//
// Semantic terrain model (Phase 3, issue #5). See game/terrain_model.h.
//

#include "terrain_model.h"
#include "base/turbo.h"
#include "base/shared.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Open air a chopper fits in: the sprite spans y-6..y+1, so 8 rows plus one.
// It is also taller than the 7-row gaps in the slashed water fill, so patterned
// water still reads as one surface.
#define AIR_MIN          9
// Air needed above a landing / building site, in rows.
#define LAND_CLEARANCE   12
#define SLOT_CLEARANCE   16
// Ground must be at least this low for a chopper to sit on it: the chopper
// rests at y = ground-2 and the flight ceiling is y = 15 (MoveHeli).
#define GROUND_MIN_Y     17
// How far a run may wander from flat and still count. 0 = dead level, which is
// what the gear physics need: GearDown() lands only when both skids touch at
// the same height (game/chopper2.c).
#define SLOPE_TOL        0

typedef struct {
    int     id;
    int16_t ground[TERRAIN_W];
    uint8_t solid[TERRAIN_H * TERRAIN_W / 8];
} TerrainScreen;

struct TerrainModel {
    const Map     *map;
    TerrainScreen *screens;
    int            nscreens;
    int            front;
};

// ------------------------------------------------------------ derive ----
static bool mask_get(const TerrainScreen *s, int x, int y)
{
    int bit = y * TERRAIN_W + x;
    return s->solid[bit >> 3] & (1u << (bit & 7));
}

static void scan(TerrainScreen *s)
{
    memset(s->solid, 0, sizeof s->solid);
    for (int y = 0; y < TERRAIN_H; y++)
        for (int x = 0; x < TERRAIN_W; x++)
            if (getdotcolor(x, y) > 0) {
                int bit = y * TERRAIN_W + x;
                s->solid[bit >> 3] |= (uint8_t) (1u << (bit & 7));
            }

    // Ground: walk each column up from the bottom until AIR_MIN open rows in a
    // row; the ground is the solid pixel under that air.
    for (int x = 0; x < TERRAIN_W; x++) {
        int g = 0, air = 0;
        for (int y = TERRAIN_H - 1; y >= 0; y--) {
            if (mask_get(s, x, y)) { air = 0; continue; }
            if (++air == AIR_MIN) { g = y + AIR_MIN; break; }
        }
        s->ground[x] = (int16_t) g;   // 0 = solid to the top, 200 = no ground
    }
}

TerrainModel *terrain_model_derive(const Map *m)
{
    TerrainModel *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->map = m;
    t->front = INT_MAX;
    t->nscreens = map_screen_count(m);
    t->screens = calloc((size_t) (t->nscreens ? t->nscreens : 1), sizeof *t->screens);
    if (!t->screens) { free(t); return NULL; }

    // Draw offscreen: keep the framebuffer and the leaky graphics state, draw
    // each screen from the state Doscreen() starts terrain in, then put it all
    // back byte for byte.
    FrameBuffer saved_fb = fb;
    GraphicsState saved_gs;
    graphics_state_get(&saved_gs);

    for (int i = 0; i < t->nscreens; i++) {
        TerrainScreen *s = &t->screens[i];
        s->id = map_screen_id(m, i);
        settextstyle(0, 0, 0);
        setcolor(0);
        setfillstyle(1, 1);
        moveto(0, 0);
        cleardevice();
        map_draw_terrain(m, s->id);
        scan(s);
    }

    fb = saved_fb;
    graphics_state_set(&saved_gs);
    return t;
}

bool terrain_model_sync(TerrainModel *t)
{
    int n = map_screen_count(t->map);
    TerrainScreen *next = calloc((size_t) (n ? n : 1), sizeof *next);
    if (!next) return false;
    FrameBuffer saved_fb = fb;
    GraphicsState saved_gs;
    bool drew = false;
    for (int i = 0; i < n; i++) {
        int id = map_screen_id(t->map, i);
        const TerrainScreen *old = NULL;
        for (int k = 0; k < t->nscreens && !old; k++) if (t->screens[k].id == id) old = &t->screens[k];
        if (old) { next[i] = *old; continue; }
        if (!drew) { graphics_state_get(&saved_gs); drew = true; }
        next[i].id = id;
        settextstyle(0, 0, 0);
        setcolor(0);
        setfillstyle(1, 1);
        moveto(0, 0);
        cleardevice();
        map_draw_terrain(t->map, id);
        scan(&next[i]);
    }
    if (drew) {
        fb = saved_fb;
        graphics_state_set(&saved_gs);
    }
    free(t->screens);
    t->screens = next;
    t->nscreens = n;
    return true;
}

void terrain_model_free(TerrainModel *t)
{
    if (!t) return;
    free(t->screens);
    free(t);
}

void terrain_set_front(TerrainModel *t, int front) { t->front = front; }
const Map *terrain_map(const TerrainModel *t) { return t->map; }

// ----------------------------------------------------------- queries ----
static const TerrainScreen *find(const TerrainModel *t, int id)
{
    if (!t) return NULL;
    for (int i = 0; i < t->nscreens; i++)
        if (t->screens[i].id == id) return &t->screens[i];
    return NULL;
}

int terrain_height(const TerrainModel *t, int screen, int x)
{
    const TerrainScreen *s = find(t, screen);
    if (!s || x < 0 || x >= TERRAIN_W) return TERRAIN_NO_GROUND;
    return s->ground[x];
}

int terrain_sky(const TerrainModel *t, int screen, int x)
{
    const TerrainScreen *s = find(t, screen);
    if (!s || x < 0 || x >= TERRAIN_W) return TERRAIN_H;
    for (int y = 0; y < TERRAIN_H; y++) if (mask_get(s, x, y)) return y;
    return TERRAIN_H;
}

bool terrain_solid(const TerrainModel *t, int screen, int x, int y)
{
    const TerrainScreen *s = find(t, screen);
    if (!s || x < 0 || x >= TERRAIN_W || y < 0 || y >= TERRAIN_H) return false;
    return mask_get(s, x, y);
}

// Strictly inside: a point on an edge is out, so open-bound rectangles behave
// exactly like the `x > a && y > b` tests they replaced. Crossing count with the
// half-open rule for the interior.
static bool in_polygon(const MapPolygon *p, double x, double y)
{
    bool in = false;
    for (int i = 0, j = p->n - 1; i < p->n; j = i++) {
        double xi = p->pts[i].x, yi = p->pts[i].y;
        double xj = p->pts[j].x, yj = p->pts[j].y;
        // On this edge? (exact for axis-aligned edges, which is all the
        // legacy zones use)
        if ((xj - xi) * (y - yi) == (yj - yi) * (x - xi) &&
            x >= (xi < xj ? xi : xj) && x <= (xi < xj ? xj : xi) &&
            y >= (yi < yj ? yi : yj) && y <= (yi < yj ? yj : yi))
            return false;
        if ((yi > y) != (yj > y) && x < xi + (y - yi) * (xj - xi) / (yj - yi))
            in = !in;
    }
    return in;
}

bool terrain_is_water(const TerrainModel *t, int screen, double x, double y)
{
    int n;
    const MapPolygon *w = map_water(t->map, screen, &n);
    for (int i = 0; i < n; i++)
        if (in_polygon(&w[i], x, y)) return true;
    return false;
}

bool terrain_on_pad(const TerrainModel *t, int screen, double x, double y)
{
    int n;
    const MapPad *p = map_pads(t->map, screen, &n);
    for (int i = 0; i < n; i++)
        if (x > p[i].left && x < p[i].right &&
            (!p[i].has_top || y > p[i].top) && (!p[i].has_bottom || y < p[i].bottom))
            return true;
    return false;
}

// A flat run [x, x+w) with `clear` rows of open air above it, below the flight
// ceiling and out of the water. Returns its height, or -1.
static int flat_site(const TerrainModel *t, const TerrainScreen *s, int x, int w, int clear)
{
    if (w < 2 || x < 0 || x + w > TERRAIN_W) return -1;
    int g = s->ground[x];
    if (g < GROUND_MIN_Y || g >= TERRAIN_NO_GROUND || s->ground[x + w - 1] != g) return -1;
    for (int i = x; i < x + w; i++) {
        if (abs(s->ground[i] - g) > SLOPE_TOL) return -1;
        for (int y = g - clear; y < g; y++)
            if (y >= 0 && mask_get(s, i, y)) return -1;
        if (terrain_is_water(t, s->id, i, g - 1)) return -1;
    }
    return g;
}

bool terrain_landable(const TerrainModel *t, int screen, int x, int w)
{
    const TerrainScreen *s = find(t, screen);
    return s && flat_site(t, s, x, w, LAND_CLEARANCE) >= 0;
}

bool terrain_buildable(const TerrainModel *t, int screen, int x)
{
    const TerrainScreen *s = find(t, screen);
    if (!s || screen >= t->front) return false;
    if (flat_site(t, s, x, TERRAIN_SLOT_W, SLOT_CLEARANCE) < 0) return false;
    int n;
    const MapPad *p = map_pads(t->map, screen, &n);
    for (int i = 0; i < n; i++)
        if (x < p[i].right && x + TERRAIN_SLOT_W > p[i].left) return false;   // pads stay clear
    return true;
}

int terrain_slots(const TerrainModel *t, int screen, int *xs, int max)
{
    int count = 0;
    for (int x = 0; x + TERRAIN_SLOT_W <= TERRAIN_W; ) {
        if (terrain_buildable(t, screen, x)) {
            if (xs && count < max) xs[count] = x;
            count++;
            x += TERRAIN_SLOT_W;
        } else x++;
    }
    return count;
}

// --------------------------------------------------------------- fog ----
void terrain_fog_publish(const TerrainModel *t, int screen)
{
    const TerrainScreen *s = find(t, screen);
    int lo = TERRAIN_H, hi = 0;   // highest and lowest ground on the screen
    for (int x = 0; x < TERRAIN_W; x++) {
        int g = s ? s->ground[x] : TERRAIN_NO_GROUND;
        fog.ground[x] = (int16_t) g;
        if (g > 0 && g < TERRAIN_NO_GROUND) {
            if (g < lo) lo = g;
            if (g > hi) hi = g;
        }
    }
    // The fog bank settles in the valleys: its top sits a third of the way down
    // from the highest ground to the lowest. A screen without ground gets none.
    fog.top = (int16_t) (lo < hi ? lo + (hi - lo) / 3 : TERRAIN_H);
}
