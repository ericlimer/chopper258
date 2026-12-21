#pragma once
//
// The living world in flight (Phase 8, issue #10). #included into chopper2.c
// after game/campaign_hub.h; everything here is a no-op outside a campaign
// sortie (camp_flying), so a --record golden never runs a line of it.
//
// What a campaign sortie now carries in and out of the air:
//
//   buildings   destroyed ones stay destroyed (building[] starts from the save)
//               and whatever this sortie destroys is saved
//   bases       a base whose building falls is lost; its pad no longer rearms
//               or repairs; a sortie takes off from a base still standing
//   craters     the save's craters are drawn back where they were (the policy,
//               data/campaign.json "craters"); this sortie's are kept by it
//   emplacements the guns the player built stand in their slots, shoot at
//               enemy helicopters like the Ocale gun always has, and are lost
//               when a blast takes them apart
//   raid        the reinforcements the enemy massed fly out to meet the sortie
//               at the front line; the ones shot down are gone for good
//
// The rules that move all of this between sorties (repairs, reinforcements,
// counterattacks) are game/campaign_rules.c: plain data, tested on paper.

static bool    world_down_at_takeoff[1 + NumofBuildings];   // already destroyed when it took off
static bool    world_def_alive[CAMPAIGN_MAX_DEFENSES];      // emplacements, this sortie
static bool    world_raid_out;                              // the raid has been spawned
// Phase 9: a later map's buildings are tagged map placements (data kinds), not
// map 1's slots; and a sortie there takes off from (and is replaced from) its
// own base.
static bool    world_later;                                 // this sortie flies a map after the first
static int16_t world_home = 3;                              // the screen it took off from (Ocale on map 1)
static const BuildingDef *world_home_base;                  // ...its base, on a later map

static int16_t CampaignHomeScreen(void) { return world_home; }

// A later map's building `d` stands: its placement hasn't been destroyed (nor
// was it rubble at take-off, PlacedKnockOut).
static bool world_tag_standing(const BuildingDef *d) { return !PlacedDead(d->tag); }

// --- craters ---------------------------------------------------------------

// One saved crater into the mission's list, as RememberHole() would have made it.
static void world_load_crater(const CampaignCrater *h)
{
    int x1, y1, x2, y2;
    if (hole.total >= MaxHoles) return;
    crater_bounds(h->kind, h->x, h->y, h->r, &x1, &y1, &x2, &y2);
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > 320) x2 = 319;
    if (y2 > 200) y2 = 199;
    if (x1 > x2 || y1 > y2) return;
    inc(&hole.total);
    hole.size[hole.total] = imagesize((int16_t) x1, (int16_t) y1, (int16_t) x2, (int16_t) y2);
    hole.screen[hole.total] = h->screen;
    hole.hx[hole.total] = (int16_t) x1;
    hole.hy[hole.total] = (int16_t) y1;
    hole.kind[hole.total] = h->kind;
    hole.cx[hole.total] = h->x;
    hole.cy[hole.total] = h->y;
    hole.r[hole.total] = h->r;
}

static bool world_screen_known(int id)
{
    const char *owner = map_name_of(world_map, id);   // ( Phase 9: a screen of the map being flown )
    return owner && strcmp(owner, camp_map()->id) == 0;
}

// --- emplacements ----------------------------------------------------------

// Where emplacement k stands: DrawGoodGun's (x, y), the foot of its left side.
static bool world_def_spot(const CampaignDefense *d, int16_t *gx, int16_t *gy)
{
    int gh = terrain_height(world_terrain, d->screen, d->x + TERRAIN_SLOT_W / 2);
    if (gh >= TERRAIN_NO_GROUND) return false;
    *gx = (int16_t) (d->x + 3);
    *gy = (int16_t) (gh - 1);
    return true;
}

static void world_def_lost(int k, int16_t gx, int16_t gy)
{
    world_def_alive[k] = false;
    gotoxy (1,1);
    writeln_str("Emplacement destroyed.   ");
    BlowUp (gx + 5, gy - 3, 10);
}

// CheckBuildings(), after any blast on this screen: an emplacement blown
// apart is lost (the original's test for the Ocale gun: its pixels are gone).
static void CampaignDefensesCheck(void)
{
    if (!camp_flying) return;
    CampaignMap *m = camp_map();
    for (int k = 0; k < m->ndefenses; k++) {
        int16_t gx, gy;
        if (!world_def_alive[k] || m->defenses[k].screen != onscreen || !world_def_spot(&m->defenses[k], &gx, &gy))
            continue;
        if ((getdotcolor (gx + 2, gy - 1) == 0) || (getdotcolor (gx + 5, gy - 7) == 0) ||
            (getdotcolor (gx + 8, gy - 1) == 0))
            world_def_lost(k, gx, gy);
    }
}

// Enemyshoot(): each emplacement on this screen shoots at the first
// helicopter it can see, exactly as the Ocale gun does (Fire() from its tip).
static void CampaignDefensesFire(void)
{
    if (!camp_flying) return;
    CampaignMap *m = camp_map();
    for (int k = 0; k < m->ndefenses; k++) {
        int16_t gx, gy;
        Entity *eh;
        if (!world_def_alive[k] || m->defenses[k].screen != onscreen || !world_def_spot(&m->defenses[k], &gx, &gy))
            continue;
        if (getdotcolor (gx + 3, gy - 2) != 3) continue;   // ( knocked about: it can't aim )
        FOR_HELIS(eh)
        if ((eh->alive) && (eh->x < 325) && (eh->x > 20))
        {
            Fire (gx + 3, gy - 5, eh->x, eh->y);
            break;
        }
    }
}

// --- the screen, as it is drawn ----------------------------------------------

// Doscreen(), after the placements: draw the emplacements standing here, and
// on the first screen past the front line let the massed reinforcements out.
static void CampaignWorldScreen(void)
{
    if (!camp_flying) return;
    CampaignMap *m = camp_map();
    for (int k = 0; k < m->ndefenses; k++) {
        int16_t gx, gy;
        if (world_def_alive[k] && m->defenses[k].screen == onscreen && world_def_spot(&m->defenses[k], &gx, &gy))
            DrawGoodGun (gx, gy);
    }
    if (!world_raid_out && onscreen == m->front_line && m->reinforcements > 0) {
        world_raid_out = true;
        int n = m->reinforcements < camp_rules->enemy.raid_size ? m->reinforcements : camp_rules->enemy.raid_size;
        for (int k = 0; k < n; k++) {
            if (ent_free_slots(&ents) <= PLACEMENT_RESERVE) break;
            Entity *e = ent_spawn(&ents, K_HELI);
            if (!e) break;
            e->alive = true;
            e->flags = EF_PLACED | EF_RAID;
            e->screen = onscreen;
            e->x = 230 + 25 * k;
            e->y = 40 + 12 * k;
        }
        gotoxy (1,1);
        writeln_str("Enemy reinforcements!    ");
    }
}

// --- take-off and landing ----------------------------------------------------

// Start(), once the mission is set up: the world as the save has it.
static void CampaignWorldBegin(void)
{
    memset(world_down_at_takeoff, 0, sizeof world_down_at_takeoff);
    world_raid_out = false;
    world_later = false;
    world_home = 3;
    world_home_base = NULL;
    if (!camp_flying) return;
    CampaignMap *m = camp_map();
    world_later = camp_rules->map_index > 0;
    if (world_later) {   // ( Phase 9: the buildings are placements; the rubble never spawns )
        for (int i = 0; i < camp_rules->nbuildings && i < m->nbuildings; i++)
            if (!rules_standing(m, camp_rules->buildings[i].slot)) PlacedKnockOut(camp_rules->buildings[i].tag);
    }
    else
    for (int slot = 1; slot <= MapBuildings && slot <= m->nbuildings; slot++) {
        building[slot] = rules_standing(m, slot);
        world_down_at_takeoff[slot] = !building[slot];
    }
    for (int k = 0; k < m->ndefenses; k++) world_def_alive[k] = !m->defenses[k].destroyed;
    if (camp_rules->craters.persist)
        for (int k = 0; k < m->ncraters; k++)
            if (world_screen_known(m->craters[k].screen)) world_load_crater(&m->craters[k]);

    // Phase 9: on a later map, take off from its first base still standing, at
    // its pad's "takeoff" spot.
    if (world_later) {
        for (int b = 0; b < m->nbases; b++)
            if (m->bases[b].state != BASE_DESTROYED && world_screen_known(m->bases[b].screen)) {
                int16_t tx = 25, ty = 150;
                onscreen = m->bases[b].screen;
                map_takeoff(world_map, onscreen, &tx, &ty);
                x = tx;
                y = ty;
                world_home = onscreen;
                world_home_base = rules_building(camp_rules, rules_base_slot(camp_rules, onscreen));
                break;
            }
        return;
    }

    // Take off from a base that is still there. (The two take-off spots are the
    // original's: Ocale's pad, and NorthCape's for step 5.)
    CampaignBase *here = campaign_base_at(m, onscreen);
    if (here && here->state == BASE_DESTROYED)
        for (int b = 0; b < m->nbases; b++)
            if (m->bases[b].state != BASE_DESTROYED && world_screen_known(m->bases[b].screen)) {
                onscreen = m->bases[b].screen;
                x = onscreen == 15 ? 75 : 25;
                y = onscreen == 15 ? 148 : 163;
                break;
            }
}

// MissionVerdict(): is the base you'd land at still there? In a campaign
// sortie a base that was already rubble when you took off doesn't void the
// mission (a recapture ends on one); only losing it on this sortie does.
static bool CampaignBaseStands(int16_t slot)
{
    return building[slot] || (camp_flying && world_down_at_takeoff[slot]);
}

// MissionVerdict(): may the mission's own rules judge it, or is the base gone?
// Map 1: the base nearest where the sortie ended, as the original asked.
// Phase 9, a later map: the base the sortie took off from.
static bool CampaignBaseVerdict(int16_t screen)
{
    if (camp_flying && world_later) return !world_home_base || world_tag_standing(world_home_base);
    return ((CampaignBaseStands(1)) && (screen < 9)) || ((CampaignBaseStands(10)) && (screen > 9));
}

// Rearm(): does this pad's base still stand to rearm and repair you?
static bool CampaignPadWorks(int16_t screen)
{
    if (!camp_flying) return true;
    int slot = rules_base_slot(camp_rules, screen);
    if (world_later) { const BuildingDef *d = rules_building(camp_rules, slot); return !d || world_tag_standing(d); }
    return slot < 1 || slot > NumofBuildings || building[slot];
}

// CampaignSortieEnded(), before the settlement: what this sortie did to the
// world goes into the save. Returns how many raiders were shot down.
static int CampaignWorldEnd(void)
{
    CampaignMap *m = camp_map();
    if (world_later) {   // ( Phase 9: what was knocked down is what died, by tag )
        for (int i = 0; i < camp_rules->nbuildings && i < m->nbuildings; i++)
            if (!world_tag_standing(&camp_rules->buildings[i])) m->building_damage[i] = 1;
        for (int b = 0; b < m->nbases; b++) {
            const BuildingDef *d = rules_building(camp_rules, rules_base_slot(camp_rules, m->bases[b].screen));
            if (d && !world_tag_standing(d)) m->bases[b].state = BASE_DESTROYED;
        }
    }
    else {
    for (int slot = 1; slot <= MapBuildings && slot <= m->nbuildings; slot++)
        if (!building[slot]) m->building_damage[slot - 1] = 1;
    for (int b = 0; b < m->nbases; b++) {
        int slot = rules_base_slot(camp_rules, m->bases[b].screen);
        if (slot >= 1 && slot <= MapBuildings && !building[slot]) m->bases[b].state = BASE_DESTROYED;
    }
    }
    for (int k = 0; k < m->ndefenses; k++) if (!world_def_alive[k]) m->defenses[k].destroyed = true;

    int downed = 0;
    for (int i = 0; i < ent_used(&ents); i++) {
        Entity *e = ent_at(&ents, i);
        if (e->kind == K_HELI && (e->flags & EF_RAID) && !e->alive) downed++;
    }
    m->reinforcements = (int16_t) (m->reinforcements > downed ? m->reinforcements - downed : 0);

    static CampaignCrater all[MaxHoles];
    int n = 0;
    for (int k = 1; k <= hole.total && n < MaxHoles; k++)
        if (world_screen_known(hole.screen[k]))
            all[n++] = (CampaignCrater) { hole.screen[k], hole.kind[k], hole.cx[k], hole.cy[k], hole.r[k] };
    campaign_keep_craters(m, camp_rules, all, n);
    return downed;
}
