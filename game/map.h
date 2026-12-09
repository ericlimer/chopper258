#pragma once
//
// Maps as data (Phase 2, issue #4).
//
// A map is an ordered list of screens loaded from data/maps/<name>.json. Each
// screen carries its id, its west/east neighbours, and the terrain draw ops that
// used to be the hardcoded DrawGroundN() functions. Mission hooks, building
// slots, landing pads and warps are NOT here yet -- they stay in C until the
// phases that make them data (3-5) give them a reader.
//
// Screen ids are still world positions (several formulas turn onscreen into an
// absolute x), so the loader only accepts neighbours at id-1 / id+1 until
// Phase 9 gives screens a world x. Ids not in the map draw nothing and link to
// id±1, which is how flying off either end of the strip has always behaved.
//
// See data/README.md for the file format.

#include <stdint.h>
#include <stddef.h>

typedef struct Map Map;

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
