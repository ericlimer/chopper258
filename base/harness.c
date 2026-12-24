//
// Deterministic replay harness core (Phase 0). See base/harness.h for the why.
//
// This file owns the modes, the .rec / .digest files, the virtual clock
// accumulator, the input record/replay buffers, and the two-channel digest
// comparison. It knows nothing about the game's globals -- the sim-state hash
// is built in game/harness_state.h and handed to harness_tick().
//

#include "harness.h"
#include "shared.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <stdint.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>

// ---------------------------------------------------------------- modes ----
static bool         s_headless    = false;
static bool         s_debug       = false;
static bool         s_dump_terrain = false;
static bool         s_dump_terrain_model = false;
static bool         s_entity_selftest = false;
static bool         s_world_selftest = false;
static bool         s_mission_selftest = false;
static bool         s_campaign_selftest = false;
static const char  *s_campaign_check = NULL;
static int          s_pilot_override = 0;   // --pilot rookie|veteran (tests/pilots.sh)
static bool         s_campaign_sim = false; // --campaign-sim: play campaigns out on paper
static int          s_procgen = 0;          // Phase 10: 1 --procgen, 2 --procgen-map, 3 --procgen-selftest
static uint64_t     s_procgen_seed = 0;
static int          s_procgen_depth = 0;
static bool         s_fog          = false;
static int          s_renderscale = 3;
static rec_mode_t   s_rec         = REC_OFF;
static clock_mode_t s_clock       = CLK_PACED;

static const char *s_data_dir = NULL;

// Map file hash: record = what this run loaded; replay = what the .rec says.
static uint64_t s_map_hash      = 0;
static bool     s_rec_map_known = false;
// Missions (Phase 5) are hashed separately: recordings made before them carry
// no "missions" line and are not checked against it.
static uint64_t s_missions_hash      = 0;
static bool     s_rec_missions_known = false;

static char s_rec_path[PATH_MAX];
static char s_digest_path[PATH_MAX];

// Session recording (#19): normal play is REC_RECORD with s_session set. It
// writes a file at each mission end, and the game still uses the real roster.
static bool s_session = false;
// --feed: the "keyboard" is another recording's input (tests/sessions.sh).
static bool s_fed     = false;
// Phase 6: a session plays a saved campaign (game/campaign_game.h); a golden
// plays the built-in roster. A session's .rec says so ("campaigns"), so its
// replay takes the same path; a --record golden's doesn't.
static bool s_rec_campaigns = false;

// ---------------------------------------------------------------- seeds ----
static uint64_t s_seed_world = 0x243F6A8885A308D3ULL;
static uint64_t s_seed_play  = 0x13198A2E03707344ULL;

// ------------------------------------------------------------ sim clock ----
static int64_t s_sim_ns = 0;

// -------------------------------------------------------- input buffers ----
// keypressed(): we record the total number of calls (the tick bound) and the
// ordinals at which the result was true (compact -- keys are sparse).
static uint64_t  s_kp_calls    = 0;   // record: running total; replay: bound
static uint64_t *s_kp_true     = NULL;
static size_t    s_kp_true_n   = 0, s_kp_true_cap = 0;

// readkey(): one recorded value per call, in call order.
static int      *s_rk          = NULL;
static size_t    s_rk_n        = 0, s_rk_cap = 0;

// replay cursors
static uint64_t  s_kp_idx        = 0;   // next keypressed ordinal
static size_t    s_kp_true_cur   = 0;
static size_t    s_rk_idx        = 0;   // next readkey ordinal

// --feed: the same arrays, holding the input to play while recording anew.
static struct {
    uint64_t  kp_calls, kp_idx;
    uint64_t *kp_true;
    size_t    kp_true_n, kp_true_cur;
    int      *rk;
    size_t    rk_n, rk_idx;
} s_feed;

// ------------------------------------------------------- roster reads ----
// One entry per harness_fopen_input() of a session, in call order. Recorded
// like input, because the game re-reads the roster before every mission.
typedef struct { char *data; size_t len; } roster_t;   // len 0 = no file
static roster_t *s_roster   = NULL;
static size_t    s_roster_n = 0, s_roster_idx = 0;

// ------------------------------------------------------------- digests ----
typedef struct { uint64_t sim, frame; } digest_t;
static digest_t *s_dig        = NULL;   // record: buffered; replay: expected
static size_t    s_dig_n      = 0, s_dig_cap = 0;
static size_t    s_tick       = 0;      // ticks emitted so far
// The two channels are tracked independently so the report can distinguish a
// deliberate frame-only change (re-baseline candidate) from a sim divergence
// (a real regression, or a gameplay change that needs a re-record). See §4.
static long      s_first_sim_div   = -1;
static long      s_first_frame_div = -1;
static bool      s_have_expected = false;
static bool      s_failed     = false;

// ------------------------------------------------------------- helpers ----
static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n);
    if (!q) { fprintf(stderr, "harness: out of memory\n"); exit(3); }
    return q;
}

static void push_kp_true(uint64_t ord)
{
    if (s_kp_true_n == s_kp_true_cap) {
        s_kp_true_cap = s_kp_true_cap ? s_kp_true_cap * 2 : 256;
        s_kp_true = xrealloc(s_kp_true, s_kp_true_cap * sizeof *s_kp_true);
    }
    s_kp_true[s_kp_true_n++] = ord;
}

static void push_rk(int v)
{
    if (s_rk_n == s_rk_cap) {
        s_rk_cap = s_rk_cap ? s_rk_cap * 2 : 256;
        s_rk = xrealloc(s_rk, s_rk_cap * sizeof *s_rk);
    }
    s_rk[s_rk_n++] = v;
}

static void push_dig(uint64_t sim, uint64_t frame)
{
    if (s_dig_n == s_dig_cap) {
        s_dig_cap = s_dig_cap ? s_dig_cap * 2 : 4096;
        s_dig = xrealloc(s_dig, s_dig_cap * sizeof *s_dig);
    }
    s_dig[s_dig_n].sim = sim;
    s_dig[s_dig_n].frame = frame;
    s_dig_n++;
}

static roster_t *push_roster(void)
{
    s_roster = xrealloc(s_roster, (s_roster_n + 1) * sizeof *s_roster);
    s_roster[s_roster_n] = (roster_t) { NULL, 0 };
    return &s_roster[s_roster_n++];
}

static void roster_append(roster_t *r, const void *data, size_t n)
{
    r->data = xrealloc(r->data, r->len + n);
    memcpy(r->data + r->len, data, n);
    r->len += n;
}

static void set_paths(const char *rec)
{
    snprintf(s_rec_path, sizeof s_rec_path, "%s", rec);
    snprintf(s_digest_path, sizeof s_digest_path, "%s", rec);
    size_t L = strlen(s_digest_path);
    if (L >= 4 && strcmp(s_digest_path + L - 4, ".rec") == 0)
        strcpy(s_digest_path + L - 4, ".digest");
    else
        snprintf(s_digest_path + L, sizeof s_digest_path - L, ".digest");
}

// ----------------------------------------------------------- file load ----
static void load_expected_digest(void)
{
    FILE *f = fopen(s_digest_path, "rb");
    if (!f) return;                 // no golden yet -> replay will bootstrap one
    unsigned long tick;
    unsigned long long sim, frame;
    while (fscanf(f, "%lu %llx %llx", &tick, &sim, &frame) == 3)
        push_dig(sim, frame);
    fclose(f);
    s_have_expected = (s_dig_n > 0);
    // The buffered digests now hold the EXPECTED golden; reset the write count
    // so record-vs-replay bookkeeping stays separate (replay never re-writes it
    // when expected values are present).
}

static void load_rec(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "harness: cannot open replay file %s\n", path); exit(2); }

    char line[65536];
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "world ", 6) == 0) {
            s_seed_world = strtoull(line + 6, NULL, 0);
        } else if (strncmp(line, "play ", 5) == 0) {
            s_seed_play = strtoull(line + 5, NULL, 0);
        } else if (strncmp(line, "map ", 4) == 0) {
            s_map_hash = strtoull(line + 4, NULL, 16);
            s_rec_map_known = true;
        } else if (strncmp(line, "missions ", 9) == 0) {
            s_missions_hash = strtoull(line + 9, NULL, 16);
            s_rec_missions_known = true;
        } else if (strncmp(line, "campaigns", 9) == 0) {
            s_rec_campaigns = true;
        } else if (strncmp(line, "kp_calls ", 9) == 0) {
            s_kp_calls = strtoull(line + 9, NULL, 0);
        } else if (strncmp(line, "kp_true", 7) == 0) {
            char *p = line + 7;
            while (*p) {
                while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
                if (!*p) break;
                char *end;
                unsigned long long v = strtoull(p, &end, 0);
                if (end == p) break;
                push_kp_true((uint64_t) v);
                p = end;
            }
        } else if (strncmp(line, "rk ", 3) == 0) {
            // "rk <ord> <val>" -- ord is implicit (order) but recorded for clarity
            unsigned long ord; long val;
            if (sscanf(line + 3, "%lu %ld", &ord, &val) == 2)
                push_rk((int) val);
        } else if (strncmp(line, "roster", 6) == 0 && line[6] != '+') {
            push_roster();          // "roster" starts a read; no "roster+" = no file
        } else if (strncmp(line, "roster+ ", 8) == 0 && s_roster_n > 0) {
            unsigned b;
            for (const char *p = line + 8; sscanf(p, "%2x", &b) == 1; p += 2) {
                char c = (char) b;
                roster_append(&s_roster[s_roster_n - 1], &c, 1);
            }
        }
    }
    fclose(f);
    if (s_rec == REC_REPLAY) load_expected_digest();
}

// ----------------------------------------------------------- file save ----
// Both return false (after saying why) if the file isn't safely on disk.
static bool close_written(FILE *f, const char *path)
{
    bool ok = !ferror(f);
    if (fclose(f) != 0) ok = false;
    if (!ok) fprintf(stderr, "harness: error writing %s\n", path);
    return ok;
}

static bool write_rec(void)
{
    FILE *f = fopen(s_rec_path, "wb");
    if (!f) { fprintf(stderr, "harness: cannot write %s\n", s_rec_path); return false; }
    fprintf(f, "CHOPPER258-REC 1\n");
    fprintf(f, "world %llu\n", (unsigned long long) s_seed_world);
    fprintf(f, "play %llu\n",  (unsigned long long) s_seed_play);
    fprintf(f, "map %016llx\n", (unsigned long long) s_map_hash);
    fprintf(f, "missions %016llx\n", (unsigned long long) s_missions_hash);
    if (s_session) fprintf(f, "campaigns\n");
    fprintf(f, "kp_calls %llu\n", (unsigned long long) s_kp_calls);
    for (size_t i = 0; i < s_kp_true_n; ) {
        fprintf(f, "kp_true");
        for (size_t j = 0; j < 32 && i < s_kp_true_n; j++, i++)
            fprintf(f, " %llu", (unsigned long long) s_kp_true[i]);
        fprintf(f, "\n");
    }
    for (size_t i = 0; i < s_rk_n; i++)
        fprintf(f, "rk %zu %d\n", i, s_rk[i]);
    for (size_t i = 0; i < s_roster_n; i++) {
        fprintf(f, "roster\n");
        for (size_t j = 0; j < s_roster[i].len; j++) {
            if (j % 64 == 0) fprintf(f, "%sroster+ ", j ? "\n" : "");
            fprintf(f, "%02x", (unsigned char) s_roster[i].data[j]);
        }
        if (s_roster[i].len) fprintf(f, "\n");
    }
    return close_written(f, s_rec_path);
}

static bool write_digest(void)
{
    FILE *f = fopen(s_digest_path, "wb");
    if (!f) { fprintf(stderr, "harness: cannot write %s\n", s_digest_path); return false; }
    for (size_t t = 0; t < s_dig_n; t++)
        fprintf(f, "%zu %016llx %016llx\n", t,
                (unsigned long long) s_dig[t].sim,
                (unsigned long long) s_dig[t].frame);
    return close_written(f, s_digest_path);
}

// ------------------------------------------------------------ sessions ----
#define SESSIONS_KEPT   50
#define NAMED_MISSIONS  10      // keeps the longest name under NAME_MAX (255)

static char s_sess_stamp[32];               // launch time, starts every name
static char s_sess_dir[PATH_MAX - 512];     // "" until the first write
static char s_sess_path[PATH_MAX];          // the .rec on disk now, or ""
static char s_sess_names[NAMED_MISSIONS][32];
static int  s_sess_missions = 0;
static bool s_sess_broken   = false;        // warned once; stop trying

// mkdir -p, then remember it. False if there is nowhere to write.
static bool session_dir(void)
{
    if (s_sess_dir[0]) return true;
    const char *xdg = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
    char d[sizeof s_sess_dir];
    int n;
    if (xdg && xdg[0] == '/') n = snprintf(d, sizeof d, "%s/chopper258/sessions", xdg);
    else if (home && home[0]) n = snprintf(d, sizeof d, "%s/.local/state/chopper258/sessions", home);
    else return false;
    if (n < 0 || (size_t) n >= sizeof d) return false;
    for (char *p = d + 1; ; p++) {
        if (*p != '/' && *p != 0) continue;
        char c = *p;
        *p = 0;
        if (mkdir(d, 0755) != 0 && errno != EEXIST) return false;
        *p = c;
        if (!c) break;
    }
    strcpy(s_sess_dir, d);
    return true;
}

// Only names we could have made: YYYYMMDD-HHMMSS_*.rec
static int is_session_rec(const struct dirent *e)
{
    const char *n = e->d_name;
    size_t len = strlen(n);
    for (int i = 0; i < 15; i++)
        if (i == 8 ? n[i] != '-' : (n[i] < '0' || n[i] > '9')) return 0;
    return n[15] == '_' && strcmp(n + len - 4, ".rec") == 0;
}

static void unlink_pair(const char *rec)
{
    char dig[PATH_MAX];
    snprintf(dig, sizeof dig, "%.*s.digest", (int) (strlen(rec) - 4), rec);
    unlink(rec);
    unlink(dig);
}

static void prune_sessions(void)
{
    struct dirent **e;
    int n = scandir(s_sess_dir, &e, is_session_rec, alphasort);   // oldest first
    for (int i = 0; i < n; i++) {
        if (i < n - SESSIONS_KEPT) {
            char path[PATH_MAX];
            snprintf(path, sizeof path, "%s/%s", s_sess_dir, e[i]->d_name);
            unlink_pair(path);
        }
        free(e[i]);
    }
    if (n >= 0) free(e);
}

// Write everything since launch, under a name listing the missions so far, and
// drop the previous, shorter version. Nothing here may stop the game.
static void session_save(void)
{
    if (s_sess_broken) return;
    s_sess_broken = true;                   // until this save succeeds
    if (!session_dir()) {
        fprintf(stderr, "chopper258: no folder for session recordings; not keeping this one\n");
        return;
    }

    char name[256], path[PATH_MAX], dig[PATH_MAX], tmp[PATH_MAX];
    size_t L = (size_t) snprintf(name, sizeof name, "%s", s_sess_stamp);
    for (int i = 0; i < s_sess_missions && i < NAMED_MISSIONS; i++)
        L += (size_t) snprintf(name + L, sizeof name - L, "_%s", s_sess_names[i]);
    if (s_sess_missions > NAMED_MISSIONS)
        snprintf(name + L, sizeof name - L, "_and-%d-more", s_sess_missions - NAMED_MISSIONS);
    snprintf(path, sizeof path, "%s/%s.rec", s_sess_dir, name);
    snprintf(dig,  sizeof dig,  "%s/%s.digest", s_sess_dir, name);

    // Write aside, then rename: a kill mid-write can't damage a finished one.
    snprintf(tmp, sizeof tmp, "%s/.writing-%ld.rec", s_sess_dir, (long) getpid());
    set_paths(tmp);
    if (!write_digest() || !write_rec()
        || rename(s_digest_path, dig) != 0 || rename(s_rec_path, path) != 0) {
        fprintf(stderr, "chopper258: could not save the session recording in %s\n", s_sess_dir);
        unlink_pair(s_rec_path);
        return;
    }
    if (s_sess_path[0] && strcmp(s_sess_path, path) != 0) unlink_pair(s_sess_path);
    strcpy(s_sess_path, path);
    prune_sessions();
    s_sess_broken = false;
}

void harness_session_mission(int mission, bool alive)
{
    if (!s_session) return;
    if (s_sess_missions < NAMED_MISSIONS) {
        char *out = s_sess_names[s_sess_missions];
        const char *fate = alive ? "alive" : "killed";
        if (mission > 0) snprintf(out, sizeof s_sess_names[0], "m%02d-%s", mission, fate);
        else             snprintf(out, sizeof s_sess_names[0], "practice-%s", fate);
    }
    s_sess_missions++;
    session_save();
}

void harness_session_score(int score)
{
    if (!s_session || s_sess_missions == 0) return;
    if (s_sess_missions <= NAMED_MISSIONS) {
        char *out = s_sess_names[s_sess_missions - 1];
        size_t L = strlen(out);
        snprintf(out + L, sizeof s_sess_names[0] - L, "-%dpts", score);
    }
    session_save();
}

// Turn what load_rec() just read into the keyboard for a new recording.
static void feed_from_loaded(void)
{
    s_feed.kp_calls = s_kp_calls;
    s_feed.kp_true = s_kp_true;  s_feed.kp_true_n = s_kp_true_n;
    s_feed.rk = s_rk;            s_feed.rk_n = s_rk_n;
    s_kp_calls = 0;
    s_kp_true = NULL;  s_kp_true_n = s_kp_true_cap = 0;
    s_rk = NULL;       s_rk_n = s_rk_cap = 0;
    s_roster_n = 0;
    s_fed = true;
}

static void harness_atexit(void) { harness_finish(0); }

// ---------------------------------------------------------------- init ----
void harness_init_from_args(int argc, char **argv)
{
    const char *rec = NULL, *rep = NULL, *feed = NULL;
    bool sessions = true;
    bool force_virtual = false, force_paced = false, seed_explicit = false;
    uint64_t seed_val = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if      (strcmp(a, "--headless") == 0) s_headless = true;
        else if (strcmp(a, "--debug")    == 0) s_debug = true;
        else if (strcmp(a, "--dump-terrain") == 0) s_dump_terrain = true;
        else if (strcmp(a, "--dump-terrain-model") == 0) s_dump_terrain_model = true;
        else if (strcmp(a, "--entity-selftest") == 0) s_entity_selftest = true;
        else if (strcmp(a, "--world-selftest") == 0) s_world_selftest = true;
        else if (strcmp(a, "--mission-selftest") == 0) s_mission_selftest = true;
        else if (strcmp(a, "--campaign-selftest") == 0) s_campaign_selftest = true;
        else if (strcmp(a, "--campaign-check") == 0 && i + 1 < argc) s_campaign_check = argv[++i];
        else if (strcmp(a, "--campaign-sim") == 0) s_campaign_sim = true;
        else if (strcmp(a, "--procgen-selftest") == 0) s_procgen = 3;
        else if ((strcmp(a, "--procgen") == 0 || strcmp(a, "--procgen-map") == 0) && i + 2 < argc) {
            s_procgen = strcmp(a, "--procgen") == 0 ? 1 : 2;
            char *end;
            s_procgen_seed = strtoull(argv[++i], &end, 0);
            if (*end) { fprintf(stderr, "harness: %s takes SEED DEPTH (whole numbers)\n", a); exit(2); }
            s_procgen_depth = (int) strtol(argv[++i], &end, 10);
            if (*end || s_procgen_depth < 1 || s_procgen_depth > 10000) {
                fprintf(stderr, "harness: %s takes SEED DEPTH (depth 1-10000)\n", a); exit(2);
            }
        }
        else if (strcmp(a, "--pilot") == 0 && i + 1 < argc) {
            const char *w = argv[++i];
            if (strcmp(w, "rookie") == 0) s_pilot_override = 1;
            else if (strcmp(w, "veteran") == 0) s_pilot_override = 2;
            else { fprintf(stderr, "harness: --pilot takes rookie or veteran\n"); exit(2); }
        }
        else if (strcmp(a, "--fog")      == 0) s_fog = true;
        else if (strcmp(a, "--virtual")  == 0) force_virtual = true;
        else if (strcmp(a, "--paced")    == 0) force_paced = true;
        else if (strcmp(a, "--record") == 0 && i + 1 < argc) rec = argv[++i];
        else if (strcmp(a, "--replay") == 0 && i + 1 < argc) rep = argv[++i];
        else if (strcmp(a, "--feed")   == 0 && i + 1 < argc) feed = argv[++i];
        else if (strcmp(a, "--no-session") == 0) sessions = false;
        else if (strcmp(a, "--data")   == 0 && i + 1 < argc) s_data_dir = argv[++i];
        else if (strcmp(a, "--seed")   == 0 && i + 1 < argc) {
            seed_explicit = true; seed_val = strtoull(argv[++i], NULL, 0);
        } else {
            int n = atoi(a);
            if (n > 0) s_renderscale = n;   // preserve original render-scale arg
        }
    }

    if (rep && (rec || feed)) {
        fprintf(stderr, "harness: --replay can't be combined with --record or --feed\n");
        exit(2);
    }
    if (rec) { s_rec = REC_RECORD; set_paths(rec); }
    else if (rep) { s_rec = REC_REPLAY; set_paths(rep); }
    else if (sessions && !s_debug && (!s_headless || feed)) {
        // Normal play. --debug is left out: its palette keys wouldn't replay.
        // The self-check and dump modes pass through here too, but only a
        // finished mission writes anything.
        s_rec = REC_RECORD;
        s_session = true;
        time_t now = time(NULL);
        strftime(s_sess_stamp, sizeof s_sess_stamp, "%Y%m%d-%H%M%S", localtime(&now));
    }

    if (force_virtual)                         s_clock = CLK_VIRTUAL;
    else if (force_paced)                      s_clock = CLK_PACED;
    else if (s_headless || s_rec == REC_REPLAY || s_mission_selftest) s_clock = CLK_VIRTUAL;
    else                                       s_clock = CLK_PACED;

    if (s_rec == REC_REPLAY) {
        load_rec(rep);              // seeds + input come from the recording
    } else if (feed && !seed_explicit) {
        load_rec(feed);
        feed_from_loaded();
    } else {
        if (feed) { load_rec(feed); feed_from_loaded(); }
        uint64_t base;
        if (seed_explicit) {
            base = seed_val;
        } else {
            base = (uint64_t) time(NULL) * 2654435761ULL
                 ^ ((uint64_t) getpid() << 21)
                 ^ (uint64_t) (uintptr_t) &base;
        }
        s_seed_world = base ^ 0x9E3779B97F4A7C15ULL;
        s_seed_play  = base ^ 0xC2B2AE3D27D4EB4FULL;
        if (s_seed_world == 0) s_seed_world = 0x243F6A8885A308D3ULL;
        if (s_seed_play  == 0) s_seed_play  = 0x13198A2E03707344ULL;
    }

    if (s_rec == REC_RECORD && !s_session)
        atexit(harness_atexit);
}

bool         harness_is_headless(void) { return s_headless; }
bool         harness_is_debug(void)    { return s_debug; }
bool         harness_dump_terrain(void){ return s_dump_terrain; }
bool         harness_dump_terrain_model(void){ return s_dump_terrain_model; }
bool         harness_entity_selftest(void)   { return s_entity_selftest; }
bool         harness_world_selftest(void)    { return s_world_selftest; }
bool         harness_mission_selftest(void)  { return s_mission_selftest; }
bool         harness_campaign_selftest(void) { return s_campaign_selftest; }
const char  *harness_campaign_check(void)    { return s_campaign_check; }
int          harness_pilot_override(void)    { return s_pilot_override; }
bool         harness_campaign_sim(void)      { return s_campaign_sim; }
int          harness_procgen(uint64_t *seed, int *depth)
{
    if (seed) *seed = s_procgen_seed;
    if (depth) *depth = s_procgen_depth;
    return s_procgen;
}
bool         harness_saves(void)     { return s_rec == REC_OFF || s_session; }
bool         harness_campaigns(void) { return harness_saves() || (s_rec == REC_REPLAY && s_rec_campaigns); }
bool         harness_fog(void)         { return s_fog; }
const char  *harness_data_dir(void)    { return s_data_dir; }
int          harness_renderscale(void) { return s_renderscale; }
rec_mode_t   harness_rec_mode(void)    { return s_rec; }
clock_mode_t harness_clock_mode(void)  { return s_clock; }
bool         harness_is_replaying(void){ return s_rec == REC_REPLAY || s_fed; }

// --------------------------------------------------------------- clock ----
void    harness_advance_ns(int64_t ns) { if (ns > 0) s_sim_ns += ns; }
int64_t harness_sim_now_ns(void)       { return s_sim_ns; }
bool    harness_clock_is_virtual(void) { return s_clock == CLK_VIRTUAL; }

// --------------------------------------------------------------- seeds ----
void harness_get_seeds(uint64_t *world, uint64_t *play)
{
    if (world) *world = s_seed_world;
    if (play)  *play  = s_seed_play;
}

// --------------------------------------------------------------- input ----
static bool feed_keypressed(void)
{
    if (s_feed.kp_idx >= s_feed.kp_calls) harness_finish(0);
    uint64_t ord = s_feed.kp_idx++;
    if (s_feed.kp_true_cur >= s_feed.kp_true_n || s_feed.kp_true[s_feed.kp_true_cur] != ord)
        return false;
    s_feed.kp_true_cur++;
    return true;
}

static char feed_readkey(void)
{
    if (s_feed.rk_idx >= s_feed.rk_n) { harness_finish(0); return 0; }
    return (char) s_feed.rk[s_feed.rk_idx++];
}

bool harness_keypressed(bool real)
{
    if (s_fed) real = feed_keypressed();
    switch (s_rec) {
    case REC_OFF:
        return real;
    case REC_RECORD: {
        uint64_t ord = s_kp_calls++;
        if (real) push_kp_true(ord);
        return real;
    }
    case REC_REPLAY:
        if (s_kp_idx >= s_kp_calls) {   // recording is spent
            harness_finish(s_failed ? 1 : 0);
            return false;               // (reached only when not headless)
        }
        {
            uint64_t ord = s_kp_idx++;
            if (s_kp_true_cur < s_kp_true_n && s_kp_true[s_kp_true_cur] == ord) {
                s_kp_true_cur++;
                return true;
            }
            return false;
        }
    }
    return real;
}

char harness_readkey(char real)
{
    if (s_fed) real = feed_readkey();
    switch (s_rec) {
    case REC_OFF:
        return real;
    case REC_RECORD:
        push_rk((int) real);
        return real;
    case REC_REPLAY:
        if (s_rk_idx >= s_rk_n) {
            harness_finish(s_failed ? 1 : 0);
            return 0;
        }
        return (char) s_rk[s_rk_idx++];
    }
    return real;
}

// -------------------------------------------------------------- digest ----
uint64_t harness_fnv_init(void) { return 1469598103934665603ULL; }

uint64_t harness_fnv(uint64_t h, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *) data;
    for (size_t i = 0; i < len; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

uint64_t harness_hash_fb(void)
{
    uint64_t h = harness_fnv_init();
    h = harness_fnv(h, fb.pixels, sizeof fb.pixels);
    h = harness_fnv(h, &fb.palette, sizeof fb.palette);
    h = harness_fnv(h, &fb.color,   sizeof fb.color);
    h = harness_fnv(h, &fb.bkcolor, sizeof fb.bkcolor);
    return h;
}

void harness_tick(uint64_t sim_hash, uint64_t frame_hash)
{
    if (s_rec == REC_OFF) return;

    if (s_rec == REC_RECORD) {
        push_dig(sim_hash, frame_hash);
        s_tick++;
        return;
    }

    // REPLAY
    if (s_have_expected) {
        if (s_tick < s_dig_n) {
            digest_t e = s_dig[s_tick];
            if (e.sim != sim_hash && s_first_sim_div < 0) {
                s_first_sim_div = (long) s_tick;
                s_failed = true;
                fprintf(stderr, "SIM DIVERGENCE at tick %zu: expected %016llx got %016llx\n",
                        s_tick, (unsigned long long) e.sim, (unsigned long long) sim_hash);
            }
            if (e.frame != frame_hash && s_first_frame_div < 0) {
                s_first_frame_div = (long) s_tick;
                s_failed = true;
                fprintf(stderr, "FRAME divergence at tick %zu: expected %016llx got %016llx\n",
                        s_tick, (unsigned long long) e.frame, (unsigned long long) frame_hash);
            }
        }
    } else {
        push_dig(sim_hash, frame_hash);   // bootstrap a golden from a bare .rec
    }
    s_tick++;
}

// --------------------------------------------------------------- finish ----
void harness_finish(int status)
{
    static bool done = false;
    if (done) { if (s_headless) exit(status); return; }
    done = true;

    if (s_rec == REC_RECORD && !s_session) {   // a session is saved at mission ends
        write_rec();
        write_digest();
        fprintf(stderr, "harness: recorded %llu ticks to %s (+ %s)\n",
                (unsigned long long) s_kp_calls, s_rec_path, s_digest_path);
    } else if (s_rec == REC_REPLAY) {
        if (!s_have_expected) {
            write_digest();
            fprintf(stderr, "harness: bootstrapped golden %s (%zu ticks)\n",
                    s_digest_path, s_dig_n);
        } else if (s_failed) {
            if (s_first_sim_div >= 0) {
                // Sim moved: a real regression, or a deliberate gameplay change
                // that requires a re-record (never a plain frame re-baseline).
                fprintf(stderr, "REPLAY FAIL: SIM diverged at tick %ld (of %zu); "
                        "frame %s. The sim channel is the invariant -- investigate, "
                        "or re-record if the gameplay change was intended.\n",
                        s_first_sim_div, s_dig_n,
                        s_first_frame_div >= 0 ? "also moved" : "clean");
            } else {
                // Frame-only: sim held across the whole trail. If the visual change
                // was intended (HUD/art), re-baseline the frame digest; otherwise
                // it is a rendering regression.
                fprintf(stderr, "REPLAY FAIL: FRAME-only divergence, first at tick %ld "
                        "(of %zu); SIM clean across all %zu ticks. If the visual change "
                        "was intended, re-baseline the frame digest; else it is a "
                        "rendering regression.\n",
                        s_first_frame_div, s_dig_n, s_dig_n);
            }
            status = 1;
        } else if (s_tick != s_dig_n) {
            // Replay ended (usually a recorded Esc/Q) before reproducing every
            // golden tick, or ran past them -- a control-flow divergence.
            fprintf(stderr, "REPLAY FAIL: replayed %zu ticks, golden has %zu "
                    "[kp %llu/%llu, rk %zu/%zu]\n",
                    s_tick, s_dig_n, (unsigned long long) s_kp_idx,
                    (unsigned long long) s_kp_calls, s_rk_idx, s_rk_n);
            status = 1;
        } else {
            fprintf(stderr, "REPLAY OK: %zu ticks matched\n", s_tick);
            status = 0;
        }
    }

    if (s_headless) exit(status);
}

// --- content files -------------------------------------------------------
void harness_set_map_hash(uint64_t hash)
{
    if (s_rec == REC_RECORD) { s_map_hash = hash; return; }
    if (s_rec != REC_REPLAY || !s_rec_map_known || hash == s_map_hash) return;
    fprintf(stderr, "REPLAY FAIL: %s was recorded against different content files "
            "(data/maps/map1.json or data/entities/; recorded %016llx, loaded %016llx). "
            "Content is part of the input: re-record the golden if the change was intended.\n",
            s_rec_path, (unsigned long long) s_map_hash, (unsigned long long) hash);
    exit(1);
}

// --- external file isolation ---------------------------------------------
static FILE *open_roster(const roster_t *r)
{
    return r->len ? fmemopen(r->data, r->len, "rb") : NULL;
}

FILE *harness_fopen_input(const char *path)
{
    // A session plays with the real roster, so it keeps what each read saw.
    if (s_session) {
        roster_t *r = push_roster();
        FILE *f = fopen(path, "rb");
        if (!f) return NULL;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) roster_append(r, buf, n);
        fclose(f);
        return open_roster(r);
    }
    // Replaying one hands the same reads back, in order.
    if (s_rec == REC_REPLAY && s_roster_idx < s_roster_n)
        return open_roster(&s_roster[s_roster_idx++]);
    // Deliberate recordings and their replays must not depend on ambient files,
    // so the roster falls back to its built-in defaults.
    if (s_rec != REC_OFF) return NULL;
    return fopen(path, "rb");
}

FILE *harness_fopen_output(const char *path)
{
    // Record and replay must not persist to the real save; discard the write.
    // A session is normal play: it saves.
    if (s_rec != REC_OFF && !s_session) return fopen("/dev/null", "wb");
    return fopen(path, "wb");
}

void harness_set_missions_hash(uint64_t hash)
{
    if (s_rec == REC_RECORD) { s_missions_hash = hash; return; }
    if (s_rec != REC_REPLAY || !s_rec_missions_known || hash == s_missions_hash) return;
    fprintf(stderr, "REPLAY FAIL: %s was recorded against different missions (data/missions/; "
            "recorded %016llx, loaded %016llx). Content is part of the input: re-record the "
            "golden if the change was intended.\n",
            s_rec_path, (unsigned long long) s_missions_hash, (unsigned long long) hash);
    exit(1);
}
