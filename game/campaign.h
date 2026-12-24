#pragma once
//
// Campaign state and its save format (Phase 6, issue #8).
//
// A campaign is everything that outlives one sortie: the pilot roster (which
// used to be pilots.txt), both RNG streams, the maps it is fought over with
// their front line, bases, building damage and craters, the munitions
// stockpile, the mission counters and the currently offered missions.
//
// Most of that has no job yet. Phase 6 is the *format*, designed once so later
// phases don't accrete it: the roster, the counters and the RNG are live now;
// the front line, bases, buildings, stockpile and offered set are carried and
// saved, and the campaign layer (Phase 7) and the living world (Phase 8) give
// them meaning. Craters are compact data (screen + rectangle), never pixels, and
// a campaign with none is as valid as one at the cap (I-7).
//
// The save is one JSON document per campaign, {"version": N, ...}. Older
// versions load through campaign_migrate()'s chain of steps; a newer version is
// refused rather than guessed at. Writing is canonical: the same Campaign
// always writes the same bytes, so write -> read -> write is byte-identical
// (tests/campaign.sh, `--campaign-selftest`).
//
// This module is plain data: no game globals, no harness, no files. Where the
// saves live, when they are written and the screens that pick them are in
// game/campaign_game.h.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// 0: the old pilots.txt roster, as a document ({"version": 0, "pilots": [...]}).
// 1: the first campaign save.
// 2: Phase 7's campaign layer: funds, missions won, won/lost, chopper upgrades.
// 3: Phase 8's living world: craters as [screen, kind, x, y, r], threatened
//    bases, enemy reinforcements, player emplacements, the enemy's turn count.
// 4: Phase 10's endless war: how deep it has gone, and the generated theatre
//    it is being fought in, frozen as the text it was generated as.
#define CAMPAIGN_VERSION        4

#define CAMPAIGN_UPGRADES       3     // armor, capacity, engine (game/vehicle.h's UpgradeAxis)
#define CAMPAIGN_UPGRADE_MAX    3

#define CAMPAIGN_PILOTS         6     // the roster screen's six slots
#define CAMPAIGN_MAX_MAPS       8
#define CAMPAIGN_MAX_BASES      8     // per map
#define CAMPAIGN_MAX_BUILDINGS  32    // per map
#define CAMPAIGN_MAX_CRATERS    200   // per map (MaxHoles, the in-mission cap)
#define CAMPAIGN_MAX_OFFERED    8
#define CAMPAIGN_MAX_DEFENSES   8     // per map: emplacements the player built
#define CAMPAIGN_MAX_REINFORCE  99    // per map: enemy reinforcements massing
#define CAMPAIGN_THEATRE_MAX    65535 // the frozen theatre's text, in bytes (version 4)

#define CAMPAIGN_NAME_MAX       20    // campaign name, in bytes
#define CAMPAIGN_ID_MAX         32    // map id
#define CAMPAIGN_PNAME_MAX      20    // pilot name (pilottype.name holds 20)
#define CAMPAIGN_STAT_MAX       10    // pilot status / rank (pilottype holds 10)

typedef struct {
    char    name[CAMPAIGN_PNAME_MAX + 1];
    char    rank[CAMPAIGN_STAT_MAX + 1];
    char    status[CAMPAIGN_STAT_MAX + 1];   // "alive" "dead" "missing" "retired" "C"
    int16_t missions;
    int16_t score;
    double  dmg;
} CampaignPilot;

// A crater as the blast that made it (game/crater.h): never pixels.
typedef struct {
    int16_t screen;
    uint8_t kind;        // CraterKind
    int16_t x, y, r;
} CampaignCrater;

// THREATENED (version 3): the enemy's counterattack is coming for it. Defend it
// on the next sortie or it falls at the enemy's next turn.
typedef enum { BASE_INTACT, BASE_DESTROYED, BASE_THREATENED } CampaignBaseState;

// An emplacement the player built in a terrain slot on a friendly screen
// (version 3). `x` is the slot's left column.
typedef struct {
    int16_t screen, x;
    bool    destroyed;
} CampaignDefense;

typedef struct {
    int16_t           screen;
    CampaignBaseState state;
} CampaignBase;

typedef struct {
    char           id[CAMPAIGN_ID_MAX + 1];  // "map1": data/maps/<id>.json
    int16_t        front_line;               // screens west of this id are friendly
    int            nbases;
    CampaignBase   bases[CAMPAIGN_MAX_BASES];
    int            nbuildings;
    uint8_t        building_damage[CAMPAIGN_MAX_BUILDINGS];   // 0 = standing
    int16_t        reinforcements;           // enemy helicopters massing (version 3)
    int            ndefenses;
    CampaignDefense defenses[CAMPAIGN_MAX_DEFENSES];
    int            ncraters;
    CampaignCrater craters[CAMPAIGN_MAX_CRATERS];
} CampaignMap;

typedef enum { CAMPAIGN_ONGOING, CAMPAIGN_WON, CAMPAIGN_LOST } CampaignState;

typedef struct {
    char          name[CAMPAIGN_NAME_MAX + 1];
    uint64_t      seed;                  // rng_world's state when it began
    uint64_t      rng_world, rng_play;   // both streams, as of the last save (I-5)
    int32_t       sorties;               // missions flown (practice doesn't count)
    int32_t       survived;              // ...that the pilot came back from
    int32_t       score;                 // points the roster has earned in it
    int16_t       bombs, missiles, megabombs;   // the stockpile: sorties draw on it
    int           noffered;
    int16_t       offered[CAMPAIGN_MAX_OFFERED];   // mission ids on offer this turn
    int32_t       funds;                 // money (version 2)
    int32_t       won;                   // missions won outright
    CampaignState state;
    int16_t       upgrades[CAMPAIGN_UPGRADES];     // chopper upgrade levels, 0..3
    int32_t       enemy_turns;           // turns the enemy has taken (version 3)
    int32_t       depth;                 // endless theatres opened so far (version 4)
    // The generated theatre being fought now, exactly as game/procgen.h wrote
    // it: one JSON object holding a map file, its rules and its operations.
    // Empty when there is none. Frozen: it is never generated again, so the
    // map stays the map the commander learned (VISION §3).
    char          theatre[CAMPAIGN_THEATRE_MAX + 1];
    int           current_map;           // index into maps
    int           nmaps;
    CampaignMap   maps[CAMPAIGN_MAX_MAPS];
    CampaignPilot pilots[CAMPAIGN_PILOTS];
} Campaign;

// What a new campaign starts from, and what a migration fills in for fields an
// older save didn't have.
typedef struct {
    const char *name;
    uint64_t    rng_world, rng_play;
    const char *map_id;
    int16_t     front_line;
    int         nbases;
    int16_t     base_screens[CAMPAIGN_MAX_BASES];
    int         nbuildings;
    // version 2: what the commander starts with (0 = the built-in amounts)
    int32_t     funds;
    int16_t     bombs, missiles, megabombs;
} CampaignDefaults;

// Built-in starting purse and stockpile, for defaults that don't say.
#define CAMPAIGN_START_FUNDS      300
#define CAMPAIGN_START_BOMBS      600
#define CAMPAIGN_START_MISSILES   20
#define CAMPAIGN_START_MEGABOMBS  20

const char *campaign_upgrade_key(int axis);   // "armor", "capacity", "engine"
const char *campaign_state_name(CampaignState s);

// The six pilots the game has always shipped with.
void campaign_default_roster(CampaignPilot out[CAMPAIGN_PILOTS]);

// A fresh campaign: `roster`, or the default roster when NULL.
void campaign_new(Campaign *c, const CampaignDefaults *d, const CampaignPilot *roster);

// The canonical save text (malloc'd, NUL-terminated; *len without the NUL).
// NULL only when out of memory.
char *campaign_write(const Campaign *c, size_t *len);

// Parse a save of any version up to CAMPAIGN_VERSION, migrating it forward.
// *from gets the version the text was written at. Strict: an unknown key, a
// value out of range or a newer version is an error naming the node.
bool campaign_read(const char *text, size_t len, const CampaignDefaults *d,
                   Campaign *c, int *from, char *err, size_t errlen);

// Bring a campaign that holds only what version `from` saved up to
// CAMPAIGN_VERSION, one step at a time. campaign_read() calls it; so does the
// pilots.txt import, whose roster is a version-0 campaign.
bool campaign_migrate(Campaign *c, int from, const CampaignDefaults *d,
                      char *err, size_t errlen);

bool campaign_equal(const Campaign *a, const Campaign *b);

// Randomised write -> read -> write round trips and the format's own checks.
// Prints a summary; returns 0 when everything passed.
int  campaign_selftest(int rounds);
