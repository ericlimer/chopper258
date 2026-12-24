#pragma once
//
// The campaign layer in the game (Phase 7, issue #9). #included into chopper2.c
// after game/campaign_game.h; the rules it plays by are game/campaign_rules.h
// (data/campaign.json), the state it moves is game/campaign.h.
//
// In normal play the roster screen and SELECT MISSION are gone. TitleScreen()
// opens COMMAND instead (CampaignCommand), and a sortie goes:
//
//   COMMAND   the strategic strip (every screen of the map as one column: its
//             ground, the bases, the front line, the offered missions), the
//             purse, the stockpile, the chopper, and this turn's offered set
//             with each mission's advisory rating and reward. R recruits a
//             pilot, P shows the roster.
//   BRIEFING  the mission's briefing with the outfitting folded in (VISION §3):
//             pick the pilot, draw munitions from the stockpile (and buy
//             crates), buy chopper upgrades, launch.
//   ...the mission flies exactly as it always did, except that every rearm
//      and resupply draws on the stockpile (CampaignRefill) and armor plates
//      soak enemy shells...
//   LEDGER    after the General and the stats: pay, stipend, rounds returned,
//             the front line, and whether the pilot walked away.
//
// A --record golden and its replays never come here (no campaign): they keep
// the roster and SELECT MISSION, so every golden still replays. Pilot stats
// reach nothing in flight (I-1): the only campaign state the sim reads is the
// vehicle (upgrades) and the stockpile.

#include "campaign_rules.h"
#include <stdarg.h>

static const Mission *camp_pick;             // chosen at COMMAND, taken by Start()
static bool    camp_flying;                  // this sortie is a campaign sortie
static int16_t camp_load[MUNI_COUNT];        // what it took off with
static int16_t camp_drawn[MUNI_COUNT];       // ...plus what resupply drew since

static const char *const rating_name[5] = { "", "easy", "regular", "hard", "very hard" };
static char hub_msg[160];                    // shown once on COMMAND's bottom line instead of the keys

static const Missions *world_ops;            // data/operations/ (Phase 8): only COMMAND offers them
static bool EndlessReady(char *why, size_t n);   // game/campaign_endless.h (Phase 10)
static void Deeper(void);
static bool hub_endless_line(int y);
static Missions *theatre_ops;                // the endless theatre's operations (Phase 10), while one is loaded

static int CampaignWorldEnd(void);           // game/campaign_world.h

// A mission COMMAND can offer: one of the twenty-odd, or an operation.
static const Mission *camp_mission(int id)
{
    const Mission *m = world_missions ? mission_by_id(world_missions, id) : NULL;
    if (!m && world_ops) m = mission_by_id(world_ops, id);
    if (!m && theatre_ops) m = mission_by_id(theatre_ops, id);
    return m;
}

static bool camp_mission_ok(int id) { return camp_mission(id) != NULL; }

// Phase 8: the campaign's operations, checked like any mission, and never
// sharing an id with one (the roster's counters and the digest go by id).
bool game_set_operations(const Missions *ops, char *err, size_t errlen)
{
    if (!missions_check(ops, err, errlen)) return false;
    for (int i = 0; i < ops->n; i++)
        if (world_missions && mission_by_id(world_missions, ops->m[i].id)) {
            snprintf(err, errlen, "operation %d has the same id as a mission in data/missions/", ops->m[i].id);
            return false;
        }
    world_ops = ops;
    return true;
}

static int cmp_int(const void *a, const void *b) { return *(const int *) a - *(const int *) b; }

// One map of the arc against the world (Phase 9: every map is checked, and a
// later map's buildings get their screens from their tagged placements).
static bool check_map_rules(CampaignRules *r, char *err, size_t errlen)
{
    const char *mn = r->map;
    bool loaded = false;
    for (int k = 0; k < map_count(world_map); k++) loaded |= strcmp(map_name_at(world_map, k), mn) == 0;
    if (!loaded) {
        snprintf(err, errlen, "%s: no map called \"%s\" in data/maps/", mn, mn);
        return false;
    }
    r->nscreens = 0;
    for (int k = 0; k < map_screen_count(world_map) && r->nscreens < RULES_MAX_SCREENS; k++) {
        int id = map_screen_id(world_map, k);
        const char *owner = map_name_of(world_map, id);
        if (owner && strcmp(owner, mn) == 0) r->screens[r->nscreens++] = id;
    }
    qsort(r->screens, (size_t) r->nscreens, sizeof r->screens[0], cmp_int);
    #define ON_MAP(id) (map_name_of(world_map, (id)) && strcmp(map_name_of(world_map, (id)), mn) == 0)

    if (r->map_index == 0 && r->nbuildings > MapBuildings) {
        snprintf(err, errlen, "buildings: the map has %d building slots, not %d", MapBuildings, r->nbuildings);
        return false;
    }
    for (int i = 0; i < r->nbuildings; i++) {
        BuildingDef *b = &r->buildings[i];
        if (b->tag[0]) {   // ( Phase 9: a map placement is the building )
            int sc = NO_SCREEN;
            const MapEntity *pe = map_entity_by_tag(world_map, b->tag, &sc);
            int16_t kind = pe ? entity_kind(entity_defs, pe->kind) : 0;
            if (!pe || !ON_MAP(sc)) {
                snprintf(err, errlen, "%s: building slot %d: no placement on %s is tagged \"%s\"", mn, b->slot, mn, b->tag);
                return false;
            }
            if (kind < K_LEGACY_END) {
                snprintf(err, errlen, "%s: building slot %d: \"%s\" is a %s; a building must be a data kind", mn,
                         b->slot, b->tag, pe->kind);
                return false;
            }
            b->screen = sc;
        }
        if (!ON_MAP(b->screen)) {
            snprintf(err, errlen, "buildings: slot %d's screen %d isn't a screen of the map", b->slot, b->screen);
            return false;
        }
    }
    if (!rules_check_bases(r, err, errlen)) return false;
    for (int i = 0; i < r->npool; i++) {
        const PoolEntry *e = &r->pool[i];
        if (!camp_mission_ok(e->mission)) {
            snprintf(err, errlen, "pool: mission %d doesn't exist in data/missions/ or data/operations/", e->mission);
            return false;
        }
        if (!ON_MAP(e->theatre)) {
            snprintf(err, errlen, "pool: mission %d's theatre %d isn't a screen of the map", e->mission, e->theatre);
            return false;
        }
    }
    if (r->map_index > 0) {
        if (!ON_MAP(r->start_front_line)) {
            snprintf(err, errlen, "%s: front_line %d isn't a screen of the map", mn, r->start_front_line);
            return false;
        }
        bool base = false;
        for (int i = 0; i < r->nbuildings; i++) base |= r->buildings[i].fn == BLD_BASE;
        if (!base) {
            snprintf(err, errlen, "%s: a map needs a base to take off from", mn);
            return false;
        }
    }
    #undef ON_MAP
    return true;
}

bool game_set_campaign_rules(CampaignRules *r, char *err, size_t errlen)
{
    for (int i = 0; i < r->nmaps; i++)
        if (!check_map_rules(r->maps[i], err, errlen)) return false;
    camp_root = camp_root_rw = r;
    camp_rules = r;
    return true;
}

// The rules of the campaign's map `mi`, made current: what COMMAND shows, what
// a sortie flies over and settles against (Phase 9).
static void camp_use_map(int mi)
{
    if (!cur_campaign || mi < 0 || mi >= cur_campaign->nmaps) return;
    cur_campaign->current_map = mi;
    const CampaignRules *mr = rules_map(camp_root, cur_campaign->maps[mi].id);
    camp_rules = mr ? mr : camp_root;
}

// An offered mission's pool entry, on whichever map it belongs to.
static const PoolEntry *camp_entry(int mission)
{
    const CampaignRules *mr = rules_for_mission(camp_root, mission);
    return mr ? rules_pool_entry(mr, mission) : NULL;
}

int game_campaign_sim(const CampaignRules *r) { return campaign_sim(r, camp_mission_ok); }

static int16_t *camp_pile(int k)
{
    return k == MUNI_BOMBS ? &cur_campaign->bombs : k == MUNI_MISSILES ? &cur_campaign->missiles
                                                                       : &cur_campaign->megabombs;
}

static CampaignMap *camp_map(void) { return &cur_campaign->maps[cur_campaign->current_map]; }

// The current map's screen ids, west to east.
static int camp_screen_ids(int *ids, int max)
{
    int n = 0;
    for (int i = 0; i < camp_rules->nscreens && n < max; i++) ids[n++] = camp_rules->screens[i];
    return n;
}

static int camp_screens_held(void)
{
    int ids[64], n = camp_screen_ids(ids, 64);
    return rules_screens_held(camp_map(), ids, n);
}

// --- in flight -------------------------------------------------------------

// The four places the original handed out ammo (take-off aside): a rearm on a
// pad, a replacement chopper after an eject, the autopilot's pickup, and the
// missiles/mega bombs topped up with each rearm. Outside a campaign sortie this
// is exactly the old assignment (`target`), so every golden is untouched. In
// one, it draws from the stockpile: a rearm (`full`) fills back up to what the
// sortie took off with, the others to the smaller of that and their old value,
// never past what the pile holds, and never taking away what is on board.
int16_t CampaignRefill(int kind, int16_t cur, int16_t target, bool full)
{
    if (!camp_flying) return target;
    int16_t want = full ? camp_load[kind] : (target < camp_load[kind] ? target : camp_load[kind]);
    if (cur >= want) return cur;
    int16_t *pile = camp_pile(kind);
    int16_t take = (int16_t) (want - cur) < *pile ? (int16_t) (want - cur) : *pile;
    *pile = (int16_t) (*pile - take);
    camp_drawn[kind] = (int16_t) (camp_drawn[kind] + take);
    return (int16_t) (cur + take);
}

// Start(): take the mission COMMAND picked. False when there isn't one (no
// campaign): SELECT MISSION picks it, as it always did.
bool CampaignTakeMission(void)
{
    camp_flying = false;
    if (!cur_campaign || !camp_pick) return false;
    cur_mission = camp_pick;
    camp_pick = NULL;
    camp_flying = true;
    return true;
}

// Start(), after the loadout: the vehicle this sortie flies and what it carries.
void CampaignSortieBegin(void)
{
    chopper_def = vehicle_stock();
    armor_left = 0;
    if (!camp_flying) return;
    chopper_def = vehicle_upgraded(cur_campaign->upgrades);
    armor_left = chopper_def.armor;
    ammo = camp_load[MUNI_BOMBS];
    ammo2 = camp_load[MUNI_MISSILES];
    ammo3 = camp_load[MUNI_MEGABOMBS];
    memcpy(camp_drawn, camp_load, sizeof camp_drawn);
}

// --- drawing helpers -------------------------------------------------------

static void say(int x, int y, int ink, const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    setcolor((uint16_t) ink);
    outtextxy((int16_t) x, (int16_t) y, buf);
}

static void hub_wipe(int x1, int y1, int x2, int y2)
{
    setfillstyle(1, 0);
    bar((int16_t) x1, (int16_t) y1, (int16_t) x2, (int16_t) y2);
}

// The bottom line: what the keys do here, or what just went wrong.
static void hub_prompt(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    fit_text(buf, 306);
    hub_wipe(4, 189, 315, 199);
    setcolor(2);
    outtextxy(6, 190, buf);
}

static const char *plural(int n, const char *one, const char *many) { return n == 1 ? one : many; }

// --- the strategic strip -----------------------------------------------------
// One column per screen, west to east: its ground in miniature (the terrain
// model's heights), bases as flags (struck through when destroyed), enemy sky
// stippled, the front line as a vertical rule, and under each offered mission's
// theatre the key that picks it.

static void hub_strip(int top, int h)
{
    int ids[64], n = camp_screen_ids(ids, 64);
    if (n == 0) return;
    int colw = 304 / n, x0 = 8 + (304 - colw * n) / 2;
    const CampaignMap *m = camp_map();
    int fx = x0 + colw * n;

    setcolor(3);
    rectangle((int16_t) (x0 - 1), (int16_t) (top - 1), (int16_t) (x0 + colw * n), (int16_t) (top + h));
    for (int i = 0; i < n; i++) {
        int id = ids[i], cx = x0 + i * colw, ground_mid = top + h - 1;
        bool hostile = id >= m->front_line;
        if (hostile && fx > cx) fx = cx;
        for (int k = 0; k < colw; k++) {
            int tx = (2 * k + 1) * 320 / (2 * colw);
            int gh = terrain_height(world_terrain, id, tx);
            int gy = gh >= TERRAIN_NO_GROUND ? top + h : top + gh * h / 200;
            if (gy < top + h) {
                setcolor(1);
                line((int16_t) (cx + k), (int16_t) gy, (int16_t) (cx + k), (int16_t) (top + h - 1));
            }
            if (hostile && (k % 4) == 2)
                for (int yy = top + 3 + (i % 2) * 2; yy < gy - 2; yy += 4) putpixel((int16_t) (cx + k), (int16_t) yy, 2);
            if (k == colw / 2) ground_mid = gy;
        }
        for (int b = 0; b < m->nbases; b++) {
            if (m->bases[b].screen != id) continue;
            int px = cx + colw / 2, gy = ground_mid > top + h - 1 ? top + h - 1 : ground_mid;
            setcolor(3);
            line((int16_t) px, (int16_t) (gy - 9), (int16_t) px, (int16_t) (gy - 1));
            line((int16_t) px, (int16_t) (gy - 9), (int16_t) (px + 4), (int16_t) (gy - 7));
            line((int16_t) (px + 4), (int16_t) (gy - 7), (int16_t) px, (int16_t) (gy - 5));
            if (m->bases[b].state == BASE_DESTROYED) {
                line((int16_t) (px - 3), (int16_t) (gy - 10), (int16_t) (px + 5), (int16_t) (gy - 2));
                line((int16_t) (px + 5), (int16_t) (gy - 10), (int16_t) (px - 3), (int16_t) (gy - 2));
            } else if (m->bases[b].state == BASE_THREATENED) {   // ( Phase 8: under attack )
                line((int16_t) (px + 2), (int16_t) (gy - 16), (int16_t) (px + 2), (int16_t) (gy - 13));
                putpixel((int16_t) (px + 2), (int16_t) (gy - 11), 3);
            }
        }
        for (int d = 0; d < m->ndefenses; d++) {   // ( Phase 8: emplacements, a dot on the ground )
            if (m->defenses[d].screen != id || m->defenses[d].destroyed) continue;
            int px = cx + m->defenses[d].x * colw / 320, gy = ground_mid > top + h - 1 ? top + h - 1 : ground_mid;
            putpixel((int16_t) px, (int16_t) (gy - 1), 3);
            putpixel((int16_t) (px + 1), (int16_t) (gy - 1), 3);
        }
    }
    // the front line
    setcolor(3);
    line((int16_t) fx, (int16_t) (top - 4), (int16_t) fx, (int16_t) (top + h + 3));
    line((int16_t) (fx - 1), (int16_t) (top - 4), (int16_t) (fx - 1), (int16_t) (top + h + 3));

    // the offered missions, by theatre
    hub_wipe(3, top + h + 1, 316, top + h + 11);
    for (int k = 0; k < cur_campaign->noffered && cur_campaign->state != CAMPAIGN_LOST; k++) {
        const PoolEntry *e = rules_pool_entry(camp_rules, cur_campaign->offered[k]);   // ( this map's only )
        if (!e) continue;
        for (int i = 0; i < n; i++) {
            if (ids[i] != e->theatre) continue;
            int before = 0, same = 0;   // offers sharing a theatre sit side by side
            for (int q = 0; q < cur_campaign->noffered; q++) {
                const PoolEntry *o = rules_pool_entry(camp_rules, cur_campaign->offered[q]);
                if (!o || o->theatre != e->theatre) continue;
                same++;
                before += q < k;
            }
            int x = x0 + i * colw + colw / 2 - 3 * same + 6 * before;
            say(x, top + h + 2, 2, "%d", k + 1);
        }
    }
}

// --- the roster, recruits ----------------------------------------------------

static int camp_alive_count(void)
{
    int n = 0;
    for (int i = 1; i <= CAMPAIGN_PILOTS; i++) n += pstreq(t_pilot[i].status, "alive");
    return n;
}

static void RosterView(void)
{
    cleardevice();
    settextstyle(2, 0, 4);
    setcolor(3);
    rectangle(2, 2, 317, 197);
    say(8, 6, 2, "ROSTER   name, rank, status, sorties, points");
    for (int i = 1; i <= CAMPAIGN_PILOTS; i++) {
        const struct pilottype *p = &t_pilot[i];
        const char *st = p->status + 1;
        if (strcmp(st, "missing") == 0) st = "missing in action";
        else if (strcmp(st, "C") == 0) st = "contaminated";
        int y = 6 + i * 24;
        say(8, y, 1, "%d) %s", i, p->name + 1);
        say(150, y, 1, "%s", p->rank + 1);
        say(20, y + 10, 2, "%s, %d %s, %d %s", st, p->totalmissions, plural(p->totalmissions, "sortie", "sorties"),
            p->totalscore, plural(p->totalscore, "point", "points"));
        if (pstreq(p->status, "alive"))
            say(230, y, 2, "%d%% to walk", rules_survival_chance(camp_rules, p->totalmissions));
    }
    hub_prompt("Any key: back.  Walk: his odds of surviving a crash.");
    if (readkey() == 27) return;
}

// Type a name, up to 15 letters. False on Esc.
static bool type_name(char *out, int max, int x, int y)
{
    int n = 0;
    out[0] = 0;
    for (;;) {
        hub_wipe(x, y, 315, y + 9);
        say(x, y, 1, "%s_", out);
        char k = readkey();
        if (k == 27) return false;
        if (k == 13) { if (n > 0) return true; continue; }
        if (k == 8 || k == 83 || k == 75) { if (n > 0) out[--n] = 0; continue; }
        if (n < max && (unsigned char) k >= 32 && (unsigned char) k < 127) { out[n++] = k; out[n] = 0; }
    }
}

// R at COMMAND: a fresh Private into the first slot nobody alive holds.
static void Recruit(void)
{
    int slot = 0;
    for (int i = 1; i <= CAMPAIGN_PILOTS && !slot; i++) if (!pstreq(t_pilot[i].status, "alive")) slot = i;
    if (!slot) { snprintf(hub_msg, sizeof hub_msg, "The roster is full. Six living pilots is the limit."); return; }
    if (cur_campaign->funds < camp_rules->recruit_price) {
        snprintf(hub_msg, sizeof hub_msg, "A recruit costs $%d. You have $%d.", camp_rules->recruit_price,
                 (int) cur_campaign->funds);
        return;
    }
    hub_prompt("Recruit for $%d, into slot %d (%s). Name, then ENTER:", camp_rules->recruit_price, slot,
               t_pilot[slot].name + 1);
    char name[16];
    hub_wipe(4, 177, 315, 188);
    if (!type_name(name, 15, 6, 178)) { snprintf(hub_msg, sizeof hub_msg, "Nobody recruited."); return; }
    init_pilot(&t_pilot[slot], name, 0, 0, 0.0, "alive", "Private");
    cur_campaign->funds -= camp_rules->recruit_price;
    CampaignSaveRoster();
    snprintf(hub_msg, sizeof hub_msg, "%s has signed up. He has no idea what for.", name);
}

// --- the world, at COMMAND (Phase 8) ----------------------------------------

// One line under the purse: a base under threat, else a fallen one, else what
// a radar can see of the enemy (or that nothing can).
static void hub_world_line(int y)
{
    const CampaignMap *m = camp_map();
    char name[40];
    // ( Phase 9: a threat or a loss on any open map, this one first )
    for (int pass = 0; pass < 2; pass++)
        for (int q = 0; q < cur_campaign->nmaps; q++) {
            int mi = (cur_campaign->current_map + q) % cur_campaign->nmaps;
            const CampaignMap *om = &cur_campaign->maps[mi];
            const CampaignRules *mr = rules_map(camp_root, om->id);
            if (!mr) continue;
            for (int b = 0; b < om->nbases; b++)
                if (om->bases[b].state == (pass == 0 ? BASE_THREATENED : BASE_DESTROYED)) {
                    say(8, y, 3, pass == 0 ? "%s is under attack. Defend it or lose it."
                                           : "%s has fallen. A recapture is on offer.",
                        rules_base_name(mr, om->bases[b].screen, name, sizeof name));
                    return;
                }
        }
    if (rules_has_radar(camp_rules, m))
        say(8, y, 2, "Radar: %d enemy %s massing, %d%% chance they attack.", m->reinforcements,
            plural(m->reinforcements, "helicopter", "helicopters"), rules_attack_chance(camp_rules, m));
    else
        say(8, y, 2, "No radar of ours. The enemy's plans are anyone's guess.");
}

// Phase 9: one line on the next map of the arc: when it opens, and for what.
static void hub_arc_line(int y)
{
    const CampaignRules *x = rules_next_map(camp_root, cur_campaign);
    if (!x && hub_endless_line(y)) return;
    if (!x) {
        if (camp_root->nmaps > 1) say(8, y, 1, "Every map is open. Win %s to win the war.", camp_root->maps[camp_root->nmaps - 1]->title[0] ? camp_root->maps[camp_root->nmaps - 1]->title : "the last one");
        return;
    }
    const char *t = x->title[0] ? x->title : x->map;
    if (cur_campaign->won < x->after_wins)
        say(8, y, 1, "Next: %s, after %d won (%d so far).", t, x->after_wins, (int) cur_campaign->won);
    else
        say(8, y, 3, "%s is open to us: X sends the war there, $%d.", t, x->open_price);
}

// X at COMMAND (Phase 9): open the next map of the arc. Phase 10: past the
// arc, go deeper into the endless war.
static void Expand(void)
{
    const CampaignRules *x = rules_next_map(camp_root, cur_campaign);
    if (!x) { Deeper(); return; }
    if (!campaign_can_expand(camp_root, cur_campaign)) {
        snprintf(hub_msg, sizeof hub_msg, "Win %d missions first. You have won %d.", x->after_wins, (int) cur_campaign->won);
        return;
    }
    if (cur_campaign->funds < x->open_price) {
        snprintf(hub_msg, sizeof hub_msg, "Opening %s costs $%d. You have $%d.", x->title[0] ? x->title : x->map,
                 x->open_price, (int) cur_campaign->funds);
        return;
    }
    campaign_expand(cur_campaign, camp_root);
    camp_use_map(cur_campaign->current_map);
    campaign_world_offers(cur_campaign, camp_root, world_random);
    CampaignSaveRoster();   // ironman
    snprintf(hub_msg, sizeof hub_msg, "The war moves to %s. Hold the old map too.",
             x->title[0] ? x->title : x->map);
}

// B at COMMAND: rebuild a friendly gun or radar, repair an emplacement, or put
// a new one in a free terrain slot on a friendly screen (Phase 3's slots).
enum { BUILD_REBUILD, BUILD_REPAIR, BUILD_NEW };
typedef struct {
    int  what, index, screen, x, price;
    char label[64];
} BuildOption;

static int build_options(BuildOption *o, int max)
{
    CampaignMap *m = camp_map();
    int n = 0;
    char name[40];
    for (int i = 0; i < camp_rules->nbuildings && n < max; i++) {
        const BuildingDef *d = &camp_rules->buildings[i];
        if ((d->fn != BLD_EMPLACEMENT && d->fn != BLD_RADAR) || !rules_friendly(m, d->screen) ||
            rules_standing(m, d->slot)) continue;
        o[n] = (BuildOption) { BUILD_REBUILD, d->slot, d->screen, 0, camp_rules->repair_price, "" };
        snprintf(o[n].label, sizeof o[n].label, "Rebuild %s", rules_building_name(d, name, sizeof name));
        n++;
    }
    for (int k = 0; k < m->ndefenses && n < max; k++) {
        if (!m->defenses[k].destroyed || !rules_friendly(m, m->defenses[k].screen)) continue;
        o[n] = (BuildOption) { BUILD_REPAIR, k, m->defenses[k].screen, m->defenses[k].x, camp_rules->repair_price, "" };
        snprintf(o[n].label, sizeof o[n].label, "Repair the emplacement on screen %d", m->defenses[k].screen);
        n++;
    }
    int ids[64], nid = camp_screen_ids(ids, 64);
    for (int i = nid - 1; i >= 0 && n < max && m->ndefenses < CAMPAIGN_MAX_DEFENSES; i--) {   // nearest the front first
        if (!rules_friendly(m, ids[i])) continue;
        int xs[32], ns = terrain_slots(world_terrain, ids[i], xs, 32);
        for (int s = 0; s < ns; s++) {
            bool used = false;
            for (int k = 0; k < m->ndefenses; k++) used |= m->defenses[k].screen == ids[i] && m->defenses[k].x == xs[s];
            if (used) continue;
            o[n] = (BuildOption) { BUILD_NEW, 0, ids[i], xs[s], camp_rules->emplacement_price, "" };
            snprintf(o[n].label, sizeof o[n].label, "New emplacement on screen %d", ids[i]);
            n++;
            break;   // one offer per screen
        }
    }
    return n;
}

static void BuildScreen(void)
{
    BuildOption opt[8];
    for (;;) {
        int n = build_options(opt, 8);
        setgraphmode(3);
        cleardevice();
        settextstyle(2, 0, 4);
        setcolor(3);
        rectangle(2, 2, 317, 197);
        say(8, 6, 2, "BUILD   friendly screens only");
        char funds[24];
        snprintf(funds, sizeof funds, "$%d", (int) cur_campaign->funds);
        say(312 - text_measure(4, funds), 6, 3, "%s", funds);
        say(8, 20, 1, "Guns shoot at enemy helicopters on their screen.");
        say(8, 30, 1, "Blown apart, a gun is lost until it's repaired.");
        if (n == 0) say(16, 50, 1, "Nothing to build: every slot behind the line is taken.");
        for (int i = 0; i < n; i++) {
            say(12, 50 + i * 12, 1, "%d) %s", i + 1, opt[i].label);
            say(260, 50 + i * 12, 2, "$%d", opt[i].price);
        }
        if (hub_msg[0]) { hub_prompt("%s", hub_msg); hub_msg[0] = 0; }
        else hub_prompt(n ? "1-%d build   Esc back" : "Esc back", n);
        char k = readkey();
        if (k == 27) return;
        if (k < '1' || k >= '1' + n) continue;
        BuildOption *b = &opt[k - '1'];
        if (cur_campaign->funds < b->price) {
            snprintf(hub_msg, sizeof hub_msg, "That's $%d. You have $%d.", b->price, (int) cur_campaign->funds);
            continue;
        }
        CampaignMap *m = camp_map();
        cur_campaign->funds -= b->price;
        if (b->what == BUILD_REBUILD) m->building_damage[b->index - 1] = 0;
        else if (b->what == BUILD_REPAIR) m->defenses[b->index].destroyed = false;
        else m->defenses[m->ndefenses++] = (CampaignDefense) { (int16_t) b->screen, (int16_t) b->x, false };
        campaign_clear_craters(m, b->screen);   // ( the site is cleared to build on )
        CampaignSaveRoster();   // ironman: what's bought is bought
        snprintf(hub_msg, sizeof hub_msg, "Done. $%d left.", (int) cur_campaign->funds);
    }
}

// --- COMMAND -----------------------------------------------------------------

static void hub_draw(int sel)
{
    Campaign *c = cur_campaign;
    const CampaignMap *m = camp_map();
    cleardevice();
    settextstyle(2, 0, 4);
    setcolor(3);
    rectangle(2, 2, 317, 197);
    say(8, 4, 2, "COMMAND   %s", c->name);
    char funds[24];
    snprintf(funds, sizeof funds, "$%d", (int) c->funds);
    say(312 - text_measure(4, funds), 4, 3, "%s", funds);

    if (camp_rules->generated)   // ( Phase 10: a theatre of the endless war )
        say(8, 12, 1, "Theatre %d: %s", camp_rules->depth, camp_rules->title);
    else if (camp_root->nmaps > 1)   // ( Phase 9: which map of the arc this is )
        say(8, 12, 1, "%d/%d %s", camp_rules->map_index + 1, camp_root->nmaps - (rules_theatre(camp_root) ? 1 : 0),
            camp_rules->title[0] ? camp_rules->title : camp_rules->map);
    hub_strip(22, 36);

    int held = camp_screens_held();
    if (m->front_line >= camp_rules->victory_front_line)
        say(8, 71, 1, "Front line: screen %d. The map is won.", m->front_line);
    else
        say(8, 71, 1, "Front line: screen %d. Push it to %d to win the map.", m->front_line,
            camp_rules->victory_front_line);
    say(8, 80, 1, "Held: %d screens, paying $%d a sortie.", held, held * camp_rules->stipend_per_screen);
    say(8, 89, 1, "Stock: %d bombs, %d missiles, %d mega bombs.", c->bombs, c->missiles, c->megabombs);
    say(8, 98, 1, "Armor %d, capacity %d, engine %d.  %d %s alive.", c->upgrades[0], c->upgrades[1],
        c->upgrades[2], camp_alive_count(), plural(camp_alive_count(), "pilot", "pilots"));
    hub_world_line(107);
    hub_arc_line(116);

    if (c->state == CAMPAIGN_LOST) {
        bool bases_left = false;
        for (int i = 0; i < m->nbases; i++) bases_left |= m->bases[i].state != BASE_DESTROYED;
        say(8, 124, 3, "CAMPAIGN LOST");
        say(8, 136, 1, bases_left || m->nbases == 0 ? "No pilots left, and no money to hire one."
                                                   : "Every base is gone. There is nowhere to land.");
        say(8, 146, 1, "The General has taken up gardening.");
        hub_prompt("P roster   Esc quit");
        return;
    }
    say(8, 126, 2, c->state == CAMPAIGN_WON ? "OFFERED (the war is won; the missions aren't)"
                                             : "OFFERED (taking one forfeits the others)");
    for (int k = 0; k < c->noffered; k++) {
        const Mission *ms = camp_mission(c->offered[k]);
        const PoolEntry *e = camp_entry(c->offered[k]);
        if (!ms || !e) continue;
        int y = 137 + k * 11;
        int d = ms->advisory_difficulty >= 1 && ms->advisory_difficulty <= 4 ? ms->advisory_difficulty : 0;
        const char *id = ms->name;
        while (*id && (*id < '0' || *id > '9')) id++;   // "MISSION  7A" -> "7A"
        if (!*id) id = "OP";                            // ( an operation: "RECAPTURE OCALE" )
        const char *verb = strncmp(ms->verb, "base_", 5) == 0 ? ms->verb + 5 : ms->verb;
        say(12, y, 1, "%d)", k + 1);
        say(28, y, 1, "%s", id);
        say(56, y, 1, "%s", verb);
        say(152, y, 2, "%s", rating_name[d]);
        say(212, y, 1, "$%d", e->reward);
        if (e->push) say(244, y, 3, "PUSH");
        else if (e->recaptures != NO_SCREEN) say(244, y, 3, "RETAKE");
        else if (e->defends != NO_SCREEN) {
            const CampaignRules *mr = rules_for_mission(camp_root, c->offered[k]);
            int mi = campaign_map_index(c, mr);
            CampaignBase *b = mi >= 0 ? campaign_base_at(&c->maps[mi], e->defends) : NULL;
            if (b && b->state == BASE_THREATENED) say(244, y, 3, "DEFEND");
        }
        say(282, y, 1, "s%d", e->theatre);
        if (k == sel) { setcolor(3); rectangle(8, (int16_t) (y - 2), 312, (int16_t) (y + 9)); }
    }
    if (hub_msg[0]) { hub_prompt("%s", hub_msg); hub_msg[0] = 0; }
    else if (campaign_can_expand(camp_root, c))
        hub_prompt("1-%d brief  X expand  B build  R hire  P roster  Esc", c->noffered);
    else if (EndlessReady(NULL, 0))
        hub_prompt("1-%d brief  X deeper  B build  R hire  P roster  Esc", c->noffered);
    else hub_prompt("1-%d brief  B build  R hire $%d  P roster  Esc quit", c->noffered, camp_rules->recruit_price);
}

// Returns the offer picked (0-based).
static int HubScreen(void)
{
    int sel = 0;
    setgraphmode(3);
    hub_draw(sel);
    for (;;) {
        char k = readkey();
        bool lost = cur_campaign->state == CAMPAIGN_LOST;
        int pick = -1;
        if (k == 27) Shutdown();
        else if (k == 'p' || k == 'P') { RosterView(); hub_draw(sel); }
        else if (lost) continue;
        else if (k == 'r' || k == 'R') { Recruit(); hub_draw(sel); }
        else if (k == 'b' || k == 'B') { BuildScreen(); setgraphmode(3); hub_draw(sel); }
        else if (k == 'x' || k == 'X') { Expand(); sel = 0; hub_draw(sel); }
        else if (k == 72 && sel > 0) { sel--; hub_draw(sel); }
        else if (k == 80 && sel < cur_campaign->noffered - 1) { sel++; hub_draw(sel); }
        else if (k == 13) pick = sel;
        else if (k >= '1' && k < '1' + cur_campaign->noffered) pick = k - '1';
        if (pick >= 0) {
            if (camp_alive_count() == 0) {
                hub_prompt("Nobody left to fly it. R recruits a pilot for $%d.", camp_rules->recruit_price);
                continue;
            }
            hub_msg[0] = 0;
            return pick;
        }
    }
}

// --- BRIEFING: the mission, and outfitting it --------------------------------

enum { ROW_PILOT, ROW_BOMBS, ROW_MISSILES, ROW_MEGABOMBS, ROW_UPGRADE, ROW_LAUNCH, ROW_COUNT };
#define ROW_Y(r) (122 + (r) * 11)

typedef struct {
    const Mission   *m;
    const PoolEntry *e;
    int              pilot;           // 1..6
    int              axis;            // which upgrade the UPGRADE row points at
    int16_t          load[MUNI_COUNT];
} Outfit;

static int16_t muni_max(int k)
{
    VehicleDef v = vehicle_upgraded(cur_campaign->upgrades);
    return k == MUNI_BOMBS ? v.bombs : k == MUNI_MISSILES ? v.missiles : v.megabombs;
}

static void clamp_load(Outfit *o, int k)
{
    int16_t hi = muni_max(k) < *camp_pile(k) ? muni_max(k) : *camp_pile(k);
    if (o->load[k] > hi) o->load[k] = hi;
    if (o->load[k] < 0) o->load[k] = 0;
}

static const char *const muni_label[MUNI_COUNT] = { "BOMBS", "MISSILES", "MEGA BOMBS" };

static void outfit_row(const Outfit *o, int row, bool sel)
{
    int y = ROW_Y(row);
    hub_wipe(3, y - 1, 316, y + 9);
    if (sel) say(5, y, 3, ">");
    if (row == ROW_PILOT) {
        const struct pilottype *p = &t_pilot[o->pilot];
        say(12, y, 2, "PILOT");
        say(80, y, 1, "%s, %s, %d %s", p->name + 1, p->rank + 1, p->totalmissions,
            plural(p->totalmissions, "sortie", "sorties"));
    } else if (row >= ROW_BOMBS && row <= ROW_MEGABOMBS) {
        int k = row - ROW_BOMBS;
        say(12, y, 2, "%s", muni_label[k]);
        say(80, y, 1, "%d", o->load[k]);
        say(110, y, 1, "stock %d", *camp_pile(k));
        say(176, y, 1, "max %d", muni_max(k));
        say(232, y, 2, "+%d for $%d", camp_rules->crate[k], camp_rules->crate_price[k]);
    } else if (row == ROW_UPGRADE) {
        static const int ax[CAMPAIGN_UPGRADES] = { 80, 130, 200 };
        say(12, y, 2, "UPGRADE");
        for (int a = 0; a < CAMPAIGN_UPGRADES; a++)
            say(ax[a], y, a == o->axis ? 3 : 1, "%s %d", upgrade_name(a), cur_campaign->upgrades[a]);
        int l = cur_campaign->upgrades[o->axis];
        if (l < CAMPAIGN_UPGRADE_MAX) say(262, y, 2, "$%d", camp_rules->upgrade_price[o->axis][l]);
        else say(262, y, 2, "max");
    } else {
        say(12, y, 3, "LAUNCH");
    }
}

static void outfit_help(const Outfit *o, int row)
{
    if (row == ROW_PILOT) hub_prompt("LEFT/RIGHT: who flies it.   Esc: back");
    else if (row <= ROW_MEGABOMBS) hub_prompt("LEFT/RIGHT: how many to take.   ENTER: buy a crate");
    else if (row == ROW_UPGRADE) {
        int l = cur_campaign->upgrades[o->axis];
        if (l >= CAMPAIGN_UPGRADE_MAX) hub_prompt("LEFT/RIGHT: which.  The %s is as good as it gets.", upgrade_name(o->axis));
        else hub_prompt("ENTER: %s %d for $%d (%s)", upgrade_name(o->axis), l + 1,
                        camp_rules->upgrade_price[o->axis][l], upgrade_effect(o->axis));
    }
    else hub_prompt("ENTER: fly it.   Unspent rounds come back with the chopper.");
}

static void outfit_funds(void)
{
    char funds[24];
    snprintf(funds, sizeof funds, "$%d", (int) cur_campaign->funds);
    hub_wipe(250, 1, 316, 10);
    say(312 - text_measure(4, funds), 2, 3, "%s", funds);
}

static void outfit_draw(const Outfit *o, int sel)
{
    static const TextStyle body = { 4, 1, -8, TEXT_LEFT };
    cleardevice();
    settextstyle(2, 0, 4);
    int d = o->m->advisory_difficulty >= 1 && o->m->advisory_difficulty <= 4 ? o->m->advisory_difficulty : 0;
    char title[96];
    snprintf(title, sizeof title, "%s : %s, %s", o->m->name, o->m->verb, rating_name[d]);
    if (text_measure(4, title) > 240)   // ( Phase 8: an operation's long name: drop the verb )
        snprintf(title, sizeof title, "%s : %s", o->m->name, rating_name[d]);
    say(6, 2, 2, "%s", title);
    outfit_funds();
    // the briefing, in a box as tall as it needs (it wraps itself, fact 16)
    int lines = text_line_count(4, 304, o->m->briefing);
    int bottom = 12 + 8 + lines * 8;
    if (bottom > 104) bottom = 104;
    setcolor(3);
    rectangle(2, 12, 317, (int16_t) bottom);
    text_box(8, 15, 304, bottom - 16, &body, o->m->briefing);
    if (o->e->recaptures != NO_SCREEN)
        say(6, bottom + 3, 2, "Screen %d.  Retaking it costs $%d when you land.", o->e->theatre,
            camp_rules->recapture_price);
    else
        say(6, bottom + 3, 2, "Screen %d.  Reward $%d%s", o->e->theatre, o->e->reward,
            o->e->push && cur_campaign->state == CAMPAIGN_ONGOING ? ", and the front line moves." : ".");
    for (int r = 0; r < ROW_COUNT; r++) outfit_row(o, r, r == sel);
    outfit_help(o, sel);
}

static bool buy(int price)
{
    if (cur_campaign->funds < price) {
        hub_prompt("That's $%d. You have $%d.", price, (int) cur_campaign->funds);
        return false;
    }
    cur_campaign->funds -= price;
    return true;
}

// True: launch, with the pilot in *pilnum and the loads in camp_load.
static bool OutfitScreen(const Mission *m, const PoolEntry *e, int16_t *pilnum)
{
    Outfit o = { m, e, 0, 0, { 0 } };
    for (int i = 1; i <= CAMPAIGN_PILOTS && !o.pilot; i++) if (pstreq(t_pilot[i].status, "alive")) o.pilot = i;
    if (!o.pilot) return false;
    for (int k = 0; k < MUNI_COUNT; k++) { o.load[k] = muni_max(k); clamp_load(&o, k); }

    int sel = ROW_LAUNCH;
    setgraphmode(3);
    outfit_draw(&o, sel);
    for (;;) {
        char k = readkey();
        int was = sel;
        bool redraw_row = false, bought = false;
        if (k == 27) return false;
        else if (k == 72) sel = sel > 0 ? sel - 1 : ROW_COUNT - 1;
        else if (k == 80) sel = sel < ROW_COUNT - 1 ? sel + 1 : 0;
        else if (k == 75 || k == 77) {
            int dir = k == 77 ? 1 : -1;
            if (sel == ROW_PILOT) {
                for (int step = 1; step <= CAMPAIGN_PILOTS; step++) {
                    int p = (o.pilot - 1 + dir * step + 2 * CAMPAIGN_PILOTS) % CAMPAIGN_PILOTS + 1;
                    if (pstreq(t_pilot[p].status, "alive")) { o.pilot = p; break; }
                }
            } else if (sel >= ROW_BOMBS && sel <= ROW_MEGABOMBS) {
                int q = sel - ROW_BOMBS;
                o.load[q] = (int16_t) (o.load[q] + dir * (q == MUNI_BOMBS ? 10 : 1));
                clamp_load(&o, q);
            } else if (sel == ROW_UPGRADE) {
                o.axis = (o.axis + dir + CAMPAIGN_UPGRADES) % CAMPAIGN_UPGRADES;
                outfit_help(&o, sel);
            }
            redraw_row = true;
        } else if (k == 13 || k == 'l' || k == 'L') {
            if (sel == ROW_LAUNCH || k != 13) break;
            if (sel >= ROW_BOMBS && sel <= ROW_MEGABOMBS) {
                int q = sel - ROW_BOMBS;
                if (buy(camp_rules->crate_price[q])) {
                    int16_t *pile = camp_pile(q);
                    long v = (long) *pile + camp_rules->crate[q];
                    *pile = (int16_t) (v > INT16_MAX ? INT16_MAX : v);
                    bought = true;
                }
            } else if (sel == ROW_UPGRADE) {
                int a = o.axis;
                if (cur_campaign->upgrades[a] >= CAMPAIGN_UPGRADE_MAX)
                    hub_prompt("The %s is as good as it gets.", upgrade_name(a));
                else if (buy(camp_rules->upgrade_price[a][cur_campaign->upgrades[a]])) {
                    cur_campaign->upgrades[a]++;
                    if (a == UPG_CAPACITY)   // more room: fill it, as far as the pile goes
                        for (int q = 0; q < MUNI_COUNT; q++) o.load[q] = muni_max(q);
                    bought = true;
                }
            }
        }
        if (bought) {
            CampaignSaveRoster();   // ironman: what's bought is bought
            for (int q = 0; q < MUNI_COUNT; q++) clamp_load(&o, q);
            outfit_funds();
            for (int r = 0; r < ROW_COUNT; r++) outfit_row(&o, r, r == sel);
            hub_prompt("Bought. $%d left.", (int) cur_campaign->funds);
        } else if (sel != was) {
            outfit_row(&o, was, false);
            outfit_row(&o, sel, true);
            outfit_help(&o, sel);
        } else if (redraw_row) outfit_row(&o, sel, true);
    }

    // Launch: the rounds leave the pile now (ironman: quit mid-sortie and
    // they're gone with the pilot).
    for (int q = 0; q < MUNI_COUNT; q++) {
        clamp_load(&o, q);
        camp_load[q] = o.load[q];
        *camp_pile(q) = (int16_t) (*camp_pile(q) - o.load[q]);
    }
    *pilnum = (int16_t) o.pilot;
    return true;
}

// Is every offered mission still one the rules and the missions know, and
// still offerable with the world as it is?
static bool offers_valid(void)
{
    if (cur_campaign->noffered < 1) return false;
    for (int i = 0; i < cur_campaign->noffered; i++) {
        const CampaignRules *mr = rules_for_mission(camp_root, cur_campaign->offered[i]);
        int mi = campaign_map_index(cur_campaign, mr);
        const PoolEntry *e = mr ? rules_pool_entry(mr, cur_campaign->offered[i]) : NULL;
        if (!e || mi < 0 || !camp_mission_ok(cur_campaign->offered[i]) || !rules_offerable_on(mr, cur_campaign, mi, e))
            return false;
    }
    return true;
}

// TitleScreen(): COMMAND instead of the roster. False when this run doesn't
// play campaigns (a golden): the roster it always was.
bool CampaignCommand(int16_t *pilnum, struct pilottype *pil)
{
    if (!CampaignRosterBegin()) return false;
    camp_use_map(cur_campaign->nmaps - 1);   // ( Phase 9: COMMAND looks at the newest map )
    if (cur_campaign->state != CAMPAIGN_LOST && !offers_valid()) {
        campaign_world_offers(cur_campaign, camp_root, world_random);
        CampaignSaveRoster();
    }
    for (;;) {
        int k = HubScreen();
        const Mission *m = camp_mission(cur_campaign->offered[k]);
        const PoolEntry *e = camp_entry(cur_campaign->offered[k]);
        // ( Phase 9: the sortie flies on the offer's map, and settles against its rules )
        camp_use_map(campaign_map_index(cur_campaign, rules_for_mission(camp_root, cur_campaign->offered[k])));
        if (m && e && OutfitScreen(m, e, pilnum)) { camp_pick = m; break; }
        camp_use_map(cur_campaign->nmaps - 1);
    }

    // ( what Roster() always did with the pilot it picked )
    setgraphmode(1);
    t_pilot[*pilnum].totalmissions = t_pilot[*pilnum].totalmissions + 1;
    *pil = t_pilot[*pilnum];
    pstrcpy(pil->status, "missing");
    Save(pil, *pilnum);           // ironman: he's missing until he's back, the rounds are drawn
    pstrcpy(pil->status, "alive");
    return true;
}

// --- LEDGER ------------------------------------------------------------------

static void LedgerScreen(const Settlement *st, const char *survivor, bool defeat)
{
    setgraphmode(3);
    cleardevice();
    settextstyle(2, 0, 4);
    setcolor(3);
    rectangle(2, 2, 317, 197);
    say(8, 6, 2, "COMMAND LEDGER");
    int y = 24;
    say(16, y, 1, "Mission pay"); say(250, y, 1, "+$%d", st->pay); y += 11;
    say(16, y, 1, "Score"); say(250, y, 1, "+$%d", st->score_pay); y += 11;
    say(16, y, 1, "Stipend, %d screens held", camp_screens_held()); say(250, y, 1, "+$%d", st->stipend); y += 11;
    if (st->replacement) { say(16, y, 1, "A new chopper"); say(250, y, 1, "-$%d", st->replacement); y += 11; }
    say(16, y, 2, "Funds"); say(250, y, 2, "$%d", (int) cur_campaign->funds); y += 16;

    if (st->returned[0] || st->returned[1] || st->returned[2])
        say(16, y, 1, "Back on the pile: %d bombs, %d missiles, %d mega bombs.", st->returned[0], st->returned[1],
            st->returned[2]);
    else say(16, y, 1, "No rounds came back.");
    y += 11;
    if (!st->won) { say(16, y, 1, st->pay > 0 ? "Half pay: half a job." : "No pay: the job wasn't done."); y += 11; }
    if (st->front_to != st->front_from) say(16, y, 3, "The front line moves to screen %d.", st->front_to);
    else say(16, y, 1, "The front line stays at screen %d.", st->front_to);
    y += 11;
    char name[40];
    if (st->relieved != NO_SCREEN) {
        say(16, y, 3, "%s is safe. The attack is broken.", rules_base_name(camp_rules, st->relieved, name, sizeof name));
        y += 11;
    }
    if (st->recaptured != NO_SCREEN) {
        say(16, y, 3, "%s is ours again, for $%d.", rules_base_name(camp_rules, st->recaptured, name, sizeof name),
            st->recapture_cost);
        y += 11;
    }
    if (survivor && *survivor) { say(16, y, 2, "%s", survivor); y += 11; }
    y += 6;
    if (st->victory && camp_root->nmaps == 1) {
        say(16, y, 3, "THE MAP IS WON."); y += 11;
        say(16, y, 1, "The enemy has been pushed all the way back to"); y += 9;
        say(16, y, 1, "NorthCape. The General has asked for a bigger map."); y += 9;
        say(16, y, 1, "Until it comes, the missions keep coming."); y += 11;
    } else if (st->victory) {   // ( Phase 9: the last map of the arc )
        say(16, y, 3, "THE WAR IS WON."); y += 11;
        say(16, y, 1, "The enemy has run out of map. The General has"); y += 9;
        say(16, y, 1, "run out of medals and is handing out his own."); y += 9;
        say(16, y, 1, "Nobody has told the enemy. The missions keep coming."); y += 11;
    } else if (st->map_won && camp_rules->generated) {   // ( Phase 10: a theatre of the endless war )
        say(16, y, 3, "THE THEATRE IS WON."); y += 11;
        say(16, y, 1, "The enemy has fallen back further east, where"); y += 9;
        say(16, y, 1, "there is always more east. X at COMMAND follows."); y += 11;
    } else if (st->map_won) {
        const CampaignRules *x = rules_next_map(camp_root, cur_campaign);
        say(16, y, 3, "THE MAP IS WON."); y += 11;
        say(16, y, 1, "The General has asked for a bigger map."); y += 9;
        if (x) say(16, y, 1, "He has one: %s, after %d won.", x->title[0] ? x->title : x->map, x->after_wins);
        else say(16, y, 1, "Somebody else is already fighting over it.");
        y += 11;
    }
    if (st->victory && EndlessReady(NULL, 0)) {   // ( Phase 10 )
        say(16, y, 3, "The map makers say there is more east. X at COMMAND."); y += 11;
    }
    if (defeat) {
        say(16, y, 3, "CAMPAIGN LOST."); y += 11;
        say(16, y, 1, "No pilots left and no money to hire one."); y += 9;
        say(16, y, 1, "The General is updating his resume."); y += 11;
    }
    hub_prompt("Any key.");
    readkey();
}

// After the ledger: what the enemy did while the chopper was being hosed down.
// Phase 9: the map just flown in full; every other open map in a line or two.
static int enemy_turn_lines(const EnemyTurn *t, const CampaignRules *mr, const CampaignMap *m, int y, bool brief)
{
    char name[40];
    for (int i = 0; i < t->nfallen; i++) {
        say(16, y, 3, "%s has fallen. Nobody came.", rules_base_name(mr, t->fallen[i], name, sizeof name));
        y += 11;
    }
    if (brief) {
        if (t->attacked && t->front_to != t->front_from) { say(16, y, 3, "It pushed the line back to screen %d.", t->front_to); y += 11; }
        if (t->threatened != NO_SCREEN) {
            say(16, y, 3, "%s is under attack.", rules_base_name(mr, t->threatened, name, sizeof name));
            y += 11;
        }
        if (!t->nfallen && !(t->attacked && t->front_to != t->front_from) && t->threatened == NO_SCREEN) {
            say(16, y, 1, t->nrepaired ? "It rebuilt and kept to itself." : "Quiet.");
            y += 11;
        }
        return y;
    }
    for (int i = 0; i < t->nrepaired; i++) {
        say(16, y, 1, "It rebuilt %s.", rules_building_name(rules_building(mr, t->repaired[i]), name, sizeof name));
        y += 11;
    }
    if (rules_has_radar(mr, m)) {
        say(16, y, 1, "Radar: its factories built %d, %d now massing.", t->reinforced, t->reinforcements);
        y += 11;
    } else {
        say(16, y, 1, "Nobody has a radar on its factories.");
        y += 11;
    }
    if (t->attacked) {
        if (t->front_to != t->front_from) say(16, y, 3, "It counterattacked. The line falls back to screen %d.", t->front_to);
        else say(16, y, 3, "It counterattacked, and was held at the line.");
        y += 11;
        if (t->threatened != NO_SCREEN) {
            say(16, y, 3, "%s is under attack.", rules_base_name(mr, t->threatened, name, sizeof name));
            y += 9;
            say(16, y, 1, "Defend it on the next sortie or lose it.");
            y += 11;
        }
    } else if (t->nrepaired == 0 && t->nfallen == 0) {
        say(16, y, 1, "Otherwise it sat tight.");
        y += 11;
    }
    if (t->craters_to < t->craters_from) {
        say(16, y, 1, "The ground settled: %d %s filled in.", t->craters_from - t->craters_to,
            plural(t->craters_from - t->craters_to, "crater", "craters"));
        y += 11;
    }
    return y;
}

static void EnemyTurnScreen(const EnemyTurn *turns, int flown, int downed)
{
    setgraphmode(3);
    cleardevice();
    settextstyle(2, 0, 4);
    setcolor(3);
    rectangle(2, 2, 317, 197);
    say(8, 6, 2, "THE ENEMY'S TURN");
    int y = 24;
    if (downed > 0) {
        say(16, y, 1, "You shot down %d of its reinforcements.", downed);
        y += 11;
    }
    bool defeat = false;
    for (int q = 0; q < cur_campaign->nmaps; q++) {
        int mi = (flown + q) % cur_campaign->nmaps;   // ( the map just flown first )
        const CampaignRules *mr = rules_map(camp_root, cur_campaign->maps[mi].id);
        if (!mr || y > 170) continue;
        if (cur_campaign->nmaps > 1) {
            say(8, y, 2, "%s", mr->title[0] ? mr->title : mr->map);
            y += 10;
        }
        y = enemy_turn_lines(&turns[mi], mr, &cur_campaign->maps[mi], y, q > 0);
        defeat |= turns[mi].defeat;
    }
    if (defeat) {
        y += 6;
        say(16, y, 3, "CAMPAIGN LOST."); y += 11;
        say(16, y, 1, "Every base is gone. The General is filling in"); y += 9;
        say(16, y, 1, "a form about it, in triplicate."); y += 11;
    }
    hub_prompt("Any key.");
    readkey();
}

// The main loop, after MissionResults (a mission, not practice): count it, and
// when it was a campaign sortie settle it, give a downed pilot his chance to
// walk away, check for defeat, draw the next turn's offers and show the
// ledger. Save() follows and writes it all.
void CampaignSortieEnded(struct pilottype *pilot, int16_t pilnum_, bool alive, int score)
{
    if (!cur_campaign) return;
    if (cur_campaign->sorties < INT32_MAX) cur_campaign->sorties++;
    if (alive && cur_campaign->survived < INT32_MAX) cur_campaign->survived++;
    int64_t s = (int64_t) cur_campaign->score + score;
    cur_campaign->score = (int32_t) (s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s);
    if (!camp_flying) return;
    camp_flying = false;

    int downed = CampaignWorldEnd();   // ( Phase 8: what the sortie did to the world )

    SortieReport rep;
    memset(&rep, 0, sizeof rep);
    rep.mission = mis;
    rep.hate = mission_hate;
    rep.score = score;
    rep.chopper_lost = status < 1 || totalejects > 0;
    bool home = alive && eject == 0 && status > 0;
    int16_t left[MUNI_COUNT] = { ammo, ammo2, ammo3 };
    for (int k = 0; k < MUNI_COUNT; k++)
        rep.returned[k] = home ? (left[k] < camp_drawn[k] ? left[k] : camp_drawn[k]) : 0;
    rep.screens_held = camp_screens_held();
    Settlement st = campaign_settle(cur_campaign, camp_rules, &rep);

    // A pilot the sortie killed (or lost) may walk away: the odds grow with the
    // sorties he had flown before this one. An outcome, decided after the
    // flight -- never read in it (I-1). rng_world: it's the campaign's dice.
    char survivor[96] = "";
    if (pstreq(pilot->status, "dead") || pstreq(pilot->status, "missing")) {
        int chance = rules_survival_chance(camp_rules, pilot->totalmissions - 1);
        if (chance > 0 && world_random(100) < chance) {
            pstrcpy(pilot->status, "alive");
            snprintf(survivor, sizeof survivor, "%s walked out of it. He'd rather not discuss it.", pilot->name + 1);
        }
    }
    if (pilnum_ >= 1 && pilnum_ <= CAMPAIGN_PILOTS) pilot_to_campaign(&cur_campaign->pilots[pilnum_ - 1], pilot);
    bool defeat = campaign_check_defeat(cur_campaign, camp_rules);
    int flown = cur_campaign->current_map;
    static EnemyTurn et[CAMPAIGN_MAX_MAPS];
    campaign_world_turn(cur_campaign, camp_root, world_random, et);   // ( Phase 8; Phase 9: every open map )
    LedgerScreen(&st, survivor, defeat);   // ( still on the map flown: its names, its line )
    if (cur_campaign->state != CAMPAIGN_LOST) campaign_world_offers(cur_campaign, camp_root, world_random);
    if (!defeat) EnemyTurnScreen(et, flown, downed);
    camp_use_map(cur_campaign->nmaps - 1);
}
