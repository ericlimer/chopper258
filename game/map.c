//
// Map loader and terrain interpreter (Phase 2, issue #4). See game/map.h.
//

#include "map.h"
#include "base/json.h"
#include "base/turbo.h"
#include "base/font.h"
#include "base/harness.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The terrain op vocabulary: every primitive the original DrawGroundN()
// functions used, nothing more. A new op is a C change and needs review.
typedef enum {
    OP_SETCOLOR, OP_MOVETO, OP_LINETO, OP_LINE, OP_FLOODFILL,
    OP_SETFILLSTYLE, OP_SETLINESTYLE, OP_SETTEXTSTYLE, OP_OUTTEXTXY,
} TerrainOpKind;

typedef struct {
    const char   *name;
    TerrainOpKind kind;
    int           nints;     // integer arguments
    bool          text;      // followed by one string argument
} TerrainOpSpec;

static const TerrainOpSpec op_specs[] = {
    { "setcolor",     OP_SETCOLOR,     1, false },  // color
    { "moveto",       OP_MOVETO,       2, false },  // x, y
    { "lineto",       OP_LINETO,       2, false },  // x, y
    { "line",         OP_LINE,         4, false },  // x1, y1, x2, y2
    { "floodfill",    OP_FLOODFILL,    3, false },  // x, y, bordercolor
    { "setfillstyle", OP_SETFILLSTYLE, 2, false },  // pattern, color
    { "setlinestyle", OP_SETLINESTYLE, 3, false },  // style, pattern, thickness (a no-op, kept for fidelity)
    { "settextstyle", OP_SETTEXTSTYLE, 3, false },  // font, direction, charsize
    { "outtextxy",    OP_OUTTEXTXY,    2, true  },  // x, y, "text"
};

typedef struct {
    TerrainOpKind kind;
    int16_t       a[4];
    char         *text;
} TerrainOp;

typedef struct {
    int        y, to;            // leave the edge at or below y (y >= this) and you reach `to`
    bool       on;
} MapBranch;

typedef struct {
    int        id, west, east;
    int        owner;            // which merged map file (Phase 9)
    MapBranch  east_below, west_below;
    MapWarp   *warps;
    int        nwarps;
    MapWeather weather;
    TerrainOp *ops;
    int        nops;
    MapPolygon *water;       // splash zones (Phase 3)
    int         nwater;
    MapPad     *pads;        // landing pads / rearm zones (Phase 3)
    int         npads;
    MapEntity  *ents;        // entity placements (Phase 4)
    int         nents;
} MapScreen;

#define MAP_MAX_FILES 16

struct Map {
    MapScreen *screens;
    int        nscreens;
    int        nents;        // placements across every screen
    uint64_t   file_hash;    // the first map file's bytes (what recordings check)
    char      *names[MAP_MAX_FILES];   // each merged file's "name"
    int        nnames;
};

// ------------------------------------------------------------- errors ----
typedef struct {
    const char *path;
    char       *buf;
    size_t      len;
} Err;

static bool fail(Err *e, const char *fmt, ...)
{
    int n = snprintf(e->buf, e->len, "%s: ", e->path);
    if (n < 0 || (size_t) n >= e->len) return false;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->buf + n, e->len - (size_t) n, fmt, ap);
    va_end(ap);
    return false;
}

// ------------------------------------------------------------ loading ----
static bool in_range(long v, long lo, long hi) { return v >= lo && v <= hi; }

// Reject values the engine can't draw, so a bad map fails at load, not mid-game.
static bool check_op(Err *e, int sid, int k, const TerrainOpSpec *sp, const long *a)
{
    const char *bad = NULL;
    switch (sp->kind) {
    case OP_SETCOLOR:     if (!in_range(a[0], 0, 3)) bad = "color must be 0-3 (strict CGA)"; break;
    case OP_FLOODFILL:    if (!in_range(a[2], 0, 3)) bad = "border color must be 0-3"; break;
    case OP_SETFILLSTYLE:
        if (!in_range(a[0], 0, 3)) bad = "fill pattern must be 0-3";
        else if (!in_range(a[1], 0, 3)) bad = "fill color must be 0-3";
        break;
    case OP_SETTEXTSTYLE: if (!font_has_size((int) a[2])) bad = "no font of that charsize"; break;
    default: break;
    }
    if (bad) return fail(e, "screen %d op %d (%s): %s", sid, k, sp->name, bad);
    return true;
}

static bool load_op(Err *e, const Json *j, int node, int sid, int k, TerrainOp *op)
{
    if (json_kind(j, node) != JSON_ARRAY || json_len(j, node) < 1)
        return fail(e, "screen %d op %d: expected [\"name\", args...]", sid, k);

    int name = json_at(j, node, 0);
    const TerrainOpSpec *sp = NULL;
    for (size_t i = 0; i < sizeof op_specs / sizeof op_specs[0]; i++)
        if (json_eq(j, name, op_specs[i].name)) sp = &op_specs[i];
    if (!sp) return fail(e, "screen %d op %d: unknown op", sid, k);

    int want = 1 + sp->nints + (sp->text ? 1 : 0);
    if (json_len(j, node) != want)
        return fail(e, "screen %d op %d (%s): expected %d argument(s), got %d",
                    sid, k, sp->name, want - 1, json_len(j, node) - 1);

    long a[4] = { 0 };
    for (int i = 0; i < sp->nints; i++)
        if (!json_long(j, json_at(j, node, 1 + i), &a[i]) || !in_range(a[i], INT16_MIN, INT16_MAX))
            return fail(e, "screen %d op %d (%s): argument %d must be a 16-bit integer",
                        sid, k, sp->name, i + 1);
    if (!check_op(e, sid, k, sp, a)) return false;

    op->kind = sp->kind;
    for (int i = 0; i < 4; i++) op->a[i] = (int16_t) a[i];
    op->text = NULL;
    if (sp->text) {
        op->text = json_strdup(j, json_at(j, node, 1 + sp->nints));
        if (!op->text)
            return fail(e, "screen %d op %d (%s): last argument must be a plain ASCII string",
                        sid, k, sp->name);
    }
    return true;
}

static bool get_int(Err *e, const Json *j, int obj, const char *key, int where, long *out)
{
    int v = json_get(j, obj, key);
    if (v < 0) return fail(e, "screen #%d: missing \"%s\"", where, key);
    if (!json_long(j, v, out) || !in_range(*out, INT16_MIN, INT16_MAX))
        return fail(e, "screen #%d: \"%s\" must be a 16-bit integer", where, key);
    return true;
}

// "water": [ [[x,y], [x,y], [x,y], ...], ... ] -- polygons of at least 3 points.
static bool load_water(Err *e, const Json *j, int node, int sid, MapScreen *s)
{
    if (node < 0) return true;                    // optional
    if (json_kind(j, node) != JSON_ARRAY)
        return fail(e, "screen %d: \"water\" must be an array of polygons", sid);
    s->nwater = json_len(j, node);
    s->water = calloc((size_t) (s->nwater ? s->nwater : 1), sizeof *s->water);
    if (!s->water) return fail(e, "out of memory");
    for (int w = 0; w < s->nwater; w++) {
        int poly = json_at(j, node, w);
        int n = json_kind(j, poly) == JSON_ARRAY ? json_len(j, poly) : 0;
        if (n < 3)
            return fail(e, "screen %d water %d: expected a polygon of at least 3 [x, y] points", sid, w);
        MapPolygon *p = &s->water[w];
        p->pts = calloc((size_t) n, sizeof *p->pts);
        if (!p->pts) return fail(e, "out of memory");
        p->n = n;
        for (int k = 0; k < n; k++) {
            int pt = json_at(j, poly, k);
            long xy[2];
            if (json_kind(j, pt) != JSON_ARRAY || json_len(j, pt) != 2 ||
                !json_long(j, json_at(j, pt, 0), &xy[0]) || !in_range(xy[0], INT16_MIN, INT16_MAX) ||
                !json_long(j, json_at(j, pt, 1), &xy[1]) || !in_range(xy[1], INT16_MIN, INT16_MAX))
                return fail(e, "screen %d water %d point %d: expected [x, y] 16-bit integers", sid, w, k);
            p->pts[k].x = (int16_t) xy[0];
            p->pts[k].y = (int16_t) xy[1];
        }
    }
    return true;
}

// "pads": [ {"left": l, "right": r, "top": t, "bottom": b}, ... ] -- open bounds;
// "top" / "bottom" are optional (unbounded when absent).
static bool load_pads(Err *e, const Json *j, int node, int sid, MapScreen *s)
{
    if (node < 0) return true;                    // optional
    if (json_kind(j, node) != JSON_ARRAY)
        return fail(e, "screen %d: \"pads\" must be an array", sid);
    s->npads = json_len(j, node);
    s->pads = calloc((size_t) (s->npads ? s->npads : 1), sizeof *s->pads);
    if (!s->pads) return fail(e, "out of memory");
    for (int k = 0; k < s->npads; k++) {
        int pad = json_at(j, node, k);
        if (json_kind(j, pad) != JSON_OBJECT)
            return fail(e, "screen %d pad %d: expected an object", sid, k);
        static const char *const keys[4] = { "left", "right", "top", "bottom" };
        long v[4] = { 0, 0, INT16_MIN, INT16_MAX };
        bool has[4] = { false, false, false, false };
        for (int i = 0; i < 4; i++) {
            int n = json_get(j, pad, keys[i]);
            if (n < 0) continue;
            if (!json_long(j, n, &v[i]) || !in_range(v[i], INT16_MIN, INT16_MAX))
                return fail(e, "screen %d pad %d: \"%s\" must be a 16-bit integer", sid, k, keys[i]);
            has[i] = true;
        }
        if (!has[0] || !has[1] || v[0] >= v[1])
            return fail(e, "screen %d pad %d: needs \"left\" < \"right\"", sid, k);
        if (v[2] >= v[3])
            return fail(e, "screen %d pad %d: needs \"top\" < \"bottom\"", sid, k);
        MapPad *p = &s->pads[k];
        p->left = (int16_t) v[0]; p->right = (int16_t) v[1];
        p->top = (int16_t) v[2];  p->bottom = (int16_t) v[3];
        p->has_top = has[2];      p->has_bottom = has[3];
        int t = json_get(j, pad, "takeoff");   // Phase 9: optional
        if (t >= 0) {
            long xy[2];
            if (json_kind(j, t) != JSON_ARRAY || json_len(j, t) != 2 ||
                !json_long(j, json_at(j, t, 0), &xy[0]) || !in_range(xy[0], 0, 305) ||
                !json_long(j, json_at(j, t, 1), &xy[1]) || !in_range(xy[1], 15, 190))
                return fail(e, "screen %d pad %d: \"takeoff\" must be [x 0-305, y 15-190]", sid, k);
            p->has_takeoff = true;
            p->takeoff_x = (int16_t) xy[0];
            p->takeoff_y = (int16_t) xy[1];
        }
    }
    return true;
}

// "entities": [ {"kind": "flak", "x": 205, "y": 151}, ... ] -- "y" optional.
// Kind names are checked against data/entities/ by the game at startup.
static bool load_entities(Err *e, const Json *j, int node, int sid, MapScreen *s, int *next)
{
    if (node < 0) return true;                    // optional
    if (json_kind(j, node) != JSON_ARRAY)
        return fail(e, "screen %d: \"entities\" must be an array", sid);
    s->nents = json_len(j, node);
    s->ents = calloc((size_t) (s->nents ? s->nents : 1), sizeof *s->ents);
    if (!s->ents) return fail(e, "out of memory");
    for (int k = 0; k < s->nents; k++) {
        int ent = json_at(j, node, k);
        MapEntity *p = &s->ents[k];
        if (json_kind(j, ent) != JSON_OBJECT || !(p->kind = json_strdup(j, json_get(j, ent, "kind"))))
            return fail(e, "screen %d entity %d: expected {\"kind\": \"name\", \"x\": x}", sid, k);
        long v;
        if (!json_long(j, json_get(j, ent, "x"), &v) || !in_range(v, 0, 319))
            return fail(e, "screen %d entity %d: \"x\" must be 0-319", sid, k);
        p->x = (int16_t) v;
        int y = json_get(j, ent, "y");
        if (y >= 0) {
            if (!json_long(j, y, &v) || !in_range(v, 16, 199))
                return fail(e, "screen %d entity %d: \"y\" must be 16-199 (below the flight ceiling)", sid, k);
            p->y = (int16_t) v;
            p->has_y = true;
        }
        int t = json_get(j, ent, "tag");   // Phase 9: optional
        if (t >= 0) {
            p->tag = json_strdup(j, t);
            if (!p->tag || !p->tag[0] || strlen(p->tag) > 23)
                return fail(e, "screen %d entity %d: \"tag\" must be a name of 1 to 23 letters", sid, k);
        }
        p->index = (*next)++;
    }
    return true;
}

// "east_below": {"y": 120, "to": 60} -- leave the edge with the pilot at or
// below y (y grows downward) and you come out on `to` instead (Phase 9).
static bool load_branch(Err *e, const Json *j, int node, int sid, const char *key, MapBranch *b)
{
    if (node < 0) return true;                    // optional
    long y, to;
    if (json_kind(j, node) != JSON_OBJECT || json_len(j, node) != 2 ||
        !json_long(j, json_get(j, node, "y"), &y) || !json_long(j, json_get(j, node, "to"), &to))
        return fail(e, "screen %d: \"%s\" must be {\"y\": row, \"to\": screen}", sid, key);
    if (!in_range(y, 16, 199)) return fail(e, "screen %d: %s.y must be 16-199", sid, key);
    if (!in_range(to, -100, 100) || to == sid) return fail(e, "screen %d: %s.to must be another screen", sid, key);
    b->on = true;
    b->y = (int) y;
    b->to = (int) to;
    return true;
}

// "warps": [ {"left","right","top","bottom", "to", "x", "y"}, ... ] (Phase 9)
static bool load_warps(Err *e, const Json *j, int node, int sid, MapScreen *s)
{
    if (node < 0) return true;                    // optional
    if (json_kind(j, node) != JSON_ARRAY || json_len(j, node) > 8)
        return fail(e, "screen %d: \"warps\" must be a list of at most 8", sid);
    s->nwarps = json_len(j, node);
    s->warps = calloc((size_t) (s->nwarps ? s->nwarps : 1), sizeof *s->warps);
    if (!s->warps) return fail(e, "out of memory");
    static const char *const keys[7] = { "left", "right", "top", "bottom", "to", "x", "y" };
    static const long lo[7] = { -1, 1, -1, 16, -100, 0, 15 }, hi[7] = { 319, 321, 199, 201, 100, 305, 190 };
    for (int k = 0; k < s->nwarps; k++) {
        int w = json_at(j, node, k);
        if (json_kind(j, w) != JSON_OBJECT || json_len(j, w) != 7)
            return fail(e, "screen %d warp %d: expected {left, right, top, bottom, to, x, y}", sid, k);
        long v[7];
        for (int i = 0; i < 7; i++)
            if (!json_long(j, json_get(j, w, keys[i]), &v[i]) || !in_range(v[i], lo[i], hi[i]))
                return fail(e, "screen %d warp %d: \"%s\" must be %ld-%ld", sid, k, keys[i], lo[i], hi[i]);
        if (v[0] >= v[1] || v[2] >= v[3])
            return fail(e, "screen %d warp %d: needs left < right and top < bottom", sid, k);
        if (v[4] == sid) return fail(e, "screen %d warp %d: \"to\" must be another screen", sid, k);
        s->warps[k] = (MapWarp) { (int16_t) v[0], (int16_t) v[1], (int16_t) v[2], (int16_t) v[3],
                                  (int) v[4], (int16_t) v[5], (int16_t) v[6] };
    }
    return true;
}

// "weather": {"wind": n, "fog": bool, "dark": bool} -- each optional (Phase 9)
static bool load_weather(Err *e, const Json *j, int node, int sid, MapScreen *s)
{
    if (node < 0) return true;                    // optional
    if (json_kind(j, node) != JSON_OBJECT)
        return fail(e, "screen %d: \"weather\" must be an object", sid);
    for (int k = 0; k < json_len(j, node); k++) {
        int kn = json_key_at(j, node, k), v = kn + 1;
        long n;
        if (json_eq(j, kn, "wind")) {
            if (!json_long(j, v, &n) || !in_range(n, -100, 100))
                return fail(e, "screen %d: weather.wind must be -100 to 100 (hundredths of a pixel a tick)", sid);
            s->weather.wind = (int16_t) n;
        } else if (json_eq(j, kn, "fog")) {
            if (!json_bool(j, v, &s->weather.fog)) return fail(e, "screen %d: weather.fog must be true or false", sid);
        } else if (json_eq(j, kn, "dark")) {
            if (!json_bool(j, v, &s->weather.dark)) return fail(e, "screen %d: weather.dark must be true or false", sid);
        } else
            return fail(e, "screen %d: weather: unknown key (wind, fog, dark)", sid);
    }
    return true;
}

static bool load_screen(Err *e, const Json *j, int node, int where, MapScreen *s, int *nents)
{
    if (json_kind(j, node) != JSON_OBJECT)
        return fail(e, "screen #%d: expected an object", where);

    long id, west, east;
    if (!get_int(e, j, node, "id", where, &id) ||
        !get_int(e, j, node, "west", where, &west) ||
        !get_int(e, j, node, "east", where, &east))
        return false;

    // Phase 9: links are free; map_check_links() checks where they land once
    // every map is loaded.
    if (west == id || east == id)
        return fail(e, "screen %ld: a screen can't be its own neighbour", id);

    int ops = json_get(j, node, "ops");
    if (json_kind(j, ops) != JSON_ARRAY)
        return fail(e, "screen %ld: missing \"ops\" array", id);

    s->id = (int) id; s->west = (int) west; s->east = (int) east;
    s->nops = json_len(j, ops);
    s->ops = calloc((size_t) (s->nops ? s->nops : 1), sizeof *s->ops);
    if (!s->ops) return fail(e, "out of memory");
    for (int k = 0; k < s->nops; k++)
        if (!load_op(e, j, json_at(j, ops, k), s->id, k, &s->ops[k])) return false;
    return load_water(e, j, json_get(j, node, "water"), s->id, s) &&
           load_pads(e, j, json_get(j, node, "pads"), s->id, s) &&
           load_entities(e, j, json_get(j, node, "entities"), s->id, s, nents) &&
           load_branch(e, j, json_get(j, node, "east_below"), s->id, "east_below", &s->east_below) &&
           load_branch(e, j, json_get(j, node, "west_below"), s->id, "west_below", &s->west_below) &&
           load_warps(e, j, json_get(j, node, "warps"), s->id, s) &&
           load_weather(e, j, json_get(j, node, "weather"), s->id, s);
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = NULL;
    size_t cap = 0, n = 0, r;
    do {
        if (n == cap) {
            cap = cap ? cap * 2 : 16384;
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

Map *map_load(const char *path, char *errbuf, size_t errlen)
{
    Err e = { path, errbuf, errlen };
    size_t len = 0;
    char *src = read_file(path, &len);
    if (!src) { fail(&e, "cannot read map file"); return NULL; }
    Map *m = map_load_text(path, src, len, errbuf, errlen);
    free(src);
    return m;
}

Map *map_load_text(const char *path, const char *src, size_t len, char *errbuf, size_t errlen)
{
    Err e = { path, errbuf, errlen };
    char jerr[128];
    Json *j = json_parse(src, len, jerr, sizeof jerr);
    if (!j) { fail(&e, "%s", jerr); return NULL; }

    Map *m = calloc(1, sizeof *m);
    bool ok = m != NULL;
    if (!ok) fail(&e, "out of memory");

    int screens = ok ? json_get(j, 0, "screens") : -1;
    if (ok && (json_kind(j, 0) != JSON_OBJECT || json_kind(j, screens) != JSON_ARRAY))
        ok = fail(&e, "expected an object with a \"screens\" array");

    if (ok) {
        m->nscreens = json_len(j, screens);
        m->screens = calloc((size_t) (m->nscreens ? m->nscreens : 1), sizeof *m->screens);
        if (!m->screens) ok = fail(&e, "out of memory");
    }
    for (int i = 0; ok && i < m->nscreens; i++) {
        ok = load_screen(&e, j, json_at(j, screens, i), i, &m->screens[i], &m->nents);
        for (int k = 0; ok && k < i; k++)
            if (m->screens[k].id == m->screens[i].id)
                ok = fail(&e, "screen id %d appears twice", m->screens[i].id);
    }
    for (int i = 0; ok && i < m->nscreens; i++)   // Phase 9: a tag names one placement
        for (int a = 0; ok && a < m->screens[i].nents; a++) {
            const char *tg = m->screens[i].ents[a].tag;
            for (int k = 0; ok && tg && k <= i; k++)
                for (int b = 0; ok && b < (k == i ? a : m->screens[k].nents); b++)
                    if (m->screens[k].ents[b].tag && strcmp(m->screens[k].ents[b].tag, tg) == 0)
                        ok = fail(&e, "entity tag \"%s\" is used twice (screens %d and %d)", tg,
                                  m->screens[k].id, m->screens[i].id);
        }

    if (ok) {   // Phase 9: a world merges several maps, so each says which it is
        int nm = json_get(j, 0, "name");
        m->names[0] = nm >= 0 ? json_strdup(j, nm) : NULL;
        if (!m->names[0] || !m->names[0][0] || strlen(m->names[0]) > 32)
            ok = fail(&e, "expected a \"name\" of 1 to 32 letters");
        m->nnames = 1;
    }
    if (ok) m->file_hash = harness_fnv(harness_fnv_init(), src, len);
    json_free(j);
    if (!ok) { map_free(m); return NULL; }
    return m;
}

void map_free(Map *m)
{
    if (!m) return;
    for (int i = 0; i < m->nscreens; i++) {
        for (int k = 0; k < m->screens[i].nops; k++) free(m->screens[i].ops[k].text);
        free(m->screens[i].ops);
        for (int w = 0; w < m->screens[i].nwater; w++) free(m->screens[i].water[w].pts);
        free(m->screens[i].water);
        free(m->screens[i].pads);
        for (int k = 0; k < m->screens[i].nents; k++) {
            free(m->screens[i].ents[k].kind);
            free(m->screens[i].ents[k].tag);
        }
        free(m->screens[i].ents);
        free(m->screens[i].warps);
    }
    for (int k = 0; k < m->nnames; k++) free(m->names[k]);
    free(m->screens);
    free(m);
}

// ------------------------------------------------------------- worlds ----
static const MapScreen *find(const Map *m, int id);

static const MapEntity *find_tag(const Map *m, const char *tag, int *screen)
{
    for (int i = 0; m && tag && i < m->nscreens; i++)
        for (int k = 0; k < m->screens[i].nents; k++)
            if (m->screens[i].ents[k].tag && strcmp(m->screens[i].ents[k].tag, tag) == 0) {
                if (screen) *screen = m->screens[i].id;
                return &m->screens[i].ents[k];
            }
    return NULL;
}

bool map_merge(Map *world, Map *more, char *errbuf, size_t errlen)
{
    Err e = { more && more->names[0] ? more->names[0] : "map", errbuf, errlen };
    if (world->nnames + more->nnames > MAP_MAX_FILES) return fail(&e, "a world holds at most %d maps", MAP_MAX_FILES);
    for (int k = 0; k < world->nnames; k++)
        if (strcmp(world->names[k], more->names[0]) == 0) return fail(&e, "a map called \"%s\" is already loaded", more->names[0]);
    for (int i = 0; i < more->nscreens; i++) {
        if (find(world, more->screens[i].id))
            return fail(&e, "screen id %d is already a screen of another map (ids are unique across maps)",
                        more->screens[i].id);
        for (int k = 0; k < more->screens[i].nents; k++)
            if (find_tag(world, more->screens[i].ents[k].tag, NULL))
                return fail(&e, "entity tag \"%s\" is already used by another map", more->screens[i].ents[k].tag);
    }
    MapScreen *all = realloc(world->screens, (size_t) (world->nscreens + more->nscreens) * sizeof *all);
    if (!all) return fail(&e, "out of memory");
    world->screens = all;
    int owner = world->nnames;
    for (int k = 0; k < more->nnames; k++) world->names[world->nnames++] = more->names[k];
    for (int i = 0; i < more->nscreens; i++) {
        MapScreen s = more->screens[i];
        s.owner += owner;
        for (int k = 0; k < s.nents; k++) s.ents[k].index += world->nents;
        world->screens[world->nscreens++] = s;
    }
    world->nents += more->nents;
    free(more->screens);
    free(more);
    return true;
}

bool map_unmerge_last(Map *world, const char *name)
{
    if (!world || world->nnames < 2 || strcmp(world->names[world->nnames - 1], name) != 0) return false;
    int owner = world->nnames - 1, kept = 0, gone = 0;
    for (int i = 0; i < world->nscreens; i++) {
        MapScreen *s = &world->screens[i];
        if (s->owner != owner) { world->screens[kept++] = *s; continue; }
        gone += s->nents;
        for (int k = 0; k < s->nops; k++) free(s->ops[k].text);
        free(s->ops);
        for (int w = 0; w < s->nwater; w++) free(s->water[w].pts);
        free(s->water);
        free(s->pads);
        for (int k = 0; k < s->nents; k++) { free(s->ents[k].kind); free(s->ents[k].tag); }
        free(s->ents);
        free(s->warps);
    }
    world->nscreens = kept;
    world->nents -= gone;   // ( merged last, so its placements had the highest indexes )
    free(world->names[owner]);
    world->names[owner] = NULL;
    world->nnames--;
    return true;
}

bool map_check_links(const Map *m, char *errbuf, size_t errlen)
{
    for (int i = 0; i < m->nscreens; i++) {
        const MapScreen *s = &m->screens[i];
        Err e = { m->names[s->owner], errbuf, errlen };
        struct { const char *what; int to; bool open_ok; bool on; } l[4] = {
            { "west", s->west, s->west == s->id - 1, true },
            { "east", s->east, s->east == s->id + 1, true },
            { "west_below.to", s->west_below.to, false, s->west_below.on },
            { "east_below.to", s->east_below.to, false, s->east_below.on },
        };
        for (int k = 0; k < 4; k++) {
            if (!l[k].on) continue;
            const MapScreen *t = find(m, l[k].to);
            if (t && t->owner == s->owner) continue;
            if (!t && l[k].open_ok) continue;
            return fail(&e, "screen %d: %s %d %s", s->id, l[k].what, l[k].to,
                        t ? "is a screen of another map" : "isn't a screen of this map");
        }
        for (int w = 0; w < s->nwarps; w++) {
            const MapScreen *t = find(m, s->warps[w].to);
            if (!t || t->owner != s->owner)
                return fail(&e, "screen %d warp %d: screen %d isn't a screen of this map", s->id, w, s->warps[w].to);
        }
    }
    return true;
}

int map_count(const Map *m) { return m ? m->nnames : 0; }
const char *map_name_at(const Map *m, int k) { return m && k >= 0 && k < m->nnames ? m->names[k] : NULL; }
int map_owner(const Map *m, int id) { const MapScreen *s = find(m, id); return s ? s->owner : -1; }
const char *map_name_of(const Map *m, int id) { const MapScreen *s = find(m, id); return s ? m->names[s->owner] : NULL; }

uint64_t map_file_hash(const Map *m) { return m ? m->file_hash : 0; }

// ------------------------------------------------------------ queries ----
static const MapScreen *find(const Map *m, int id)
{
    if (!m) return NULL;
    for (int i = 0; i < m->nscreens; i++)
        if (m->screens[i].id == id) return &m->screens[i];
    return NULL;
}

int map_east(const Map *m, int id) { const MapScreen *s = find(m, id); return s ? s->east : id + 1; }
int map_west(const Map *m, int id) { const MapScreen *s = find(m, id); return s ? s->west : id - 1; }

// ( From an open end the strip runs on over empty screens, as it always did,
//   but never into the screens of a map the flight didn't set off on. )
static int step_to(const Map *m, int id, int next, int home)
{
    if (find(m, id)) return next;
    const MapScreen *t = find(m, next);
    return t && t->owner != home ? id : next;
}

int map_east_at(const Map *m, int id, int y, int home)
{
    const MapScreen *s = find(m, id);
    if (s && s->east_below.on && y >= s->east_below.y) return s->east_below.to;
    return step_to(m, id, map_east(m, id), home);
}

int map_west_at(const Map *m, int id, int y, int home)
{
    const MapScreen *s = find(m, id);
    if (s && s->west_below.on && y >= s->west_below.y) return s->west_below.to;
    return step_to(m, id, map_west(m, id), home);
}

const MapWarp *map_warp_at(const Map *m, int id, double x, double y)
{
    const MapScreen *s = find(m, id);
    for (int k = 0; s && k < s->nwarps; k++) {
        const MapWarp *w = &s->warps[k];
        if (x > w->left && x < w->right && y > w->top && y < w->bottom) return w;
    }
    return NULL;
}

MapWeather map_weather(const Map *m, int id)
{
    const MapScreen *s = find(m, id);
    MapWeather none = { 0, false, false };
    return s ? s->weather : none;
}

const MapEntity *map_entity_by_tag(const Map *m, const char *tag, int *screen) { return find_tag(m, tag, screen); }

bool map_takeoff(const Map *m, int id, int16_t *x, int16_t *y)
{
    const MapScreen *s = find(m, id);
    for (int k = 0; s && k < s->npads; k++)
        if (s->pads[k].has_takeoff) {
            *x = s->pads[k].takeoff_x;
            *y = s->pads[k].takeoff_y;
            return true;
        }
    return false;
}

int map_screen_count(const Map *m) { return m ? m->nscreens : 0; }
int map_screen_id(const Map *m, int i) { return m->screens[i].id; }

const MapPolygon *map_water(const Map *m, int id, int *n)
{
    const MapScreen *s = find(m, id);
    *n = s ? s->nwater : 0;
    return s ? s->water : NULL;
}

const MapPad *map_pads(const Map *m, int id, int *n)
{
    const MapScreen *s = find(m, id);
    *n = s ? s->npads : 0;
    return s ? s->pads : NULL;
}

const MapEntity *map_entities(const Map *m, int id, int *n)
{
    const MapScreen *s = find(m, id);
    *n = s ? s->nents : 0;
    return s ? s->ents : NULL;
}

int map_entity_total(const Map *m) { return m ? m->nents : 0; }

// -------------------------------------------------------- interpreter ----
void map_draw_terrain(const Map *m, int id)
{
    const MapScreen *s = find(m, id);
    if (!s) return;
    for (int k = 0; k < s->nops; k++) {
        const TerrainOp *op = &s->ops[k];
        const int16_t *a = op->a;
        switch (op->kind) {
        case OP_SETCOLOR:     setcolor(a[0]); break;
        case OP_MOVETO:       moveto(a[0], a[1]); break;
        case OP_LINETO:       lineto(a[0], a[1]); break;
        case OP_LINE:         line(a[0], a[1], a[2], a[3]); break;
        case OP_FLOODFILL:    floodfill(a[0], a[1], a[2]); break;
        case OP_SETFILLSTYLE: setfillstyle(a[0], a[1]); break;
        case OP_SETLINESTYLE: setlinestyle(a[0], a[1], a[2]); break;
        case OP_SETTEXTSTYLE: settextstyle(a[0], a[1], a[2]); break;
        case OP_OUTTEXTXY:    outtextxy(a[0], a[1], op->text); break;
        }
    }
}
