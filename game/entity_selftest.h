#pragma once
//
// Headless checks for the entity system (Phase 4, issue #6):
//   ./bin/chopper258 --entity-selftest      (run by tests/entities.sh)
//
// #included at the end of chopper2.c: it drives the real game code (Doscreen,
// MoveEnemyHeli, Enemyshoot, CheckBomb, BlowUp) on real terrain, with no
// window and no input. The goldens never reach a screen with a data kind on
// it and never fly two helicopters, so this is what proves those paths.
//
// Each check prints "ok" or "FAIL". The last line is a digest of the sim state
// after the scripted scenarios; tests/entities.expected pins it, so a change
// to how the flak gun or a crowd of helicopters behaves shows up as a diff
// (re-baseline only for a deliberate change, and say so in the commit).

static int st_failures;

static void st_check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) st_failures++;
}

// ( Free the crater captures, as gamecode() does after every mission. )
static bool st_holes;
static void st_free_holes(void)
{
    int16_t k;
    if (!st_holes) return;
    for (k = 1; k <= MaxHoles; k++) freemem(hole.image[k], hole.size[k]);
    st_holes = false;
}

// ( A mission-shaped start without the title screen: day, WIMP loadout, no screen
//   hooks spawning the legacy heli, chopper hovering at (cx, cy). )
static void st_mission(int16_t screen, double cx, double cy)
{
    int16_t k;
    st_free_holes();
    ResetVars();
    st_holes = true;
    cur_mission = NULL;
    ApplyLoadout();
    fire_cadence = 1;   // ( what level '1' gave; ApplyLoadout() gives practice 0 )
    mis = 0;
    scene = "day";
    setgraphmode (2);
    bkcolor = 1;
    for (k = 1; k <= 10; k++) eheli[k] = true;
    sounds = 2;
    onscreen = screen;
    x = cx; y = cy; xv = 0; yv = 0;
    eject = 0; landed = 0; status = 4; fall = 0;
    man.x = x + 7; man.y = y - 2; man.cond = 3;
    Doscreen();
}

static Entity *st_first_data(void)
{
    for (int i = 0; i < ent_used(&ents); i++)
        if (IsDataKind(ent_at(&ents, i))) return ent_at(&ents, i);
    return NULL;
}

static void st_flak(void)
{
    char what[160];

    // Screen 12: the flak gun is a placement at x 205 (data/maps/map1.json).
    st_mission(12, 140, 60);
    Entity *f = st_first_data();
    st_check(f && f->alive && f->kind == entity_kind(entity_defs, "flak") && f->screen == 12,
             "entering screen 12 spawns its flak placement");
    if (!f) return;
    const EntityDef *d = KindDef(f);
    snprintf(what, sizeof what, "flak sits on the ground under its middle (y %d, terrain %d)",
             (int) f->y, terrain_height(world_terrain, 12, 205 + d->w / 2));
    st_check(f->y == terrain_height(world_terrain, 12, 205 + d->w / 2), what);
    st_check(getpixel(205, round_(f->y) - d->h) == 3 && getpixel(213, round_(f->y) - d->h) == 3,
             "its sprite is drawn: both barrel tips in ink 3");
    st_check(f->hp == entity_param(d, "hp", 1), "hp comes from params");

    // Hover off to its left, in range: it fires every fire_every ticks.
    int shots = 0, enemy_sound = 0;
    long every = entity_param(d, "fire_every", 60);
    for (int t = 0; t < 3 * every + 2; t++)
    {
        EntitiesThink();
        if (f->voice == d->ntones) shots++;
        int hz = 0;
        if (snd_pending(&hz) == SND_ENEMY && hz == d->tones[0]) enemy_sound++;
        snd_commit();
        if (bombtotal > 0) CheckBomb();
        man.x = x + 7; man.y = y - 2;   // ( hold the hover: shells may nudge it )
    }
    snprintf(what, sizeof what, "fires once per %ld ticks while you are in range (%d shots)", every, shots);
    st_check(shots == 3, what);
    st_check(enemy_sound == 3, "each shot asks the arbiter for its first tone");

    // Straight overhead, between its barrels: silence.
    f->time = 0;
    x = f->x + d->w / 2.0 - 7; man.x = x + 7;
    shots = 0;
    for (int t = 0; t < 2 * every; t++) { EntitiesThink(); if (f->voice == d->ntones) shots++; snd_commit(); }
    st_check(shots == 0, "never fires straight up (the dead zone)");

    // Out of range: silence.
    f->time = 0;
    x = f->x - entity_param(d, "range", 120) - 30; man.x = x + 7;
    shots = 0;
    for (int t = 0; t < 2 * every; t++) { EntitiesThink(); if (f->voice == d->ntones) shots++; snd_commit(); }
    st_check(shots == 0, "never fires out of range");

    // Two direct hits kill it; it doesn't come back on re-entry.
    double cx = f->x + d->w / 2.0, top = f->y - d->h;
    EntitiesBombHit(cx, top);
    st_check(f->alive && f->hp == entity_param(d, "hp", 1) - 1, "a direct hit costs one hp");
    EntitiesBombHit(cx, top);
    st_check(!f->alive, "the last hp kills it");
    st_check(getpixel(205, round_(f->y) - d->h) == 0, "and erases it");
    Doscreen();
    st_check(st_first_data() == f && !f->alive && ent_count_on_screen(&ents, 12) == 0,
             "a destroyed placement stays destroyed for the mission");

    // A new mission brings it back.
    st_mission(12, 140, 60);
    f = st_first_data();
    st_check(f && f->alive, "a new mission respawns it");
}

static void st_helis(void)
{
    char what[160];
    Entity *eh;
    int alive = 0, both = 0;

    // Screen 7, man up high: the legacy heli (as a screen hook would spawn it)
    // and two more from placements, all in the air at once.
    st_mission(7, 150, 50);
    enemyheli->alive = true; enemyheli->x = 40; enemyheli->y = 40;
    enemyheli->xv = 0; enemyheli->yv = 0; enemyheli->fall = false; enemyheli->tag = 1;
    curreheli = 1;
    MapEntity p1 = { "heli", 180, 30, true, 0 }, p2 = { "heli", 280, 45, true, 0 };
    EntitySpawnPlaced(&p1);
    EntitySpawnPlaced(&p2);
    FOR_HELIS(eh) alive += eh->alive;
    st_check(alive == 3 && ent_count_kind(&ents, K_HELI) == 3, "three helicopters alive at once");

    for (int t = 0; t < 300; t++)
    {
        int n = 0;
        FOR_HELIS(eh) if (eh->alive) { MoveEnemyHeli(eh); n++; }
        if (n == 3) both++;
    }
    snprintf(what, sizeof what, "all three chase you for 300 ticks without flying into each other (%d)", both);
    st_check(both == 300, what);
    Entity *h2 = ent_nth(&ents, K_HELI, 2), *h3 = ent_nth(&ents, K_HELI, 3);
    st_check(h2 && h3 && (h2->x != h3->x || h2->y != h3->y), "and they are in different places");

    // Shoot one placed heli down, well away from the others (a heli's death
    // blast takes anything within ~40 pixels): the others fly on, and deheli[]
    // doesn't lie about which one it was.
    h2->x = 300; h2->y = 120;
    int16_t dead_before = deadheli;
    bool d1 = deheli[1];
    HeliDestroyed(h2);
    alive = 0;
    FOR_HELIS(eh) alive += eh->alive;
    st_check(!h2->alive && alive == 2 && deadheli == dead_before + 1, "killing one leaves the others flying");
    st_check(deheli[1] == d1 && curreheli == 1, "a placed heli doesn't mark the legacy heli dead");
    enemyheli->x = 10; enemyheli->y = 120;
    HeliDestroyed(enemyheli);
    st_check(deheli[1] && curreheli == 0 && h3->alive, "the legacy heli still reports to deheli[1]");

    // With guns: each shoots at you, and their shells can down each other --
    // BomCrash has never asked whose shell it was. Not asserted, but pinned by
    // the digest below.
    st_mission(7, 150, 50);
    enemyheli->alive = true; enemyheli->x = 40; enemyheli->y = 40;
    enemyheli->xv = 0; enemyheli->yv = 0; enemyheli->fall = false; enemyheli->tag = 1;
    EntitySpawnPlaced(&p1);
    EntitySpawnPlaced(&p2);
    for (int t = 0; t < 240; t++)
    {
        FOR_HELIS(eh) if (eh->alive) MoveEnemyHeli(eh);
        inc(&time_);
        if (time_ == 20) Enemyshoot();
        if (time_ > 59) time_ = 0;
        if (bombtotal > 0) CheckBomb();
        man.x = x + 7; man.y = y - 2;
    }
    alive = 0;
    FOR_HELIS(eh) alive += eh->alive;
    printf("info three armed helis after 240 ticks: %d up, %d dead\n", alive, deadheli);
}

static void st_pool(void)
{
    char what[160];
    EntityPool p;
    ent_pool_init(&p);
    int n = 0;
    while (ent_spawn(&p, K_SOLDIER)) n++;
    snprintf(what, sizeof what, "the pool holds exactly %d (%d)", ENT_POOL, n);
    st_check(n == ENT_POOL, what);
    for (int i = 0; i < ENT_POOL; i++) ent_at(&p, i)->time = (int16_t) i;
    ent_free(&p, ent_nth(&p, K_SOLDIER, 5));
    st_check(ent_nth(&p, K_SOLDIER, 5)->time == 5 && ent_nth(&p, K_SOLDIER, 4)->time == 3,
             "freeing the 5th slides the 6th into its place, like DeleteMan");
    Entity *e = ent_spawn(&p, K_TANK);
    st_check(e && ent_at(&p, ENT_POOL - 1) == e, "a new spawn goes to the back of the order");

    // The soft per-screen budget, on a real mission.
    st_mission(7, 150, 50);
    MapEntity pe = { "flak", 0, 150, true, 0 };
    for (int k = 0; k < 20; k++) { pe.x = (int16_t) (k * 14); EntitySpawnPlaced(&pe); }
    snprintf(what, sizeof what, "placements stop at the screen budget of %d (%d)",
             ENT_SCREEN_BUDGET, ent_count_on_screen(&ents, 7));
    st_check(ent_count_on_screen(&ents, 7) == ENT_SCREEN_BUDGET, what);
    pe.x = 0;
    for (int k = 0; k < 20; k++) { onscreen = (int16_t) (8 + k % 3); EntitySpawnPlaced(&pe); }
    snprintf(what, sizeof what, "and leave %d slots for paratroopers (%d free)",
             PLACEMENT_RESERVE, ent_free_slots(&ents));
    st_check(ent_free_slots(&ents) == PLACEMENT_RESERVE, what);
}

static void st_arbiter(void)
{
    int hz = 0;
    snd_commit();
    snd_request(SND_ENEMY, 1000, 80);
    snd_request(SND_ENEMY, 900, 20);
    snd_request(SND_ENEMY, 800, 50);
    st_check(snd_pending(&hz) == SND_ENEMY && hz == 900, "the nearest enemy wins among enemies");
    snd_request(SND_RELEASE, 0, 0);
    st_check(snd_pending(&hz) == SND_ENEMY && hz == 900, "a release doesn't cut an enemy off");
    snd_request(SND_PLAYER_WEAPON, 2500, 0);
    st_check(snd_pending(&hz) == SND_PLAYER_WEAPON && hz == 2500, "your weapon beats any enemy");
    snd_request(SND_PLAYER_DAMAGE, 50, 0);
    snd_request(SND_PLAYER_WEAPON, 600, 0);
    st_check(snd_pending(&hz) == SND_PLAYER_DAMAGE && hz == 50, "hitting the ground beats everything");
    snd_commit();
    st_check(snd_pending(NULL) == -1, "a commit forgets every request");

    // Eight enemies at once still come out as one clear voice: the nearest.
    for (int k = 0; k < 8; k++) snd_request(SND_ENEMY, 1000 + 100 * k, 200 - 20 * k);
    st_check(snd_pending(&hz) == SND_ENEMY && hz == 1700, "eight enemies: the nearest is heard");
    snd_commit();
}

int entity_selftest(void)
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

    st_flak();
    st_helis();
    st_pool();
    st_arbiter();

    // Pin the end state of the scripted scenarios (the sim digest's own hash).
    printf("digest %016llx\n", (unsigned long long) harness_sim_hash());
    st_free_holes();
    printf(st_failures ? "entity selftest: %d FAILED\n" : "entity selftest: all passed\n", st_failures);
    return st_failures ? 1 : 0;
}
