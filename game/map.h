#pragma once
//
// Maps as data (Phase 2, issue #4).
//
// A map is an ordered list of screens loaded from data/maps/<name>.json. Each
// screen carries its id, its west/east neighbours, the terrain draw ops that
// used to be the hardcoded DrawGroundN() functions, and (Phase 3, issue #5) its
// water polygons and landing pads. Map 1's mission hooks and building slots
// are still C (game/chopper2.c); later maps carry theirs as entity placements.
//
// Phase 9 (issue #11): a *world* is several map files merged (map_merge), each
// screen remembering which file it came from. Screen ids are unique across the
// world and links are free: any screen of the same map, or id±1 (an open end:
// ids not in the world draw nothing and link to id±1, which is how flying off
// either end of the strip has always behaved). A screen may also branch on
// altitude (leave the edge low and you go somewhere else), hold warps (cave
// mouths: fly into the rectangle and come out on another screen) and carry
// weather (wind, fog, darkness). Map 1's few formulas that still read ids as
// world positions (the cruise missile, the plane) only ever run on map 1.
//
// See data/README.md for the file format.

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct Map Map;

// A water polygon (Phase 3). Points in screen pixels; a point is in the water
// when it is strictly inside (on an edge is out). See terrain_is_water().
typedef struct { int16_t x, y; } MapPoint;
typedef struct {
    MapPoint *pts;
    int       n;
} MapPolygon;

// A landing pad's rearm zone (Phase 3): the pilot (man.x, man.y) must be strictly
// inside. top / bottom are optional; when absent that side is unbounded.
typedef struct {
    int16_t left, right, top, bottom;
    bool    has_top, has_bottom;
    bool    has_takeoff;          // Phase 9: "takeoff": [x, y], the chopper's spot at take-off
    int16_t takeoff_x, takeoff_y;
} MapPad;

// An entity placement (Phase 4): put one `kind` (a data/entities/ name) on the
// screen when the player first gets there in a mission. x is the left edge of
// its sprite; y is the row its base sits on, or, without "y", the ground under
// its middle (the terrain model). `index` is unique across the whole map.
typedef struct {
    char   *kind;
    int16_t x, y;
    bool    has_y;
    int     index;
    char   *tag;      // optional "tag": a name missions and the campaign use (NULL: none)
} MapEntity;

// A cave mouth (Phase 9): the chopper strictly inside the rectangle (pilot
// coordinates, man.x / man.y) comes out on screen `to` with its top-left at x, y.
typedef struct {
    int16_t left, right, top, bottom;
    int     to;
    int16_t x, y;
} MapWarp;

// Weather (Phase 9). wind: hundredths of a pixel per tick added to the
// chopper's x while it flies; fog: the fog bank (presentation only, never in
// the framebuffer); dark: the screen's background is black, as the Mark
// Currie Zone's always was.
typedef struct {
    int16_t wind;
    bool    fog, dark;
} MapWeather;

// Load and validate a map file. Returns NULL and fills `err` with a message that
// names the file and the bad node.
Map     *map_load(const char *path, char *err, size_t errlen);
void     map_free(Map *m);
// Phase 10: the same from a map document held in memory (`path` only names it
// in errors). A generated map is read by exactly this, like any file.
Map     *map_load_text(const char *path, const char *src, size_t len, char *err, size_t errlen);

// Move every screen of `more` into `world` (Phase 9) and free `more`. Fails,
// leaving `world` untouched, when a screen id or a placement tag is already in
// the world. Placement indexes carry on from the world's, so the first map's
// stay what they were.
bool     map_merge(Map *world, Map *more, char *err, size_t errlen);

// Phase 10: take the map called `name` back out of the world, freeing its
// screens. Only the map merged last can go (its placements hold the highest
// indexes); false, and nothing changes, for any other.
bool     map_unmerge_last(Map *world, const char *name);

// After the last merge: every link, branch and warp must land on a screen of
// its own map (or, for a plain west/east link, be an open end at id±1).
bool     map_check_links(const Map *world, char *err, size_t errlen);

// The "name" of the map file screen `id` came from ("map1"), NULL when the id
// isn't in the world. map_owner() is that map's index in merge order (0 = the
// first map loaded), or -1.
const char *map_name_of(const Map *m, int id);
int         map_owner(const Map *m, int id);
int         map_count(const Map *m);          // map files merged into the world
const char *map_name_at(const Map *m, int k);

// FNV-1a hash of the map file's bytes. The replay harness records it so a
// golden replayed against an edited map fails with a clear message.
uint64_t map_file_hash(const Map *m);

// Run screen `id`'s terrain ops, in order, on the live graphics state. Nothing
// is reset first and nothing is restored after: later drawing in Doscreen()
// depends on the state the ops leave behind, exactly as it did on the C code.
void     map_draw_terrain(const Map *m, int id);

int      map_east(const Map *m, int id);   // neighbour when leaving the right edge
int      map_west(const Map *m, int id);   // neighbour when leaving the left edge
// ...the same, leaving at height y (Phase 9: "east_below" / "west_below"), for a
// flight that set off on map `home` (map_owner): from an open end the strip
// never runs on into another map's screens.
int      map_east_at(const Map *m, int id, int y, int home);
int      map_west_at(const Map *m, int id, int y, int home);
// The warp the pilot at (x, y) is strictly inside on screen `id`, or NULL.
const MapWarp    *map_warp_at(const Map *m, int id, double x, double y);
// Screen `id`'s weather (all zero when it has none).
MapWeather        map_weather(const Map *m, int id);

// Screens in file order, for code that walks the whole map (terrain model).
int      map_screen_count(const Map *m);
int      map_screen_id(const Map *m, int i);

// Water polygons / landing pads of screen `id` (NULL with *n = 0 when none).
const MapPolygon *map_water(const Map *m, int id, int *n);
const MapPad     *map_pads(const Map *m, int id, int *n);
// Entity placements of screen `id`, and how many the whole map has.
const MapEntity  *map_entities(const Map *m, int id, int *n);
int               map_entity_total(const Map *m);
// The placement tagged `tag` and the screen it is on (*screen), or NULL.
const MapEntity  *map_entity_by_tag(const Map *m, const char *tag, int *screen);
// A pad's take-off point (Phase 9, "takeoff": [x, y]): where a sortie starting
// on screen `id` puts the chopper. False when its pads don't say.
bool              map_takeoff(const Map *m, int id, int16_t *x, int16_t *y);
