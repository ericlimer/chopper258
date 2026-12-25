#pragma once
//
// Procedural theatres for the endless war (Phase 10, issue #12).
//
// Once the war is won, the campaign keeps going: COMMAND opens a generated
// theatre, and winning it opens a deeper, harder one, for as long as the
// commander lasts. A theatre is exactly what a hand-authored expansion is:
//
//   map         a data/maps/ document: screens of terrain ops (the Phase 2
//               vocabulary: lines and flood fills), links, pads with take-off
//               spots, water, weather and tagged entity placements
//   theatre     a data/campaign.json "expansions" entry: its buildings, its
//               pool of missions, its front lines and its enemy
//   operations  data/operations/ documents, one per mission
//
// procgen_theatre() writes all three as one JSON object, and the game reads
// each part with the loader a file would go through (map_load_text,
// rules_add_theatre, missions_parse): nothing downstream can tell a generated
// theatre from an authored one. The text is frozen into the campaign save
// (game/campaign.h, version 4) and never generated again, so the map the
// commander learns stays that map (VISION §3).
//
// Reproducible: the same seed and depth write the same bytes on every machine.
// Integer arithmetic only, its own xorshift64 seeded from the caller's seed
// (the game draws that from rng_world, I-5), and no reads of anything else.
//
// Plain data: no game globals, no files beyond the config loader.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROCGEN_VERSION 1            // bumped when the same seed would write a different theatre
#define PROCGEN_MAX_SCREENS 12
#define PROCGEN_FIRST_MISSION 900    // operation ids: 900 + k
#define PROCGEN_MAX_OPS (PROCGEN_MAX_SCREENS + 4)   // a push per screen, a defence and a recapture per base

typedef struct ProcgenConfig ProcgenConfig;

// data/endless.json: how a theatre grows with depth, and the names and the
// mission text it is written in. Strict: NULL with `err` naming the node.
ProcgenConfig *procgen_load(const char *path, char *err, size_t errlen);
void           procgen_free(ProcgenConfig *c);

// What opening the theatre at `depth` costs (the price is also written into
// the theatre's rules).
int  procgen_open_price(const ProcgenConfig *c, int depth);
int  procgen_first_screen(const ProcgenConfig *c);

// Write the theatre for (seed, depth >= 1) into `out` as one JSON object:
// {"generator", "depth", "seed", "map", "theatre", "operations"}. Returns its
// length, or 0 when it doesn't fit in `cap` (with room for the NUL).
size_t procgen_theatre(const ProcgenConfig *c, uint64_t seed, int depth, char *out, size_t cap);

// The map's name for that depth ("endless3"): one theatre's screens and tags
// never collide with the next one's in a save's history.
