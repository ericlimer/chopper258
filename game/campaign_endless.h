#pragma once
//
// The endless war in the game (Phase 10, issue #12). #included into chopper2.c
// after game/campaign_world.h.
//
// The war is won on the last authored map, and then it isn't over: X at
// COMMAND opens a generated theatre (game/procgen.h), and winning that opens a
// deeper, harder one, as long as the commander can pay for it. A theatre is
// generated once, from a seed drawn from rng_world, and frozen into the save
// (Campaign.theatre). Loading the campaign puts it back into the world through
// the loaders a hand-authored expansion goes through:
//
//   its map          map_load_text, merged into the world (map_merge), its
//                    links checked, its placements checked against the entity
//                    kinds, and its screens added to the terrain model
//   its operations   missions_parse + missions_check, ids clear of every other
//   its rules        rules_add_theatre + check_map_rules: the arc's last map,
//                    but never the one that wins the war
//
// One theatre lives in the world at a time. Going deeper takes the old one out
// (its map, rules and operations) and replaces its CampaignMap with the new
// theatre's: the authored maps stay open and keep needing defending, the old
// theatre is history.
//
// Nothing here runs outside a campaign: no golden ever merges a theatre, so the
// world every recording hashes is the one data/maps/ describes.

#include "procgen.h"
#include "base/json.h"

static const ProcgenConfig *endless_cfg;               // data/endless.json
static char theatre_map_name[CAMPAIGN_ID_MAX + 1];     // the theatre map merged into the world ("" none)

// Startup: the screens theatres use must be free in the world.
bool game_set_endless(const ProcgenConfig *c, char *err, size_t errlen)
{
    int first = procgen_first_screen(c);
    for (int id = first - 1; id <= first + PROCGEN_MAX_SCREENS; id++)
        if (map_owner(world_map, id) >= 0) {
            snprintf(err, errlen, "first_screen: theatres use screens %d-%d (and the open ends either side), "
                     "but screen %d is on %s", first, first + PROCGEN_MAX_SCREENS - 1, id, map_name_of(world_map, id));
            return false;
        }
    for (int id = PROCGEN_FIRST_MISSION; id < PROCGEN_FIRST_MISSION + PROCGEN_MAX_OPS; id++)
        if ((world_missions && mission_by_id(world_missions, id)) || (world_ops && mission_by_id(world_ops, id))) {
            snprintf(err, errlen, "mission ids %d-%d are the theatres' operations, but mission %d is in "
                     "data/missions/ or data/operations/", PROCGEN_FIRST_MISSION,
                     PROCGEN_FIRST_MISSION + PROCGEN_MAX_OPS - 1, id);
            return false;
        }
    endless_cfg = c;
    return true;
}

// Take the theatre (if any) back out of the world.
static void EndlessUninstall(void)
{
    if (camp_rules && camp_rules->generated) camp_rules = camp_root;
    if (camp_root_rw) rules_drop_theatre(camp_root_rw);
    missions_free(theatre_ops);
    theatre_ops = NULL;
    if (theatre_map_name[0]) {
        map_unmerge_last(world_map_rw, theatre_map_name);
        theatre_map_name[0] = 0;
        if (world_terrain_rw) terrain_model_sync(world_terrain_rw);
        EntitiesResize();
    }
}

// Put a frozen theatre into the world (replacing any there). False, with the
// world as it was before any theatre, and `err` saying why, on bad content.
static bool EndlessInstall(const char *text, int depth, char *err, size_t errlen)
{
    EndlessUninstall();
    char jerr[128];
    Json *j = json_parse(text, strlen(text), jerr, sizeof jerr);
    if (!j) { snprintf(err, errlen, "theatre: %s", jerr); return false; }
    const char *ms = NULL, *ts = NULL;
    size_t mn = 0, tn = 0;
    int ops = json_get(j, 0, "operations"), nops = json_len(j, ops);
    const char **texts = NULL;
    size_t *lens = NULL;
    bool ok = json_kind(j, 0) == JSON_OBJECT;
    if (!ok || json_kind(j, json_get(j, 0, "map")) != JSON_OBJECT || json_kind(j, json_get(j, 0, "theatre")) != JSON_OBJECT ||
        json_kind(j, ops) != JSON_ARRAY || nops < 1) {
        snprintf(err, errlen, "theatre: expected an object with \"map\", \"theatre\" and \"operations\"");
        ok = false;
    }
    if (ok) {
        json_span(j, json_get(j, 0, "map"), &ms, &mn);
        json_span(j, json_get(j, 0, "theatre"), &ts, &tn);
        Map *m = map_load_text("theatre map", ms, mn, err, errlen);
        ok = m != NULL;
        if (ok) {
            char name[CAMPAIGN_ID_MAX + 1];
            snprintf(name, sizeof name, "%s", map_name_at(m, 0));
            ok = map_merge(world_map_rw, m, err, errlen);
            if (!ok) map_free(m);
            else snprintf(theatre_map_name, sizeof theatre_map_name, "%s", name);
        }
    }
    ok = ok && map_check_links(world_map, err, errlen);
    ok = ok && EntityCheckPlacements(entity_defs, map_count(world_map) - 1, err, errlen);
    if (ok && (!(world_terrain_rw ? terrain_model_sync(world_terrain_rw) : true) || !EntitiesResize())) {
        snprintf(err, errlen, "out of memory");
        ok = false;
    }
    if (ok) {
        texts = calloc((size_t) nops, sizeof *texts);
        lens = calloc((size_t) nops, sizeof *lens);
        ok = texts && lens;
        if (!ok) snprintf(err, errlen, "out of memory");
        for (int i = 0; ok && i < nops; i++)
            if (json_kind(j, json_at(j, ops, i)) != JSON_OBJECT || !json_span(j, json_at(j, ops, i), &texts[i], &lens[i])) {
                snprintf(err, errlen, "theatre operations[%d]: expected a mission object", i);
                ok = false;
            }
    }
    if (ok) ok = (theatre_ops = missions_parse("theatre operations", texts, lens, nops, err, errlen)) != NULL;
    ok = ok && missions_check(theatre_ops, err, errlen);
    for (int i = 0; ok && i < theatre_ops->n; i++) {
        int id = theatre_ops->m[i].id;
        if ((world_missions && mission_by_id(world_missions, id)) || (world_ops && mission_by_id(world_ops, id))) {
            snprintf(err, errlen, "theatre operation %d has the id of a mission in data/missions/ or data/operations/", id);
            ok = false;
        }
    }
    if (ok) {
        CampaignRules *x = rules_add_theatre(camp_root_rw, ts, tn, depth, err, errlen);
        ok = x != NULL;
        if (ok && strcmp(x->map, theatre_map_name) != 0) {
            snprintf(err, errlen, "theatre: its rules are for \"%s\", its map is \"%s\"", x->map, theatre_map_name);
            ok = false;
        }
        ok = ok && check_map_rules(x, err, errlen);
    }
    free(texts);
    free(lens);
    json_free(j);
    if (!ok) EndlessUninstall();
    return ok;
}

// CampaignPick(): the campaign just loaded may be fighting in a theatre.
static void CampaignEndlessLoad(void)
{
    if (!cur_campaign || !cur_campaign->theatre[0]) return;
    char err[256];
    if (!EndlessInstall(cur_campaign->theatre, cur_campaign->depth, err, sizeof err)) {
        fprintf(stderr, "chopper258: campaign %d's endless theatre doesn't load: %s\n", cur_campaign_slot, err);
        exit(2);
    }
}

// --- going deeper ------------------------------------------------------------

// The theatre on the campaign's last map, if it is fighting in one.
static const CampaignRules *endless_theatre(void) { return rules_theatre(camp_root); }

// Can COMMAND open the next theatre? False with `why` (a hub message) if not.
static bool EndlessReady(char *why, size_t n)
{
    const Campaign *c = cur_campaign;
    if (!endless_cfg || !c || c->state == CAMPAIGN_LOST) { if (why) snprintf(why, n, "There is no more map. The General checked."); return false; }
    if (rules_next_map(camp_root, c)) { if (why) snprintf(why, n, "There is still an authored map to open first."); return false; }
    if (c->state != CAMPAIGN_WON) { if (why) snprintf(why, n, "Win the war first. Then we'll talk."); return false; }
    const CampaignRules *x = endless_theatre();
    if (x) {
        int mi = campaign_map_index(c, x);
        if (mi >= 0 && c->maps[mi].front_line < x->victory_front_line) {
            if (why) snprintf(why, n, "Win %s first: push to screen %d.", x->title, x->victory_front_line);
            return false;
        }
    } else if (c->nmaps >= CAMPAIGN_MAX_MAPS) { if (why) snprintf(why, n, "The General has run out of map tables."); return false; }
    return true;
}

static int EndlessPrice(void) { return endless_cfg ? procgen_open_price(endless_cfg, cur_campaign->depth + 1) : 0; }

// Past the arc: generate the next theatre, freeze it into the campaign and
// send the war there. False, with `msg` saying why and nothing changed.
static bool EndlessGoDeeper(char *msg, size_t n)
{
    Campaign *c = cur_campaign;
    if (!EndlessReady(msg, n)) return false;
    int price = EndlessPrice();
    if (c->funds < price) {
        snprintf(msg, n, "The next theatre costs $%d. You have $%d.", price, (int) c->funds);
        return false;
    }
    uint64_t seed = 0;
    for (int k = 0; k < 4; k++) seed = (seed << 16) | world_random(0xffff);   // ( rng_world, I-5 )
    static char text[CAMPAIGN_THEATRE_MAX + 1];
    int depth = c->depth + 1;
    char err[256];
    if (!procgen_theatre(endless_cfg, seed, depth, text, sizeof text)) {
        snprintf(msg, n, "The map makers ran out of paper. (The theatre is too big for a save.)");
        return false;
    }
    if (!EndlessInstall(text, depth, err, sizeof err)) {
        snprintf(msg, n, "The new theatre won't load: %.100s", err);
        CampaignEndlessLoad();   // ( put the old one back )
        return false;
    }
    campaign_open_theatre(c, camp_root);
    c->depth = depth;
    snprintf(c->theatre, sizeof c->theatre, "%s", text);
    camp_use_map(c->current_map);
    campaign_world_offers(c, camp_root, world_random);
    snprintf(msg, n, "Theatre %d: %s. Nobody has been there. Yet.", depth, camp_rules->title);
    return true;
}

// X at COMMAND, past the arc.
static void Deeper(void)
{
    if (EndlessGoDeeper(hub_msg, sizeof hub_msg)) CampaignSaveRoster();   // ironman
}

// COMMAND's line on the endless war, once the arc is all open (y as hub_arc_line).
static bool hub_endless_line(int y)
{
    if (!endless_cfg || rules_next_map(camp_root, cur_campaign)) return false;
    const CampaignRules *x = endless_theatre();
    if (cur_campaign->state != CAMPAIGN_WON) return false;
    if (EndlessReady(NULL, 0))
        say(8, y, 3, "%s: X goes deeper, $%d.", x ? "Theatre won" : "The war is won", EndlessPrice());
    else if (x)
        say(8, y, 1, "Theatre %d. Push to screen %d to go deeper.", x->depth, x->victory_front_line);
    return true;
}
