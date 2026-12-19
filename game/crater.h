#pragma once
//
// Craters as compact data (Phase 8, issue #10).
//
// The original remembered a crater by capturing the framebuffer rectangle
// around the blast (getimage) and pasting it back whenever the screen was drawn
// again (putimage). That kept a malloc'd picture per crater, leaked, read past
// its array at saturation (F-4) and could never be saved. A crater is now what
// made it: which kind of blast, where, how big. Drawing one again replays that
// blast's erasing circles onto the freshly drawn screen -- no sound, no delay.
//
// The same five numbers are what a campaign saves (game/campaign.h), so a
// crater outlives the mission without ever being a picture (VISION §3, I-7).

#include <stdint.h>

typedef enum {
    CRATER_BOMB  = 1,   // BombBlowUp's small charge: a disc of radius r
    CRATER_BLAST = 2,   // BlowUp: three overlapping discs, (x,y) (x+5,y+4) (x+5,y-4)
    CRATER_CRASH = 3,   // Crash with the pilot out: eight discs around (x,y)
    CRATER_KIND_MAX = 3
} CraterKind;

#define CRATER_MAX_RADIUS 99

// The rectangle the crater covers, as the code that made it measured it.
static inline void crater_bounds(int kind, int x, int y, int r,
                                 int *x1, int *y1, int *x2, int *y2)
{
    switch (kind) {
    case CRATER_BLAST: *x1 = x - r; *y1 = y - r - 4; *x2 = x + r + 5; *y2 = y + r + 4; break;
    case CRATER_CRASH: *x1 = x - r - 10; *y1 = y - r - 10; *x2 = x + r + 10; *y2 = y + r + 10; break;
    default:           *x1 = x - r; *y1 = y - r; *x2 = x + r; *y2 = y + r; break;
    }
}
