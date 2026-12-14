#pragma once
//
// Sound arbiter (Phase 4, issue #6).
//
// There is one PC speaker (AGENTS.md fact 15) and now any number of things that
// want it. Without a referee, more entities would make the game sound worse:
// whoever called sound() last in a tick would win, and that is an accident of
// loop order. So each tick the sources *ask*, and once per tick the arbiter
// plays the one that matters most:
//
//     player damage  >  player weapon  >  nearest enemy  >  release
//
// Ties go to the nearer source, then to whoever asked first. "Release" is a
// noise ending (the original's nosound() when a counter hits zero): it only
// silences the speaker if nobody else wants it.
//
// Not arbitrated, on purpose:
//  * The engine (EngineSounds). It is the bed everything else plays over: it
//    sets the speaker late in a tick and the arbiter's pick replaces it at the
//    start of the next, exactly the timeline the original had.
//  * Blocking effects: explosion and crash sweeps (BlowUp, Crash, BomCrash).
//    They run with the sim stopped, so nothing competes with them.
//
// Sound never touches the sim or either digest.

#include <stdint.h>

typedef enum {
    SND_PLAYER_DAMAGE = 0,
    SND_PLAYER_WEAPON = 1,
    SND_ENEMY         = 2,
    SND_RELEASE       = 3,
} SoundPriority;

// Ask for `hz` (0 = silence) this tick. `dist` breaks ties within a priority:
// pass the distance to the player for enemies, 0 for the player's own noises.
void snd_request(SoundPriority prio, int hz, double dist);

// Play the winner and forget every request. With no requests, leave the
// speaker alone (whatever it is playing -- usually the engine -- carries on).
void snd_commit(void);

// The winner as it stands, without playing it: priority, or -1 if nothing has
// asked. For tests.
int  snd_pending(int *hz);
