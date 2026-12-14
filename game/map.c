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
    int        id, west, east;
    TerrainOp *ops;
    int        nops;
    MapPolygon *water;       // splash zones (Phase 3)
    int         nwater;
    MapPad     *pads;        // landing pads / rearm zones (Phase 3)
    int         npads;
    MapEntity  *ents;        // entity placements (Phase 4)
    int         nents;
} MapScreen;

struct Map {
    MapScreen *screens;
    int        nscreens;
    int        nents;        // placements across every screen
    uint64_t   file_hash;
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
        p->index = (*next)++;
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

    // Screen ids are still world positions (map.h), so links can't reorder yet.
    if (west != id - 1 || east != id + 1)
        return fail(e, "screen %ld: west/east must be %ld/%ld until screens have a "
                       "world position (Phase 9)", id, id - 1, id + 1);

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
           load_entities(e, j, json_get(j, node, "entities"), s->id, s, nents);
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

    char jerr[128];
    Json *j = json_parse(src, len, jerr, sizeof jerr);
    if (!j) { fail(&e, "%s", jerr); free(src); return NULL; }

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

    if (ok) m->file_hash = harness_fnv(harness_fnv_init(), src, len);
    json_free(j);
    free(src);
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
        for (int k = 0; k < m->screens[i].nents; k++) free(m->screens[i].ents[k].kind);
        free(m->screens[i].ents);
    }
    free(m->screens);
    free(m);
}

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
