#pragma once
//
// Sim-state serialization for the replay harness (Phase 0).
//
// This header is textually #included into chopper2.c AFTER all the game globals
// are declared, so it can read them directly. It builds the FNV-1a "sim digest"
// -- the channel that must never change during a refactor (I-4). The frame
// digest (the framebuffer) is handled entirely in base/harness.c.
//
// Rules that keep this deterministic across a record run and a replay run:
//   * Never hash a pointer (they differ between processes). Craters used to
//     hold malloc'd pictures; since Phase 8 they are plain numbers, and the
//     digest still hashes only the geometry it always did (hx/hy/screen/size).
//   * Only hash active entities (sold[1..totalmen], bomb[1..bombtotal],
//     craters 1..hole.total). Inactive slots are zero-initialized globals and
//     would be deterministic anyway, but hashing only live ones keeps the digest
//     meaningful and cheap.
//   * The small status arrays (building/deheli/eheli) are fully initialized in
//     ResetVars(), so their used ranges are hashed wholesale.
//
// The list is intentionally the state that decides mission outcomes: chopper /
// man / enemy kinematics, status/condition, the ammo triple, buildings, dead
// helis, step, timers, and the score input CalcDif.

#include "base/harness.h"
#include <string.h>

static uint64_t harness_sim_hash(void)
{
    uint64_t h = harness_fnv_init();
    #define H(v) h = harness_fnv(h, &(v), sizeof (v))
    #define H16(v) do { int16_t t16 = (int16_t) (v); H(t16); } while (0)

    // chopper
    H(x); H(y); H(xv); H(yv); H(mfall); H(fall); H(status); H(damage);
    H(landed); H(eject); H(bpower); H(under); H(auto_); H(splash);

    // munitions
    H(ammo); H(ammo2); H(ammo3); H(bombtotal);

    // the pilot on foot
    H(man.x); H(man.y); H(man.xv); H(man.yv);
    H(man.cond); H(man.time); H(man.eject); H(man.screen);

    // enemy helicopter
    H(enemyheli->x); H(enemyheli->y); H(enemyheli->xv); H(enemyheli->yv);
    { bool fall_ = enemyheli->fall != 0; // (helitype.fall was a bool)
      H(enemyheli->alive); H(fall_); H(curreheli); H(deadheli); }

    // cruise missile (state fields only -- the struct also carries sprite art)
    // (cruisetype kept these as int16_t; the entity stores whole-number doubles)
    H16(cruise->x); H16(cruise->y); H16(cruise->xv); H16(cruise->yv);
    H(cruise->alive); H16(cruise->screen);

    // tank (same cruisetype)
    H16(tank->x); H16(tank->y); H16(tank->xv); H16(tank->yv);
    H(tank->alive); H16(tank->screen);

    // plane
    H(pl->x); H(pl->y); H(pl->xv); H(pl->yv);
    H(pl->alive); H(pl->hp); H(pl->engine); H(pl->fall);

    // Phase 4: entities the translated code doesn't know about (data kinds,
    // extra helicopters from map placements), in spawn order. None exist until
    // a placement spawns, so recordings that never meet one hash nothing here.
    for (int i = 0; i < ent_used(&ents); i++) {
        Entity *e = ent_at(&ents, i);
        if (e->kind == K_SOLDIER || (e->flags & EF_LEGACY)) continue;
        H(e->kind); H(e->alive); H(e->x); H(e->y); H(e->xv); H(e->yv);
        H(e->hp); H(e->time); H(e->screen); H(e->fall);
    }

    // world / mission state
    H(onscreen); H(step); H(side); H(time_); H(time2);
    // ( Phase 5 retired `level`. Its byte stays, fixed at '1': every golden was
    //   recorded at '1' (WIMP), whose ammo the missions' default loadout now
    //   gives, so the old trails stay comparable. The ammo itself is hashed above,
    //   and the fire cadence (was `lvl`) is the next byte. )
    { char level_ = '1'; H(mis); H(level_); H(fire_cadence); }
    H(HitTotal); H(totalejects); H(totalmen);
    H(noise1); H(noise2); H(noise3);
    H(area); H(counter2); H(CalcDif);

    // scene is a pointer to a string literal -- hash its content, not the address
    if (scene) h = harness_fnv(h, scene, strlen(scene));

    // status arrays (fully initialized in ResetVars, used ranges are 1-based)
    // building[]: hash the slots the map uses, not the capacity, so raising the
    // population cap (NumofBuildings) doesn't change the digest.
    for (int i = 1; i <= MapBuildings; i++) H(building[i]);
    for (int i = 1; i <= 10; i++) { H(deheli[i]); H(eheli[i]); }

    // active soldiers
    for (int i = 1; i <= totalmen && i <= MaxSoldiers; i++) {
        Entity *s = sold_at(i);
        H(s->x); H(s->y); H(s->xv); H(s->yv);
        H(s->hp); H(s->screen);   // ( hp was persontype.cond: same int16 )
    }

    // active bombs / missiles
    for (int i = 1; i <= bombtotal && i <= MaxBomb; i++) {
        H(bomb[i].x); H(bomb[i].y); H(bomb[i].xv); H(bomb[i].yv);
        H(bomb[i].power); H(bomb[i].kind); H(bomb[i].dir);
    }

    // craters: the geometry the digest has always hashed (kind/cx/cy/r are newer)
    H(hole.total);
    for (int i = 1; i <= hole.total && i <= MaxHoles; i++) {
        H(hole.hx[i]); H(hole.hy[i]); H(hole.screen[i]); H(hole.size[i]);
    }

    #undef H16
    #undef H
    return h;
}

// Called once per mission tick (top of Main's while loop) and once after
// CalcTime() so the outcome-deciding CalcDif lands in the trail. Cheap when the
// harness is off -- the hashes are only computed when recording or replaying.
static inline void harness_game_tick(void)
{
    if (harness_rec_mode() == REC_OFF) return;
    harness_tick(harness_sim_hash(), harness_hash_fb());
}
