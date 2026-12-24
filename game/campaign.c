//
// Campaign state and its save format (Phase 6, issue #8). See game/campaign.h.
//

#include "campaign.h"
#include "crater.h"
#include "base/json.h"

#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------ defaults ----

static void set_pilot(CampaignPilot *p, const char *name, int missions, int score,
                      double dmg, const char *status, const char *rank)
{
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    snprintf(p->rank, sizeof p->rank, "%s", rank);
    snprintf(p->status, sizeof p->status, "%s", status);
    p->missions = (int16_t) missions;
    p->score = (int16_t) score;
    p->dmg = dmg;
}

void campaign_default_roster(CampaignPilot out[CAMPAIGN_PILOTS])
{
    // ( the same six load_pilots() in game/title.h has always started from )
    set_pilot(&out[0], "Mark Currie",    8, 1874,  90.0, "retired", "General");
    set_pilot(&out[1], "Gef",            3,  312,  24.3, "dead",    "2nd Liut.");
    set_pilot(&out[2], "The Rookie",     1,    1,   0.0, "alive",   "Private");
    set_pilot(&out[3], "Use arrow keys", 1,    0,   0.0, "missing", "Private");
    set_pilot(&out[4], "Mark Currie",    8, 2075, 235.0, "retired", "General");
    set_pilot(&out[5], "F1 = Make new",  1,   97,  23.1, "alive",   "Private");
}

// Everything version 1 added: one map with its bases standing, the RNG, the
// counters and stockpile at zero.
static void fill_v1(Campaign *c, const CampaignDefaults *d)
{
    snprintf(c->name, sizeof c->name, "%s", d->name ? d->name : "Campaign");
    c->rng_world = d->rng_world ? d->rng_world : 0x243F6A8885A308D3ULL;
    c->rng_play  = d->rng_play  ? d->rng_play  : 0x13198A2E03707344ULL;
    c->seed = c->rng_world;
    c->sorties = c->survived = c->score = 0;
    c->bombs = c->missiles = c->megabombs = 0;
    c->noffered = 0;
    c->current_map = 0;
    c->nmaps = 1;
    CampaignMap *m = &c->maps[0];
    memset(m, 0, sizeof *m);
    snprintf(m->id, sizeof m->id, "%s", d->map_id ? d->map_id : "map1");
    m->front_line = d->front_line;
    m->nbases = d->nbases < CAMPAIGN_MAX_BASES ? d->nbases : CAMPAIGN_MAX_BASES;
    for (int i = 0; i < m->nbases; i++)
        m->bases[i] = (CampaignBase) { d->base_screens[i], BASE_INTACT };
    m->nbuildings = d->nbuildings < CAMPAIGN_MAX_BUILDINGS ? d->nbuildings : CAMPAIGN_MAX_BUILDINGS;
}

// Everything version 2 added: the purse, and a stockpile to draw on. Version 1
// carried a stockpile but nothing ever drew on it (it was always empty), so a
// version-1 save gets the starting one. Nothing won, nothing upgraded.
static void fill_v2(Campaign *c, const CampaignDefaults *d)
{
    c->funds = d->funds > 0 ? d->funds : CAMPAIGN_START_FUNDS;
    c->bombs = d->bombs > 0 ? d->bombs : CAMPAIGN_START_BOMBS;
    c->missiles = d->missiles > 0 ? d->missiles : CAMPAIGN_START_MISSILES;
    c->megabombs = d->megabombs > 0 ? d->megabombs : CAMPAIGN_START_MEGABOMBS;
    c->won = 0;
    c->state = CAMPAIGN_ONGOING;
    for (int i = 0; i < CAMPAIGN_UPGRADES; i++) c->upgrades[i] = 0;
}

// Everything version 3 added: no reinforcements, no emplacements, no enemy
// turns yet, no base under threat. (Version 2 couldn't hold a threatened base
// or a kind of crater; its craters were converted as they were read.)
static void fill_v3(Campaign *c, const CampaignDefaults *d)
{
    (void) d;
    c->enemy_turns = 0;
    for (int i = 0; i < c->nmaps; i++) {
        c->maps[i].reinforcements = 0;
        c->maps[i].ndefenses = 0;
    }
}

// Everything version 4 added: the endless war hasn't started.
static void fill_v4(Campaign *c, const CampaignDefaults *d)
{
    (void) d;
    c->depth = 0;
    c->theatre[0] = 0;
}

void campaign_new(Campaign *c, const CampaignDefaults *d, const CampaignPilot *roster)
{
    memset(c, 0, sizeof *c);
    if (roster) memcpy(c->pilots, roster, sizeof c->pilots);
    else campaign_default_roster(c->pilots);
    fill_v1(c, d);
    fill_v2(c, d);
    fill_v3(c, d);
    fill_v4(c, d);
}

const char *campaign_upgrade_key(int axis)
{
    static const char *const k[CAMPAIGN_UPGRADES] = { "armor", "capacity", "engine" };
    return axis >= 0 && axis < CAMPAIGN_UPGRADES ? k[axis] : "?";
}

const char *campaign_state_name(CampaignState s)
{
    return s == CAMPAIGN_WON ? "won" : s == CAMPAIGN_LOST ? "lost" : "ongoing";
}

// ----------------------------------------------------------- migration ----

// One step per version: migrate[v] turns what version v saved into version v+1.
// Add a step (and bump CAMPAIGN_VERSION) whenever the format changes; never edit
// an old step, a save written by it may still be on someone's disk.
static bool migrate_0_to_1(Campaign *c, const CampaignDefaults *d, char *err, size_t errlen)
{
    (void) err; (void) errlen;
    fill_v1(c, d);      // a version-0 save is a roster and nothing else
    return true;
}

static bool migrate_1_to_2(Campaign *c, const CampaignDefaults *d, char *err, size_t errlen)
{
    (void) err; (void) errlen;
    fill_v2(c, d);      // version 1 had no economy; its (always empty) stockpile is filled
    return true;
}

static bool migrate_2_to_3(Campaign *c, const CampaignDefaults *d, char *err, size_t errlen)
{
    (void) err; (void) errlen;
    fill_v3(c, d);      // the living world starts quiet
    return true;
}

static bool migrate_3_to_4(Campaign *c, const CampaignDefaults *d, char *err, size_t errlen)
{
    (void) err; (void) errlen;
    fill_v4(c, d);      // nobody has gone past the war yet
    return true;
}

typedef bool (*MigrateStep)(Campaign *, const CampaignDefaults *, char *, size_t);
static const MigrateStep migrate[CAMPAIGN_VERSION] = { migrate_0_to_1, migrate_1_to_2, migrate_2_to_3,
                                                       migrate_3_to_4 };

bool campaign_migrate(Campaign *c, int from, const CampaignDefaults *d, char *err, size_t errlen)
{
    if (from < 0 || from > CAMPAIGN_VERSION) {
        snprintf(err, errlen, "no migration from version %d", from);
        return false;
    }
    for (int v = from; v < CAMPAIGN_VERSION; v++)
        if (!migrate[v](c, d, err, errlen)) return false;
    return true;
}

// -------------------------------------------------------------- writing ----

typedef struct { char *buf; size_t len, cap; bool oom; } Out;

static void put(Out *o, const char *fmt, ...)
{
    if (o->oom) return;
    for (;;) {
        va_list ap;
        va_start(ap, fmt);
        int n = vsnprintf(o->buf + o->len, o->cap - o->len, fmt, ap);
        va_end(ap);
        if (n < 0) { o->oom = true; return; }
        if ((size_t) n < o->cap - o->len) { o->len += (size_t) n; return; }
        size_t cap = (o->cap + (size_t) n + 1) * 2;
        char *nb = realloc(o->buf, cap);
        if (!nb) { o->oom = true; return; }
        o->buf = nb;
        o->cap = cap;
    }
}

// Printable ASCII as itself; anything else as \u00XX, which reads back to the
// same byte. Pilot names are typed at the roster and can hold any key code.
static void put_str(Out *o, const char *s)
{
    put(o, "\"");
    for (const unsigned char *p = (const unsigned char *) s; *p; p++) {
        if (*p == '"' || *p == '\\') put(o, "\\%c", *p);
        else if (*p >= 0x20 && *p < 0x7f) put(o, "%c", *p);
        else put(o, "\\u%04x", *p);
    }
    put(o, "\"");
}

// The shortest text that reads back to exactly this double.
static void put_double(Out *o, double v)
{
    char b[40];
    for (int prec = 1; prec <= 17; prec++) {
        snprintf(b, sizeof b, "%.*g", prec, v);
        if (strtod(b, NULL) == v && signbit(strtod(b, NULL)) == signbit(v)) break;
    }
    put(o, "%s", b);
}

static const char *base_state_name(CampaignBaseState s)
{
    return s == BASE_DESTROYED ? "destroyed" : s == BASE_THREATENED ? "threatened" : "intact";
}

char *campaign_write(const Campaign *c, size_t *len)
{
    Out o = { 0 };
    o.cap = 4096;
    o.buf = malloc(o.cap);
    if (!o.buf) return NULL;

    put(&o, "{\n  \"version\": %d,\n  \"name\": ", CAMPAIGN_VERSION);
    put_str(&o, c->name);
    put(&o, ",\n  \"seed\": \"%016" PRIx64 "\",\n", c->seed);
    put(&o, "  \"rng\": { \"world\": \"%016" PRIx64 "\", \"play\": \"%016" PRIx64 "\" },\n",
        c->rng_world, c->rng_play);
    put(&o, "  \"counters\": { \"sorties\": %d, \"survived\": %d, \"score\": %d, \"enemy_turns\": %d },\n",
        (int) c->sorties, (int) c->survived, (int) c->score, (int) c->enemy_turns);
    put(&o, "  \"stockpile\": { \"bombs\": %d, \"missiles\": %d, \"megabombs\": %d },\n",
        c->bombs, c->missiles, c->megabombs);
    put(&o, "  \"economy\": { \"funds\": %d, \"won\": %d, \"state\": \"%s\" },\n",
        (int) c->funds, (int) c->won, campaign_state_name(c->state));
    put(&o, "  \"chopper\": {");
    for (int i = 0; i < CAMPAIGN_UPGRADES; i++)
        put(&o, "%s \"%s\": %d", i ? "," : "", campaign_upgrade_key(i), c->upgrades[i]);
    put(&o, " },\n");
    put(&o, "  \"endless\": { \"depth\": %d%s", (int) c->depth, c->theatre[0] ? ", \"theatre\": " : " },\n");
    if (c->theatre[0]) put(&o, "%s },\n", c->theatre);   // ( verbatim: it is frozen )
    put(&o, "  \"offered\": [");
    for (int i = 0; i < c->noffered; i++) put(&o, "%s%d", i ? ", " : "", c->offered[i]);
    put(&o, "],\n  \"current_map\": %d,\n  \"maps\": [\n", c->current_map);
    for (int i = 0; i < c->nmaps; i++) {
        const CampaignMap *m = &c->maps[i];
        put(&o, "    {\n      \"id\": ");
        put_str(&o, m->id);
        put(&o, ",\n      \"front_line\": %d,\n      \"bases\": [", m->front_line);
        for (int k = 0; k < m->nbases; k++)
            put(&o, "%s{ \"screen\": %d, \"state\": \"%s\" }", k ? ", " : " ",
                m->bases[k].screen, base_state_name(m->bases[k].state));
        put(&o, "%s],\n      \"buildings\": [", m->nbases ? " " : "");
        for (int k = 0; k < m->nbuildings; k++)
            put(&o, "%s%d", k ? ", " : "", m->building_damage[k]);
        put(&o, "],\n      \"reinforcements\": %d,\n      \"defenses\": [", m->reinforcements);
        for (int k = 0; k < m->ndefenses; k++)
            put(&o, "%s[%d, %d, %d]", k ? ", " : "", m->defenses[k].screen, m->defenses[k].x,
                m->defenses[k].destroyed ? 1 : 0);
        put(&o, "],\n      \"craters\": [");
        for (int k = 0; k < m->ncraters; k++) {
            const CampaignCrater *h = &m->craters[k];
            put(&o, "%s\n        [%d, %d, %d, %d, %d]", k ? "," : "",
                h->screen, h->kind, h->x, h->y, h->r);
        }
        put(&o, "%s]\n    }%s\n", m->ncraters ? "\n      " : "", i + 1 < c->nmaps ? "," : "");
    }
    put(&o, "  ],\n  \"pilots\": [\n");
    for (int i = 0; i < CAMPAIGN_PILOTS; i++) {
        const CampaignPilot *p = &c->pilots[i];
        put(&o, "    { \"name\": ");
        put_str(&o, p->name);
        put(&o, ", \"rank\": ");
        put_str(&o, p->rank);
        put(&o, ", \"status\": ");
        put_str(&o, p->status);
        put(&o, ", \"missions\": %d, \"score\": %d, \"dmg\": ", p->missions, p->score);
        put_double(&o, p->dmg);
        put(&o, " }%s\n", i + 1 < CAMPAIGN_PILOTS ? "," : "");
    }
    put(&o, "  ]\n}\n");

    if (o.oom) { free(o.buf); return NULL; }
    if (len) *len = o.len;
    return o.buf;
}

// -------------------------------------------------------------- reading ----

typedef struct {
    const Json *j;
    char       *err;
    size_t      errlen;
    int         version;
} Rd;

static bool fail(Rd *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->err, r->errlen, fmt, ap);
    va_end(ap);
    return false;
}

// Every key of `obj` must be one of `keys` (NULL-terminated).
static bool only_keys(Rd *r, int obj, const char *where, const char *const *keys)
{
    if (json_kind(r->j, obj) != JSON_OBJECT) return fail(r, "%s: expected an object", where);
    for (int k = 0; k < json_len(r->j, obj); k++) {
        int kn = json_key_at(r->j, obj, k);
        bool known = false;
        for (const char *const *s = keys; *s && !known; s++) known = json_eq(r->j, kn, *s);
        if (!known) {
            char *name = json_strdup(r->j, kn);
            fail(r, "%s: unknown key \"%s\" (version %d)", where, name ? name : "?", r->version);
            free(name);
            return false;
        }
    }
    return true;
}

static int need(Rd *r, int obj, const char *where, const char *key)
{
    int n = json_get(r->j, obj, key);
    if (n < 0) fail(r, "%s: missing \"%s\"", where, key);
    return n;
}

static bool get_long(Rd *r, int obj, const char *where, const char *key, long lo, long hi, long *out)
{
    int n = need(r, obj, where, key);
    if (n < 0) return false;
    if (!json_long(r->j, n, out) || *out < lo || *out > hi)
        return fail(r, "%s.%s: expected a whole number from %ld to %ld", where, key, lo, hi);
    return true;
}

static bool get_i16(Rd *r, int obj, const char *where, const char *key, long lo, long hi, int16_t *out)
{
    long v;
    if (!get_long(r, obj, where, key, lo, hi, &v)) return false;
    *out = (int16_t) v;
    return true;
}

static bool get_i32(Rd *r, int obj, const char *where, const char *key, long lo, long hi, int32_t *out)
{
    long v;
    if (!get_long(r, obj, where, key, lo, hi, &v)) return false;
    *out = (int32_t) v;
    return true;
}

static bool get_str(Rd *r, int obj, const char *where, const char *key, char *out, size_t cap)
{
    int n = need(r, obj, where, key);
    if (n < 0) return false;
    char *s = json_strdup(r->j, n);
    if (!s) return fail(r, "%s.%s: expected a string", where, key);
    size_t L = strlen(s);
    if (L >= cap) { free(s); return fail(r, "%s.%s: longer than %zu bytes", where, key, cap - 1); }
    memcpy(out, s, L + 1);
    free(s);
    return true;
}

static bool get_hex64(Rd *r, int obj, const char *where, const char *key, uint64_t *out)
{
    char s[24];
    if (!get_str(r, obj, where, key, s, sizeof s)) return false;
    size_t L = strlen(s);
    char *end;
    if (L == 0 || L > 16 || strspn(s, "0123456789abcdef") != L)
        return fail(r, "%s.%s: expected 1-16 lowercase hex digits", where, key);
    *out = strtoull(s, &end, 16);
    if (*out == 0) return fail(r, "%s.%s: an RNG state can't be zero", where, key);
    return true;
}

static bool read_pilot(Rd *r, int node, int i, CampaignPilot *p)
{
    static const char *const keys[] = { "name", "rank", "status", "missions", "score", "dmg", NULL };
    char where[32];
    snprintf(where, sizeof where, "pilots[%d]", i);
    if (!only_keys(r, node, where, keys)) return false;
    memset(p, 0, sizeof *p);
    if (!get_str(r, node, where, "name", p->name, sizeof p->name)) return false;
    if (!get_str(r, node, where, "rank", p->rank, sizeof p->rank)) return false;
    if (!get_str(r, node, where, "status", p->status, sizeof p->status)) return false;
    if (!get_i16(r, node, where, "missions", INT16_MIN, INT16_MAX, &p->missions)) return false;
    if (!get_i16(r, node, where, "score", INT16_MIN, INT16_MAX, &p->score)) return false;
    int n = need(r, node, where, "dmg");
    if (n < 0) return false;
    if (!json_double(r->j, n, &p->dmg)) return fail(r, "%s.dmg: expected a number", where);
    return true;
}

static bool read_map(Rd *r, int node, int i, CampaignMap *m)
{
    static const char *const keys2[] = { "id", "front_line", "bases", "buildings", "craters", NULL };
    static const char *const keys3[] = { "id", "front_line", "bases", "buildings", "reinforcements",
                                         "defenses", "craters", NULL };
    const char *const *keys = r->version >= 3 ? keys3 : keys2;
    char where[48];
    snprintf(where, sizeof where, "maps[%d]", i);
    if (!only_keys(r, node, where, keys)) return false;
    memset(m, 0, sizeof *m);
    if (!get_str(r, node, where, "id", m->id, sizeof m->id)) return false;
    if (!get_i16(r, node, where, "front_line", INT16_MIN, INT16_MAX, &m->front_line)) return false;

    int a = need(r, node, where, "bases");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_BASES)
        return fail(r, "%s.bases: expected a list of at most %d", where, CAMPAIGN_MAX_BASES);
    m->nbases = json_len(r->j, a);
    for (int k = 0; k < m->nbases; k++) {
        static const char *const bkeys[] = { "screen", "state", NULL };
        char bw[64];
        snprintf(bw, sizeof bw, "%s.bases[%d]", where, k);
        int b = json_at(r->j, a, k);
        if (!only_keys(r, b, bw, bkeys)) return false;
        if (!get_i16(r, b, bw, "screen", INT16_MIN, INT16_MAX, &m->bases[k].screen)) return false;
        int s = need(r, b, bw, "state");
        if (s < 0) return false;
        if (json_eq(r->j, s, "intact")) m->bases[k].state = BASE_INTACT;
        else if (json_eq(r->j, s, "destroyed")) m->bases[k].state = BASE_DESTROYED;
        else if (r->version >= 3 && json_eq(r->j, s, "threatened")) m->bases[k].state = BASE_THREATENED;
        else if (r->version >= 3) return fail(r, "%s.state: expected \"intact\", \"threatened\" or \"destroyed\"", bw);
        else return fail(r, "%s.state: expected \"intact\" or \"destroyed\"", bw);
    }

    a = need(r, node, where, "buildings");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_BUILDINGS)
        return fail(r, "%s.buildings: expected a list of at most %d", where, CAMPAIGN_MAX_BUILDINGS);
    m->nbuildings = json_len(r->j, a);
    for (int k = 0; k < m->nbuildings; k++) {
        long v;
        if (!json_long(r->j, json_at(r->j, a, k), &v) || v < 0 || v > 255)
            return fail(r, "%s.buildings[%d]: expected a damage level from 0 to 255", where, k);
        m->building_damage[k] = (uint8_t) v;
    }

    if (r->version >= 3) {
        if (!get_i16(r, node, where, "reinforcements", 0, CAMPAIGN_MAX_REINFORCE, &m->reinforcements)) return false;
        a = need(r, node, where, "defenses");
        if (a < 0) return false;
        if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_DEFENSES)
            return fail(r, "%s.defenses: expected a list of at most %d", where, CAMPAIGN_MAX_DEFENSES);
        m->ndefenses = json_len(r->j, a);
        for (int k = 0; k < m->ndefenses; k++) {
            int h = json_at(r->j, a, k);
            long v[3];
            bool ok = json_kind(r->j, h) == JSON_ARRAY && json_len(r->j, h) == 3;
            for (int q = 0; ok && q < 3; q++)
                ok = json_long(r->j, json_at(r->j, h, q), &v[q]) && v[q] >= INT16_MIN && v[q] <= INT16_MAX;
            if (!ok || v[2] < 0 || v[2] > 1)
                return fail(r, "%s.defenses[%d]: expected [screen, x, destroyed 0/1]", where, k);
            m->defenses[k] = (CampaignDefense) { (int16_t) v[0], (int16_t) v[1], v[2] == 1 };
        }
    }

    a = need(r, node, where, "craters");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_CRATERS)
        return fail(r, "%s.craters: expected a list of at most %d", where, CAMPAIGN_MAX_CRATERS);
    m->ncraters = json_len(r->j, a);
    for (int k = 0; k < m->ncraters; k++) {
        int h = json_at(r->j, a, k);
        long v[5];
        bool ok = json_kind(r->j, h) == JSON_ARRAY && json_len(r->j, h) == 5;
        for (int q = 0; ok && q < 5; q++)
            ok = json_long(r->j, json_at(r->j, h, q), &v[q]) && v[q] >= INT16_MIN && v[q] <= INT16_MAX;
        if (r->version >= 3) {
            if (!ok || v[1] < 1 || v[1] > CRATER_KIND_MAX || v[4] < 0 || v[4] > CRATER_MAX_RADIUS)
                return fail(r, "%s.craters[%d]: expected [screen, kind 1-%d, x, y, radius 0-%d]", where, k,
                            CRATER_KIND_MAX, CRATER_MAX_RADIUS);
            m->craters[k] = (CampaignCrater) { (int16_t) v[0], (uint8_t) v[1], (int16_t) v[2],
                                               (int16_t) v[3], (int16_t) v[4] };
        } else {
            // Versions 1-2 kept a rectangle. (Nothing ever wrote one: Phase 6
            // carried the list, Phase 8 is the first to fill it.) It reads as a
            // bomb crater filling the rectangle's shorter side.
            if (!ok) return fail(r, "%s.craters[%d]: expected [screen, x1, y1, x2, y2]", where, k);
            long w = labs(v[3] - v[1]), h2 = labs(v[4] - v[2]);
            long rad = (w < h2 ? w : h2) / 2;
            m->craters[k] = (CampaignCrater) { (int16_t) v[0], CRATER_BOMB, (int16_t) ((v[1] + v[3]) / 2),
                                               (int16_t) ((v[2] + v[4]) / 2),
                                               (int16_t) (rad > CRATER_MAX_RADIUS ? CRATER_MAX_RADIUS : rad) };
        }
    }
    return true;
}

// Version 0: a roster and nothing else. Up to six pilots, in slot order; slots
// it doesn't name keep the default pilot, as pilots.txt's loader always did.
static bool read_v0(Rd *r, Campaign *c)
{
    static const char *const keys[] = { "version", "pilots", NULL };
    if (!only_keys(r, 0, "save", keys)) return false;
    int a = need(r, 0, "save", "pilots");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_PILOTS)
        return fail(r, "pilots: expected a list of at most %d", CAMPAIGN_PILOTS);
    campaign_default_roster(c->pilots);
    for (int i = 0; i < json_len(r->j, a); i++)
        if (!read_pilot(r, json_at(r->j, a, i), i, &c->pilots[i])) return false;
    return true;
}

// Version 2's additions: the purse and the chopper.
static bool read_v2_parts(Rd *r, Campaign *c)
{
    static const char *const eco_keys[] = { "funds", "won", "state", NULL };
    static const char *const chop_keys[] = { "armor", "capacity", "engine", NULL };
    int o = need(r, 0, "save", "economy");
    if (o < 0 || !only_keys(r, o, "economy", eco_keys)) return false;
    if (!get_i32(r, o, "economy", "funds", 0, INT32_MAX, &c->funds)) return false;
    if (!get_i32(r, o, "economy", "won", 0, INT32_MAX, &c->won)) return false;
    int s = need(r, o, "economy", "state");
    if (s < 0) return false;
    if (json_eq(r->j, s, "ongoing")) c->state = CAMPAIGN_ONGOING;
    else if (json_eq(r->j, s, "won")) c->state = CAMPAIGN_WON;
    else if (json_eq(r->j, s, "lost")) c->state = CAMPAIGN_LOST;
    else return fail(r, "economy.state: expected \"ongoing\", \"won\" or \"lost\"");

    o = need(r, 0, "save", "chopper");
    if (o < 0 || !only_keys(r, o, "chopper", chop_keys)) return false;
    for (int i = 0; i < CAMPAIGN_UPGRADES; i++)
        if (!get_i16(r, o, "chopper", campaign_upgrade_key(i), 0, CAMPAIGN_UPGRADE_MAX, &c->upgrades[i]))
            return false;
    return true;
}

// Version 4: "endless": { "depth": n, "theatre": {...} }. The theatre is kept
// as the exact text it was written as; the game reads what is inside it
// (game/campaign_endless.h), this module only carries it.
static bool read_v4_parts(Rd *r, Campaign *c)
{
    static const char *const keys[] = { "depth", "theatre", NULL };
    int o = need(r, 0, "save", "endless");
    if (o < 0 || !only_keys(r, o, "endless", keys)) return false;
    if (!get_i32(r, o, "endless", "depth", 0, 10000, &c->depth)) return false;
    int t = json_get(r->j, o, "theatre");
    if (t < 0) return true;
    const char *src;
    size_t len;
    if (json_kind(r->j, t) != JSON_OBJECT || !json_span(r->j, t, &src, &len))
        return fail(r, "endless.theatre: expected an object");
    if (len > CAMPAIGN_THEATRE_MAX)
        return fail(r, "endless.theatre: %zu bytes, more than %d", len, CAMPAIGN_THEATRE_MAX);
    memcpy(c->theatre, src, len);
    c->theatre[len] = 0;
    return true;
}

// Versions 1 to 4 (2 adds "economy" and "chopper"; 3 adds to the maps and counters).
static bool read_v1(Rd *r, Campaign *c)
{
    static const char *const keys1[] = { "version", "name", "seed", "rng", "counters", "stockpile",
                                         "offered", "current_map", "maps", "pilots", NULL };
    static const char *const keys2[] = { "version", "name", "seed", "rng", "counters", "stockpile",
                                         "economy", "chopper",
                                         "offered", "current_map", "maps", "pilots", NULL };
    static const char *const keys4[] = { "version", "name", "seed", "rng", "counters", "stockpile",
                                         "economy", "chopper", "endless",
                                         "offered", "current_map", "maps", "pilots", NULL };
    const char *const *keys = r->version >= 4 ? keys4 : r->version >= 2 ? keys2 : keys1;
    static const char *const rng_keys[] = { "world", "play", NULL };
    static const char *const cnt_keys2[] = { "sorties", "survived", "score", NULL };
    static const char *const cnt_keys3[] = { "sorties", "survived", "score", "enemy_turns", NULL };
    const char *const *cnt_keys = r->version >= 3 ? cnt_keys3 : cnt_keys2;
    static const char *const stk_keys[] = { "bombs", "missiles", "megabombs", NULL };
    if (!only_keys(r, 0, "save", keys)) return false;
    if (!get_str(r, 0, "save", "name", c->name, sizeof c->name)) return false;
    if (!get_hex64(r, 0, "save", "seed", &c->seed)) return false;

    int o = need(r, 0, "save", "rng");
    if (o < 0 || !only_keys(r, o, "rng", rng_keys)) return false;
    if (!get_hex64(r, o, "rng", "world", &c->rng_world)) return false;
    if (!get_hex64(r, o, "rng", "play", &c->rng_play)) return false;

    o = need(r, 0, "save", "counters");
    if (o < 0 || !only_keys(r, o, "counters", cnt_keys)) return false;
    if (!get_i32(r, o, "counters", "sorties", 0, INT32_MAX, &c->sorties)) return false;
    if (!get_i32(r, o, "counters", "survived", 0, INT32_MAX, &c->survived)) return false;
    if (!get_i32(r, o, "counters", "score", INT32_MIN, INT32_MAX, &c->score)) return false;
    if (r->version >= 3 && !get_i32(r, o, "counters", "enemy_turns", 0, INT32_MAX, &c->enemy_turns)) return false;

    o = need(r, 0, "save", "stockpile");
    if (o < 0 || !only_keys(r, o, "stockpile", stk_keys)) return false;
    if (!get_i16(r, o, "stockpile", "bombs", 0, INT16_MAX, &c->bombs)) return false;
    if (!get_i16(r, o, "stockpile", "missiles", 0, INT16_MAX, &c->missiles)) return false;
    if (!get_i16(r, o, "stockpile", "megabombs", 0, INT16_MAX, &c->megabombs)) return false;

    int a = need(r, 0, "save", "offered");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_OFFERED)
        return fail(r, "offered: expected a list of at most %d mission ids", CAMPAIGN_MAX_OFFERED);
    c->noffered = json_len(r->j, a);
    for (int i = 0; i < c->noffered; i++) {
        long v;
        if (!json_long(r->j, json_at(r->j, a, i), &v) || v < 0 || v > INT16_MAX)
            return fail(r, "offered[%d]: expected a mission id", i);
        c->offered[i] = (int16_t) v;
    }

    a = need(r, 0, "save", "maps");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) < 1 || json_len(r->j, a) > CAMPAIGN_MAX_MAPS)
        return fail(r, "maps: expected a list of 1 to %d maps", CAMPAIGN_MAX_MAPS);
    c->nmaps = json_len(r->j, a);
    for (int i = 0; i < c->nmaps; i++)
        if (!read_map(r, json_at(r->j, a, i), i, &c->maps[i])) return false;

    long cm;
    if (!get_long(r, 0, "save", "current_map", 0, c->nmaps - 1, &cm)) return false;
    c->current_map = (int) cm;

    a = need(r, 0, "save", "pilots");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) != CAMPAIGN_PILOTS)
        return fail(r, "pilots: expected exactly %d pilots", CAMPAIGN_PILOTS);
    for (int i = 0; i < CAMPAIGN_PILOTS; i++)
        if (!read_pilot(r, json_at(r->j, a, i), i, &c->pilots[i])) return false;
    return (r->version < 2 || read_v2_parts(r, c)) && (r->version < 4 || read_v4_parts(r, c));
}

bool campaign_read(const char *text, size_t len, const CampaignDefaults *d,
                   Campaign *c, int *from, char *err, size_t errlen)
{
    Json *j = json_parse(text, len, err, errlen);
    if (!j) return false;
    Rd r = { j, err, errlen, -1 };
    bool ok = false;
    long v;
    memset(c, 0, sizeof *c);

    if (json_kind(j, 0) != JSON_OBJECT) fail(&r, "save: expected an object");
    else if (json_get(j, 0, "version") < 0) fail(&r, "save: missing \"version\"");
    else if (!json_long(j, json_get(j, 0, "version"), &v) || v < 0)
        fail(&r, "save: \"version\" must be a whole number");
    else if (v > CAMPAIGN_VERSION)
        fail(&r, "save: version %ld is from a newer chopper258 (this one reads up to %d)",
             v, CAMPAIGN_VERSION);
    else {
        r.version = (int) v;
        ok = r.version == 0 ? read_v0(&r, c) : read_v1(&r, c);
        if (ok) ok = campaign_migrate(c, r.version, d, err, errlen);
        if (ok && from) *from = r.version;
    }
    json_free(j);
    return ok;
}

bool campaign_equal(const Campaign *a, const Campaign *b)
{
    if (strcmp(a->name, b->name) || a->seed != b->seed || a->rng_world != b->rng_world ||
        a->rng_play != b->rng_play || a->sorties != b->sorties || a->survived != b->survived ||
        a->score != b->score || a->bombs != b->bombs || a->missiles != b->missiles ||
        a->megabombs != b->megabombs || a->noffered != b->noffered ||
        a->current_map != b->current_map || a->nmaps != b->nmaps ||
        a->funds != b->funds || a->won != b->won || a->state != b->state || a->enemy_turns != b->enemy_turns ||
        memcmp(a->upgrades, b->upgrades, sizeof a->upgrades) ||
        a->depth != b->depth || strcmp(a->theatre, b->theatre))
        return false;
    if (memcmp(a->offered, b->offered, (size_t) a->noffered * sizeof a->offered[0])) return false;
    for (int i = 0; i < a->nmaps; i++) {
        const CampaignMap *x = &a->maps[i], *y = &b->maps[i];
        if (strcmp(x->id, y->id) || x->front_line != y->front_line || x->nbases != y->nbases ||
            x->nbuildings != y->nbuildings || x->ncraters != y->ncraters ||
            x->reinforcements != y->reinforcements || x->ndefenses != y->ndefenses)
            return false;
        for (int k = 0; k < x->ndefenses; k++)
            if (x->defenses[k].screen != y->defenses[k].screen || x->defenses[k].x != y->defenses[k].x ||
                x->defenses[k].destroyed != y->defenses[k].destroyed)
                return false;
        for (int k = 0; k < x->nbases; k++)
            if (x->bases[k].screen != y->bases[k].screen || x->bases[k].state != y->bases[k].state)
                return false;
        if (memcmp(x->building_damage, y->building_damage, (size_t) x->nbuildings)) return false;
        for (int k = 0; k < x->ncraters; k++) {
            const CampaignCrater *p = &x->craters[k], *q = &y->craters[k];
            if (p->screen != q->screen || p->kind != q->kind || p->x != q->x ||
                p->y != q->y || p->r != q->r)
                return false;
        }
    }
    for (int i = 0; i < CAMPAIGN_PILOTS; i++) {
        const CampaignPilot *p = &a->pilots[i], *q = &b->pilots[i];
        if (strcmp(p->name, q->name) || strcmp(p->rank, q->rank) || strcmp(p->status, q->status) ||
            p->missions != q->missions || p->score != q->score ||
            memcmp(&p->dmg, &q->dmg, sizeof p->dmg))
            return false;
    }
    return true;
}

// ------------------------------------------------------------ selftest ----
// Its own xorshift, never rng_world or rng_play (I-5).

static uint64_t t_rng = 0x9E3779B97F4A7C15ULL;
static uint64_t t_next(void)
{
    t_rng ^= t_rng << 13; t_rng ^= t_rng >> 7; t_rng ^= t_rng << 17;
    return t_rng;
}
static long t_range(long lo, long hi) { return lo + (long) (t_next() % (uint64_t) (hi - lo + 1)); }

static void t_str(char *out, size_t cap)
{
    size_t n = (size_t) t_range(0, (long) cap - 1);
    for (size_t i = 0; i < n; i++) {
        // mostly printable, sometimes a quote, backslash, control or high byte
        long k = t_range(0, 9);
        out[i] = (char) (k < 7 ? t_range(0x20, 0x7e) : k == 7 ? "\"\\"[t_range(0, 1)] : t_range(1, 255));
    }
    out[n] = 0;
}

static double t_double(void)
{
    for (;;) {
        uint64_t bits = t_next();
        double d;
        memcpy(&d, &bits, sizeof d);
        switch (t_range(0, 3)) {
        case 0: return (double) t_range(0, 30000) / 10.0;   // the kind the game makes
        case 1: return (double) t_range(-1000, 1000);
        default: if (isfinite(d)) return d;                 // and anything else finite
        }
    }
}

static void t_campaign(Campaign *c)
{
    memset(c, 0, sizeof *c);
    t_str(c->name, sizeof c->name);
    c->seed = t_next() | 1;
    c->rng_world = t_next() | 1;
    c->rng_play = t_next() | 1;
    c->sorties = (int32_t) t_range(0, INT32_MAX);
    c->survived = (int32_t) t_range(0, INT32_MAX);
    c->score = (int32_t) t_range(INT32_MIN, INT32_MAX);
    c->bombs = (int16_t) t_range(0, INT16_MAX);
    c->missiles = (int16_t) t_range(0, INT16_MAX);
    c->megabombs = (int16_t) t_range(0, INT16_MAX);
    c->noffered = (int) t_range(0, CAMPAIGN_MAX_OFFERED);
    for (int i = 0; i < c->noffered; i++) c->offered[i] = (int16_t) t_range(0, INT16_MAX);
    c->funds = (int32_t) t_range(0, INT32_MAX);
    c->won = (int32_t) t_range(0, INT32_MAX);
    c->state = (CampaignState) t_range(0, 2);
    for (int i = 0; i < CAMPAIGN_UPGRADES; i++) c->upgrades[i] = (int16_t) t_range(0, CAMPAIGN_UPGRADE_MAX);
    c->enemy_turns = (int32_t) t_range(0, INT32_MAX);
    c->depth = (int32_t) t_range(0, 10000);
    if (t_range(0, 1)) {   // ( a theatre is carried, never read here: any object will do )
        int n = (int) t_range(0, 40);
        size_t at = (size_t) snprintf(c->theatre, sizeof c->theatre, "{\"n\": [");
        for (int k = 0; k < n; k++)
            at += (size_t) snprintf(c->theatre + at, sizeof c->theatre - at, "%s{\"x\": %ld}", k ? ", " : "",
                                    t_range(INT16_MIN, INT16_MAX));
        snprintf(c->theatre + at, sizeof c->theatre - at, "]}");
    }
    c->nmaps = (int) t_range(1, CAMPAIGN_MAX_MAPS);
    c->current_map = (int) t_range(0, c->nmaps - 1);
    for (int i = 0; i < c->nmaps; i++) {
        CampaignMap *m = &c->maps[i];
        t_str(m->id, sizeof m->id);
        m->front_line = (int16_t) t_range(INT16_MIN, INT16_MAX);
        m->nbases = (int) t_range(0, CAMPAIGN_MAX_BASES);
        for (int k = 0; k < m->nbases; k++)
            m->bases[k] = (CampaignBase) { (int16_t) t_range(INT16_MIN, INT16_MAX),
                                           (CampaignBaseState) t_range(0, 2) };
        m->nbuildings = (int) t_range(0, CAMPAIGN_MAX_BUILDINGS);
        for (int k = 0; k < m->nbuildings; k++) m->building_damage[k] = (uint8_t) t_range(0, 255);
        m->reinforcements = (int16_t) t_range(0, CAMPAIGN_MAX_REINFORCE);
        m->ndefenses = (int) t_range(0, CAMPAIGN_MAX_DEFENSES);
        for (int k = 0; k < m->ndefenses; k++)
            m->defenses[k] = (CampaignDefense) { (int16_t) t_range(INT16_MIN, INT16_MAX),
                                                 (int16_t) t_range(INT16_MIN, INT16_MAX), t_range(0, 1) == 1 };
        // a third empty, a third full, the rest anywhere between (I-7)
        long pick = t_range(0, 2);
        m->ncraters = pick == 0 ? 0 : pick == 1 ? CAMPAIGN_MAX_CRATERS : (int) t_range(1, CAMPAIGN_MAX_CRATERS);
        for (int k = 0; k < m->ncraters; k++)
            m->craters[k] = (CampaignCrater) {
                (int16_t) t_range(INT16_MIN, INT16_MAX), (uint8_t) t_range(1, CRATER_KIND_MAX),
                (int16_t) t_range(INT16_MIN, INT16_MAX), (int16_t) t_range(INT16_MIN, INT16_MAX),
                (int16_t) t_range(0, CRATER_MAX_RADIUS) };
    }
    for (int i = 0; i < CAMPAIGN_PILOTS; i++) {
        CampaignPilot *p = &c->pilots[i];
        t_str(p->name, sizeof p->name);
        t_str(p->rank, sizeof p->rank);
        t_str(p->status, sizeof p->status);
        p->missions = (int16_t) t_range(INT16_MIN, INT16_MAX);
        p->score = (int16_t) t_range(INT16_MIN, INT16_MAX);
        p->dmg = t_double();
    }
}

int campaign_selftest(int rounds)
{
    static Campaign a, b;
    static const CampaignDefaults d = { "Selftest", 1, 2, "map1", 4, 2, { 3, 15 }, 12 };
    char err[256];
    int failed = 0, checks = 0, empty = 0, full = 0, identical = 0;

    for (int i = 0; i < rounds; i++) {
        t_campaign(&a);
        for (int m = 0; m < a.nmaps; m++) {
            empty += a.maps[m].ncraters == 0;
            full += a.maps[m].ncraters == CAMPAIGN_MAX_CRATERS;
        }
        size_t n1, n2;
        char *s1 = campaign_write(&a, &n1);
        int from = -1;
        if (!s1 || !campaign_read(s1, n1, &d, &b, &from, err, sizeof err)) {
            printf("FAIL round %d: its own save didn't read back: %s\n", i, s1 ? err : "out of memory");
            failed++;
        } else {
            char *s2 = campaign_write(&b, &n2);
            if (from != CAMPAIGN_VERSION || !campaign_equal(&a, &b)) {
                printf("FAIL round %d: read back a different campaign\n", i);
                failed++;
            } else if (!s2 || n1 != n2 || memcmp(s1, s2, n1)) {
                printf("FAIL round %d: write -> read -> write isn't byte-identical\n", i);
                failed++;
            } else identical++;
            free(s2);
        }
        free(s1);
        checks++;
    }

    // A fresh campaign, and the version-0 roster migrating to it.
    campaign_new(&a, &d, NULL);
    const char *v0 = "{ \"version\": 0, \"pilots\": [] }";
    int from = -1;
    if (!campaign_read(v0, strlen(v0), &d, &b, &from, err, sizeof err) || from != 0 ||
        !campaign_equal(&a, &b)) {
        printf("FAIL an empty version-0 roster isn't a fresh campaign: %s\n", err);
        failed++;
    }
    checks++;

    printf("campaign round trips: %d of %d byte-identical (maps with 0 craters: %d, with %d: %d)\n",
           identical, rounds, empty, CAMPAIGN_MAX_CRATERS, full);
    printf("%s campaign selftest (%d checks)\n", failed ? "FAIL" : "PASS", checks);
    return failed ? 1 : 0;
}
