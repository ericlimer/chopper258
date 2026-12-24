#pragma once
//
// Missions as data (Phase 5 part A, issue #7). One JSON file per mission in
// data/missions/; see data/README.md for the format.
//
// A mission used to live in four switch statements: the briefing (missiona.h),
// the spawn setup (MissionSet), per-screen hooks (Doscreen / Main) and the
// outcome (MissionResults). All four are data now:
//
//   briefing  -- a title and a paragraph, wrapped by the text engine (Phase 1)
//   setup     -- effects run once when the mission starts (spawns, scene, step)
//   triggers  -- { on, when, then }: a small condition language and a small
//                effect list, fired at fixed points in the tick
//   outcomes  -- ordered rules; EVERY rule whose condition holds applies, in
//                file order (the original's if-chains were not exclusive, and
//                several missions build their score up rule by rule)
//
// This module only loads and validates. Conditions and effects are evaluated
// against the game's globals in game/mission_game.h, which is #included into
// chopper2.c like the rest of the translated game.
//
// The vocabulary is deliberately small. Anything that needs more than this is a
// C-side verb (part B), not a bigger language.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// --- conditions -----------------------------------------------------------
// A condition is a JSON object; all its keys must hold (AND). Each key is one
// atom below. "any" and "not" nest whole conditions.
typedef enum {
    C_SCREEN,            // "screen": n             onscreen == n
    C_STEP,              // "step": n               step == n (the mission's progress counter)
    C_EJECTED,           // "ejected": bool         the pilot is out of the chopper
    C_MAN_IN_RECT,       // "man_in_rect": [x1,y1,x2,y2]   the pilot, strictly inside
    C_HELI_IN_RECT,      // "heli_in_rect": [x1,y1,x2,y2]  the chopper, strictly inside
    C_ELAPSED_LT,        // "elapsed_lt": s         mission clock (virtual seconds) < s
    C_ELAPSED_LE,        // "elapsed_le": s
    C_ROLL,              // "roll": [lo,hi]         setup only: lo <= the mission's d10 roll < hi
    C_PILOT_ALIVE,       // "pilot_alive": bool
    C_ENTITY_DEAD,       // "entity_dead": "heli" | "heli:N" | "tank" | "plane" | "cruise",
                         //   or a list of them (all dead)
    C_ENTITY_ALIVE,      // "entity_alive": same names (all alive)
    C_BUILDING_DEAD,     // "building_dead": n      building slot n destroyed
    C_BUILDING_ALIVE,    // "building_alive": n
    C_BASE_HIT,          // "base_hit": bool        the cruise missile hit Ocale Base
    C_BUILDINGS_DEAD,    // "buildings_dead": { "of": [n,...], "between": [lo,hi] }
    C_SCORE_GT,          // "score_gt": n           outcomes only: the score so far
    C_SCORE_EQ,          // "score_eq": n
    C_RANK_IN,           // "rank_in": ["Private", ...]   outcomes only: the pilot's rank
    C_CRUISE_NEAR_CHOPPER, // "cruise_near_chopper": d   |cruise x - chopper x| < d (open)
    C_CRUISE_WORLD_X_LT, // "cruise_world_x_lt": n  cruise x measured from Ocale's screen < n
    C_PLACED_DEAD,       // "placed_dead": "tag" | ["tag", ...]   Phase 9: those map placements
                         //   (data/maps "entities" with a "tag") are destroyed, all of them
    C_PLACED_ALIVE,      // "placed_alive": same; none of them is destroyed
    C_ANY,               // "any": [cond, ...]
    C_NOT,               // "not": cond
} CondOp;

enum { ENT_REF_HELI = 1, ENT_REF_TANK, ENT_REF_PLANE, ENT_REF_CRUISE };

typedef struct Cond Cond;
typedef struct {
    Cond *atoms;
    int   n;
} CondList;              // all atoms must hold; n == 0 always holds

struct Cond {
    CondOp    op;
    long      a[4];      // numeric arguments (rects, ranges, values)
    bool      flag;      // bool-valued atoms
    int       ent;       // ENT_REF_* for entity_dead / entity_alive; a[0] = heli number
    char    **strs;      // rank_in, placed_dead / placed_alive
    int       nstrs;
    long     *list;      // buildings_dead "of"
    int       nlist;
    CondList *sub;       // any: nsub alternatives; not: exactly one
    int       nsub;
};

// --- effects --------------------------------------------------------------
typedef enum {
    E_SET_STEP,          // { "set_step": n }
    E_MESSAGE,           // { "message": "text", "delay": ms }   status line, top left
    E_DRAW,              // { "draw": [x1,y1,x2,y2,ink] }        one line on the framebuffer
    E_SET_SCENE,         // { "set_scene": "night" | "day" }
    E_SPAWN,             // { "spawn": "heli"|"cruise"|"plane", ... }  a legacy vehicle
    E_CLEAR_HELI_POSTS,  // { "clear_heli_posts": [n,...] }  those guard helis never take off
    E_FLASH,             // { "flash": true }                the nuclear flash
} EffOp;

typedef struct {
    EffOp    op;
    CondList when;       // optional "if": the effect runs only when it holds
    long     a[5];
    int      na;
    char    *text;       // message text / scene name
    long     delay;      // message: ms to hold it (virtual clock)
    int      spawn;      // ENT_REF_* for spawn
    bool     has_x;      // spawn: which fields were given
    bool     has_y, has_xv, has_yv, has_tag;
    long     x, y, xv, yv, tag;
} Effect;

typedef struct {
    Effect *e;
    int     n;
} EffectList;

// --- triggers -------------------------------------------------------------
typedef enum {
    EV_TICK,             // once per Main() tick, after the enemies have moved and fired
    EV_SCREEN_DRAWN,     // Doscreen(), after the screen's terrain and buildings are drawn
    EV_REARM,            // the chopper rearmed on a pad; replaces the "Are you returning?"
                         // prompt on the trigger's screen (its "when" must name a screen)
    EV_CRUISE_DESTROYED, // the cruise missile blew up (shot, or hit the ground)
    EV_COUNT
} MissionEvent;

typedef struct {
    MissionEvent on;
    CondList     when;
    EffectList   then;
    int          screen;  // EV_REARM: the screen it claims (from "when")
} Trigger;

// --- outcomes -------------------------------------------------------------
typedef struct {
    int   y;             // pixel row of this line
    char *text;
} TextLine;

typedef struct {
    CondList  when;
    TextLine *lines;     // drawn at x 65
    int       nlines;
    bool      has_score, has_add, has_hate;
    bool      score_is_screen;   // quirk: mission 1 scored a death by the screen number
    long      score, add, hate;
    char     *pilot_status;   // NULL, or a roster status to set ("C" = contaminated)
} OutcomeRule;

typedef struct {
    int   ammo;          // bombs at take-off
    int   rearm;         // bombs after a safe landing on a pad
    int   eject_recovery;// bombs when the chopper is replaced after the pilot ejected
    int   pickup;        // bombs when the autopilot picks the pilot up
} Loadout;

typedef struct Mission {
    int         id;
    char       *name;             // "MISSION  1A" (the title adds " :")
    char       *verb;
    int         advisory_difficulty;   // 1..4: which "SELECT MISSION" choice offers it
    int         offer_slot;       // its place in that choice's list (the d5 roll indexes it)
    char       *briefing;         // one paragraph; '\n' breaks a line
    int         briefing_bottom;  // bottom edge of the briefing box (y)
    Loadout     loadout;
    int         fire_cadence;     // 0..3: how many times per second the enemy fires (was `lvl`)
    bool        helis_strafe_base;     // enemy helis shoot at Ocale Base too
    bool        keeps_curreheli;  // quirk: the next mission's reset keeps `curreheli`
    EffectList  setup;
    Trigger    *triggers;
    int         ntriggers;
    OutcomeRule *outcomes;
    int         noutcomes;
    TextLine   *blame;            // the General's office when the base was lost
    int         nblame;
    bool        blame_first;      // drawn before the common verdict (else after)
} Mission;

typedef struct Missions {
    Mission  *m;                  // sorted by difficulty, then offer slot
    int       n;
    uint64_t  hash;               // FNV-1a over every file's name and bytes, in load order
} Missions;

// Defaults a mission gets when it doesn't say: the old WIMP (level 1) values,
// which every golden was recorded at.
#define MISSION_DEFAULT_AMMO        150
#define MISSION_DEFAULT_REARM       150
#define MISSION_DEFAULT_EJECT_AMMO  50
#define MISSION_DEFAULT_PICKUP_AMMO 40
#define MISSION_DEFAULT_CADENCE     1
#define MISSION_BRIEFING_X          65
#define MISSION_BRIEFING_Y          35
#define MISSION_BRIEFING_W          205
#define MISSION_BRIEFING_BOTTOM     150

// Load every *.json in `dir`. Returns NULL and fills `err` (naming the file and
// the bad node) on any error.
Missions      *missions_load(const char *dir, char *err, size_t errlen);
void           missions_free(Missions *ms);
// Phase 10: the same, from `n` mission documents held as text (`label` names
// them in errors). A generated theatre's operations come this way.
Missions      *missions_parse(const char *label, const char *const *texts, const size_t *lens, int n,
                              char *err, size_t errlen);

const Mission *mission_by_id(const Missions *ms, int id);
// How many missions choice `difficulty` offers, and the k-th of them (0-based).
int            mission_bucket_size(const Missions *ms, int difficulty);
const Mission *mission_in_bucket(const Missions *ms, int difficulty, int k);

// The verbs a mission may name (VISION §3).
bool           mission_verb_known(const char *verb);
