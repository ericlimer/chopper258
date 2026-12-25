//
// Missions as data (Phase 5 part A, issue #7). See game/mission.h.
//
// The loader is strict: an unknown key anywhere is an error, so a typo in a
// condition can't silently become "always true".
//

#include "mission.h"
#include "base/json.h"
#include "base/harness.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const Json *j;
    const char *file;
    char       *err;
    size_t      errlen;
} Ctx;

enum { IN_SETUP = 1, IN_TRIGGER = 2, IN_OUTCOME = 4 };

static bool fail(Ctx *c, const char *fmt, ...)
{
    int n = snprintf(c->err, c->errlen, "%s: ", c->file);
    if (n < 0 || (size_t) n >= c->errlen) return false;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->err + n, c->errlen - (size_t) n, fmt, ap);
    va_end(ap);
    return false;
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = NULL;
    size_t cap = 0, n = 0, r;
    do {
        if (n == cap) {
            cap = cap ? cap * 2 : 4096;
            char *nb = realloc(buf, cap + 1);
            if (!nb) { free(buf); fclose(f); return NULL; }
            buf = nb;
        }
        r = fread(buf + n, 1, cap - n, f);
        n += r;
    } while (r > 0);
    bool err = ferror(f);
    fclose(f);
    if (err) { free(buf); return NULL; }
    buf[n] = 0;
    *len = n;
    return buf;
}

static char *key_name(Ctx *c, int obj, int k, int *val)
{
    int kn = json_key_at(c->j, obj, k);
    *val = kn + 1;
    return json_strdup(c->j, kn);
}

static bool get_long(Ctx *c, int node, long *out, const char *what)
{
    if (node < 0 || !json_long(c->j, node, out)) return fail(c, "%s must be an integer", what);
    return true;
}

static bool get_bool(Ctx *c, int node, bool *out, const char *what)
{
    if (node < 0 || !json_bool(c->j, node, out)) return fail(c, "%s must be true or false", what);
    return true;
}

static bool get_longs(Ctx *c, int node, long *out, int n, const char *what)
{
    if (json_kind(c->j, node) != JSON_ARRAY || json_len(c->j, node) != n)
        return fail(c, "%s must be an array of %d integers", what, n);
    for (int i = 0; i < n; i++)
        if (!json_long(c->j, json_at(c->j, node, i), &out[i]))
            return fail(c, "%s must be an array of %d integers", what, n);
    return true;
}

static char *get_str(Ctx *c, int node, const char *what)
{
    char *s = json_kind(c->j, node) == JSON_STRING ? json_strdup(c->j, node) : NULL;
    if (!s) fail(c, "%s must be a plain ASCII string", what);
    return s;
}

// --- conditions -------------------------------------------------------------
static bool parse_cond(Ctx *c, int obj, CondList *out, int where, const char *what);

static bool parse_entity_ref(Ctx *c, int node, Cond *a, const char *what)
{
    char *s = get_str(c, node, what);
    if (!s) return false;
    bool ok = true;
    if (strcmp(s, "heli") == 0)        { a->ent = ENT_REF_HELI; a->a[0] = 1; }
    else if (strncmp(s, "heli:", 5) == 0) {
        char *end;
        long n = strtol(s + 5, &end, 10);
        if (*end || n < 1 || n > 10) ok = fail(c, "%s \"%s\": heli numbers are 1-10", what, s);
        a->ent = ENT_REF_HELI; a->a[0] = n;
    }
    else if (strcmp(s, "tank") == 0)   a->ent = ENT_REF_TANK;
    else if (strcmp(s, "plane") == 0)  a->ent = ENT_REF_PLANE;
    else if (strcmp(s, "cruise") == 0) a->ent = ENT_REF_CRUISE;
    else ok = fail(c, "%s \"%s\": expected heli, heli:N, tank, plane or cruise", what, s);
    free(s);
    return ok;
}

static bool parse_atom(Ctx *c, const char *key, int v, Cond *a, int where, const char *what)
{
    char w[160];
    snprintf(w, sizeof w, "%s \"%s\"", what, key);
    memset(a, 0, sizeof *a);

    if (!strcmp(key, "screen"))       { a->op = C_SCREEN;   return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "step"))         { a->op = C_STEP;     return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "ejected"))      { a->op = C_EJECTED;  return get_bool(c, v, &a->flag, w); }
    if (!strcmp(key, "pilot_alive"))  { a->op = C_PILOT_ALIVE; return get_bool(c, v, &a->flag, w); }
    if (!strcmp(key, "base_hit"))     { a->op = C_BASE_HIT; return get_bool(c, v, &a->flag, w); }
    if (!strcmp(key, "man_in_rect"))  { a->op = C_MAN_IN_RECT;  return get_longs(c, v, a->a, 4, w); }
    if (!strcmp(key, "heli_in_rect")) { a->op = C_HELI_IN_RECT; return get_longs(c, v, a->a, 4, w); }
    if (!strcmp(key, "elapsed_lt"))   { a->op = C_ELAPSED_LT; return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "elapsed_le"))   { a->op = C_ELAPSED_LE; return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "building_dead"))  { a->op = C_BUILDING_DEAD;  return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "building_alive")) { a->op = C_BUILDING_ALIVE; return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "entity_dead"))  { a->op = C_ENTITY_DEAD;  return parse_entity_ref(c, v, a, w); }
    if (!strcmp(key, "entity_alive")) { a->op = C_ENTITY_ALIVE; return parse_entity_ref(c, v, a, w); }
    if (!strcmp(key, "cruise_near_chopper")) { a->op = C_CRUISE_NEAR_CHOPPER; return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "cruise_world_x_lt"))   { a->op = C_CRUISE_WORLD_X_LT;   return get_long(c, v, &a->a[0], w); }
    if (!strcmp(key, "placed_dead") || !strcmp(key, "placed_alive")) {   // ( Phase 9 )
        a->op = key[7] == 'd' ? C_PLACED_DEAD : C_PLACED_ALIVE;
        bool list = json_kind(c->j, v) == JSON_ARRAY;
        a->nstrs = list ? json_len(c->j, v) : 1;
        if (a->nstrs < 1) return fail(c, "%s: an empty list", w);
        a->strs = calloc((size_t) a->nstrs, sizeof *a->strs);
        for (int i = 0; i < a->nstrs; i++)
            if (!(a->strs[i] = get_str(c, list ? json_at(c->j, v, i) : v, w))) return false;
        return true;
    }
    if (!strcmp(key, "roll")) {
        a->op = C_ROLL;
        if (!(where & IN_SETUP)) return fail(c, "%s: \"roll\" is only meaningful in \"setup\"", w);
        return get_longs(c, v, a->a, 2, w);
    }
    if (!strcmp(key, "score_gt") || !strcmp(key, "score_eq") || !strcmp(key, "rank_in")) {
        if (!(where & IN_OUTCOME)) return fail(c, "%s is only meaningful in \"outcomes\"", w);
        if (key[0] == 'r') {
            a->op = C_RANK_IN;
            if (json_kind(c->j, v) != JSON_ARRAY || json_len(c->j, v) < 1)
                return fail(c, "%s must be a non-empty array of rank names", w);
            a->nstrs = json_len(c->j, v);
            a->strs = calloc((size_t) a->nstrs, sizeof *a->strs);
            for (int i = 0; i < a->nstrs; i++)
                if (!(a->strs[i] = get_str(c, json_at(c->j, v, i), w))) return false;
            return true;
        }
        a->op = key[6] == 'g' ? C_SCORE_GT : C_SCORE_EQ;
        return get_long(c, v, &a->a[0], w);
    }
    if (!strcmp(key, "buildings_dead")) {
        a->op = C_BUILDINGS_DEAD;
        if (json_kind(c->j, v) != JSON_OBJECT) return fail(c, "%s must be { \"of\": [...], \"between\": [lo,hi] }", w);
        int of = json_get(c->j, v, "of"), bt = json_get(c->j, v, "between");
        if (json_len(c->j, v) != 2 || of < 0 || bt < 0 || json_kind(c->j, of) != JSON_ARRAY)
            return fail(c, "%s must be { \"of\": [...], \"between\": [lo,hi] }", w);
        a->nlist = json_len(c->j, of);
        a->list = calloc((size_t) (a->nlist ? a->nlist : 1), sizeof *a->list);
        for (int i = 0; i < a->nlist; i++)
            if (!json_long(c->j, json_at(c->j, of, i), &a->list[i]))
                return fail(c, "%s: \"of\" lists building slot numbers", w);
        return get_longs(c, bt, a->a, 2, w);
    }
    if (!strcmp(key, "any")) {
        a->op = C_ANY;
        if (json_kind(c->j, v) != JSON_ARRAY || json_len(c->j, v) < 1)
            return fail(c, "%s must be a non-empty array of conditions", w);
        a->nsub = json_len(c->j, v);
        a->sub = calloc((size_t) a->nsub, sizeof *a->sub);
        for (int i = 0; i < a->nsub; i++)
            if (!parse_cond(c, json_at(c->j, v, i), &a->sub[i], where, w)) return false;
        return true;
    }
    if (!strcmp(key, "not")) {
        a->op = C_NOT;
        a->nsub = 1;
        a->sub = calloc(1, sizeof *a->sub);
        return parse_cond(c, v, &a->sub[0], where, w);
    }
    return fail(c, "%s: unknown condition (see data/README.md for the vocabulary)", w);
}

static bool parse_cond(Ctx *c, int obj, CondList *out, int where, const char *what)
{
    memset(out, 0, sizeof *out);
    if (json_kind(c->j, obj) != JSON_OBJECT) return fail(c, "%s: a condition is an object", what);
    // "entity_dead" / "entity_alive" may list several names (all must hold):
    // a JSON object can't say "entity_dead" twice.
    int keys = json_len(c->j, obj), cap = 0;
    for (int k = 0; k < keys; k++) {
        int v;
        char *key = key_name(c, obj, k, &v);
        bool list = key && !strncmp(key, "entity_", 7) && json_kind(c->j, v) == JSON_ARRAY;
        cap += list ? json_len(c->j, v) : 1;
        free(key);
    }
    out->atoms = calloc((size_t) (cap ? cap : 1), sizeof *out->atoms);
    for (int k = 0; k < keys; k++) {
        int v;
        char *key = key_name(c, obj, k, &v);
        if (!key) return fail(c, "%s: bad key", what);
        bool ok = true;
        if (!strncmp(key, "entity_", 7) && json_kind(c->j, v) == JSON_ARRAY) {
            if (json_len(c->j, v) < 1) ok = fail(c, "%s \"%s\": an empty list", what, key);
            for (int i = 0; ok && i < json_len(c->j, v); i++)
                ok = parse_atom(c, key, json_at(c->j, v, i), &out->atoms[out->n++], where, what);
        } else
            ok = parse_atom(c, key, v, &out->atoms[out->n++], where, what);
        free(key);
        if (!ok) return false;
    }
    return true;
}

// --- effects ----------------------------------------------------------------
static bool parse_spawn(Ctx *c, int obj, Effect *e, const char *w)
{
    int kv = json_get(c->j, obj, "spawn");
    char *kind = get_str(c, kv, w);
    if (!kind) return false;
    if (!strcmp(kind, "heli")) e->spawn = ENT_REF_HELI;
    else if (!strcmp(kind, "cruise")) e->spawn = ENT_REF_CRUISE;
    else if (!strcmp(kind, "plane")) e->spawn = ENT_REF_PLANE;
    free(kind);
    if (!e->spawn) return fail(c, "%s: \"spawn\" is one of heli, cruise, plane (the legacy vehicles; "
                               "data kinds are placed on the map)", w);
    struct { const char *k; long *v; bool *has; } f[] = {
        { "x", &e->x, &e->has_x }, { "y", &e->y, &e->has_y }, { "xv", &e->xv, &e->has_xv },
        { "yv", &e->yv, &e->has_yv }, { "tag", &e->tag, &e->has_tag },
    };
    for (int i = 0; i < 5; i++) {
        int v = json_get(c->j, obj, f[i].k);
        if (v < 0) continue;
        if (!get_long(c, v, f[i].v, w)) return false;
        *f[i].has = true;
    }
    if (e->spawn == ENT_REF_HELI && !(e->has_x && e->has_y && e->has_tag && !e->has_xv && !e->has_yv))
        return fail(c, "%s: a heli spawn takes \"x\", \"y\" and \"tag\" (its deheli number)", w);
    if (e->spawn == ENT_REF_CRUISE && !(e->has_x && e->has_y && e->has_xv && e->has_yv && !e->has_tag))
        return fail(c, "%s: a cruise spawn takes \"x\", \"y\", \"xv\" and \"yv\"", w);
    if (e->spawn == ENT_REF_PLANE && (e->has_y || e->has_xv || e->has_yv || e->has_tag))
        return fail(c, "%s: a plane spawn takes only an optional \"x\"", w);
    return true;
}

static bool parse_effect(Ctx *c, int obj, Effect *e, int where, const char *what)
{
    memset(e, 0, sizeof *e);
    if (json_kind(c->j, obj) != JSON_OBJECT) return fail(c, "%s: an effect is an object", what);
    int n = json_len(c->j, obj), main_key = -1, nmain = 0;
    static const char *const ops[] = { "set_step", "message", "draw", "set_scene", "spawn",
                                       "clear_heli_posts", "flash" };
    static const char *const spawn_args[] = { "x", "y", "xv", "yv", "tag" };
    for (int k = 0; k < n; k++) {
        int v;
        char *key = key_name(c, obj, k, &v);
        bool known = false;
        for (int i = 0; i < 7; i++) if (key && !strcmp(key, ops[i])) { main_key = i; nmain++; known = true; }
        if (key && !strcmp(key, "if")) {
            known = true;
            if (!parse_cond(c, v, &e->when, where, what)) { free(key); return false; }
        }
        if (key && !strcmp(key, "delay")) known = true;
        for (int i = 0; i < 5; i++) if (key && !strcmp(key, spawn_args[i])) known = true;
        if (!known) { fail(c, "%s: unknown effect key \"%s\"", what, key ? key : "?"); free(key); return false; }
        free(key);
    }
    if (nmain != 1) return fail(c, "%s: an effect names exactly one of set_step, message, draw, "
                                "set_scene, spawn, clear_heli_posts, flash", what);
    int v = json_get(c->j, obj, ops[main_key]);
    char w[160];
    snprintf(w, sizeof w, "%s \"%s\"", what, ops[main_key]);
    bool spawnish = false;
    for (int i = 0; i < 5; i++) if (json_get(c->j, obj, spawn_args[i]) >= 0) spawnish = true;
    if (spawnish && main_key != 4) return fail(c, "%s: x/y/xv/yv/tag belong to \"spawn\"", w);
    if (json_get(c->j, obj, "delay") >= 0 && main_key != 1) return fail(c, "%s: \"delay\" belongs to \"message\"", w);

    switch (main_key) {
    case 0:
        e->op = E_SET_STEP;
        return get_long(c, v, &e->a[0], w);
    case 1:
        e->op = E_MESSAGE;
        if (!(e->text = get_str(c, v, w))) return false;
        if (json_get(c->j, obj, "delay") >= 0) {
            if (!get_long(c, json_get(c->j, obj, "delay"), &e->delay, w)) return false;
            if (e->delay < 0 || e->delay > 10000) return fail(c, "%s: \"delay\" is 0-10000 ms", w);
        }
        return true;
    case 2:
        e->op = E_DRAW;
        e->na = 5;
        if (!get_longs(c, v, e->a, 5, w)) return false;
        if (e->a[4] < 0 || e->a[4] > 3) return fail(c, "%s: the ink is 0-3 (strict CGA)", w);
        return true;
    case 3:
        e->op = E_SET_SCENE;
        if (!(e->text = get_str(c, v, w))) return false;
        if (strcmp(e->text, "day") && strcmp(e->text, "night")) return fail(c, "%s: \"day\" or \"night\"", w);
        return true;
    case 4:
        e->op = E_SPAWN;
        if (!(where & IN_SETUP)) return fail(c, "%s: spawns happen in \"setup\"", w);
        return parse_spawn(c, obj, e, w);
    case 5:
        e->op = E_CLEAR_HELI_POSTS;
        if (json_kind(c->j, v) != JSON_ARRAY || json_len(c->j, v) < 1 || json_len(c->j, v) > 5)
            return fail(c, "%s: an array of 1-5 heli numbers", w);
        e->na = json_len(c->j, v);
        for (int i = 0; i < e->na; i++)
            if (!json_long(c->j, json_at(c->j, v, i), &e->a[i]) || e->a[i] < 1 || e->a[i] > 10)
                return fail(c, "%s: heli numbers are 1-10", w);
        return true;
    case 6: {
        bool b;
        e->op = E_FLASH;
        if (!get_bool(c, v, &b, w)) return false;
        return b ? true : fail(c, "%s: write \"flash\": true, or leave it out", w);
    }
    }
    return false;
}

static bool parse_effects(Ctx *c, int arr, EffectList *out, int where, const char *what)
{
    memset(out, 0, sizeof *out);
    if (json_kind(c->j, arr) != JSON_ARRAY) return fail(c, "%s must be an array of effects", what);
    out->n = json_len(c->j, arr);
    out->e = calloc((size_t) (out->n ? out->n : 1), sizeof *out->e);
    for (int i = 0; i < out->n; i++) {
        char w[160];
        snprintf(w, sizeof w, "%s[%d]", what, i);
        if (!parse_effect(c, json_at(c->j, arr, i), &out->e[i], where, w)) return false;
    }
    return true;
}

// --- text -------------------------------------------------------------------
// Result / office text: an array of strings, one per 8-pixel row starting at
// `first_y`, or objects { "y": n, "text": "..." } to place one row exactly.
static bool parse_lines(Ctx *c, int arr, int first_y, TextLine **out, int *n, const char *what)
{
    if (json_kind(c->j, arr) != JSON_ARRAY) return fail(c, "%s must be an array of lines", what);
    *n = json_len(c->j, arr);
    *out = calloc((size_t) (*n ? *n : 1), sizeof **out);
    for (int i = 0; i < *n; i++) {
        int ln = json_at(c->j, arr, i);
        (*out)[i].y = first_y + 8 * i;
        if (json_kind(c->j, ln) == JSON_OBJECT) {
            long y;
            int yv = json_get(c->j, ln, "y"), tv = json_get(c->j, ln, "text");
            if (json_len(c->j, ln) != 2 || yv < 0 || tv < 0 || !json_long(c->j, yv, &y))
                return fail(c, "%s[%d]: a line is a string or { \"y\": n, \"text\": \"...\" }", what, i);
            (*out)[i].y = (int) y;
            ln = tv;
        }
        if (!((*out)[i].text = get_str(c, ln, what))) return false;
    }
    return true;
}

// --- one mission ------------------------------------------------------------
static bool check_keys(Ctx *c, int obj, const char *const *allowed, const char *what)
{
    for (int k = 0; k < json_len(c->j, obj); k++) {
        int v;
        char *key = key_name(c, obj, k, &v);
        bool ok = false;
        for (int i = 0; key && allowed[i]; i++) if (!strcmp(key, allowed[i])) ok = true;
        if (!ok) { fail(c, "%s: unknown key \"%s\"", what, key ? key : "?"); free(key); return false; }
        free(key);
    }
    return true;
}

static bool parse_trigger(Ctx *c, int obj, Trigger *t, const char *w)
{
    static const char *const keys[] = { "on", "when", "then", NULL };
    static const char *const evs[] = { "tick", "screen_drawn", "rearm", "cruise_destroyed" };
    if (json_kind(c->j, obj) != JSON_OBJECT) return fail(c, "%s must be an object", w);
    if (!check_keys(c, obj, keys, w)) return false;
    int on = json_get(c->j, obj, "on");
    t->on = EV_COUNT;
    for (int i = 0; i < EV_COUNT; i++) if (on >= 0 && json_eq(c->j, on, evs[i])) t->on = (MissionEvent) i;
    if (t->on == EV_COUNT)
        return fail(c, "%s: \"on\" is one of tick, screen_drawn, rearm, cruise_destroyed", w);
    int wh = json_get(c->j, obj, "when");
    if (wh >= 0 && !parse_cond(c, wh, &t->when, IN_TRIGGER, w)) return false;
    int th = json_get(c->j, obj, "then");
    if (th < 0) return fail(c, "%s: \"then\" is required", w);
    if (!parse_effects(c, th, &t->then, IN_TRIGGER, w)) return false;
    if (t->on == EV_REARM) {
        t->screen = -999;
        for (int i = 0; i < t->when.n; i++)
            if (t->when.atoms[i].op == C_SCREEN) t->screen = (int) t->when.atoms[i].a[0];
        if (t->screen == -999)
            return fail(c, "%s: a rearm trigger must name its \"screen\" in \"when\" (it replaces "
                        "that pad's \"Are you returning?\" prompt)", w);
    }
    return true;
}

static bool parse_outcome(Ctx *c, int obj, OutcomeRule *r, const char *w)
{
    static const char *const keys[] = { "when", "text", "line", "score", "add_score", "hate",
                                        "pilot_status", "score_is_screen", NULL };
    if (json_kind(c->j, obj) != JSON_OBJECT) return fail(c, "%s must be an object", w);
    if (!check_keys(c, obj, keys, w)) return false;
    int v = json_get(c->j, obj, "when");
    if (v >= 0 && !parse_cond(c, v, &r->when, IN_OUTCOME, w)) return false;
    long line = 0;
    if ((v = json_get(c->j, obj, "line")) >= 0 && !get_long(c, v, &line, w)) return false;
    if ((v = json_get(c->j, obj, "text")) >= 0 &&
        !parse_lines(c, v, MISSION_BRIEFING_Y + 8 * (int) line, &r->lines, &r->nlines, w)) return false;
    if ((v = json_get(c->j, obj, "score")) >= 0) { r->has_score = true; if (!get_long(c, v, &r->score, w)) return false; }
    if ((v = json_get(c->j, obj, "score_is_screen")) >= 0 &&
        !get_bool(c, v, &r->score_is_screen, w)) return false;
    if ((v = json_get(c->j, obj, "add_score")) >= 0) { r->has_add = true; if (!get_long(c, v, &r->add, w)) return false; }
    if ((v = json_get(c->j, obj, "hate")) >= 0) {
        r->has_hate = true;
        if (!get_long(c, v, &r->hate, w)) return false;
        if (r->hate < -3 || r->hate > 2) return fail(c, "%s: \"hate\" is -3..2 (see data/README.md)", w);
    }
    if ((v = json_get(c->j, obj, "pilot_status")) >= 0) {
        if (!(r->pilot_status = get_str(c, v, w))) return false;
        if (strlen(r->pilot_status) > 10) return fail(c, "%s: \"pilot_status\" is at most 10 characters", w);
    }
    return true;
}

static bool load_mission(Ctx *c, Mission *m)
{
    static const char *const keys[] = { "id", "name", "verb", "advisory_difficulty", "offer_slot",
        "briefing", "loadout", "fire_cadence", "helis_strafe_base", "keeps_curreheli", "setup",
        "triggers", "outcomes", "office", NULL };
    const Json *j = c->j;
    if (json_kind(j, 0) != JSON_OBJECT) return fail(c, "expected an object");
    if (!check_keys(c, 0, keys, "mission")) return false;

    long v;
    int n;
    if (!get_long(c, json_get(j, 0, "id"), &v, "\"id\"")) return false;
    if (v < 1 || v > 999) return fail(c, "\"id\" is 1-999");
    m->id = (int) v;
    if (!(m->name = get_str(c, json_get(j, 0, "name"), "\"name\""))) return false;
    if (!(m->verb = get_str(c, json_get(j, 0, "verb"), "\"verb\""))) return false;
    if (!mission_verb_known(m->verb)) return fail(c, "\"verb\" \"%s\" isn't one of the verbs (data/README.md)", m->verb);
    if (!get_long(c, json_get(j, 0, "advisory_difficulty"), &v, "\"advisory_difficulty\"")) return false;
    if (v < 1 || v > 4) return fail(c, "\"advisory_difficulty\" is 1-4 (the SELECT MISSION choices)");
    m->advisory_difficulty = (int) v;
    if (!get_long(c, json_get(j, 0, "offer_slot"), &v, "\"offer_slot\"")) return false;
    if (v < 0 || v > 99) return fail(c, "\"offer_slot\" is 0-99");
    m->offer_slot = (int) v;

    // briefing
    n = json_get(j, 0, "briefing");
    {
        static const char *const bk[] = { "text", "bottom", NULL };
        if (json_kind(j, n) != JSON_OBJECT) return fail(c, "\"briefing\" is required: { \"text\": \"...\" }");
        if (!check_keys(c, n, bk, "\"briefing\"")) return false;
        if (!(m->briefing = get_str(c, json_get(j, n, "text"), "\"briefing\" \"text\""))) return false;
        m->briefing_bottom = MISSION_BRIEFING_BOTTOM;
        int b = json_get(j, n, "bottom");
        if (b >= 0) {
            if (!get_long(c, b, &v, "\"briefing\" \"bottom\"")) return false;
            if (v < 60 || v > 190) return fail(c, "\"briefing\" \"bottom\" is 60-190");
            m->briefing_bottom = (int) v;
        }
    }

    // loadout and fire cadence (what `level` used to decide)
    m->loadout = (Loadout) { MISSION_DEFAULT_AMMO, MISSION_DEFAULT_REARM,
                             MISSION_DEFAULT_EJECT_AMMO, MISSION_DEFAULT_PICKUP_AMMO };
    if ((n = json_get(j, 0, "loadout")) >= 0) {
        static const char *const lk[] = { "ammo", "rearm", "eject_recovery", "pickup", NULL };
        int *dst[] = { &m->loadout.ammo, &m->loadout.rearm, &m->loadout.eject_recovery, &m->loadout.pickup };
        if (json_kind(j, n) != JSON_OBJECT) return fail(c, "\"loadout\" must be an object");
        if (!check_keys(c, n, lk, "\"loadout\"")) return false;
        for (int i = 0; i < 4; i++) {
            int lv = json_get(j, n, lk[i]);
            if (lv < 0) continue;
            if (!get_long(c, lv, &v, "\"loadout\" value")) return false;
            if (v < 0 || v > 999) return fail(c, "\"loadout\" \"%s\" is 0-999", lk[i]);
            *dst[i] = (int) v;
        }
    }
    m->fire_cadence = MISSION_DEFAULT_CADENCE;
    if ((n = json_get(j, 0, "fire_cadence")) >= 0) {
        if (!get_long(c, n, &v, "\"fire_cadence\"")) return false;
        if (v < 0 || v > 3) return fail(c, "\"fire_cadence\" is 0-3");
        m->fire_cadence = (int) v;
    }
    if ((n = json_get(j, 0, "helis_strafe_base")) >= 0 && !get_bool(c, n, &m->helis_strafe_base, "\"helis_strafe_base\"")) return false;
    if ((n = json_get(j, 0, "keeps_curreheli")) >= 0 && !get_bool(c, n, &m->keeps_curreheli, "\"keeps_curreheli\"")) return false;

    if ((n = json_get(j, 0, "setup")) >= 0 && !parse_effects(c, n, &m->setup, IN_SETUP, "\"setup\"")) return false;

    if ((n = json_get(j, 0, "triggers")) >= 0) {
        if (json_kind(j, n) != JSON_ARRAY) return fail(c, "\"triggers\" must be an array");
        m->ntriggers = json_len(j, n);
        m->triggers = calloc((size_t) (m->ntriggers ? m->ntriggers : 1), sizeof *m->triggers);
        for (int i = 0; i < m->ntriggers; i++) {
            char w[64];
            snprintf(w, sizeof w, "\"triggers\"[%d]", i);
            if (!parse_trigger(c, json_at(j, n, i), &m->triggers[i], w)) return false;
        }
    }

    n = json_get(j, 0, "outcomes");
    if (json_kind(j, n) != JSON_ARRAY || json_len(j, n) < 1)
        return fail(c, "\"outcomes\" is required: a non-empty array of rules");
    m->noutcomes = json_len(j, n);
    m->outcomes = calloc((size_t) m->noutcomes, sizeof *m->outcomes);
    for (int i = 0; i < m->noutcomes; i++) {
        char w[64];
        snprintf(w, sizeof w, "\"outcomes\"[%d]", i);
        if (!parse_outcome(c, json_at(j, n, i), &m->outcomes[i], w)) return false;
    }

    if ((n = json_get(j, 0, "office")) >= 0) {
        static const char *const ok[] = { "base_lost", "base_lost_first", NULL };
        if (json_kind(j, n) != JSON_OBJECT) return fail(c, "\"office\" must be an object");
        if (!check_keys(c, n, ok, "\"office\"")) return false;
        int bl = json_get(j, n, "base_lost");
        if (bl >= 0 && !parse_lines(c, bl, 59, &m->blame, &m->nblame, "\"office\" \"base_lost\"")) return false;
        int bf = json_get(j, n, "base_lost_first");
        if (bf >= 0 && !get_bool(c, bf, &m->blame_first, "\"office\" \"base_lost_first\"")) return false;
    }
    return true;
}

// --- the directory ------------------------------------------------------------
static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(char *const *) a, *(char *const *) b);
}

static int cmp_offer(const void *a, const void *b)
{
    const Mission *x = a, *y = b;
    if (x->advisory_difficulty != y->advisory_difficulty) return x->advisory_difficulty - y->advisory_difficulty;
    return x->offer_slot - y->offer_slot;
}

Missions *missions_load(const char *dir, char *err, size_t errlen)
{
    Ctx c = { NULL, dir, err, errlen };
    DIR *dp = opendir(dir);
    if (!dp) { fail(&c, "cannot open the mission directory"); return NULL; }
    char **files = NULL;
    int nfiles = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(dp))) {
        size_t l = strlen(de->d_name);
        if (l < 6 || strcmp(de->d_name + l - 5, ".json") != 0) continue;
        if (nfiles == cap) {
            cap = cap ? cap * 2 : 32;
            char **nf = realloc(files, (size_t) cap * sizeof *files);
            if (!nf) break;
            files = nf;
        }
        files[nfiles++] = strdup(de->d_name);
    }
    closedir(dp);
    qsort(files, (size_t) nfiles, sizeof *files, cmp_str);

    Missions *ms = calloc(1, sizeof *ms);
    bool ok = ms && (ms->m = calloc((size_t) (nfiles ? nfiles : 1), sizeof *ms->m));
    if (!ok) fail(&c, "out of memory");
    if (ok && nfiles == 0) ok = fail(&c, "no missions (*.json) here");
    uint64_t h = harness_fnv_init();

    for (int i = 0; ok && i < nfiles; i++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, files[i]);
        Ctx fc = { NULL, path, err, errlen };
        size_t len = 0;
        char *src = read_file(path, &len);
        if (!src) { ok = fail(&fc, "cannot read"); break; }
        h = harness_fnv(h, files[i], strlen(files[i]) + 1);
        h = harness_fnv(h, src, len);
        char jerr[128];
        Json *j = json_parse(src, len, jerr, sizeof jerr);
        if (!j) ok = fail(&fc, "%s", jerr);
        else {
            fc.j = j;
            ok = load_mission(&fc, &ms->m[ms->n++]);
            json_free(j);
        }
        free(src);
    }
    for (int i = 0; ok && i < ms->n; i++)
        for (int k = 0; ok && k < i; k++) {
            if (ms->m[i].id == ms->m[k].id)
                ok = fail(&c, "two missions have \"id\" %d", ms->m[i].id);
            else if (ms->m[i].advisory_difficulty == ms->m[k].advisory_difficulty &&
                     ms->m[i].offer_slot == ms->m[k].offer_slot)
                ok = fail(&c, "missions %d and %d share difficulty %d, offer slot %d", ms->m[k].id,
                          ms->m[i].id, ms->m[i].advisory_difficulty, ms->m[i].offer_slot);
        }
    for (int i = 0; i < nfiles; i++) free(files[i]);
    free(files);
    if (!ok) { missions_free(ms); return NULL; }
    qsort(ms->m, (size_t) ms->n, sizeof *ms->m, cmp_offer);
    ms->hash = h;
    return ms;
}

// Phase 10: missions that arrive as text rather than files (a generated
// theatre's operations, frozen in a campaign save). Each text is one mission
// document in exactly the file format, read by the same loader with the same
// checks; `label` names it in errors. Sorted like a directory.
Missions *missions_parse(const char *label, const char *const *texts, const size_t *lens, int n,
                         char *err, size_t errlen)
{
    Ctx c = { NULL, label, err, errlen };
    Missions *ms = calloc(1, sizeof *ms);
    bool ok = ms && (ms->m = calloc((size_t) (n > 0 ? n : 1), sizeof *ms->m));
    if (!ok) fail(&c, "out of memory");
    if (ok && n == 0) ok = fail(&c, "no missions");
    uint64_t h = harness_fnv_init();
    for (int i = 0; ok && i < n; i++) {
        char where[96];
        snprintf(where, sizeof where, "%s[%d]", label, i);
        Ctx fc = { NULL, where, err, errlen };
        h = harness_fnv(h, texts[i], lens[i]);
        char jerr[128];
        Json *j = json_parse(texts[i], lens[i], jerr, sizeof jerr);
        if (!j) ok = fail(&fc, "%s", jerr);
        else {
            fc.j = j;
            ok = load_mission(&fc, &ms->m[ms->n++]);
            json_free(j);
        }
    }
    for (int i = 0; ok && i < ms->n; i++)
        for (int k = 0; ok && k < i; k++) {
            if (ms->m[i].id == ms->m[k].id)
                ok = fail(&c, "two missions have \"id\" %d", ms->m[i].id);
            else if (ms->m[i].advisory_difficulty == ms->m[k].advisory_difficulty &&
                     ms->m[i].offer_slot == ms->m[k].offer_slot)
                ok = fail(&c, "missions %d and %d share difficulty %d, offer slot %d", ms->m[k].id,
                          ms->m[i].id, ms->m[i].advisory_difficulty, ms->m[i].offer_slot);
        }
    if (!ok) { missions_free(ms); return NULL; }
    qsort(ms->m, (size_t) ms->n, sizeof *ms->m, cmp_offer);
    ms->hash = h;
    return ms;
}

// Freeing. Every array is calloc'd before it is filled, so a mission that
// failed halfway is zero past the failure and frees like a whole one.
static void cond_list_free(CondList *l)
{
    for (int i = 0; l->atoms && i < l->n; i++) {
        Cond *a = &l->atoms[i];
        for (int k = 0; a->strs && k < a->nstrs; k++) free(a->strs[k]);
        free(a->strs);
        free(a->list);
        for (int k = 0; a->sub && k < a->nsub; k++) cond_list_free(&a->sub[k]);
        free(a->sub);
    }
    free(l->atoms);
}

static void effect_list_free(EffectList *l)
{
    for (int i = 0; l->e && i < l->n; i++) {
        cond_list_free(&l->e[i].when);
        free(l->e[i].text);
    }
    free(l->e);
}

static void lines_free(TextLine *t, int n)
{
    for (int i = 0; t && i < n; i++) free(t[i].text);
    free(t);
}

static void mission_free(Mission *m)
{
    free(m->name);
    free(m->verb);
    free(m->briefing);
    effect_list_free(&m->setup);
    for (int i = 0; m->triggers && i < m->ntriggers; i++) {
        cond_list_free(&m->triggers[i].when);
        effect_list_free(&m->triggers[i].then);
    }
    free(m->triggers);
    for (int i = 0; m->outcomes && i < m->noutcomes; i++) {
        cond_list_free(&m->outcomes[i].when);
        lines_free(m->outcomes[i].lines, m->outcomes[i].nlines);
        free(m->outcomes[i].pilot_status);
    }
    free(m->outcomes);
    lines_free(m->blame, m->nblame);
}

void missions_free(Missions *ms)
{
    if (!ms) return;
    for (int i = 0; ms->m && i < ms->n; i++) mission_free(&ms->m[i]);
    free(ms->m);
    free(ms);
}

const Mission *mission_by_id(const Missions *ms, int id)
{
    for (int i = 0; ms && i < ms->n; i++) if (ms->m[i].id == id) return &ms->m[i];
    return NULL;
}

int mission_bucket_size(const Missions *ms, int difficulty)
{
    int n = 0;
    for (int i = 0; ms && i < ms->n; i++) if (ms->m[i].advisory_difficulty == difficulty) n++;
    return n;
}

const Mission *mission_in_bucket(const Missions *ms, int difficulty, int k)
{
    for (int i = 0; ms && i < ms->n; i++)
        if (ms->m[i].advisory_difficulty == difficulty && k-- == 0) return &ms->m[i];
    return NULL;
}

bool mission_verb_known(const char *verb)
{
    static const char *const verbs[] = { "destroy", "intercept", "retrieve", "rescue", "push",
        "escort", "defend", "recon", "supply", "search_and_destroy", "asset_pickup",
        "base_recapture", NULL };
    for (int i = 0; verbs[i]; i++) if (!strcmp(verb, verbs[i])) return true;
    return false;
}
