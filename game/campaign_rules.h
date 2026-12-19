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
// Plain data and arithmetic: no game globals, no files beyond the loader, no
// RNG of its own (the caller passes rng_world's draw in).

#include "campaign.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RULES_MAX_POOL 64

enum { MUNI_BOMBS, MUNI_MISSILES, MUNI_MEGABOMBS, MUNI_COUNT };

typedef struct {
    int  mission;        // mission id (data/missions/)
    int  theatre;        // the screen its objective is on
    bool push;           // won, it moves the front line past the theatre
    int  reward;         // paid on top of the score when won (half when partly done)
} PoolEntry;

typedef struct {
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
    uint64_t  hash;                 // FNV-1a of the file's bytes
} CampaignRules;

// Load and validate data/campaign.json. NULL with `err` naming the node on any
// problem (unknown key, value out of range, a mission listed twice).
CampaignRules *campaign_rules_load(const char *path, char *err, size_t errlen);

const PoolEntry *rules_pool_entry(const CampaignRules *r, int mission);

// Screens of `ids` (the map's screen ids) west of the front line.
int  rules_screens_held(const CampaignMap *m, const int *ids, int nids);

// Is this pool entry on offer with the front line where it is? Push missions
// only while their theatre is still ahead of the line and within reach;
// everything else always.
bool rules_eligible(const CampaignRules *r, const PoolEntry *e, int front_line);

// Draw this turn's offered set into c->offered (c->noffered). One push mission
// first when any is eligible, then the rest from everything eligible, no
// repeats; listed cheapest reward first. `rnd(n)` returns 0..n-1 (rng_world).
void campaign_draw_offers(Campaign *c, const CampaignRules *r, uint16_t (*rnd)(uint16_t));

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
    int16_t returned[MUNI_COUNT];
    int     front_from, front_to;
    bool    won;             // the mission was won outright
    bool    victory;         // ...and that won the map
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
// (offers eligible, funds never negative, the line never retreating). Prints a
// summary; 0 when all of it holds. `mission_ok(id)` says a mission id exists.
int  campaign_sim(const CampaignRules *r, bool (*mission_ok)(int));
