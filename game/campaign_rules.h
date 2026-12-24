#pragma once
//
// The campaign layer's rules (Phase 7, issue #9): data/campaign.json.
//
// game/campaign.h is the state a campaign carries from sortie to sortie. This is
// the commander's game that moves it: what a turn offers, what things cost,
// what a sortie pays and how the front line moves. All of it is data (I-6); the
// numbers live in data/campaign.json and data/README.md documents them.
//
// A turn: the hub offers `offers` missions from the map's pool, drawn from
// rng_world (I-5) against the current front line. The commander takes one (the
// rest are forfeit: the next turn draws a fresh set), outfits it from the
// stockpile and flies it. The sortie settles (campaign_settle): the mission's
// score plus its reward when won, a stipend for every screen held, minus a
// replacement chopper when it was lost; unspent rounds go back on the pile. A
// won *push* mission moves the front line past its theatre. The front line
// reaching `victory_front_line` wins the map; no living pilot and no money to
// recruit one loses the campaign.
//
// Phase 8 (issue #10) makes the world take a turn back. After every settled
// sortie the enemy repairs what it holds, its factories mass reinforcements,
// and it may counterattack: the front line gives a screen and the friendly base
// nearest it is threatened. A threatened base is defended by winning a mission
// that "defends" it (one is always offered); left alone, it falls at the next
// enemy turn. A fallen base is retaken by a "recaptures" mission (clear the
// screen, land on its pad, pay). Every base gone loses the campaign. Buildings
// have functions (data/campaign.json "buildings"): bases rearm and repair,
// emplacements shoot, radars watch, factories reinforce. Craters persist as
// compact data, filtered and smoothed by a policy that one value switches off.
//
// Plain data and arithmetic: no game globals, no files beyond the loader, no
// RNG of its own (the caller passes rng_world's draw in).

#include "campaign.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RULES_MAX_POOL 64
#define RULES_MAX_SCREENS 64
#define RULES_MAX_NEEDS 4
#define NO_SCREEN (-1000)  // "none" for a screen field (screen ids are -100..100)

enum { MUNI_BOMBS, MUNI_MISSILES, MUNI_MEGABOMBS, MUNI_COUNT };

typedef struct {
    int  mission;        // mission id (data/missions/ or data/operations/)
    int  theatre;        // the screen its objective is on
    bool push;           // won, it moves the front line past the theatre
    int  reward;         // paid on top of the score when won (half when partly done)
    // Phase 8
    int  needs[RULES_MAX_NEEDS];   // building slots that must stand for it to be offered
    int  nneeds;
    int  defends;        // won, it lifts the threat on this base's screen (NO_SCREEN: none)
    int  recaptures;     // offered only while this base is destroyed; won, retakes it
    bool on_demand;      // offered only when needed (a defends/recaptures operation)
} PoolEntry;

// What a building slot does (data/campaign.json "buildings"). The slots and
// where they are drawn are the original's (game/chopper2.c); the functions are
// data.
typedef enum {
    BLD_TARGET,          // just something to blow up
    BLD_BASE,            // a friendly base: its pad rearms and repairs while it stands
    BLD_EMPLACEMENT,     // a friendly gun: shoots at enemy helicopters on its screen
    BLD_RADAR,           // enemy: emboldens counterattacks. Friendly: COMMAND sees them coming
    BLD_FACTORY,         // enemy: masses reinforcements between sorties
    BLD_FUNCTION_COUNT
} BuildingFunction;

typedef struct {
    int              slot;     // 1-based, as building[] is
    int              screen;
    BuildingFunction fn;
    char             name[24]; // optional: what the screens call it ("Ocale Base")
    char             tag[24];  // Phase 9: a later map's building is the map placement with
                               // this tag (its screen comes from the map); "" on map 1
} BuildingDef;

// I-7: craters persist only through this policy. `persist` false switches the
// whole layer off (nothing kept, nothing drawn back) without touching anything
// else; craters already in a save are left alone, so turning it back on finds
// them again.
typedef struct {
    bool persist;
    int  min_radius;      // smaller craters aren't kept (severity threshold)
    int  max_per_map;     // past this, the oldest go first
    int  smooth_per_turn; // each enemy turn every crater's radius shrinks this much
} CraterPolicy;

typedef struct {
    int repair_chance;            // percent, per destroyed building it holds, per turn
    int repairs_per_turn;
    int reinforce_chance;         // percent, per standing factory it holds, per turn
    int max_reinforcements;
    int raid_size;                // reinforcements that fly out to meet one sortie, at most
    int attack_base;              // percent chance of a counterattack each turn...
    int attack_per_reinforcement; // ...plus this per helicopter massing
    int attack_per_radar;         // ...plus this per radar it holds
    int attack_max;
    int min_front_line;           // the line is never pushed west of this
} EnemyRules;

typedef struct CampaignRules {
    char      map[CAMPAIGN_ID_MAX + 1];
    int32_t   start_funds;
    int16_t   start_stock[MUNI_COUNT];
    int       victory_front_line;   // front line at or past this: the map is won
    int       offers;               // missions offered per turn
    int       push_reach;           // push missions offered up to this many screens past the line
    int       stipend_per_screen;
    int       recruit_price;
    int       replacement_price;    // a chopper lost on a sortie
    int       crate[MUNI_COUNT];    // rounds in one crate
    int       crate_price[MUNI_COUNT];
    int       upgrade_price[CAMPAIGN_UPGRADES][CAMPAIGN_UPGRADE_MAX];   // price of level 1, 2, 3
    int       survival_per_sortie;  // percent chance per sortie flown that a downed pilot lives
    int       survival_max;
    int       npool;
    PoolEntry pool[RULES_MAX_POOL];
    // Phase 8
    int          nbuildings;
    BuildingDef  buildings[CAMPAIGN_MAX_BUILDINGS];   // by slot order
    CraterPolicy craters;
    EnemyRules   enemy;
    int          emplacement_price;   // a new gun in a free slot
    int          repair_price;        // rebuilding a friendly gun or radar
    int          recapture_price;     // paid when a recapture is won
    // Phase 9: the arc. The file's top level is the first map. "expansions" are
    // the maps after it; each one is a copy of everything above with its own
    // map, title, buildings, pool and front lines (and, if it says, enemy).
    char      title[32];            // what COMMAND calls the map ("Ocale to NorthCape")
    int       map_index;            // place in the arc, 0 = the first map
    bool      last_map;             // winning this map wins the campaign
    int       after_wins;           // missions won before it can be opened (0: the first map)
    int       open_price;           // what opening it costs
    int       start_front_line;     // its front line when it opens
    int       nscreens;             // its screen ids, west to east (game_set_campaign_rules)
    int       screens[RULES_MAX_SCREENS];
    int       nmaps;                // first map only: how many maps the arc has
    struct CampaignRules *maps[CAMPAIGN_MAX_MAPS];   // first map only: maps[0] is itself
    uint64_t  hash;                 // FNV-1a of the file's bytes
    // Phase 10: the endless theatre. Not in data/campaign.json: generated
    // (game/procgen.h), frozen in the save and added to the arc at its end
    // while the campaign that owns it is loaded (rules_add_theatre).
    bool      generated;
    int       depth;                // which theatre of the endless war (1, 2, ...)
} CampaignRules;

// Load and validate data/campaign.json. NULL with `err` naming the node on any
// problem (unknown key, value out of range, a mission listed twice).
CampaignRules *campaign_rules_load(const char *path, char *err, size_t errlen);

const PoolEntry *rules_pool_entry(const CampaignRules *r, int mission);

// Every "defends" / "recaptures" in the pool names one of the map's bases.
// (A later map's buildings only get their screens from the map, so the game
// calls this again once it has filled them in.)
bool rules_check_bases(const CampaignRules *r, char *err, size_t errlen);

// --- the arc (Phase 9) -------------------------------------------------------
// `root` is what campaign_rules_load() returned (the first map's rules).

// The rules of the map called `id` ("map2"), or NULL.
const CampaignRules *rules_map(const CampaignRules *root, const char *id);
// The rules of the map whose pool has `mission`, or NULL.
const CampaignRules *rules_for_mission(const CampaignRules *root, int mission);
// The campaign's map that `mr` describes (its index in c->maps), or -1.
int  campaign_map_index(const Campaign *c, const CampaignRules *mr);
// The next map of the arc, not yet opened (NULL: every map is open).
const CampaignRules *rules_next_map(const CampaignRules *root, const Campaign *c);
// Missions won is enough to open it (it may still cost more than the purse).
bool campaign_can_expand(const CampaignRules *root, const Campaign *c);
// Open the next map: pay for it, add it to the campaign with its bases
// standing and its front line where the rules start it, and make it the map
// COMMAND looks at. False (and nothing changes) when it can't be.
bool campaign_expand(Campaign *c, const CampaignRules *root);
// A fresh CampaignMap for `mr`'s map: its bases (its "base" buildings) intact.
void rules_map_init(const CampaignRules *mr, CampaignMap *m);

// --- the endless war (Phase 10) ---------------------------------------------
// A generated theatre's rules: one "expansions" entry as text, read by the same
// code with the same checks, appended to the root's arc as its last map but
// never the map that wins the war (last_map stays with the authored one). Any
// theatre already there is dropped first: the arc holds one at a time. NULL
// (and the arc as it was, minus the old theatre) with `err` on bad rules.
CampaignRules *rules_add_theatre(CampaignRules *root, const char *src, size_t len, int depth,
                                 char *err, size_t errlen);
void           rules_drop_theatre(CampaignRules *root);
// The theatre on the arc now, or NULL.
const CampaignRules *rules_theatre(const CampaignRules *root);
// Send the campaign to the theatre just added: pay its price (never below
// zero), and put its map in place of the last theatre's (a map whose rules are
// gone) or after the authored ones. False when it is already open or there's
// no room.
bool campaign_open_theatre(Campaign *c, const CampaignRules *root);

// This turn's offers for the whole campaign: the newest map's set
// (campaign_draw_offers), then, for every older map, a defence of each base
// under threat and a recapture of each that fell -- the enemy fights on maps
// already left behind (VISION §3). At most `offers` + 1 in all. Leaves
// c->current_map on the newest map.
void campaign_world_offers(Campaign *c, const CampaignRules *root, uint16_t (*rnd)(uint16_t));

// Screens of `ids` (the map's screen ids) west of the front line.
int  rules_screens_held(const CampaignMap *m, const int *ids, int nids);

// Is this pool entry on offer with the front line where it is? Push missions
// only while their theatre is still ahead of the line and within reach;
// everything else always.
bool rules_eligible(const CampaignRules *r, const PoolEntry *e, int front_line);

// ...and with the world as it is (Phase 8): the buildings it needs standing,
// a recapture only while its base is down, an on-demand defence only while its
// base is threatened.
bool rules_offerable(const CampaignRules *r, const Campaign *c, const PoolEntry *e);
// ...on the campaign's map `mi` rather than the current one (Phase 9).
bool rules_offerable_on(const CampaignRules *r, const Campaign *c, int mi, const PoolEntry *e);

// Draw this turn's offered set into c->offered (c->noffered). First a mission
// that defends each threatened base, then one push mission when any is
// eligible, then a recapture for each fallen base, then the rest from
// everything offerable; no repeats; listed cheapest reward first. `rnd(n)`
// returns 0..n-1 (rng_world).
void campaign_draw_offers(Campaign *c, const CampaignRules *r, uint16_t (*rnd)(uint16_t));

// --- the world (Phase 8) ---------------------------------------------------

const char        *rules_function_name(BuildingFunction f);
const BuildingDef *rules_building(const CampaignRules *r, int slot);
// The building slot of the base on `screen`, or 0.
int                rules_base_slot(const CampaignRules *r, int screen);
// What to call a building: its "name", or "the radar on screen 8". `out` holds 40.
const char        *rules_building_name(const BuildingDef *d, char *out, size_t n);
// The base on `screen` by name ("the base on screen N" if it has none).
const char        *rules_base_name(const CampaignRules *r, int screen, char *out, size_t n);
CampaignBase      *campaign_base_at(CampaignMap *m, int screen);
bool               rules_standing(const CampaignMap *m, int slot);
// Screens with a lower id than the front line are friendly.
static inline bool rules_friendly(const CampaignMap *m, int screen) { return screen < m->front_line; }

// Replace the map's craters with `in` (oldest first) as the policy keeps them:
// none below the severity threshold, none wholly inside another on its screen,
// at most max_per_map (newest kept). With persist off the map's craters are
// left exactly as they were. Returns how many are kept.
int  campaign_keep_craters(CampaignMap *m, const CampaignRules *r, const CampaignCrater *in, int n);
void campaign_clear_craters(CampaignMap *m, int screen);

// A base's slot and state move together: destroyed <-> damaged.
void campaign_set_base(CampaignMap *m, const CampaignRules *r, int screen, CampaignBaseState s);

typedef struct {
    int  fallen[CAMPAIGN_MAX_BASES];   // screens of bases that fell (a threat left alone)
    int  nfallen;
    int  repaired[CAMPAIGN_MAX_BUILDINGS];   // slots the enemy rebuilt
    int  nrepaired;
    int  reinforced;          // reinforcements added this turn
    int  reinforcements;      // massing now
    int  attack_chance;       // percent, this turn
    bool attacked;
    int  threatened;          // screen of the base now threatened, or NO_SCREEN
    int  front_from, front_to;
    int  craters_from, craters_to;
    bool defeat;              // ...and that was the last base
} EnemyTurn;

// The enemy's turn, after a sortie is settled. Does nothing once the campaign
// is lost. Draws from `rnd` (rng_world) in a fixed order.
EnemyTurn campaign_enemy_turn(Campaign *c, const CampaignRules *r, uint16_t (*rnd)(uint16_t));

// Phase 9: the enemy's turn on every open map, in arc order, counted as one
// turn. out[i] is map i's. The campaign is lost when every base on every map
// is down.
void campaign_world_turn(Campaign *c, const CampaignRules *root, uint16_t (*rnd)(uint16_t),
                         EnemyTurn out[CAMPAIGN_MAX_MAPS]);

// Percent chance of a counterattack with the world as it is.
int  rules_attack_chance(const CampaignRules *r, const CampaignMap *m);
// Standing radars on friendly screens: COMMAND can see the enemy coming.
bool rules_has_radar(const CampaignRules *r, const CampaignMap *m);

// What a sortie did, as the settlement needs it.
typedef struct {
    int     mission;
    int     hate;            // the General's verdict: 0 done, 1 partly, else not
    int     score;           // mission score (may be negative)
    bool    chopper_lost;
    int16_t returned[MUNI_COUNT];   // unspent rounds coming back to the pile
    int     screens_held;
} SortieReport;

typedef struct {
    int     pay, score_pay, stipend, replacement;   // money in (and out)
    int     recapture_cost;  // paid for a base retaken
    int     relieved;        // the base whose threat was lifted, or NO_SCREEN
    int     recaptured;      // the base retaken, or NO_SCREEN
    int16_t returned[MUNI_COUNT];
    int     front_from, front_to;
    bool    won;             // the mission was won outright
    bool    map_won;         // ...and that carried the line to the map's victory line (Phase 9)
    bool    victory;         // ...and that won the campaign (the last map of the arc)
} Settlement;

// Settle a sortie into the campaign. Funds never go below zero.
Settlement campaign_settle(Campaign *c, const CampaignRules *r, const SortieReport *s);

// No living pilot and no money for a recruit: the campaign is lost. Sets the
// state and returns true the first time.
bool campaign_check_defeat(Campaign *c, const CampaignRules *r);

// Percent chance a pilot who has flown `sorties` before this one walks away
// from a sortie that killed him (outcome only: never read in flight, I-1).
int  rules_survival_chance(const CampaignRules *r, int sorties);

// --campaign-sim: whole campaigns played out on paper against these rules --
// a commander who wins everything must win the map, one who loses everything
// must lose the campaign, and a thousand random ones must keep every rule
// (offers eligible, funds never negative, the line retreating only on the
// enemy's turn and a screen at a time). Phase 8 adds a base taken and retaken,
// a base defended, and the soak: 50 enemy turns with no sorties at all must
// leave a world that is in bounds, has moved, and keeps still once lost.
// Prints a summary; 0 when all of it holds. `mission_ok(id)` says a mission id
// exists.
int  campaign_sim(const CampaignRules *r, bool (*mission_ok)(int));
