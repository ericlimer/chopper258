//
// --dump-terrain-model (Phase 3, issue #5): print what the terrain model derived
// for every screen and check it against the hardcoded rules it replaced.
// tests/terrain.sh diffs the output against tests/terrain_model.expected and
// fails on a non-zero exit.
//
// The legacy_* functions below are verbatim copies of the C the map data
// replaced (CheckGround()'s splash zones and Main()'s two landing-pad tests,
// game/chopper2.c before Phase 3). They live here only as the reference the
// data must match; nothing in the game calls them.
//

#include "terrain_model.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

static bool legacy_splash(int onscreen, double x, double y)
{
    bool splash = false;
    if (onscreen == 9)
        if ((x > 170) && (y < 300) && (y > 120)) splash = true;
    if (onscreen == 12)
        if ((x > 245) && (y > 160)) splash = true;
    if (onscreen == 13)
        if ((y > 160)) splash = true;
    if (onscreen == 14)
        if ((x < 150) && (y > 160)) splash = true;
    return splash;
}

static bool legacy_pad(int onscreen, double mx, double my)
{
    if (onscreen == 3)
        if ((mx > 15) && (mx < 60) && (my > 150)) return true;
    if (onscreen == 15)
        if ((mx > 50) && (mx < 105)) return true;
    return false;
}

// Probe coordinates: a 0.5px grid over well past the screen, plus each integer
// boundary and its two floating-point neighbours, where an off-by-one or a
// `>` vs `>=` slip would show.
static int probes(double *out, double lo, double hi)
{
    int n = 0;
    for (double v = lo; v <= hi; v += 0.5) out[n++] = v;
    for (double v = ceil(lo); v <= hi; v += 1.0) {
        out[n++] = nextafter(v, -INFINITY);
        out[n++] = nextafter(v, INFINITY);
    }
    return n;
}

static double px[4096], py[4096];

static bool check_legacy(const TerrainModel *t, const char *what,
                         bool (*legacy)(int, double, double),
                         bool (*model)(const TerrainModel *, int, double, double))
{
    int nx = probes(px, -64, 400), ny = probes(py, -64, 400);
    long tested = 0;
    for (int s = -2; s <= 19; s++)
        for (int i = 0; i < nx; i++)
            for (int j = 0; j < ny; j++, tested++)
                if (legacy(s, px[i], py[j]) != model(t, s, px[i], py[j])) {
                    printf("check %s FAIL screen %d at (%.17g, %.17g): legacy %d, map %d\n",
                           what, s, px[i], py[j], legacy(s, px[i], py[j]), model(t, s, px[i], py[j]));
                    return false;
                }
    printf("check %s OK (%ld points, screens -2..19)\n", what, tested);
    return true;
}

static void dump_screen(const TerrainModel *t, int s)
{
    uint64_t h = 1469598103934665603ull;
    int lo = TERRAIN_H, hi = 0;
    for (int x = 0; x < TERRAIN_W; x++) {
        int g = terrain_height(t, s, x);
        h = (h ^ (uint64_t) (g & 0xff)) * 1099511628211ull;
        h = (h ^ (uint64_t) (g >> 8))   * 1099511628211ull;
        if (g < lo) lo = g;
        if (g > hi) hi = g;
    }
    printf("screen %3d ground %016llx y %d-%d land", s, (unsigned long long) h, lo, hi);

    // Landing sites as runs of left-skid x positions.
    int runs = 0;
    for (int x = 0; x < TERRAIN_W; x++) {
        if (!terrain_landable(t, s, x, TERRAIN_HELI_W)) continue;
        int e = x;
        while (e + 1 < TERRAIN_W && terrain_landable(t, s, e + 1, TERRAIN_HELI_W)) e++;
        printf(" %d-%d@%d", x, e, terrain_height(t, s, x));
        runs++;
        x = e;
    }
    if (!runs) printf(" none");

    int xs[TERRAIN_W / TERRAIN_SLOT_W];
    int n = terrain_slots(t, s, xs, (int) (sizeof xs / sizeof xs[0]));
    printf(" slots %d", n);
    for (int i = 0; i < n; i++) printf("%s%d", i ? "," : " ", xs[i]);
    printf("\n");
}

// Exit criterion: derived landability agrees with the authored pads -- each pad
// has a landing site where the pilot ends up inside the pad. On landing the
// chopper rests at y = ground-1 (GearDown) and man.y = y-2.
static bool check_pad(const TerrainModel *t, int s)
{
    bool has_pad = false, agrees = false;
    for (int x = 0; x < TERRAIN_W; x++) {
        int g = terrain_height(t, s, x);
        if (g >= TERRAIN_NO_GROUND) continue;
        bool on = terrain_on_pad(t, s, x + 7, g - 3);
        has_pad = has_pad || terrain_on_pad(t, s, x + 7, -1000) || on;
        if (on && terrain_landable(t, s, x, TERRAIN_HELI_W)) agrees = true;
    }
    if (!has_pad) return true;
    printf("check pad-landable screen %d %s\n", s, agrees ? "OK" : "FAIL");
    return agrees;
}

int terrain_model_dump(const TerrainModel *t)
{
    bool ok = true;
    int first = -2, last = 19;
    const Map *m = terrain_map(t);

    for (int s = first; s <= last; s++) dump_screen(t, s);
    // Phase 9: the later maps' screens, in file order.
    for (int i = 0; i < map_screen_count(m); i++)
        if (map_owner(m, map_screen_id(m, i)) > 0) dump_screen(t, map_screen_id(m, i));

    // Exit criterion: the water mask splashes exactly where the old rules did.
    ok = check_legacy(t, "water-matches-legacy-splash", legacy_splash, terrain_is_water) && ok;
    ok = check_legacy(t, "pads-match-legacy-rearm", legacy_pad, terrain_on_pad) && ok;

    for (int s = first; s <= last; s++) ok = check_pad(t, s) && ok;
    for (int i = 0; i < map_screen_count(m); i++) {
        int s = map_screen_id(m, i);
        if (map_owner(m, s) <= 0) continue;
        ok = check_pad(t, s) && ok;
        // Phase 9: a take-off spot sits the chopper on its pad's flat, on the
        // ground (y = ground-2, as Ocale's 25,163 and NorthCape's 75,148 do).
        int16_t tx, ty;
        if (map_takeoff(m, s, &tx, &ty)) {
            int g = terrain_height(t, s, tx);
            bool good = terrain_on_pad(t, s, tx + 7, ty - 2) && terrain_landable(t, s, tx, TERRAIN_HELI_W) && ty == g - 2;
            printf("check takeoff-on-pad screen %d %s\n", s, good ? "OK" : "FAIL");
            ok = ok && good;
        }
    }

    // Exit criterion: every slope on screens 1-2 is rejected.
    for (int s = 1; s <= 2; s++) {
        int n = 0;
        for (int x = 0; x < TERRAIN_W; x++) n += terrain_landable(t, s, x, TERRAIN_HELI_W);
        printf("check slopes-rejected screen %d %s\n", s, n ? "FAIL" : "OK");
        ok = ok && !n;
    }

    printf("%s\n", ok ? "all checks OK" : "SOME CHECKS FAILED");
    return ok ? 0 : 1;
}
