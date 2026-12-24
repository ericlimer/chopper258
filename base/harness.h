#pragma once

//
// Deterministic replay harness for chopper258 (Phase 0).
//
// Nothing here exists in the original game. It provides the four things the
// implementation plan's Phase 0 needs so that ported code can be refactored
// with proof it did not change behavior:
//
//   1. a virtual clock          -- delay()/udelay()/gettime() are driven by an
//                                  accumulated "sim" clock instead of the host
//                                  wall clock, so mission timing is a pure
//                                  function of the tick sequence.
//   2. an input record/replay   -- keypressed()/readkey() are recorded and
//      shim (by call ordinal)      replayed by call ordinal (F-3), never by
//                                  timestamp.
//   3. two seeded RNG streams   -- rng_world and rng_play (I-5), seeded from the
//                                  replay header so a recording reproduces.
//   4. a two-channel digest     -- per tick, a FNV-1a "sim" hash over gameplay
//                                  state and a "frame" hash over the framebuffer.
//
// The core (modes, files, clock, input buffers, digest I/O, termination) lives
// in base/harness.c. The gameplay-state serialization that feeds the sim digest
// lives in game/harness_state.h, because only chopper2.c can see those globals.
//

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef enum { CLK_PACED, CLK_VIRTUAL } clock_mode_t;
typedef enum { REC_OFF, REC_RECORD, REC_REPLAY } rec_mode_t;

// Parse argv for harness flags and set up modes/files/seeds. Recognized:
//   --headless            run without SDL render/sound, drive gamecode directly
//   --debug               enable developer-only key toggles (palette/bkcolor)
//   --record  <file.rec>  record input + seeds + per-tick digests to <file>
//   --replay  <file.rec>  replay input + seeds from <file>, compare digests
//   --no-session          don't keep a recording of this normal-play session
//   --feed    <file.rec>  play <file>'s input as if typed, recording as usual
//                         (a session, or --record); for tests, works headless
//   --virtual             force the virtual (instant) clock
//   --paced               force the paced (real-sleep) clock
//   --seed    <n>         seed both RNG streams from <n> (record/off only)
//   --data    <dir>       read content (maps) from <dir> instead of <exe>/../data
//   --dump-terrain        draw every screen's terrain headless, print a hash
//                         per screen + start state, and exit (tests/terrain.sh)
//   --dump-terrain-model  print the derived terrain model of every screen
//   --campaign-selftest   1000 randomised campaign save round trips (tests/campaign.sh)
//   --campaign-check F    read campaign save F (migrating it), print it canonically
//   --entity-selftest     run the entity system's headless checks (tests/entities.sh)
//   --world-selftest      run the later maps' headless checks (tests/world.sh)
//                         (heights, landing sites, slots, pads, water) and run
//                         its self-checks, then exit (tests/terrain.sh)
//   --fog                 turn on the fog layer (presentation only, Phase 3)
//   <n>                   a bare integer is the render scale (unchanged behavior)
// Unrecognized args are ignored. Headless implies the virtual clock and replay
// unless overridden.
void harness_init_from_args(int argc, char **argv);

bool         harness_is_headless(void);
bool         harness_is_debug(void);   // --debug: expose developer-only toggles
bool         harness_dump_terrain(void); // --dump-terrain: terrain snapshot mode
bool         harness_dump_terrain_model(void); // --dump-terrain-model
bool         harness_entity_selftest(void);    // --entity-selftest
bool         harness_world_selftest(void);     // --world-selftest (Phase 9)
bool         harness_mission_selftest(void);   // --mission-selftest
bool         harness_campaign_selftest(void);  // --campaign-selftest: save round trips
const char  *harness_campaign_check(void);     // --campaign-check FILE: read, print canonical
// --pilot rookie|veteran: whoever is picked at the roster flies with a rookie's
// or a maxed-out veteran's record (1 / 2; 0 = as saved). tests/pilots.sh replays
// goldens both ways: the sim digest must not care (I-1).
int          harness_pilot_override(void);
bool         harness_campaign_sim(void);       // --campaign-sim: whole campaigns, on paper
// Phase 10: 1 for --procgen SEED DEPTH (print a generated theatre), 2 for
// --procgen-map SEED DEPTH (just its map file), 3 for --procgen-selftest; 0 otherwise.
int          harness_procgen(uint64_t *seed, int *depth);
bool         harness_fog(void);        // --fog: presentation-only fog layer
const char  *harness_data_dir(void);   // --data <dir>, or NULL for the default
int          harness_renderscale(void);
rec_mode_t   harness_rec_mode(void);
clock_mode_t harness_clock_mode(void);

// --- virtual clock -------------------------------------------------------
// Advance the sim clock by ns. Called by delay()/udelay() every time the game
// asks to sleep, in every mode, so the sim clock counts nominal requested time.
void    harness_advance_ns(int64_t ns);
int64_t harness_sim_now_ns(void);
// True when delay()/udelay() must NOT really sleep.
bool    harness_clock_is_virtual(void);

// --- RNG seeds -----------------------------------------------------------
void harness_get_seeds(uint64_t *world, uint64_t *play);

// --- input shim (called from turbo.c) ------------------------------------
// keypressed(): in RECORD, record `real` and return it; in REPLAY, return the
// recorded result (and, headless, terminate cleanly when the stream is spent).
bool harness_keypressed(bool real);
// readkey(): in RECORD, record `real` and return it; in REPLAY, return the
// recorded value. `real` is computed by the caller only when not replaying.
char harness_readkey(char real);
// True while input comes from a file (--replay, --feed), so turbo.c can skip the real (blocking) readkey path.
bool harness_is_replaying(void);

// --- digest --------------------------------------------------------------
// FNV-1a helpers, exposed so game/harness_state.h can hash scattered globals.
uint64_t harness_fnv_init(void);
uint64_t harness_fnv(uint64_t h, const void *data, size_t len);
// Hash the current framebuffer (pixels + palette/color/bkcolor).
uint64_t harness_hash_fb(void);
// Emit one tick's digests. In RECORD they are buffered; in REPLAY they are
// compared against the loaded golden and the first divergence is remembered.
void harness_tick(uint64_t sim_hash, uint64_t frame_hash);

// Flush record files / print replay summary, then exit(status) if headless.
void harness_finish(int status);

// --- session recordings (#19) --------------------------------------------
// Normal play (no --record/--replay/--debug) records too, to
// ${XDG_STATE_HOME:-~/.local/state}/chopper258/sessions/, newest 50 kept:
//   20261215-180030_m07-alive-60pts_m12-killed-2pts.rec (+ .digest)
// One file per launch, rewritten as each mission ends: later missions inherit
// state from earlier ones (toggles, RNG, the clock), so only the whole run
// since launch replays. `make promote` turns one into a golden.
// Both are no-ops unless this run is a session.
void harness_session_mission(int mission, bool alive); // it just ended; 0 = practice
void harness_session_score(int score);                 // ...and scored this

// --- content files -------------------------------------------------------
// Content files are external state the sim reads (CLAUDE.md learning 10), and a
// .rec doesn't contain them. The hash covers the map file and, since Phase 4,
// every data/entities/*.json (map_file_hash folded with EntityDefs.hash).
// RECORD writes it into the .rec; REPLAY compares and, on a mismatch, fails up
// front instead of diverging at some confusing tick. Recordings made before
// maps were data have no hash and are not checked.
void harness_set_map_hash(uint64_t hash);
// Same, for data/missions/ (a separate "missions" line; older recordings have none).
void harness_set_missions_hash(uint64_t hash);

// --- external file isolation ---------------------------------------------
// The game's only external state is pilots.txt (the roster). Roster selection
// depends on pilot status, so a live, mutable pilots.txt makes replays
// non-reproducible. Under --record and its replays these route file access so a
// golden uses the fixed default roster and never persists -- goldens stay
// self-contained. A session recording (normal play) uses the real file and
// stores the content of every read in the .rec ("roster" lines), which its
// replay hands back in order; a replay never writes the real file.
FILE *harness_fopen_input(const char *path);
FILE *harness_fopen_output(const char *path);  // /dev/null during --record/--replay

// --- campaigns (Phase 6) -------------------------------------------------
// harness_saves(): this run may write the player's real save files -- normal
// play, with or without a session recording. Never a --record or any replay.
// harness_campaigns(): this run plays a saved campaign (picked at the campaign
// screen, read through harness_fopen_input). True whenever harness_saves() is,
// and when replaying a session, whose .rec carries a "campaigns" line. False for
// --record goldens and their replays: they play the built-in roster, as before.
bool harness_saves(void);
bool harness_campaigns(void);
