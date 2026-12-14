#pragma once
//
// Maps as data (Phase 2, issue #4).
//
// A map is an ordered list of screens loaded from data/maps/<name>.json. Each
// screen carries its id, its west/east neighbours, the terrain draw ops that
// used to be the hardcoded DrawGroundN() functions, and (Phase 3, issue #5) its
// water polygons and landing pads. Mission hooks, building slots and warps are
// NOT here yet -- they stay in C until the phases that make them data (4-5)
// give them a reader.
//
// Screen ids are still world positions (several formulas turn onscreen into an
// absolute x), so the loader only accepts neighbours at id-1 / id+1 until
// Phase 9 gives screens a world x. Ids not in the map draw nothing and link to
// id±1, which is how flying off either end of the strip has always behaved.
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
} MapEntity;

// Load and validate a map file. Returns NULL and fills `err` with a message that
// names the file and the bad node.
Map     *map_load(const char *path, char *err, size_t errlen);
void     map_free(Map *m);

// FNV-1a hash of the map file's bytes. The replay harness records it so a
// golden replayed against an edited map fails with a clear message.
uint64_t map_file_hash(const Map *m);

// Run screen `id`'s terrain ops, in order, on the live graphics state. Nothing
// is reset first and nothing is restored after: later drawing in Doscreen()
// depends on the state the ops leave behind, exactly as it did on the C code.
void     map_draw_terrain(const Map *m, int id);

int      map_east(const Map *m, int id);   // neighbour when leaving the right edge
int      map_west(const Map *m, int id);   // neighbour when leaving the left edge

// Screens in file order, for code that walks the whole map (terrain model).
int      map_screen_count(const Map *m);
int      map_screen_id(const Map *m, int i);

// Water polygons / landing pads of screen `id` (NULL with *n = 0 when none).
const MapPolygon *map_water(const Map *m, int id, int *n);
const MapPad     *map_pads(const Map *m, int id, int *n);
// Entity placements of screen `id`, and how many the whole map has.
const MapEntity  *map_entities(const Map *m, int id, int *n);
int               map_entity_total(const Map *m);
