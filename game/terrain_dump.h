#pragma once
//
// Terrain snapshot test (Phase 2, issue #4).
//
// The goldens only ever fly over screens 3-11, so they cannot prove that terrain
// for the other screens draws the same after a change. This mode draws every
// screen id from two fixed graphics start states and prints, per screen, the
// framebuffer hash plus the graphics state the terrain leaves behind (later
// draws in Doscreen() inherit it -- fill pattern, color, text style, pen).
//
// tests/terrain.expected was generated from the original hardcoded
// DrawGroundN() functions; tests/terrain.sh diffs the current build against it.
//
// Textually #included into chopper2.c, after the terrain drawing code.

#include "base/harness.h"
#include <stdio.h>

typedef struct {
    const char *name;
    uint16_t color, fill_pattern, fill_color;
    uint16_t text_font, text_direction, text_charsize;
    int16_t  pen_x, pen_y;
} TerrainStartState;

static const TerrainStartState terrain_start_states[] = {
    { "A", 0, 1, 1, 0, 0, 0,   0,   0 },   // what Doscreen() sets up front
    { "B", 3, 3, 1, 2, 0, 5, 160, 100 },   // leftovers from a busy screen
};

void terrain_dump(void)
{
    for (size_t s = 0; s < sizeof terrain_start_states / sizeof terrain_start_states[0]; s++)
    {
        const TerrainStartState *st = &terrain_start_states[s];
        // ( -2..19: map 1 and its open ends; then, Phase 9, every later map's screens )
        int16_t ids[64 + 22];
        int nids = 0;
        for (int16_t id = -2; id <= 19; id++) ids[nids++] = id;
        for (int i = 0; i < map_screen_count(world_map) && nids < 64 + 22; i++)
            if (map_owner(world_map, map_screen_id(world_map, i)) > 0) ids[nids++] = (int16_t) map_screen_id(world_map, i);
        for (int k = 0; k < nids; k++)
        {
            int16_t id = ids[k];
            settextstyle(st->text_font, st->text_direction, st->text_charsize);
            setcolor(st->color);
            setfillstyle(st->fill_pattern, st->fill_color);
            moveto(st->pen_x, st->pen_y);
            setbkcolor(0);
            cleardevice();                 // as Doscreen() does before terrain

            terrain_snapshot_draw(id);

            GraphicsState gs;
            graphics_state_get(&gs);
            printf("screen %3d state %s fb %016llx color %u fill %u,%u text %u,%u,%u "
                   "pen %d,%d font %d\n",
                   id, st->name, (unsigned long long) harness_hash_fb(),
                   gs.color, gs.fill_pattern, gs.fill_color,
                   gs.text_font, gs.text_direction, gs.text_charsize,
                   gs.pen_x, gs.pen_y, gs.font_size);
        }
    }
}
