#pragma once
//
// Semantic terrain model (Phase 3, issue #5).
//
// The game can now answer "how high is the ground at x?", "can I land here?",
// "can I build here?" and "is this water?" without anybody hardcoding it.
//
// How: at startup every map screen's terrain ops are drawn offscreen, one screen
// at a time, and the framebuffer is scanned into a solidity mask and a
// per-column ground height. The framebuffer and graphics state are put back
// exactly afterwards, so the game never sees it happen. Because it reads what
// the interpreter drew, it is right for any terrain the map can express,
// including procedural terrain later (Phase 10).
//
// Water and landing pads are authored (data/maps/*.json "water" / "pads").
//
// These queries SUPPLEMENT framebuffer collision; they never replace it.
// Collision stays getpixel() > 0 (AGENTS.md fact 1) because craters and
// destroyed buildings must keep changing it. The model describes the terrain as
// authored: no buildings, no craters, no HUD.
//
// Nothing here feeds the sim digest and nothing here draws.

#include "map.h"
#include <stdbool.h>

#define TERRAIN_W          320
#define TERRAIN_H          200
#define TERRAIN_NO_GROUND  TERRAIN_H   // terrain_height() when a column has no ground
#define TERRAIN_HELI_W     10          // the chopper's skids sit at x and x+9
#define TERRAIN_SLOT_W     16          // width of one emplacement slot (Phase 8)

typedef struct TerrainModel TerrainModel;

// Draw every screen of `m` offscreen and derive its model. Needs the font loaded
// (font_init) because map ops can draw text. `m` must outlive the model.
TerrainModel *terrain_model_derive(const Map *m);
const Map    *terrain_map(const TerrainModel *t);   // the map it was derived from
void          terrain_model_free(TerrainModel *t);
// Phase 10: the map grew or shrank (a generated map merged in or taken out):
// derive the screens that are new, drop the ones that are gone, keep the rest
// exactly as they were. False (and nothing changes) when out of memory.
bool          terrain_model_sync(TerrainModel *t);

// y of the ground surface in column x: the first solid pixel under the lowest
// stretch of open air a chopper fits in. Floating things above that (text,
// cave ceilings) are not ground. TERRAIN_NO_GROUND when the column has no
// ground, x is off screen, or the screen isn't in the map.
int  terrain_height(const TerrainModel *t, int screen, int x);

// Phase 10: the highest solid row in column x (TERRAIN_H when the column is
// all sky): how far down the open sky reaches, cave ceilings and all.
int  terrain_sky(const TerrainModel *t, int screen, int x);

// The solidity mask: was (x, y) drawn by the terrain ops?
bool terrain_solid(const TerrainModel *t, int screen, int x, int y);

// Can a chopper `w` pixels wide set down with its left skid at column x?
// Flat run (every column at the same height), clear air above, below the flight
// ceiling, not in water.
bool terrain_landable(const TerrainModel *t, int screen, int x, int w);

// Is there an emplacement slot starting at column x? A flat, clear run
// TERRAIN_SLOT_W wide, not in water, not on a landing pad, and on the friendly
// side of the front line (terrain_set_front).
bool terrain_buildable(const TerrainModel *t, int screen, int x);

// Enumerate non-overlapping slots left to right. Writes up to `max` slot x's to
// `xs` (may be NULL) and returns how many slots the screen has.
int  terrain_slots(const TerrainModel *t, int screen, int *xs, int max);

// Is (x, y) in one of the screen's water polygons? Strictly inside only.
bool terrain_is_water(const TerrainModel *t, int screen, double x, double y);

// Is the pilot at (x, y) strictly inside one of the screen's landing pads?
bool terrain_on_pad(const TerrainModel *t, int screen, double x, double y);

// Front line for buildability: screens with id < front are friendly. Nothing
// sets it yet (the campaign does, Phase 7/8); the default leaves every screen
// friendly.
void terrain_set_front(TerrainModel *t, int front);

// Publish screen `screen`'s ground heights to the renderer's fog layer
// (presentation only; see `fog` in base/shared.h). Called when a screen is drawn.
void terrain_fog_publish(const TerrainModel *t, int screen);
