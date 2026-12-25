#pragma once
//
// The game side of the entity system (Phase 4, issue #6).
//
// #included into chopper2.c after the globals, the drawing helpers and the
// map, like the other translated headers, because AI functions need the
// game's state (where the chopper is, Fire(), BlowUp()).
//
// The split of work:
//  * Legacy kinds (soldier, cruise, tank, plane, heli) are moved by their
//    translated code, at the exact place in the tick they always ran, because
//    the sim digest depends on that order. Their definitions only carry the
//    identity triple.
//  * Every other kind is pure data, driven from here: spawned from map
//    placements when the player first reaches the screen, drawn from its
//    sprite, thought about once a tick by its registered AI function, hurt by
//    bombs and blasts, and removed by one death routine.
//
// Adding an enemy kind is a JSON file in data/entities/. Adding a *behaviour*
// is one C function and one row in ai_registry below. Nothing else.

typedef void (*EntityAI)(Entity *e, const EntityDef *d);

static void ai_emplacement(Entity *e, const EntityDef *d);
static void ai_structure(Entity *e, const EntityDef *d);
static void ai_patrol(Entity *e, const EntityDef *d);

// ( The AI registry. A kind's "ai" names one of these. "legacy" marks the
//   kinds the translated code drives; it has no function here. )
static const struct { const char *name; EntityAI fn; } ai_registry[] = {
    { "legacy",      NULL },
    { "emplacement", ai_emplacement },
    { "structure",   ai_structure },   // ( Phase 9: buildings that are data )
    { "patrol",      ai_patrol },      // ( Phase 9: drives up and down the road )
};

static const EntityDefs *entity_defs;
static EntityAI         *kind_ai;      // kind_ai[kind], NULL for legacy kinds
static bool             *placed;       // placed[MapEntity.index]: spawned this mission?
static bool             *placed_dead;  // ...and destroyed (Phase 9: "placed_dead", campaign buildings)

static const EntityDef *KindDef(const Entity *e) { return entity_def(entity_defs, e->kind); }

// ( Data kinds: everything the translated code doesn't know about. )
static bool IsDataKind(const Entity *e) { return e->kind >= K_LEGACY_END; }

static bool EntityCheckPlacements(const EntityDefs *d, int owner, char *err, size_t errlen);

// Check the definitions against the AI registry and the map's placements.
// Called once at startup; a bad content file stops the game before it runs.
bool game_set_entity_defs(const EntityDefs *d, char *err, size_t errlen)
{
    entity_defs = d;
    free(kind_ai);
    kind_ai = calloc((size_t) d->n + 1, sizeof *kind_ai);
    free(placed);
    placed = calloc((size_t) map_entity_total(world_map) + 1, sizeof *placed);
    free(placed_dead);
    placed_dead = calloc((size_t) map_entity_total(world_map) + 1, sizeof *placed_dead);
    if (!kind_ai || !placed || !placed_dead) { snprintf(err, errlen, "out of memory"); return false; }

    for (int16_t k = 1; k <= d->n; k++) {
        const EntityDef *def = entity_def(d, k);
        int found = -1;
        for (size_t r = 0; r < sizeof ai_registry / sizeof ai_registry[0]; r++)
            if (strcmp(ai_registry[r].name, def->ai) == 0) found = (int) r;
        if (found < 0) {
            snprintf(err, errlen, "entity \"%s\": no AI function called \"%s\" is registered "
                     "(game/entity_game.h, ai_registry)", def->name, def->ai);
            return false;
        }
        if (def->legacy != (ai_registry[found].fn == NULL)) {
            snprintf(err, errlen, "entity \"%s\": %s", def->name, def->legacy
                     ? "the game drives this kind itself; its \"ai\" must be \"legacy\""
                     : "\"legacy\" is only for the kinds the translated code drives");
            return false;
        }
        kind_ai[k] = ai_registry[found].fn;
    }

    return EntityCheckPlacements(d, -1, err, errlen);
}

// Placements: a known kind, one the game can place, and on screen. Every map's
// (owner -1), or one map's (Phase 10: a generated theatre as it is merged in).
static bool EntityCheckPlacements(const EntityDefs *d, int owner, char *err, size_t errlen)
{
    for (int i = 0; i < map_screen_count(world_map); i++) {
        int id = map_screen_id(world_map, i), n;
        if (owner >= 0 && map_owner(world_map, id) != owner) continue;
        const MapEntity *pe = map_entities(world_map, id, &n);
        for (int k = 0; k < n; k++) {
            int16_t kind = entity_kind(d, pe[k].kind);
            const EntityDef *def = entity_def(d, kind);
            if (!def) {
                snprintf(err, errlen, "map screen %d entity %d: no kind \"%s\" in data/entities/",
                         id, k, pe[k].kind);
                return false;
            }
            if (def->legacy && kind != K_HELI) {
                snprintf(err, errlen, "map screen %d entity %d: \"%s\" can't be placed from map "
                         "data (only \"heli\" and data kinds can)", id, k, pe[k].kind);
                return false;
            }
            if (!def->legacy && pe[k].x + def->w > 320) {
                snprintf(err, errlen, "map screen %d entity %d: a %d-wide \"%s\" at x %d runs off "
                         "the screen", id, k, def->w, pe[k].kind, pe[k].x);
                return false;
            }
        }
    }
    return true;
}

// ( Phase 10: the world gained or lost placements (a theatre merged in or
//   taken out): size the per-placement flags to it, all clear. )
static bool EntitiesResize(void)
{
    size_t n = (size_t) map_entity_total(world_map) + 1;
    bool *p = calloc(n, sizeof *p), *pd = calloc(n, sizeof *pd);
    if (!p || !pd) { free(p); free(pd); return false; }
    free(placed);
    free(placed_dead);
    placed = p;
    placed_dead = pd;
    return true;
}

// ( Draw, or erase, a data kind's sprite. Its base sits on row e->y. )
static void EntityDraw(const Entity *e, const EntityDef *d, bool erase)
{
    for (int r = 0; r < d->h; r++)
        for (int c = 0; c < d->w; c++)
            if (d->sprite[r][c] != '.')
                plot(round_(e->x) + c, round_(e->y) - d->h + r, erase ? 0 : d->sprite[r][c] - '0');
}

// ( Status-line text, padded like the original's so it overwrites the last one. )
static void EntityText(const char *s)
{
    char line[25];
    snprintf(line, sizeof line, "%-24s", s);
    gotoxy (1,1);
    writeln_str(line);
}

static void EntityDestroyed(Entity *e, const EntityDef *d)
{
    e->alive = false;
    if ((e->flags & EF_PLACED) && e->tag >= 0 && e->tag < map_entity_total(world_map))
        placed_dead[e->tag] = true;   // ( Phase 9: missions and the campaign ask by tag )
    EntityDraw(e, d, true);
    if (d->death_text) EntityText(d->death_text);
    BlowUp (e->x + d->w / 2.0, e->y - d->h / 2.0, 12);
}

static void EntityHurt(Entity *e, const EntityDef *d)
{
    if (!e->alive) return;
    e->hp = e->hp - 1;
    if (e->hp < 1) EntityDestroyed(e, d);
}

// ( Placements leave this many pool slots free, so the translated code can
//   still drop a planeload of paratroopers on a busy map. With nothing placed,
//   soldiers get all 28 non-legacy slots, more than MaxSoldiers, as before. )
#define PLACEMENT_RESERVE 8

// ( One placement, the first time the player reaches its screen this mission.
//   Refused -- for the whole mission -- when the screen is at its budget
//   (ENT_SCREEN_BUDGET) or the pool is down to its reserve. )
static void EntitySpawnPlaced(const MapEntity *pe)
{
    int16_t kind = entity_kind(entity_defs, pe->kind);
    const EntityDef *d = entity_def(entity_defs, kind);
    if (!d) return;
    if (ent_count_on_screen(&ents, onscreen) >= ENT_SCREEN_BUDGET) return;
    if (ent_free_slots(&ents) <= PLACEMENT_RESERVE) return;
    Entity *e = ent_spawn(&ents, kind);
    if (!e) return;
    e->alive = true;
    e->flags = EF_PLACED;
    e->screen = onscreen;
    e->x = pe->x;
    if (kind == K_HELI)   // ( roams like the legacy heli; reports to deheli[0], nobody's )
        e->y = pe->has_y ? pe->y : 50;
    else
    {
        e->y = pe->has_y ? pe->y : terrain_height(world_terrain, onscreen, pe->x + d->w / 2);
        e->hp = (int16_t) entity_param(d, "hp", 1);
        e->tag = (int16_t) pe->index;
    }
}

// ( Doscreen: spawn this screen's placements once per mission, then draw the
//   data kinds standing on it. Does nothing at all on a screen without any. )
static void EntitiesEnterScreen()
{
    int n;
    const MapEntity *pe = map_entities(world_map, onscreen, &n);
    for (int k = 0; k < n; k++)
        if (!placed[pe[k].index])
        {
            placed[pe[k].index] = true;
            EntitySpawnPlaced(&pe[k]);
        }
    for (int s = 0; s < ENT_POOL; s++)
    {
        Entity *e = &ents.slot[s];
        if (e->kind && IsDataKind(e) && e->alive && e->screen == onscreen)
            EntityDraw(e, KindDef(e), false);
    }
}

// ( Once a tick, after the helicopters: every data kind on this screen thinks.
//   Walked by slot, not spawn order, because a blast inside an AI can delete
//   soldiers, which reshuffles the order but never moves a slot. )
static void EntitiesThink()
{
    for (int s = 0; s < ENT_POOL; s++)
    {
        Entity *e = &ents.slot[s];
        if (e->kind && kind_ai[e->kind] && e->alive && e->screen == onscreen)
            kind_ai[e->kind](e, KindDef(e));
    }
}

// ( BomCrash: a bomb or shell went off at (bx, by). Hits what it touched. )
static void EntitiesBombHit(double bx, double by)
{
    for (int s = 0; s < ENT_POOL; s++)
    {
        Entity *e = &ents.slot[s];
        if (!e->kind || !IsDataKind(e) || !e->alive || e->screen != onscreen) continue;
        const EntityDef *d = KindDef(e);
        if ((bx > e->x - 3) && (bx < e->x + d->w + 2) && (by > e->y - d->h - 3) && (by < e->y + 2))
            EntityHurt(e, d);
    }
}

// ( BlowUp / Crash: an explosion of radius ssize at (xx, yy). )
static void EntitiesBlast(double xx, double yy, int16_t ssize)
{
    for (int s = 0; s < ENT_POOL; s++)
    {
        Entity *e = &ents.slot[s];
        if (!e->kind || !IsDataKind(e) || !e->alive || e->screen != onscreen) continue;
        const EntityDef *d = KindDef(e);
        if ((e->x - ssize < xx) && (e->x + d->w + ssize > xx) &&
            (e->y - d->h - ssize < yy) && (e->y + ssize > yy))
            EntityHurt(e, d);
    }
}

// ( Per mission: forget which placements have been spawned. )
static void EntitiesReset()
{
    if (placed) memset(placed, 0, (size_t) map_entity_total(world_map) * sizeof *placed);
    if (placed_dead) memset(placed_dead, 0, (size_t) map_entity_total(world_map) * sizeof *placed_dead);
}

// ( Phase 9: the placement tagged `tag` was destroyed this mission (or was
//   already rubble at take-off, PlacedKnockOut). False for an unknown tag. )
static bool PlacedDead(const char *tag)
{
    const MapEntity *pe = map_entity_by_tag(world_map, tag, NULL);
    return pe && placed_dead && placed_dead[pe->index];
}

// ( Phase 9, campaign: a building the save says is destroyed never spawns. )
static void PlacedKnockOut(const char *tag)
{
    const MapEntity *pe = map_entity_by_tag(world_map, tag, NULL);
    if (!pe || !placed) return;
    placed[pe->index] = true;
    placed_dead[pe->index] = true;
}

// ---------------------------------------------------------------- AIs ----

// ( "emplacement": sits still and shoots up at you. Every `fire_every` ticks it
//   fires one shell at the pilot if he is on this screen, within `range`
//   pixels to either side, above it, and not within `dead_zone` pixels of
//   straight overhead -- it can't fire between its own barrels. Fire() lobs
//   short (built for the tank), so it aims `lead` percent of the way past
//   him; 140 puts the shell on a hovering chopper. Each shot plays the kind's
//   tones, one per tick, through the arbiter. )
static void ai_emplacement(Entity *e, const EntityDef *d)
{
    double cx = e->x + d->w / 2.0;
    double top = e->y - d->h;
    double dx = man.x - cx;
    double dy = man.y - top;

    if (e->voice > 0)
    {
        if (sounds > 0) snd_request(SND_ENEMY, d->tones[d->ntones - e->voice], abs_f64(dx) + abs_f64(dy));
        e->voice = e->voice - 1;
    }
    if (e->time < 32000) e->time = e->time + 1;
    if (e->time < entity_param(d, "fire_every", 60)) return;
    if ((man.x < 0) || (man.x > 320)) return;
    if ((abs_f64(dx) > entity_param(d, "range", 120)) || (abs_f64(dx) < entity_param(d, "dead_zone", 10))) return;
    if (dy > -10) return;   // ( only upward )

    e->time = 0;
    Fire (cx, top - 2, cx + dx * entity_param(d, "lead", 100) / 100.0, man.y);
    e->voice = (int16_t) d->ntones;
}

// ( "structure" (Phase 9): a building that is data. It never moves and never
//   shoots; bombs and blasts knock it down like anything else. If the kind sets
//   `ping_every`, it plays its tones every that many ticks while you are on
//   its screen: a radar mast's sweep, a generator's hum. That is how you hear
//   one you can't see yet. )
static void ai_structure(Entity *e, const EntityDef *d)
{
    long every = entity_param(d, "ping_every", 0);
    if (e->voice > 0)
    {
        double dx = man.x - (e->x + d->w / 2.0);
        if (sounds > 0) snd_request(SND_ENEMY, d->tones[d->ntones - e->voice], abs_f64(dx) + 100);
        e->voice = e->voice - 1;
    }
    if (every <= 0) return;
    if (e->time < 32000) e->time = e->time + 1;
    if (e->time < every) return;
    e->time = 0;
    e->voice = (int16_t) d->ntones;
}

// ( "patrol" (Phase 9): a vehicle on the road. Every `move_every` ticks it
//   rolls one pixel, but only onto ground that is there and level with where
//   it stands, into air that is clear, and no more than `roam` pixels from
//   where it was placed; otherwise it turns round. That keeps it from ever
//   drawing over terrain it would carve when it moved on (fact 1). It shoots
//   like an emplacement (`fire_every`, `range`, `dead_zone`, `lead`), on its own
//   clock. It starts out heading east. )
static void ai_patrol(Entity *e, const EntityDef *d)
{
    if (e->xv == 0) { e->xv = 1; e->fall = e->x; }   // ( first think: heading, home )
    if (e->engine < 32000) e->engine = e->engine + 1;
    if (e->engine >= entity_param(d, "move_every", 3))
    {
        e->engine = 0;
        int lead = e->xv > 0 ? round_(e->x) + d->w : round_(e->x) - 1;
        int base = round_(e->y);
        bool ok = lead >= 0 && lead < 320 && abs_f64(e->x + e->xv - e->fall) <= entity_param(d, "roam", 60);
        if (ok && getdotcolor(lead, base) == 0) ok = false;           // ( no road ahead )
        for (int r = base - d->h; ok && r < base; r++)
            if (getdotcolor(lead, r) != 0) ok = false;                 // ( something in the way )
        if (!ok) e->xv = -e->xv;
        else
        {
            EntityDraw(e, d, true);
            e->x = e->x + e->xv;
            EntityDraw(e, d, false);
        }
    }
    ai_emplacement(e, d);   // ( the gun on top: e->time is its clock )
}
