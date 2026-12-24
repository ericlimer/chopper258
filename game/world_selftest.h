#pragma once
//
// Headless checks for a world of several maps (Phase 9, issue #11):
//   ./bin/chopper258 --world-selftest       (run by tests/world.sh)
//
// #included at the end of chopper2.c, after entity_selftest.h (it borrows
// st_check and st_mission). No golden flies anywhere but map 1, so this is
// what proves the later maps' paths on real terrain with the real game code:
// the low and high roads at a branch, the cave warp, wind and weather, tagged
// placements, the patrol and structure AIs, and the take-off spot.
//
// Each check prints "ok" or "FAIL"; tests/world.expected pins the output
// (re-baseline only for a deliberate change, and say so in the commit).

static int ws_screen_count(void) { return map_screen_count(world_map); }

// ( a later-map mission start: st_mission plus the map the sortie flies )
static void ws_mission(int16_t screen, double cx, double cy)
{
    sortie_map = map_owner(world_map, screen);
    st_mission(screen, cx, cy);
}

static Entity *ws_placed(const char *tag)
{
    const MapEntity *me = map_entity_by_tag(world_map, tag, NULL);
    if (me == NULL) return NULL;
    for (int i = 0; i < ent_used(&ents); i++)
    {
        Entity *e = ent_at(&ents, i);
        if ((e->flags & EF_PLACED) && e->tag == me->index) return e;
    }
    return NULL;
}

static void ws_maps(void)
{
    char what[160];
    snprintf(what, sizeof what, "the world merges %d maps (%s, %s), %d screens", map_count(world_map),
             map_name_at(world_map, 0), map_count(world_map) > 1 ? map_name_at(world_map, 1) : "-",
             ws_screen_count());
    st_check(map_count(world_map) >= 2, what);
    st_check(map_owner(world_map, 3) == 0 && map_owner(world_map, 40) == 1 && map_owner(world_map, 70) == 1,
             "every screen knows its map (3: map 1; 40, 70: map 2)");
    st_check(map_east_at(world_map, 42, 100, 1) == 43, "east of the Fork, high: High Pass (43)");
    st_check(map_east_at(world_map, 42, 140, 1) == 60, "east of the Fork, below y 118: the Gullet (60)");
    st_check(map_east_at(world_map, 60, 150, 1) == 61 && map_east_at(world_map, 61, 150, 1) == 46,
             "the Gullet runs 60, 61, then out at Dry Lake (46)");
    st_check(map_west_at(world_map, 46, 140, 1) == 61 && map_west_at(world_map, 46, 100, 1) == 45,
             "west of Dry Lake: low into the Gullet, high to the Depot");
    st_check(map_west_at(world_map, 40, 100, 1) == 39 && map_owner(world_map, 39) < 0,
             "west of Kettle is an open end, not map 1");
    st_check(map_east_at(world_map, 17, 100, 0) == 18 && map_owner(world_map, 18) < 0,
             "east of map 1's last screen is an open end, not map 2");
    int16_t tx = 0, ty = 0;
    st_check(map_takeoff(world_map, 40, &tx, &ty) && tx == 20 && ty == 163,
             "Kettle's pad has a take-off spot (20, 163)");
    int sc = 0;
    st_check(map_entity_by_tag(world_map, "cinder-hq", &sc) && sc == 49, "the tag cinder-hq is on screen 49");
    st_check(map_entity_by_tag(world_map, "no-such-tag", NULL) == NULL, "an unknown tag is nobody");
}

static void ws_branch(void)
{
    // Fly off the Fork's east edge low, then high: the real CheckScreen().
    ws_mission(42, 300, 140);
    man.x = 314; man.y = 140;
    CheckScreen();
    st_check(onscreen == 60, "flying east off the Fork at y 140 enters the Gullet");
    st_check(getpixel(5, 100) > 0 || getpixel(5, 60) > 0, "and the Gullet's roof is drawn above you");
    ws_mission(42, 300, 60);
    man.x = 314; man.y = 60;
    CheckScreen();
    st_check(onscreen == 43, "flying east off the Fork at y 60 crosses to High Pass");
    ws_mission(46, 5, 140);
    man.x = 0; man.y = 140;
    CheckScreen2();
    st_check(onscreen == 61, "flying west off Dry Lake low goes back up the Gullet");
}

static void ws_warp(void)
{
    ws_mission(48, 150, 150);
    man.x = 165; man.y = 150;
    CheckWarp();
    st_check(onscreen == 70 && x == 20 && y == 120 && xv == 0 && yv == 0,
             "flying into the cave mouth comes out under the salt (70) at (20, 120), hovering");
    st_check(fb.bkcolor == 0, "the cave is dark");
    ws_mission(48, 150, 150);
    eject = 1;
    man.x = 165; man.y = 150;
    CheckWarp();
    st_check(onscreen == 48, "a pilot on foot walks past the cave mouth");
    eject = 0;
    ws_mission(48, 150, 60);
    CheckWarp();
    st_check(onscreen == 48, "flying over the cave mouth doesn't enter it");
}

static void ws_weather(void)
{
    char what[160];
    ws_mission(40, 160, 60);
    st_check(weather_wind == 0 && !fog.weather, "Kettle: calm and clear");
    ws_mission(41, 160, 60);
    st_check(weather_wind == -12, "the Salt Flats: wind -12");
    double x0 = x;
    for (int t = 0; t < 100; t++) { yv = 0; MoveHeli(); }
    snprintf(what, sizeof what, "100 ticks hovering on the flats drift the chopper %.2f px west", x0 - x);
    st_check(x0 - x > 11.99 && x0 - x < 12.01, what);
    ws_mission(41, 160, 60);
    landed = 2;
    x0 = x;
    for (int t = 0; t < 100; t++) MoveHeli();
    st_check(x == x0, "landed, the wind doesn't move it");
    landed = 0;
    ws_mission(47, 160, 60);
    st_check(fog.weather, "Fog Valley: fogged in");
    ws_mission(46, 160, 60);
    st_check(!fog.weather && weather_wind == 0, "and the fog lifts on the next screen");
    ws_mission(3, 160, 60);
    st_check(weather_wind == 0 && !fog.weather, "map 1 has no weather");
}

static void ws_tags(void)
{
    ws_mission(43, 20, 40);
    Entity *sam = ws_placed("pass-sam");
    st_check(sam && sam->alive && sam->kind == entity_kind(entity_defs, "sam"), "High Pass spawns the tagged sam");
    st_check(!PlacedDead("pass-sam"), "pass-sam isn't dead yet");
    if (sam)
    {
        while (sam->alive) EntitiesBombHit(sam->x + 2, sam->y - 2);
    }
    st_check(PlacedDead("pass-sam"), "bombed, pass-sam is dead by tag");
    ws_mission(43, 20, 40);
    st_check(!PlacedDead("pass-sam") && ws_placed("pass-sam") && ws_placed("pass-sam")->alive,
             "a new mission has it back");
    ws_mission(41, 300, 40);          // ( a mission starts elsewhere, as CampaignWorldBegin does... )
    PlacedKnockOut("fork-flak");      // ( ...knocks out the save's rubble... )
    onscreen = 42;                    // ( ...and then the flight reaches it )
    Doscreen();
    st_check(ws_placed("fork-flak") == NULL, "a knocked-out placement never spawns (the campaign's rubble)");
}

static void ws_ai(void)
{
    char what[160];
    // The halftrack: rolls on the level, never more than `roam` from home, on the ground.
    ws_mission(41, 10, 30);
    Entity *h = ws_placed("flats-track");
    st_check(h && h->alive && h->kind == entity_kind(entity_defs, "halftrack"), "the Salt Flats spawn the halftrack");
    if (!h) return;
    const EntityDef *d = KindDef(h);
    double home = h->x, lo = h->x, hi = h->x;
    int16_t y0 = round_(h->y);
    bool grounded = true, turned = false;
    double last = h->x;
    int dir = 0;
    for (int t = 0; t < 1500; t++)
    {
        EntitiesThink();
        if (h->x < lo) lo = h->x;
        if (h->x > hi) hi = h->x;
        if (round_(h->y) != y0) grounded = false;
        int nd = h->x > last ? 1 : h->x < last ? -1 : 0;
        if (nd && dir && nd != dir) turned = true;
        if (nd) dir = nd;
        last = h->x;
    }
    long roam = entity_param(d, "roam", 60);
    snprintf(what, sizeof what, "in 1500 ticks it patrols %d..%d (home %d, roam %ld), and turns round",
             (int) lo, (int) hi, (int) home, roam);
    st_check(hi - lo > 20 && home - lo <= roam && hi - home <= roam && turned, what);
    st_check(grounded, "it stays on the road (its base row never moves)");
    st_check(getpixel(round_(h->x) + d->w / 2, y0) > 0, "with ground under its middle");

    // The hangar: a structure. It stands still and, now and then, hums.
    ws_mission(40, 160, 40);
    Entity *g = ws_placed("kettle-hangar");
    st_check(g && g->alive && g->kind == entity_kind(entity_defs, "hangar"), "Kettle spawns its hangar");
    if (!g) return;
    double gx = g->x, gy = g->y;
    int hums = 0;
    for (int t = 0; t < 400; t++)
    {
        EntitiesThink();
        int hz;
        if (snd_pending(&hz) == SND_ENEMY) hums++;
        snd_commit();
    }
    st_check(g->x == gx && g->y == gy && g->alive, "it never moves and never dies of old age");
    snprintf(what, sizeof what, "it hums (%d ticks of sound in 400)", hums);
    st_check(hums > 0, what);
    int hp = g->hp;
    EntitiesBombHit(g->x + 2, g->y - 2);
    st_check(g->hp == hp - 1, "a bomb costs it one hp");
}

int world_selftest(void)
{
    clrscr();
    sounds = 2;
    plane = getmem(imagesize (101,100,119,110));
    bplane = getmem(imagesize (101,100,119,110));
    LegacyInit();
    DrawEnemy();
    DrawHeli();
    DrawHeli2();
    DrawMan();
    cleardevice();

    ws_maps();
    ws_branch();
    ws_warp();
    ws_weather();
    ws_tags();
    ws_ai();

    sortie_map = 0;
    printf("digest %016llx\n", (unsigned long long) harness_sim_hash());
    st_free_holes();
    printf(st_failures ? "world selftest: %d FAILED\n" : "world selftest: all passed\n", st_failures);
    return st_failures ? 1 : 0;
}
