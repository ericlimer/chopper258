//
// The entrypoint and main loop of the chopper3 project.
// note: This is the main thread.
//
// The main thread handles interfacing with SDL, and currently communicates with the game thread
// by reading the framebuffer, and writing input down a pipe.
//
// For game code see: base/chopper2.cpp

#include "base/shared.h"
#include "base/sdl.h"
#include "base/input.h"
#include "base/sound.h"
#include "base/render.h"
#include "base/harness.h"
#include "base/turbo.h"
#include "base/json.h"
#include "game/map.h"
#include "game/terrain_model.h"
#include "game/entity.h"
#include "game/entity_def.h"
#include "game/mission.h"
#include "game/campaign.h"
#include "game/campaign_rules.h"
#include "game/procgen.h"

#include <stdio.h>
#include <signal.h>
#include <sys/time.h>
#include <time.h>
#include <execinfo.h>
#include <unistd.h>
#include <assert.h>
#include <pthread.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

int64_t basenanos; // initted at main
int frames;

pthread_t game_thread;

int64_t clocknanos();
static void run_game_thread();
static Map *load_world_map(void);
static EntityDefs *load_entity_defs(void);
static Missions *load_missions(void);
static Missions *load_operations(void);
bool game_set_operations(const Missions *ops, char *err, size_t errlen);   // game/campaign_hub.h
static CampaignRules *load_campaign_rules(void);
bool game_set_campaign_rules(CampaignRules *r, char *err, size_t errlen);   // game/campaign_hub.h
int  game_campaign_sim(const CampaignRules *r);                                    // game/campaign_hub.h
bool game_set_missions(const Missions *ms, char *err, size_t errlen);   // game/mission_game.h
int  mission_selftest(void);                     // game/mission_selftest.h
bool game_set_entity_defs(const EntityDefs *d, char *err, size_t errlen);   // game/entity_game.h
void game_set_map(Map *m);   // game/chopper2.c
void game_set_terrain(TerrainModel *t);   // game/chopper2.c
int  terrain_model_dump(const TerrainModel *t);  // game/terrain_model_dump.c
int  entity_selftest(void);                      // game/entity_selftest.h
int  world_selftest(void);                       // game/world_selftest.h
int  campaign_check(const char *path);           // game/campaign_game.h
bool game_set_endless(const ProcgenConfig *c, char *err, size_t errlen);   // game/campaign_endless.h
int  procgen_selftest(void);                     // game/procgen_selftest.h
static ProcgenConfig *load_endless(void);
static void derive_terrain(const Map *map);

int main(int argc, char **argv)
{
    harness_init_from_args(argc, argv);

    // Seed the two RNG streams (I-5) from the harness before any game code runs.
    {
        uint64_t world, play;
        harness_get_seeds(&world, &play);
        rng_set_seeds(world, play);
    }

    basenanos = clocknanos();

    Map *map = load_world_map();
    game_set_map(map);
    EntityDefs *defs = load_entity_defs();
    {
        char err[512];
        if (!game_set_entity_defs(defs, err, sizeof err)) {
            fprintf(stderr, "chopper258: bad entity content: %s\n", err);
            exit(2);
        }
    }
    // What a recording checks: the first map's file and the entity kinds it can
    // meet (the legacy five and what it places). Phase 9: later maps and the
    // kinds only they place are campaign content no golden can reach, so they
    // can be added and edited without failing every recording.
    {
        bool *used = calloc((size_t) defs->n + 1, sizeof *used);
        if (!used) { fprintf(stderr, "chopper258: out of memory\n"); exit(2); }
        for (int16_t k = 1; k <= defs->n; k++) used[k] = entity_def(defs, k)->legacy;
        for (int i = 0; i < map_screen_count(map); i++) {
            int id = map_screen_id(map, i), n = 0;
            if (map_owner(map, id) != 0) continue;
            const MapEntity *pe = map_entities(map, id, &n);
            for (int k = 0; k < n; k++) used[entity_kind(defs, pe[k].kind)] = true;
        }
        uint64_t kinds = entity_defs_hash_of(defs, used);
        free(used);
        harness_set_map_hash(harness_fnv(map_file_hash(map), &kinds, sizeof kinds));
    }
    {
        char err[512];
        Missions *ms = load_missions();
        if (!game_set_missions(ms, err, sizeof err)) {
            fprintf(stderr, "chopper258: bad mission content: %s\n", err);
            exit(2);
        }
        harness_set_missions_hash(ms->hash);
        // Phase 8: the campaign's own operations (recaptures, on-demand defences).
        // Only COMMAND offers them, so no golden reads them and no recording
        // hashes them (like data/campaign.json).
        Missions *ops = load_operations();
        if (!game_set_operations(ops, err, sizeof err)) {
            fprintf(stderr, "chopper258: bad operation content: %s\n", err);
            exit(2);
        }
    }
    // The campaign layer's rules (Phase 7): data/campaign.json, checked against
    // the missions just loaded.
    CampaignRules *rules = load_campaign_rules();
    {
        char err[512];
        if (!game_set_campaign_rules(rules, err, sizeof err)) {
            fprintf(stderr, "chopper258: bad campaign content: %s\n", err);
            exit(2);
        }
    }
    // The endless war (Phase 10): data/endless.json, how generated theatres
    // grow and what they say. Campaign-only, like the rules.
    ProcgenConfig *endless = load_endless();
    {
        char err[512];
        if (!game_set_endless(endless, err, sizeof err)) {
            fprintf(stderr, "chopper258: bad endless content: data/endless.json: %s\n", err);
            exit(2);
        }
    }
    {
        uint64_t seed;
        int depth, mode = harness_procgen(&seed, &depth);
        if (mode == 1 || mode == 2) {   // --procgen / --procgen-map SEED DEPTH
            static char text[CAMPAIGN_THEATRE_MAX + 1];
            size_t n = procgen_theatre(endless, seed, depth, text, sizeof text);
            if (!n) { fprintf(stderr, "chopper258: that theatre doesn't fit in a save\n"); return 2; }
            if (mode == 1) { fwrite(text, 1, n, stdout); printf("\n"); return 0; }
            char jerr[128];
            const char *s;
            size_t len;
            Json *j = json_parse(text, n, jerr, sizeof jerr);
            if (!j || !json_span(j, json_get(j, 0, "map"), &s, &len)) { fprintf(stderr, "chopper258: %s\n", jerr); return 2; }
            fwrite(s, 1, len, stdout);
            printf("\n");
            json_free(j);
            return 0;
        }
        if (mode == 3) {
            font_init();
            derive_terrain(map);
            return procgen_selftest();
        }
    }
    if (harness_campaign_sim())
        return game_campaign_sim(rules);

    // Campaign saves (Phase 6): randomised round trips, or read one save and
    // print it back in canonical form. No SDL, no game.
    if (harness_campaign_selftest())
        return campaign_selftest(1000);
    if (harness_campaign_check())
        return campaign_check(harness_campaign_check());

    // Terrain snapshot: draw every screen headless, print hashes, exit. No SDL.
    if (harness_dump_terrain())
    {
        font_init();
        terrain_dump();
        return 0;
    }

    // Terrain model: derive it, print it, run its self-checks, exit. No SDL.
    if (harness_dump_terrain_model())
    {
        font_init();
        TerrainModel *t = terrain_model_derive(map);
        if (!t) { fprintf(stderr, "chopper258: out of memory\n"); return 2; }
        int rc = terrain_model_dump(t);
        terrain_model_free(t);
        map_free(map);
        return rc;
    }

    // Entity system checks: real terrain, real game code, no SDL, no input.
    if (harness_entity_selftest())
    {
        font_init();
        derive_terrain(map);
        return entity_selftest();
    }
    if (harness_world_selftest())   // ( Phase 9: the later maps, same harness )
    {
        font_init();
        derive_terrain(map);
        return world_selftest();
    }

    // Mission checks: the data-driven missions against the code they replaced.
    if (harness_mission_selftest())
    {
        font_init();
        derive_terrain(map);
        return mission_selftest();
    }

    // Headless: no SDL window, no audio thread. Drive the game thread's entry
    // point directly on this thread; a replay runs to input exhaustion and the
    // harness exit()s with a pass/fail status.
    if (harness_is_headless())
    {
        if (harness_rec_mode() == REC_RECORD && !harness_is_replaying())
        {
            fprintf(stderr, "harness: --record needs a live keyboard; "
                            "run it without --headless\n");
            return 2;
        }

        font_init();      // glyph metrics feed the framebuffer, so still needed
        derive_terrain(map);
        gamecode(NULL);
        return 0;         // gamecode does not otherwise return
    }

    input_init();
    font_init();
    derive_terrain(map);
    fog.enabled = harness_fog();
    render_init(harness_renderscale());
    sound_init();

    run_game_thread();

    while (true)
    {
        frames++;

        input();
        render();
    }
}

// The semantic terrain model (Phase 3) draws every screen offscreen, so it needs
// the font and must run before the game thread touches the framebuffer.
static void derive_terrain(const Map *map)
{
    TerrainModel *t = terrain_model_derive(map);
    if (!t) { fprintf(stderr, "chopper258: out of memory deriving the terrain model\n"); exit(2); }
    game_set_terrain(t);
}

// Content lives in data/ next to bin/: <exe>/../data, unless --data says otherwise.
static void default_data_dir(char *out, size_t n)
{
    char exe[PATH_MAX] = "";
#ifdef __APPLE__
    uint32_t sz = sizeof exe;
    char raw[PATH_MAX];
    if (_NSGetExecutablePath(raw, &sz) != 0 || !realpath(raw, exe)) exe[0] = 0;
#else
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    exe[len > 0 ? len : 0] = 0;
#endif
    char *slash = strrchr(exe, '/');
    if (!slash) { snprintf(out, n, "data"); return; }   // fall back to ./data
    *slash = 0;
    snprintf(out, n, "%s/../data", exe);
}

static void data_dir(char *dir, size_t n)
{
    if (harness_data_dir()) snprintf(dir, n, "%s", harness_data_dir());
    else default_data_dir(dir, n);
}

// Entity kinds (Phase 4): data/entities/*.json. The kinds the translated code
// drives must be there, at the ids game/entity.h gives them.
static EntityDefs *load_entity_defs(void)
{
    static const char *const legacy[] = ENT_LEGACY_KINDS;
    char dir[PATH_MAX], path[PATH_MAX + 32], err[512];
    data_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/entities", dir);
    EntityDefs *d = entity_defs_load(path, legacy, (int) (sizeof legacy / sizeof legacy[0]),
                                     err, sizeof err);
    if (!d) {
        fprintf(stderr, "chopper258: cannot load the entity kinds: %s\n", err);
        exit(2);
    }
    return d;
}

// Missions (Phase 5): data/missions/*.json.
static Missions *load_missions(void)
{
    char dir[PATH_MAX], path[PATH_MAX + 32], err[512];
    data_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/missions", dir);
    Missions *ms = missions_load(path, err, sizeof err);
    if (!ms) {
        fprintf(stderr, "chopper258: cannot load the missions: %s\n", err);
        exit(2);
    }
    return ms;
}

// Campaign operations (Phase 8): data/operations/*.json, missions in the same
// format that only the campaign offers.
static Missions *load_operations(void)
{
    char dir[PATH_MAX], path[PATH_MAX + 32], err[512];
    data_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/operations", dir);
    Missions *ms = missions_load(path, err, sizeof err);
    if (!ms) {
        fprintf(stderr, "chopper258: cannot load the operations: %s\n", err);
        exit(2);
    }
    return ms;
}

// The campaign layer (Phase 7): data/campaign.json.
static CampaignRules *load_campaign_rules(void)
{
    char dir[PATH_MAX], path[PATH_MAX + 32], err[512];
    data_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/campaign.json", dir);
    CampaignRules *r = campaign_rules_load(path, err, sizeof err);
    if (!r) {
        fprintf(stderr, "chopper258: cannot load the campaign rules: %s\n", err);
        exit(2);
    }
    return r;
}

// The endless war (Phase 10): data/endless.json.
static ProcgenConfig *load_endless(void)
{
    char dir[PATH_MAX], path[PATH_MAX + 32], err[512];
    data_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/endless.json", dir);
    ProcgenConfig *c = procgen_load(path, err, sizeof err);
    if (!c) {
        fprintf(stderr, "chopper258: cannot load the endless war: %s\n", err);
        exit(2);
    }
    return c;
}

static int cmp_name(const void *a, const void *b) { return strcmp(*(char *const *) a, *(char *const *) b); }

// The world: map1.json, the original strip, first (its screens, placements and
// hash are what every recording knows), then every other data/maps/*.json in
// file-name order (Phase 9). The campaign opens the later ones as expansions.
static Map *load_world_map(void)
{
    char dir[PATH_MAX], path[PATH_MAX + 64], err[512];
    data_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/maps/map1.json", dir);

    Map *m = map_load(path, err, sizeof err);
    if (!m) {
        fprintf(stderr, "chopper258: cannot load the map: %s\n"
                        "  (content is read from <exe>/../data; use --data DIR to point elsewhere)\n",
                err);
        exit(2);
    }

    char maps[PATH_MAX + 8];
    snprintf(maps, sizeof maps, "%s/maps", dir);
    DIR *dp = opendir(maps);
    char *names[32];
    int n = 0;
    struct dirent *de;
    while (dp && (de = readdir(dp)) && n < 32) {
        size_t l = strlen(de->d_name);
        if (l < 6 || strcmp(de->d_name + l - 5, ".json") != 0 || strcmp(de->d_name, "map1.json") == 0) continue;
        names[n++] = strdup(de->d_name);
    }
    if (dp) closedir(dp);
    qsort(names, (size_t) n, sizeof *names, cmp_name);
    bool ok = true;
    for (int i = 0; i < n; i++) {
        snprintf(path, sizeof path, "%s/%s", maps, names[i]);
        free(names[i]);
        if (!ok) continue;
        Map *more = map_load(path, err, sizeof err);
        if (!more) { ok = false; continue; }
        if (!map_merge(m, more, err, sizeof err)) { map_free(more); ok = false; }
    }
    if (ok) ok = map_check_links(m, err, sizeof err);
    if (!ok) {
        fprintf(stderr, "chopper258: cannot load the maps: %s\n", err);
        exit(2);
    }
    return m;
}

static void run_game_thread()
{
    int rc = pthread_create(&game_thread, NULL, gamecode, NULL);
    assert(rc == 0);
}

int64_t rawclocknanos()
{
    struct timespec ts;
    clock_gettime( CLOCK_MONOTONIC_RAW, &ts);
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int64_t clocknanos()
{
    return rawclocknanos() - basenanos;
}

int64_t epochnanos()
{
    struct timeval tv;
    int rc = gettimeofday(&tv, NULL);
    (void)(rc);

    return tv.tv_sec * 1000000000LL + tv.tv_usec * 1000;
}

int64_t threadnanos()
{
    struct timespec ts;
    clock_gettime( CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

#ifndef NDEBUG
void logprintf(const char* fmt, ...)
{
    char buf[4096];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, 4096, fmt, ap);
    va_end(ap);

    int64_t nanos = clocknanos();
    printf("%ld.%09ld %s", nanos / 1000000000, nanos % 1000000000, buf);
}
#endif
