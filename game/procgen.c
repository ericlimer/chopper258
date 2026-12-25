//
// Procedural theatres for the endless war (Phase 10, issue #12). See game/procgen.h.
//

#include "procgen.h"
#include "base/json.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------- config ----

enum { NAMES_THEATRE, NAMES_BASE, NAMES_FLATS, NAMES_HILLS, NAMES_LAKES, NAMES_RIDGES, NAMES_COUNT };
static const char *const names_key[NAMES_COUNT + 1] = { "theatres", "bases", "flats", "hills", "lakes", "ridges", NULL };

// What a screen's target is. The first six are entity kinds (data/entities/).
enum { K_FLAK, K_SAM, K_HALFTRACK, K_MAST, K_FUELDUMP, K_HQ, K_DEFEND, K_RECAPTURE, K_COUNT };
static const char *const kind_key[K_COUNT + 1] = { "flak", "sam", "halftrack", "mast", "fueldump", "hq",
                                               "defend", "recapture", NULL };
static const int kind_w[6]    = { 9, 11, 14, 9, 20, 22 };    // sprite widths (data/entities/)
static const int kind_flat[6] = { 24, 26, 64, 24, 34, 36 };  // the flat each one stands on

enum { T_WON, T_FAILED, T_KILLED, T_LOST, T_ELSEWHERE, T_COUNT };
static const char *const text_key[T_COUNT] = { "won", "failed", "killed", "lost", "elsewhere" };

#define MAX_BRIEFINGS 4

typedef struct {
    char *title, *verb;
    char *brief[MAX_BRIEFINGS];
    int   nbrief;
    char *text[T_COUNT];
} KindText;

typedef struct { int first, per_depth, max; } Ramp;   // min(max, first + (depth-1) * per_depth)

enum { EN_REPAIR, EN_REPAIRS, EN_REINFORCE, EN_MAX_REINF, EN_RAID, EN_ATTACK_BASE, EN_ATTACK_REINF,
       EN_ATTACK_RADAR, EN_ATTACK_MAX, EN_COUNT };
static const char *const enemy_key[EN_COUNT] = { "repair_chance", "repairs_per_turn", "reinforce_chance",
    "max_reinforcements", "raid_size", "attack_base", "attack_per_reinforcement", "attack_per_radar", "attack_max" };
static const int enemy_hi[EN_COUNT] = { 100, 32, 100, 99, 8, 100, 100, 100, 100 };

struct ProcgenConfig {
    int      first_screen;
    Ramp     screens, cadence, guards;
    int      price_first, price_per;
    int      reward_push, reward_hq, reward_defend, reward_per;
    int      sams_from, helis_from;
    int      wx_wind, wx_fog, wx_dark, wx_per, wx_max, wx_max_wind;
    int      enemy[EN_COUNT], enemy_per[EN_COUNT];
    char   **names[NAMES_COUNT];
    int      nnames[NAMES_COUNT];
    KindText text[K_COUNT];
};

typedef struct { const Json *j; char *err; size_t errlen; } Rd;

static bool fail(Rd *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->err, r->errlen, fmt, ap);
    va_end(ap);
    return false;
}

static bool only_keys(Rd *r, int obj, const char *where, const char *const *keys)
{
    if (json_kind(r->j, obj) != JSON_OBJECT) return fail(r, "%s: expected an object", where);
    for (int k = 0; k < json_len(r->j, obj); k++) {
        int kn = json_key_at(r->j, obj, k);
        bool known = false;
        for (const char *const *s = keys; *s && !known; s++) known = json_eq(r->j, kn, *s);
        if (!known) {
            char *name = json_strdup(r->j, kn);
            fail(r, "%s: unknown key \"%s\"", where, name ? name : "?");
            free(name);
            return false;
        }
    }
    return true;
}

static bool get_int(Rd *r, int obj, const char *where, const char *key, long lo, long hi, int *out)
{
    long v;
    int n = json_get(r->j, obj, key);
    if (n < 0) return fail(r, "%s: missing \"%s\"", where, key);
    if (!json_long(r->j, n, &v) || v < lo || v > hi)
        return fail(r, "%s.%s: expected a whole number from %ld to %ld", where, key, lo, hi);
    *out = (int) v;
    return true;
}

static bool get_ramp(Rd *r, const char *key, long lo, long hi, Ramp *out)
{
    static const char *const keys[] = { "first", "per_depth", "max", NULL };
    int o = json_get(r->j, 0, key);
    if (o < 0) return fail(r, "endless: missing \"%s\"", key);
    if (!only_keys(r, o, key, keys)) return false;
    if (!get_int(r, o, key, "first", lo, hi, &out->first) || !get_int(r, o, key, "per_depth", 0, hi, &out->per_depth) ||
        !get_int(r, o, key, "max", lo, hi, &out->max))
        return false;
    if (out->max < out->first) return fail(r, "%s.max: at least \"first\" (%d)", key, out->first);
    return true;
}

static int ramp(const Ramp *rp, int depth)
{
    long v = rp->first + (long) (depth - 1) * rp->per_depth;
    return v > rp->max ? rp->max : (int) v;
}

// Mission text is ASCII the CGA font has, with {place} {base} {miles}
// {theatre} and the capitalised {PLACE} {BASE} for titles.
static const char *const vars[] = { "place", "base", "miles", "theatre", "PLACE", "BASE", NULL };

static bool check_text(Rd *r, const char *s, const char *where)
{
    for (const char *p = s; *p; p++) {
        if (*p < 0x20 || *p > 0x7e) return fail(r, "%s: plain ASCII only", where);
        if (*p == '{') {
            const char *e = strchr(p, '}');
            bool known = false;
            for (int k = 0; e && vars[k] && !known; k++)
                known = (size_t) (e - p - 1) == strlen(vars[k]) && strncmp(p + 1, vars[k], strlen(vars[k])) == 0;
            if (!known) return fail(r, "%s: unknown placeholder at \"%.12s\" (place, base, miles, theatre, PLACE, BASE)", where, p);
            p = e;
        }
    }
    return true;
}

static bool get_text(Rd *r, int obj, const char *where, const char *key, char **out, bool required)
{
    int n = json_get(r->j, obj, key);
    if (n < 0) {
        if (required) return fail(r, "%s: missing \"%s\"", where, key);
        return true;
    }
    char w[96];
    snprintf(w, sizeof w, "%s.%s", where, key);
    *out = json_strdup(r->j, n);
    if (!*out || !**out) return fail(r, "%s: expected text", w);
    return check_text(r, *out, w);
}

static bool read_kind(Rd *r, int o, int k, KindText *t)
{
    static const char *const keys[] = { "title", "verb", "briefings", "won", "failed", "killed", "lost", "elsewhere", NULL };
    char where[48];
    snprintf(where, sizeof where, "text.%s", kind_key[k]);
    if (o < 0) return fail(r, "text: missing \"%s\"", kind_key[k]);
    if (!only_keys(r, o, where, keys)) return false;
    if (!get_text(r, o, where, "title", &t->title, true) || !get_text(r, o, where, "verb", &t->verb, true)) return false;
    int a = json_get(r->j, o, "briefings");
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) < 1 || json_len(r->j, a) > MAX_BRIEFINGS)
        return fail(r, "%s.briefings: expected 1 to %d paragraphs", where, MAX_BRIEFINGS);
    t->nbrief = json_len(r->j, a);
    for (int i = 0; i < t->nbrief; i++) {
        char w[64];
        snprintf(w, sizeof w, "%s.briefings[%d]", where, i);
        t->brief[i] = json_strdup(r->j, json_at(r->j, a, i));
        if (!t->brief[i] || !*t->brief[i]) return fail(r, "%s: expected text", w);
        if (!check_text(r, t->brief[i], w)) return false;
    }
    for (int i = 0; i < T_COUNT; i++) {
        bool need = i <= T_KILLED || (k == K_DEFEND && i == T_LOST) || (k == K_RECAPTURE && i == T_ELSEWHERE);
        if (!get_text(r, o, where, text_key[i], &t->text[i], need)) return false;
        if (t->text[i] && !need) return fail(r, "%s.%s: only %s has that", where, text_key[i],
                                             i == T_LOST ? "defend" : "recapture");
    }
    return true;
}

// Greedy wrap at `width` characters; returns the line count, writing lines
// into out (each NUL-terminated, `stride` bytes apart) when out isn't NULL.
#define WRAP_WIDTH 33
#define WRAP_LINES 5
#define LINE_MAX_BYTES 48
static int wrap(const char *s, int width, char out[][LINE_MAX_BYTES], int max)
{
    int n = 0;
    const char *p = s;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *end = p, *brk = NULL;
        int len = 0;
        while (*end && len < width) { if (*end == ' ') brk = end; end++; len++; }
        if (*end && *end != ' ' && brk) end = brk;
        if (out && n < max) {
            int l = (int) (end - p);
            if (l > LINE_MAX_BYTES - 2) l = LINE_MAX_BYTES - 2;
            snprintf(out[n], LINE_MAX_BYTES, "%s%.*s", n == 0 ? " " : "", l, p);
        }
        n++;
        p = end;
    }
    return n;
}

static size_t expand(char *out, size_t cap, const char *t, const char *const val[]);

ProcgenConfig *procgen_load(const char *path, char *err, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "can't open %s", path); return NULL; }
    size_t cap = 16384, len = 0, got;
    char *src = malloc(cap);
    while (src && (got = fread(src + len, 1, cap - len, f)) > 0) {
        len += got;
        if (len == cap) { char *nb = realloc(src, cap *= 2); if (!nb) free(src); src = nb; }
    }
    fclose(f);
    if (!src) { snprintf(err, errlen, "out of memory"); return NULL; }
    char jerr[128];
    Json *j = json_parse(src, len, jerr, sizeof jerr);
    if (!j) { snprintf(err, errlen, "%s: %s", path, jerr); free(src); return NULL; }

    static const char *const keys[] = { "first_screen", "screens", "open_price", "rewards", "fire_cadence", "guards",
        "sams_from_depth", "helis_from_depth", "weather", "enemy", "enemy_per_depth", "names", "text", NULL };
    static const char *const pkeys[] = { "first", "per_depth", NULL };
    static const char *const rkeys[] = { "push", "hq", "defend", "per_depth", NULL };
    static const char *const wkeys[] = { "wind", "fog", "dark", "per_depth", "max", "max_wind", NULL };
    char rerr[256] = "";
    Rd r = { j, rerr, sizeof rerr };
    ProcgenConfig *c = calloc(1, sizeof *c);
    bool ok = c != NULL;
    if (!ok) fail(&r, "out of memory");
    ok = ok && only_keys(&r, 0, "endless", keys);
    ok = ok && get_int(&r, 0, "endless", "first_screen", -100, 100 - PROCGEN_MAX_SCREENS - 1, &c->first_screen);
    ok = ok && get_ramp(&r, "screens", 4, PROCGEN_MAX_SCREENS, &c->screens);
    if (ok && c->screens.first < 7) ok = fail(&r, "screens.first: at least 7 (two bases and five fights)");
    ok = ok && get_ramp(&r, "fire_cadence", 0, 3, &c->cadence);
    ok = ok && get_ramp(&r, "guards", 0, 4, &c->guards);
    int o;
    if (ok) {
        o = json_get(j, 0, "open_price");
        ok = o >= 0 ? only_keys(&r, o, "open_price", pkeys) : fail(&r, "endless: missing \"open_price\"");
        ok = ok && get_int(&r, o, "open_price", "first", 0, 1000000, &c->price_first) &&
             get_int(&r, o, "open_price", "per_depth", 0, 100000, &c->price_per);
    }
    if (ok) {
        o = json_get(j, 0, "rewards");
        ok = o >= 0 ? only_keys(&r, o, "rewards", rkeys) : fail(&r, "endless: missing \"rewards\"");
        ok = ok && get_int(&r, o, "rewards", "push", 0, 10000, &c->reward_push) &&
             get_int(&r, o, "rewards", "hq", 0, 10000, &c->reward_hq) &&
             get_int(&r, o, "rewards", "defend", 0, 10000, &c->reward_defend) &&
             get_int(&r, o, "rewards", "per_depth", 0, 1000, &c->reward_per);
    }
    ok = ok && get_int(&r, 0, "endless", "sams_from_depth", 1, 10000, &c->sams_from) &&
         get_int(&r, 0, "endless", "helis_from_depth", 1, 10000, &c->helis_from);
    if (ok) {
        o = json_get(j, 0, "weather");
        ok = o >= 0 ? only_keys(&r, o, "weather", wkeys) : fail(&r, "endless: missing \"weather\"");
        ok = ok && get_int(&r, o, "weather", "wind", 0, 100, &c->wx_wind) &&
             get_int(&r, o, "weather", "fog", 0, 100, &c->wx_fog) &&
             get_int(&r, o, "weather", "dark", 0, 100, &c->wx_dark) &&
             get_int(&r, o, "weather", "per_depth", 0, 100, &c->wx_per) &&
             get_int(&r, o, "weather", "max", 0, 100, &c->wx_max) &&
             get_int(&r, o, "weather", "max_wind", 5, 100, &c->wx_max_wind);
    }
    if (ok) {
        o = json_get(j, 0, "enemy");
        const char *ekeys[EN_COUNT + 1];
        for (int i = 0; i < EN_COUNT; i++) ekeys[i] = enemy_key[i];
        ekeys[EN_COUNT] = NULL;
        ok = o >= 0 ? only_keys(&r, o, "enemy", ekeys) : fail(&r, "endless: missing \"enemy\"");
        for (int i = 0; ok && i < EN_COUNT; i++) ok = get_int(&r, o, "enemy", enemy_key[i], 0, enemy_hi[i], &c->enemy[i]);
        o = ok ? json_get(j, 0, "enemy_per_depth") : -1;
        ok = ok && (o >= 0 ? only_keys(&r, o, "enemy_per_depth", ekeys) : fail(&r, "endless: missing \"enemy_per_depth\""));
        for (int i = 0; ok && i < EN_COUNT; i++)
            if (json_get(j, o, enemy_key[i]) >= 0)
                ok = get_int(&r, o, "enemy_per_depth", enemy_key[i], 0, enemy_hi[i], &c->enemy_per[i]);
    }
    if (ok) {
        o = json_get(j, 0, "names");
        ok = o >= 0 ? only_keys(&r, o, "names", names_key) : fail(&r, "endless: missing \"names\"");
        for (int k = 0; ok && k < NAMES_COUNT; k++) {
            int a = json_get(j, o, names_key[k]);
            if (json_kind(j, a) != JSON_ARRAY || json_len(j, a) < (k == NAMES_BASE ? 2 : 1) || json_len(j, a) > 64) {
                ok = fail(&r, "names.%s: expected a list of %d to 64 names", names_key[k], k == NAMES_BASE ? 2 : 1);
                break;
            }
            c->nnames[k] = json_len(j, a);
            c->names[k] = calloc((size_t) c->nnames[k], sizeof *c->names[k]);
            if (!c->names[k]) { ok = fail(&r, "out of memory"); break; }
            int maxlen = k == NAMES_THEATRE ? 24 : k == NAMES_BASE ? 11 : 14;
            for (int i = 0; ok && i < c->nnames[k]; i++) {
                char w[48];
                snprintf(w, sizeof w, "names.%s[%d]", names_key[k], i);
                c->names[k][i] = json_strdup(j, json_at(j, a, i));
                const char *s = c->names[k][i];
                if (!s || !*s || (int) strlen(s) > maxlen) ok = fail(&r, "%s: a name of 1 to %d letters", w, maxlen);
                else if (strpbrk(s, "0123456789{}")) ok = fail(&r, "%s: no digits or braces (COMMAND reads digits as a mission number)", w);
                else ok = check_text(&r, s, w);
            }
        }
    }
    if (ok) {
        o = json_get(j, 0, "text");
        ok = o >= 0 ? only_keys(&r, o, "text", kind_key) : fail(&r, "endless: missing \"text\"");
        for (int k = 0; ok && k < K_COUNT; k++) ok = read_kind(&r, json_get(j, o, kind_key[k]), k, &c->text[k]);
    }
    // Every debrief fits its rows with the longest names there are.
    if (ok) {
        const char *longest[4] = { "", "", "eleven miles", "" };
        int pick[4] = { -1, NAMES_BASE, -1, NAMES_THEATRE };
        size_t best[4] = { 0, 0, 0, 0 };
        for (int k = NAMES_FLATS; k <= NAMES_RIDGES; k++)
            for (int i = 0; i < c->nnames[k]; i++)
                if (strlen(c->names[k][i]) > best[0]) { best[0] = strlen(c->names[k][i]); longest[0] = c->names[k][i]; }
        for (int v = 1; v < 4; v++)
            for (int i = 0; pick[v] >= 0 && i < c->nnames[pick[v]]; i++)
                if (strlen(c->names[pick[v]][i]) > best[v]) { best[v] = strlen(c->names[pick[v]][i]); longest[v] = c->names[pick[v]][i]; }
        char base[24];
        snprintf(base, sizeof base, "%s Base", longest[1]);
        const char *val[6] = { longest[0], base, longest[2], longest[3], longest[0], base };
        for (int k = 0; ok && k < K_COUNT; k++)
            for (int t = 0; ok && t < T_COUNT; t++) {
                if (!c->text[k].text[t]) continue;
                char buf[512];
                expand(buf, sizeof buf, c->text[k].text[t], val);
                int n = wrap(buf, WRAP_WIDTH, NULL, 0);
                if (n > WRAP_LINES)
                    ok = fail(&r, "text.%s.%s: needs %d lines with the longest names, the debrief has %d",
                              kind_key[k], text_key[t], n, WRAP_LINES);
            }
    }
    json_free(j);
    free(src);
    if (!ok) {
        snprintf(err, errlen, "%s: %s", path, rerr);
        procgen_free(c);
        return NULL;
    }
    return c;
}

void procgen_free(ProcgenConfig *c)
{
    if (!c) return;
    for (int k = 0; k < NAMES_COUNT; k++) {
        for (int i = 0; c->names[k] && i < c->nnames[k]; i++) free(c->names[k][i]);
        free(c->names[k]);
    }
    for (int k = 0; k < K_COUNT; k++) {
        free(c->text[k].title);
        free(c->text[k].verb);
        for (int i = 0; i < c->text[k].nbrief; i++) free(c->text[k].brief[i]);
        for (int t = 0; t < T_COUNT; t++) free(c->text[k].text[t]);
    }
    free(c);
}

int procgen_open_price(const ProcgenConfig *c, int depth) { return c->price_first + (depth - 1) * c->price_per; }
int procgen_first_screen(const ProcgenConfig *c) { return c->first_screen; }

static void procgen_map_name(int depth, char *out, size_t n) { snprintf(out, n, "endless%d", depth); }

// ---------------------------------------------------------------- RNG ----
// Its own stream, so a theatre is a pure function of (seed, depth).

typedef struct { uint64_t s; } Rng;

static void rng_seed(Rng *g, uint64_t seed, int depth)
{
    uint64_t z = seed + 0x9e3779b97f4a7c15ULL * (uint64_t) (depth + 1);   // splitmix64
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    z ^= z >> 31;
    g->s = z ? z : 0x2545f4914f6cdd1dULL;
}

static uint64_t rng_next(Rng *g)
{
    uint64_t x = g->s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return g->s = x;
}

static int rnd(Rng *g, int n) { return n <= 1 ? 0 : (int) ((rng_next(g) >> 33) % (uint64_t) n); }
static int range(Rng *g, int lo, int hi) { return hi <= lo ? lo : lo + rnd(g, hi - lo + 1); }
static bool chance(Rng *g, int pct) { return rnd(g, 100) < pct; }

// --------------------------------------------------------------- text ----

typedef struct { char *buf; size_t len, cap; bool full; } Out;

static void put(Out *o, const char *fmt, ...)
{
    if (o->full) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(o->buf + o->len, o->cap - o->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t) n >= o->cap - o->len) { o->full = true; return; }
    o->len += (size_t) n;
}

static void put_str(Out *o, const char *s)
{
    put(o, "\"");
    for (const char *p = s; *p; p++) {
        if (*p == '"' || *p == '\\') put(o, "\\%c", *p);
        else put(o, "%c", *p);
    }
    put(o, "\"");
}

// Fill the placeholders: val[] follows vars[].
static size_t expand(char *out, size_t cap, const char *t, const char *const val[])
{
    size_t n = 0;
    for (const char *p = t; *p && n + 1 < cap; p++) {
        if (*p == '{') {
            const char *e = strchr(p, '}');
            for (int k = 0; e && vars[k]; k++)
                if ((size_t) (e - p - 1) == strlen(vars[k]) && strncmp(p + 1, vars[k], strlen(vars[k])) == 0) {
                    bool upper = k >= 4;
                    for (const char *v = val[k]; *v && n + 1 < cap; v++)
                        out[n++] = upper && *v >= 'a' && *v <= 'z' ? (char) (*v - 32) : *v;
                    p = e;
                    break;
                }
            if (p != e) out[n++] = *p;   // ( can't happen: the loader checked the placeholders )
        } else out[n++] = *p;
    }
    out[n] = 0;
    return n;
}

// --------------------------------------------------------------- land ----

typedef struct { int x, y; } Pt;

enum { P_BASE, P_TARGET, P_GUARD, P_PICKET };

typedef struct {
    int purpose, kind;     // kind: K_* (entity kinds only)
    int x, w, y;           // the flat it stands on
} Station;

typedef struct { int kind; int x, y; bool has_y; char tag[24]; } Placement;

typedef struct {
    int       id, arche;   // arche: NAMES_FLATS .. NAMES_RIDGES
    char      place[24];
    Pt        land[64];
    int       nland;
    Pt        lake[3][4];  // (x0,a) (x0+q,a+d) (x1-q,a+d) (x1,a)
    int       nlakes;
    Station   st[8];
    int       nst;
    Placement ent[10];
    int       nent;
    int       primary;     // its target kind (K_*), -1 on the home screen
    char      target_tag[24], picket_tag[24], base_tag[24];
    bool      pad;
    int       pad_x, pad_y;  // the base flat's left end and height
    int       wind;
    bool      fog, dark;
} Screen;

typedef struct {
    const ProcgenConfig *c;
    Rng      g;
    int      depth, n, first, home, fwd;
    char     name[24], theatre[32], base_name[2][24];
    Screen   s[PROCGEN_MAX_SCREENS];
    bool     used_name[NAMES_COUNT][64];
} Gen;

#define GROUND_BOTTOM 186    // nothing lower: the flood fill seeds on row 199
#define STATION_TOP   105    // flats no higher than this
#define STATION_BOTTOM 172
#define GAP_MIN       26

static int peak_top(int depth) { int t = 82 - 3 * depth; return t < 56 ? 56 : t; }

static void add_pt(Screen *s, int x, int y)
{
    if (s->nland < 64 && (s->nland == 0 || x > s->land[s->nland - 1].x)) s->land[s->nland++] = (Pt) { x, y };
}

// Fill the gap (x0, a) -> (x1, b) with something worth flying over.
static void gap(Gen *G, Screen *s, int x0, int a, int x1, int b, bool lake_ok)
{
    int w = x1 - x0, top = peak_top(G->depth);
    int shape = rnd(&G->g, 10);
    int lo = a < b ? a : b, hi = a > b ? a : b;
    if (shape >= 8 && lake_ok && w >= 84 && a <= 172 && s->nlakes < 3) {     // a lake, then the slope
        int wl = range(&G->g, 50, w - 30), d = range(&G->g, 10, 16), q = wl / 4;
        if (a + d > GROUND_BOTTOM) d = GROUND_BOTTOM - a;
        Pt *L = s->lake[s->nlakes++];
        L[0] = (Pt) { x0, a }; L[1] = (Pt) { x0 + q, a + d }; L[2] = (Pt) { x0 + wl - q, a + d }; L[3] = (Pt) { x0 + wl, a };
        for (int i = 1; i < 4; i++) add_pt(s, L[i].x, L[i].y);
        if (s->arche == NAMES_FLATS) s->arche = NAMES_LAKES;
    } else if (shape >= 5 && w >= 40) {                                       // one peak
        int py = lo - range(&G->g, 15, 75);
        if (py < top) py = top;
        add_pt(s, x0 + w / 4 + rnd(&G->g, w / 2), py);
        int arche = py < 100 ? NAMES_RIDGES : NAMES_HILLS;
        if (s->arche == NAMES_FLATS || (arche == NAMES_RIDGES && s->arche == NAMES_HILLS)) s->arche = arche;
    } else if (shape >= 3 && w >= 70) {                                       // two humps
        int p1 = lo - range(&G->g, 10, 45), p2 = lo - range(&G->g, 10, 45);
        if (p1 < top) p1 = top;
        if (p2 < top) p2 = top;
        add_pt(s, x0 + w / 4, p1);
        add_pt(s, x0 + w / 2, lo - 4 > top ? lo - 4 : top);
        add_pt(s, x0 + 3 * w / 4, p2);
        if (s->arche == NAMES_FLATS) s->arche = NAMES_HILLS;
    } else if (shape >= 2 && w >= 34) {                                       // a dip
        int vy = hi + range(&G->g, 6, 18);
        add_pt(s, x0 + w / 2, vy > GROUND_BOTTOM ? GROUND_BOTTOM : vy);
    }
    add_pt(s, x1, b);
}

static int station_width(const Station *t)
{
    if (t->purpose == P_BASE) return 100;
    if (t->purpose == P_TARGET) return kind_flat[t->kind];
    return 22;
}

static void pick_place(Gen *G, Screen *s)
{
    int k = s->arche, n = G->c->nnames[k], free_ = 0;
    for (int i = 0; i < n && i < 64; i++) free_ += !G->used_name[k][i];
    if (free_ == 0) { int a = rnd(&G->g, 26), b = rnd(&G->g, 26);   // ( one draw per statement: argument order is unspecified )
                      snprintf(s->place, sizeof s->place, "Point %c%c", 'A' + a, 'A' + b); return; }
    int pick = rnd(&G->g, free_);
    for (int i = 0; i < n && i < 64; i++)
        if (!G->used_name[k][i] && pick-- == 0) {
            G->used_name[k][i] = true;
            snprintf(s->place, sizeof s->place, "%s", G->c->names[k][i]);
            return;
        }
}

static void place(Screen *s, int kind, int x, const char *tag)
{
    if (s->nent >= 10) return;
    Placement *p = &s->ent[s->nent++];
    p->kind = kind;
    p->x = x;
    p->has_y = false;
    snprintf(p->tag, sizeof p->tag, "%s", tag ? tag : "");
}

static int guard_kind(Gen *G, bool track_ok)
{
    int opts[3], n = 0;
    opts[n++] = K_FLAK;
    if (G->depth >= G->c->sams_from) opts[n++] = K_SAM;
    if (track_ok) opts[n++] = K_HALFTRACK;
    return opts[rnd(&G->g, n)];
}

static void lay_screen(Gen *G, int i, int *y)
{
    Screen *s = &G->s[i];
    const ProcgenConfig *c = G->c;
    s->id = G->first + i;
    s->arche = NAMES_FLATS;

    // The stations: flats with something on them, west to east.
    s->nst = 0;
    if (i == G->home || i == G->fwd) s->st[s->nst++] = (Station) { P_BASE, 0, 0, 0, 0 };
    if (s->primary >= 0) s->st[s->nst++] = (Station) { P_TARGET, s->primary, 0, 0, 0 };
    if (i == G->home + 1 || (G->fwd >= 0 && i == G->fwd + 1))
        s->st[s->nst++] = (Station) { P_PICKET, guard_kind(G, false), 0, 0, 0 };
    int guards = ramp(&c->guards, G->depth);
    int extra = i == G->home ? 0 : range(&G->g, guards / 2, guards);
    for (int k = 0; k < extra && s->nst < 8; k++) s->st[s->nst++] = (Station) { P_GUARD, guard_kind(G, false), 0, 0, 0 };
    // ...and as many as fit, dropping guards from the end.
    for (;;) {
        int need = 0;
        for (int k = 0; k < s->nst; k++) need += station_width(&s->st[k]) + GAP_MIN;
        need += GAP_MIN;
        if (i == G->home) need -= GAP_MIN;   // ( the base starts at the west edge )
        if (need <= 320 || s->nst <= 1) break;
        s->nst--;
    }
    // Shuffle everything after a base, which stays first.
    int fixed = (i == G->home || i == G->fwd) ? 1 : 0;
    for (int k = s->nst - 1; k > fixed; k--) {
        int q = fixed + rnd(&G->g, k - fixed + 1);
        Station t = s->st[k]; s->st[k] = s->st[q]; s->st[q] = t;
    }

    // Gaps: the slack shared out at random.
    int total = 0, ngaps = s->nst + 1;
    for (int k = 0; k < s->nst; k++) total += station_width(&s->st[k]);
    int gaps[9], weight[9], wsum = 0;
    for (int k = 0; k < ngaps; k++) { gaps[k] = GAP_MIN; weight[k] = range(&G->g, 1, 8); }
    if (i == G->home) { gaps[0] = 0; weight[0] = 0; }
    for (int k = 0; k < ngaps; k++) { total += gaps[k]; wsum += weight[k]; }
    int slack = 320 - total, given = 0;
    for (int k = 0; k < ngaps; k++) {
        int add = wsum ? slack * weight[k] / wsum : 0;
        gaps[k] += add;
        given += add;
    }
    gaps[ngaps - 1] += slack - given;

    // Heights, and the line through them.
    s->nland = 0;
    s->nlakes = 0;
    add_pt(s, 0, *y);
    int x = 0, cur = *y;
    for (int k = 0; k < s->nst; k++) {
        Station *t = &s->st[k];
        t->w = station_width(t);
        t->y = t->purpose == P_BASE ? (i == G->home ? *y : range(&G->g, 140, STATION_BOTTOM))
                                    : range(&G->g, STATION_TOP, STATION_BOTTOM);
        t->x = x + gaps[k];
        if (gaps[k] > 0) gap(G, s, x, cur, t->x, t->y, k > 0);
        add_pt(s, t->x, t->y);   // ( no-op at x 0 on the home screen )
        add_pt(s, t->x + t->w, t->y);
        x = t->x + t->w;
        cur = t->y;
    }
    int exit_y = range(&G->g, 120, 170);
    gap(G, s, x, cur, 320, exit_y, s->nst > 0);
    *y = exit_y;

    // What stands on the flats.
    s->nent = 0;
    s->pad = false;
    for (int k = 0; k < s->nst; k++) {
        const Station *t = &s->st[k];
        if (t->purpose == P_BASE) {
            s->pad = true;
            s->pad_x = t->x;
            s->pad_y = t->y;
            snprintf(s->base_tag, sizeof s->base_tag, "e%d-base-%d", G->depth, s->id);
            place(s, -1, t->x + 62, s->base_tag);   // ( -1: the hangar )
        } else {
            int kw = kind_w[t->kind];
            char tag[24] = "";
            if (t->purpose == P_TARGET) {
                snprintf(s->target_tag, sizeof s->target_tag, "e%d-%s-%d", G->depth, kind_key[t->kind], s->id);
                snprintf(tag, sizeof tag, "%s", s->target_tag);
            } else if (t->purpose == P_PICKET) {
                snprintf(s->picket_tag, sizeof s->picket_tag, "e%d-picket-%d", G->depth, s->id);
                snprintf(tag, sizeof tag, "%s", s->picket_tag);
            }
            place(s, t->kind, t->x + (t->w - kw) / 2, tag[0] ? tag : NULL);
        }
    }
    if (i != G->home && G->depth >= c->helis_from && chance(&G->g, 30 + 5 * (G->depth - c->helis_from))) {
        place(s, -2, range(&G->g, 40, 260), NULL);   // ( -2: a helicopter on patrol )
        s->ent[s->nent - 1].y = range(&G->g, 40, 70);
        s->ent[s->nent - 1].has_y = true;
    }

    // Weather: never at home.
    s->wind = 0;
    s->fog = s->dark = false;
    if (i != G->home) {
        int more = c->wx_per * (G->depth - 1);
        #define WX(p) ((p) + more > c->wx_max ? c->wx_max : (p) + more)
        if (chance(&G->g, WX(c->wx_wind))) {
            int top = 10 + 5 * G->depth;
            if (top > c->wx_max_wind) top = c->wx_max_wind;
            int w = range(&G->g, 5, top);   // ( two statements, so every compiler draws in this order )
            s->wind = chance(&G->g, 50) ? -w : w;
        }
        s->fog = chance(&G->g, WX(c->wx_fog));
        s->dark = chance(&G->g, WX(c->wx_dark));
        #undef WX
    }
    pick_place(G, s);
}

// ------------------------------------------------------------ writing ----

static void write_map(Gen *G, Out *o)
{
    put(o, "{\"name\": ");
    put_str(o, G->name);
    put(o, ", \"screens\": [");
    for (int i = 0; i < G->n; i++) {
        const Screen *s = &G->s[i];
        put(o, "%s\n  {\"id\": %d, \"west\": %d, \"east\": %d, \"note\": ", i ? "," : "", s->id, s->id - 1, s->id + 1);
        put_str(o, s->place);
        if (s->pad)
            put(o, ", \"pads\": [{\"left\": %d, \"right\": %d, \"top\": %d, \"takeoff\": [%d, %d]}]",
                s->pad_x + 4, s->pad_x + 44, s->pad_y - 15, s->pad_x + 12, s->pad_y - 2);
        if (s->wind || s->fog || s->dark) {
            put(o, ", \"weather\": {");
            const char *sep = "";
            if (s->wind) { put(o, "\"wind\": %d", s->wind); sep = ", "; }
            if (s->fog) { put(o, "%s\"fog\": true", sep); sep = ", "; }
            if (s->dark) put(o, "%s\"dark\": true", sep);
            put(o, "}");
        }
        if (s->nlakes) {
            put(o, ", \"water\": [");
            for (int k = 0; k < s->nlakes; k++) {
                const Pt *L = s->lake[k];
                put(o, "%s[[%d, %d], [%d, %d], [%d, 300], [%d, 300]]", k ? ", " : "",
                    L[0].x, L[0].y - 30, L[3].x, L[0].y - 30, L[3].x, L[0].x);
            }
            put(o, "]");
        }
        if (s->nent) {
            put(o, ", \"entities\": [");
            for (int k = 0; k < s->nent; k++) {
                const Placement *p = &s->ent[k];
                const char *kind = p->kind == -1 ? "hangar" : p->kind == -2 ? "heli" : kind_key[p->kind];
                put(o, "%s{\"kind\": \"%s\", \"x\": %d", k ? ", " : "", kind, p->x);
                if (p->has_y) put(o, ", \"y\": %d", p->y);
                if (p->tag[0]) { put(o, ", \"tag\": "); put_str(o, p->tag); }
                put(o, "}");
            }
            put(o, "]");
        }
        // Water first (the slashed fill, bounded by its own outline), then the
        // land under one line, filled from the bottom row: the order map 1's
        // screen 9 uses.
        put(o, ",\n   \"ops\": [[\"setcolor\", 1]");
        for (int k = 0; k < s->nlakes; k++) {
            const Pt *L = s->lake[k];
            put(o, ", [\"setfillstyle\", 3, 1], [\"moveto\", %d, %d]", L[0].x, L[0].y);
            for (int q = 1; q < 4; q++) put(o, ", [\"lineto\", %d, %d]", L[q].x, L[q].y);
            put(o, ", [\"lineto\", %d, %d], [\"floodfill\", %d, %d, 1]", L[0].x, L[0].y,
                (L[1].x + L[2].x) / 2, L[0].y + (L[1].y - L[0].y) / 2);
        }
        put(o, ", [\"setfillstyle\", 1, 1], [\"moveto\", %d, %d]", s->land[0].x, s->land[0].y);
        for (int k = 1; k < s->nland; k++) put(o, ", [\"lineto\", %d, %d]", s->land[k].x, s->land[k].y);
        put(o, ", [\"floodfill\", 1, 199, 1]]}");
    }
    put(o, "\n]}");
}

// Buildings: the two bases, then every structure target in screen order.
typedef struct { int slot, screen; const char *fn; char name[32]; char tag[24]; } Bld;

static int buildings(Gen *G, Bld *b)
{
    int n = 0;
    int bases[2] = { G->home, G->fwd };
    for (int k = 0; k < 2; k++) {
        if (bases[k] < 0) continue;
        b[n] = (Bld) { n + 1, bases[k], "base", "", "" };
        snprintf(b[n].name, sizeof b[n].name, "%s", G->base_name[k]);
        snprintf(b[n].tag, sizeof b[n].tag, "%s", G->s[bases[k]].base_tag);
        n++;
    }
    for (int i = 0; i < G->n; i++) {
        int k = G->s[i].primary;
        if (k != K_MAST && k != K_FUELDUMP && k != K_HQ) continue;
        b[n] = (Bld) { n + 1, i, k == K_MAST ? "radar" : k == K_FUELDUMP ? "factory" : "target", "", "" };
        if (k == K_HQ) snprintf(b[n].name, sizeof b[n].name, "the HQ at %s", G->s[i].place);
        snprintf(b[n].tag, sizeof b[n].tag, "%s", G->s[i].target_tag);
        n++;
    }
    return n;
}

static const char *miles_word(int n)
{
    static const char *const w[] = { "no miles", "one mile", "two miles", "three miles", "four miles", "five miles",
        "six miles", "seven miles", "eight miles", "nine miles", "ten miles", "eleven miles" };
    return n >= 0 && n < 12 ? w[n] : "many miles";
}

typedef struct {
    int  id, kind, screen, base, reward, difficulty, cadence;
    bool push;
    int  needs;    // building slot, 0: none
} Op;

static void write_lines(Out *o, const char *text)
{
    char lines[WRAP_LINES + 4][LINE_MAX_BYTES];
    int n = wrap(text, WRAP_WIDTH, lines, WRAP_LINES + 4);
    if (n > WRAP_LINES + 4) n = WRAP_LINES + 4;
    put(o, "[");
    for (int i = 0; i < n; i++) { put(o, "%s", i ? ", " : ""); put_str(o, lines[i]); }
    put(o, "]");
}

static void outcome(Out *o, bool *first, const char *when, const char *text, int score, int hate)
{
    put(o, "%s\n   {\"when\": %s, \"text\": ", *first ? "" : ",", when);
    write_lines(o, text);
    put(o, ", \"score\": %d, \"hate\": %d}", score, hate);
    *first = false;
}

static void write_op(Gen *G, Out *o, const Op *op)
{
    const KindText *t = &G->c->text[op->kind];
    const Screen *s = &G->s[op->screen];
    int bi = op->base == G->home ? 0 : 1;
    char base[32];
    snprintf(base, sizeof base, "%s", G->base_name[bi]);
    const char *val[6] = { s->place, base, miles_word(op->screen - op->base), G->theatre, s->place, base };
    char buf[1024], title[64];
    expand(title, sizeof title, t->title, val);

    put(o, "{\"id\": %d, \"name\": ", op->id);
    put_str(o, title);
    put(o, ", \"verb\": ");
    put_str(o, t->verb);
    put(o, ", \"advisory_difficulty\": %d, \"offer_slot\": %d, \"fire_cadence\": %d,\n  \"briefing\": {\"text\": ",
        op->difficulty, 50 + (op->id - PROCGEN_FIRST_MISSION), op->cadence);
    expand(buf, sizeof buf, t->brief[rnd(&G->g, t->nbrief)], val);
    put_str(o, buf);
    put(o, "},\n  \"outcomes\": [");
    bool first = true;
    char when[160];
    const char *tg = op->kind == K_DEFEND || op->kind == K_RECAPTURE ? s->picket_tag : s->target_tag;
    const char *hangar = G->s[op->base].base_tag;
    #define TEXT(k) (expand(buf, sizeof buf, t->text[k], val), buf)
    if (op->kind == K_DEFEND) {
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"placed_dead\": \"%s\", \"placed_alive\": \"%s\"}", tg, hangar);
        outcome(o, &first, when, TEXT(T_WON), op->reward, 0);
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"placed_alive\": [\"%s\", \"%s\"]}", tg, hangar);
        outcome(o, &first, when, TEXT(T_FAILED), 5, 2);
        snprintf(when, sizeof when, "{\"placed_dead\": \"%s\"}", hangar);
        outcome(o, &first, when, TEXT(T_LOST), 2, 2);
        snprintf(when, sizeof when, "{\"pilot_alive\": false, \"placed_alive\": \"%s\"}", hangar);
        outcome(o, &first, when, TEXT(T_KILLED), 20, -1);
    } else if (op->kind == K_RECAPTURE) {
        int home = G->s[op->base].id;
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"screen\": %d, \"placed_dead\": \"%s\"}", home, tg);
        outcome(o, &first, when, TEXT(T_WON), 80, 0);
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"screen\": %d, \"placed_alive\": \"%s\"}", home, tg);
        outcome(o, &first, when, TEXT(T_FAILED), 10, 2);
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"not\": {\"screen\": %d}}", home);
        outcome(o, &first, when, TEXT(T_ELSEWHERE), 5, 2);
        outcome(o, &first, "{\"pilot_alive\": false}", TEXT(T_KILLED), 2, -1);
    } else {
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"placed_dead\": \"%s\"}", tg);
        outcome(o, &first, when, TEXT(T_WON), op->reward, 0);
        snprintf(when, sizeof when, "{\"pilot_alive\": true, \"placed_alive\": \"%s\"}", tg);
        outcome(o, &first, when, TEXT(T_FAILED), 5, 2);
        outcome(o, &first, "{\"pilot_alive\": false}", TEXT(T_KILLED), 2, -1);
    }
    #undef TEXT
    put(o, "]}");
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

size_t procgen_theatre(const ProcgenConfig *c, uint64_t seed, int depth, char *out, size_t cap)
{
    if (!c || depth < 1 || cap < 2) return 0;
    static Gen G;   // ( large; the generator isn't re-entered )
    memset(&G, 0, sizeof G);
    G.c = c;
    G.depth = depth;
    rng_seed(&G.g, seed, depth);
    G.n = ramp(&c->screens, depth);
    G.first = c->first_screen;
    G.home = 0;
    G.fwd = G.n / 2;
    procgen_map_name(depth, G.name, sizeof G.name);
    snprintf(G.theatre, sizeof G.theatre, "%s", c->names[NAMES_THEATRE][rnd(&G.g, c->nnames[NAMES_THEATRE])]);
    int b0 = rnd(&G.g, c->nnames[NAMES_BASE]), b1 = rnd(&G.g, c->nnames[NAMES_BASE] - 1);
    if (b1 >= b0) b1++;
    snprintf(G.base_name[0], sizeof G.base_name[0], "%s Base", c->names[NAMES_BASE][b0]);
    snprintf(G.base_name[1], sizeof G.base_name[1], "%s Base", c->names[NAMES_BASE][b1]);

    // What each screen is for: home, then a fight per screen, the forward base
    // halfway (guarded), one radar, a factory or two, and the HQ at the end.
    int mast = range(&G.g, 2, G.n - 2);
    while (mast == G.fwd || mast == G.fwd + 1 || mast == G.home + 1) mast = range(&G.g, 2, G.n - 2);
    int dumps = 1 + (G.n >= 9 && chance(&G.g, 50));
    for (int i = 0; i < G.n; i++) {
        Screen *s = &G.s[i];
        if (i == G.home) s->primary = -1;
        else if (i == G.n - 1) s->primary = K_HQ;
        else if (i == mast) s->primary = K_MAST;
        else s->primary = guard_kind(&G, true);
    }
    for (int k = 0; k < dumps; k++)
        for (int tries = 0; tries < 20; tries++) {
            int i = range(&G.g, 2, G.n - 2);
            if (G.s[i].primary == K_MAST || G.s[i].primary == K_FUELDUMP || i == G.fwd || i == G.fwd + 1) continue;
            G.s[i].primary = K_FUELDUMP;
            break;
        }

    int y = range(&G.g, 150, 168);
    for (int i = 0; i < G.n; i++) lay_screen(&G, i, &y);

    Out o = { out, 0, cap, false };
    put(&o, "{\"generator\": %d, \"depth\": %d, \"seed\": \"%016" PRIx64 "\",\n\"map\": ", PROCGEN_VERSION, depth, seed);
    write_map(&G, &o);

    // The rules: an "expansions" entry.
    Bld b[16];
    int nb = buildings(&G, b);
    int per = c->reward_per * (depth - 1);
    int cadence = ramp(&c->cadence, depth);
    Op ops[PROCGEN_MAX_OPS];
    int nops = 0;
    for (int i = 1; i < G.n; i++) {
        int need = 0;
        for (int k = 0; k < nb; k++) if (b[k].screen == i && strcmp(b[k].fn, "base") != 0) need = b[k].slot;
        int diff = clamp(1 + 3 * (i - 1) / (G.n - 2) + (depth - 1) / 3, 1, 4);
        ops[nops] = (Op) { PROCGEN_FIRST_MISSION + nops, G.s[i].primary, i, i > G.fwd ? G.fwd : G.home,
                           (G.s[i].primary == K_HQ ? c->reward_hq : c->reward_push + 5 * i) + per, diff, cadence,
                           true, need };
        nops++;
    }
    int bases[2] = { G.home, G.fwd };
    for (int k = 0; k < 2; k++) {
        ops[nops] = (Op) { PROCGEN_FIRST_MISSION + nops, K_DEFEND, bases[k] + 1, bases[k], c->reward_defend + per,
                           clamp(2 + (depth - 1) / 3, 1, 4), cadence, false, 0 };
        nops++;
        ops[nops] = (Op) { PROCGEN_FIRST_MISSION + nops, K_RECAPTURE, bases[k] + 1, bases[k], 0,
                           clamp(3 + (depth - 1) / 3, 1, 4), cadence, false, 0 };
        nops++;
    }

    put(&o, ",\n\"theatre\": {\"map\": ");
    put_str(&o, G.name);
    put(&o, ", \"title\": ");
    put_str(&o, G.theatre);
    put(&o, ", \"after_wins\": 0, \"price\": %d, \"front_line\": %d, \"victory_front_line\": %d,\n \"enemy\": {",
        procgen_open_price(c, depth), G.first + 1, G.first + G.n);
    for (int i = 0; i < EN_COUNT; i++)
        put(&o, "\"%s\": %d, ", enemy_key[i], clamp(c->enemy[i] + c->enemy_per[i] * (depth - 1), 0, enemy_hi[i]));
    put(&o, "\"min_front_line\": %d},\n \"buildings\": [", G.first + 1);
    for (int k = 0; k < nb; k++) {
        put(&o, "%s{\"slot\": %d, \"tag\": ", k ? ", " : "", b[k].slot);
        put_str(&o, b[k].tag);
        put(&o, ", \"function\": \"%s\"", b[k].fn);
        if (b[k].name[0]) { put(&o, ", \"name\": "); put_str(&o, b[k].name); }
        put(&o, "}");
    }
    put(&o, "],\n \"pool\": [");
    for (int k = 0; k < nops; k++) {
        const Op *p = &ops[k];
        put(&o, "%s\n  {\"mission\": %d, \"theatre\": %d, \"push\": %s, \"reward\": %d", k ? "," : "", p->id,
            G.s[p->screen].id, p->push ? "true" : "false", p->reward);
        if (p->needs) put(&o, ", \"needs\": [%d]", p->needs);
        if (p->kind == K_DEFEND) put(&o, ", \"defends\": %d, \"on_demand\": true", G.s[p->base].id);
        if (p->kind == K_RECAPTURE) put(&o, ", \"recaptures\": %d", G.s[p->base].id);
        put(&o, "}");
    }
    put(&o, "]},\n\"operations\": [");
    for (int k = 0; k < nops; k++) {
        put(&o, "%s\n ", k ? "," : "");
        write_op(&G, &o, &ops[k]);
    }
    put(&o, "]}");
    if (o.full) return 0;
    return o.len;
}
