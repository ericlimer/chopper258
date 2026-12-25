#pragma once
//
// --procgen-selftest (Phase 10, issue #12): generated theatres, checked by the
// game that has to fly them. #included at the end of chopper2.c; run headless
// with the real data loaded (tests/procgen.sh, against tests/procgen.expected).
//
//  1. 1000 seeds, depths 1-10. Each theatre is written twice (the same bytes:
//     reproducible), fits in a save, and goes into the world through the
//     loaders a hand-authored expansion does (EndlessInstall). Then it must be
//     playable, read off the terrain model the game derives from it:
//       reachable   the screens chain west to east and back, and the sky is
//                   open from the flight ceiling to y 40 across every screen
//       landable    both bases' take-off spots sit the chopper on its pad
//       buildable   every screen has an emplacement slot
//     ...and its content sound: every placement on level ground and out of the
//     water, every briefing fits its box, every debrief its rows, and the push
//     missions carry the front all the way to the victory line.
//  2. A war-won campaign goes four theatres deep through the hub's own code:
//     each opened for its price, frozen into the save (which round-trips and
//     loads back), won push by push, then pushed about by the enemy.
//  3. The world is exactly what it was when the theatre leaves it.
//
// The digest over all 1000 theatres is what proves "same seed, same map" across
// machines: it is in tests/procgen.expected.

static int pg_failed, pg_checks;

static void pg_check(bool ok, const char *fmt, ...)
{
    pg_checks++;
    if (ok) return;
    if (pg_failed++ < 20) {
        va_list ap;
        va_start(ap, fmt);
        printf("FAIL ");
        vprintf(fmt, ap);
        printf("\n");
        va_end(ap);
    }
}

typedef struct {
    long screens, lakes, peaks_high, wind, fog, dark, placements, helis, slots, bytes_max, ops;
    long kinds[6];
} PgStats;

// Everything about the theatre on the arc now. `label` names it in failures.
static void pg_playable(const char *label, PgStats *st)
{
    const CampaignRules *x = rules_theatre(camp_root);
    pg_check(x != NULL, "%s: no theatre on the arc", label);
    if (!x) return;
    int n = x->nscreens;
    const int *ids = x->screens;
    st->screens += n;

    // reachable: a chain of links, and an open sky over every column
    for (int i = 0; i < n; i++) {
        pg_check(map_east_at(world_map, ids[i], 100, map_owner(world_map, ids[0])) == (i + 1 < n ? ids[i + 1] : ids[i] + 1),
                 "%s: screen %d doesn't lead east to the next", label, ids[i]);
        pg_check(map_west_at(world_map, ids[i], 100, map_owner(world_map, ids[0])) == (i > 0 ? ids[i - 1] : ids[i] - 1),
                 "%s: screen %d doesn't lead west to the last", label, ids[i]);
        bool open = true;
        for (int xx = 0; xx < TERRAIN_W && open; xx++) open = terrain_sky(world_terrain, ids[i], xx) > 40;
        pg_check(open, "%s: screen %d has terrain in the sky (y 15-40)", label, ids[i]);
        int ns = terrain_slots(world_terrain, ids[i], NULL, 0);
        pg_check(ns > 0, "%s: screen %d has no emplacement slot", label, ids[i]);
        st->slots += ns;
        MapWeather w = map_weather(world_map, ids[i]);
        st->wind += w.wind != 0;
        st->fog += w.fog;
        st->dark += w.dark;
        int nw;
        map_water(world_map, ids[i], &nw);
        st->lakes += nw;
        for (int xx = 0; xx < TERRAIN_W; xx++)
            if (terrain_height(world_terrain, ids[i], xx) < 100) { st->peaks_high++; break; }

        // every placement stands on level, dry ground (helicopters fly)
        int ne;
        const MapEntity *pe = map_entities(world_map, ids[i], &ne);
        pg_check(ne <= 10, "%s: screen %d has %d placements", label, ids[i], ne);
        for (int k = 0; k < ne; k++) {
            st->placements++;
            const EntityDef *d = entity_def(entity_defs, entity_kind(entity_defs, pe[k].kind));
            if (!d || d->legacy) { st->helis++; continue; }
            static const char *const kn[6] = { "flak", "sam", "halftrack", "mast", "fueldump", "hq" };
            for (int q = 0; q < 6; q++) st->kinds[q] += strcmp(pe[k].kind, kn[q]) == 0;
            int g = terrain_height(world_terrain, ids[i], pe[k].x);
            bool level = g < TERRAIN_NO_GROUND;
            for (int c = pe[k].x; c < pe[k].x + d->w && level; c++)
                level = terrain_height(world_terrain, ids[i], c) == g && !terrain_is_water(world_terrain, ids[i], c, g - 1);
            pg_check(level, "%s: the %s at screen %d x %d isn't on level dry ground", label, pe[k].kind, ids[i], pe[k].x);
        }
    }

    // landable: both bases take off sitting on their pads
    int bases = 0;
    for (int b = 0; b < x->nbuildings; b++) {
        if (x->buildings[b].fn != BLD_BASE) continue;
        int s = x->buildings[b].screen;
        int16_t tx, ty;
        bool good = map_takeoff(world_map, s, &tx, &ty);
        if (good) {
            int g = terrain_height(world_terrain, s, tx);
            good = terrain_on_pad(world_terrain, s, tx + 7, ty - 2) && terrain_landable(world_terrain, s, tx, TERRAIN_HELI_W) &&
                   ty == g - 2;
        }
        pg_check(good, "%s: the base on screen %d doesn't sit the chopper on its pad", label, s);
        bases++;
    }
    pg_check(bases == 2, "%s: %d bases, not 2", label, bases);

    // the missions: briefings fit, debriefs fit, and the pushes reach the line
    int furthest = x->start_front_line;
    for (int k = 0; k < x->npool; k++) {
        const PoolEntry *e = &x->pool[k];
        const Mission *m = camp_mission(e->mission);
        pg_check(m != NULL, "%s: pool mission %d doesn't exist", label, e->mission);
        if (!m) continue;
        st->ops++;
        int lines = text_line_count(4, MISSION_BRIEFING_W, m->briefing);
        int room = (m->briefing_bottom - 15 - 4 - MISSION_BRIEFING_Y) / 8;
        pg_check(lines <= room, "%s: mission %d's briefing needs %d lines, the box has %d", label, m->id, lines, room);
        for (int o = 0; o < m->noutcomes; o++) {
            pg_check(m->outcomes[o].nlines <= 5, "%s: mission %d outcome %d has %d lines", label, m->id, o, m->outcomes[o].nlines);
            for (int l = 0; l < m->outcomes[o].nlines; l++)
                pg_check(strlen(m->outcomes[o].lines[l].text) <= 35, "%s: mission %d: \"%s\" is too wide", label, m->id,
                         m->outcomes[o].lines[l].text);
        }
    }
    // ( a push is offered while its screen is within reach of the line, and
    //   winning it moves the line past that screen )
    for (bool moved = true; moved;) {
        moved = false;
        for (int k = 0; k < x->npool; k++) {
            const PoolEntry *e = &x->pool[k];
            if (e->push && e->theatre >= furthest && e->theatre < furthest + x->push_reach) {
                furthest = e->theatre + 1;
                moved = true;
            }
        }
    }
    pg_check(furthest >= x->victory_front_line, "%s: the pushes stop at screen %d, short of %d", label, furthest,
             x->victory_front_line);
}

int procgen_selftest(void)
{
    if (!endless_cfg) { printf("FAIL no data/endless.json\n"); return 1; }
    static char a[CAMPAIGN_THEATRE_MAX + 1], b[CAMPAIGN_THEATRE_MAX + 1];
    int screens0 = map_screen_count(world_map), ents0 = map_entity_total(world_map), maps0 = camp_root->nmaps;
    uint64_t digest = harness_fnv_init();
    PgStats st;
    memset(&st, 0, sizeof st);

    // 1. A thousand theatres.
    for (int i = 1; i <= 1000; i++) {
        uint64_t seed = (uint64_t) i * 0x9e3779b97f4a7c15ULL;
        int depth = 1 + (i - 1) % 10;
        char label[48], err[256];
        snprintf(label, sizeof label, "seed %d depth %d", i, depth);
        size_t na = procgen_theatre(endless_cfg, seed, depth, a, sizeof a);
        size_t nb = procgen_theatre(endless_cfg, seed, depth, b, sizeof b);
        pg_check(na > 0, "%s: doesn't fit in a save (%d bytes)", label, CAMPAIGN_THEATRE_MAX);
        pg_check(na == nb && memcmp(a, b, na) == 0, "%s: two runs wrote different theatres", label);
        if (!na) continue;
        if ((long) na > st.bytes_max) st.bytes_max = (long) na;
        digest = harness_fnv(digest, a, na);
        bool in = EndlessInstall(a, depth, err, sizeof err);
        pg_check(in, "%s: doesn't load: %s", label, err);
        if (in) pg_playable(label, &st);
    }
    EndlessUninstall();
    printf("theatres: 1000 seeds, depths 1-10, %ld screens, %ld lakes, %ld high peaks, the biggest %ld bytes\n",
           st.screens, st.lakes, st.peaks_high, st.bytes_max);
    printf("weather: %ld windy, %ld foggy, %ld dark screens\n", st.wind, st.fog, st.dark);
    printf("placements: %ld (flak %ld, sam %ld, halftrack %ld, mast %ld, fueldump %ld, hq %ld, heli %ld), %ld slots\n",
           st.placements, st.kinds[0], st.kinds[1], st.kinds[2], st.kinds[3], st.kinds[4], st.kinds[5], st.helis, st.slots);
    printf("operations: %ld\n", st.ops);
    printf("digest %016" PRIx64 "\n", digest);

    // 2. Four theatres deep, as COMMAND does it.
    static Campaign sc;
    CampaignDefaults d;
    campaign_defaults(&d, "Endless");
    campaign_new(&sc, &d, NULL);
    for (int i = 1; i < camp_root->nmaps; i++) rules_map_init(camp_root->maps[i], &sc.maps[sc.nmaps++]);
    for (int i = 0; i < sc.nmaps; i++) {
        const CampaignRules *mr = rules_map(camp_root, sc.maps[i].id);
        sc.maps[i].front_line = (int16_t) mr->victory_front_line;
    }
    int authored = sc.nmaps;
    sc.state = CAMPAIGN_WON;
    sc.funds = 100000;
    Campaign *saved = cur_campaign;
    cur_campaign = &sc;
    rng_set_seeds(77, 1);
    char msg[160];
    for (int depth = 1; depth <= 4; depth++) {
        int32_t funds = sc.funds;
        pg_check(EndlessReady(msg, sizeof msg), "depth %d: not ready: %s", depth, msg);
        bool went = EndlessGoDeeper(msg, sizeof msg);
        pg_check(went, "depth %d: didn't go deeper: %s", depth, msg);
        if (!went) break;
        const CampaignRules *x = rules_theatre(camp_root);
        pg_check(sc.depth == depth && x && x->depth == depth, "depth %d: the campaign is at depth %d", depth, (int) sc.depth);
        pg_check(sc.nmaps == authored + 1 && sc.current_map == authored, "depth %d: %d maps, on map %d", depth, sc.nmaps,
                 sc.current_map);
        pg_check(sc.funds == funds - procgen_open_price(endless_cfg, depth), "depth %d: it cost $%d", depth,
                 (int) (funds - sc.funds));
        bool push = false;
        for (int k = 0; k < sc.noffered; k++) {
            const PoolEntry *e = camp_entry(sc.offered[k]);
            push |= e && e->push && rules_for_mission(camp_root, sc.offered[k]) == x;
        }
        pg_check(push, "depth %d: COMMAND offers no push in the theatre", depth);
        pg_check(!EndlessReady(NULL, 0), "depth %d: ready to go deeper before the theatre is won", depth);
        printf("depth %d: %s, %d screens, %d missions, $%d to open\n", depth, x->title, x->nscreens, x->npool,
               procgen_open_price(endless_cfg, depth));

        // the save carries it, and it loads back from the save
        size_t len;
        char *text = campaign_write(&sc, &len);
        static Campaign back;
        char err[256];
        int from;
        bool read = text && campaign_read(text, len, &d, &back, &from, err, sizeof err);
        pg_check(read && campaign_equal(&sc, &back), "depth %d: the save doesn't round-trip: %s", depth, read ? "differs" : err);
        free(text);
        if (read) {
            bool in = EndlessInstall(back.theatre, back.depth, err, sizeof err);
            pg_check(in, "depth %d: the saved theatre doesn't load back: %s", depth, err);
        }
        camp_use_map(sc.current_map);

        // win it, push by push, in theatre order
        x = rules_theatre(camp_root);
        bool won = false, victory = false;
        for (int s = 0; s < x->nscreens; s++)
            for (int k = 0; k < x->npool; k++) {
                const PoolEntry *e = &x->pool[k];
                if (!e->push || e->theatre != x->screens[s]) continue;
                SortieReport r = { e->mission, 0, 10, false, { 0, 0, 0 }, 1 };
                Settlement t = campaign_settle(&sc, x, &r);
                won |= t.map_won;
                victory |= t.victory;
            }
        pg_check(won && !victory && sc.state == CAMPAIGN_WON, "depth %d: winning every push didn't win the theatre", depth);
        pg_check(EndlessReady(NULL, 0), "depth %d: a won theatre doesn't open the next", depth);
        // ...and the enemy pushes back: in bounds, the line never west of its min
        for (int t = 0; t < 20; t++) {
            EnemyTurn out[CAMPAIGN_MAX_MAPS];
            campaign_world_turn(&sc, camp_root, world_random, out);
        }
        pg_check(sc.maps[authored].front_line >= x->enemy.min_front_line, "depth %d: the enemy pushed the line to %d", depth,
                 sc.maps[authored].front_line);
        // put the line back, as a commander would
        sc.maps[authored].front_line = (int16_t) x->victory_front_line;
        sc.state = CAMPAIGN_WON;
    }
    cur_campaign = saved;

    // 3. Out again, without a trace.
    EndlessUninstall();
    pg_check(map_screen_count(world_map) == screens0 && map_entity_total(world_map) == ents0 && camp_root->nmaps == maps0,
             "the world didn't go back to %d screens, %d placements, %d maps", screens0, ents0, maps0);
    pg_check(terrain_height(world_terrain, procgen_first_screen(endless_cfg), 100) == TERRAIN_NO_GROUND,
             "the terrain model still has a theatre screen");

    printf("%s procgen selftest (%d checks)\n", pg_failed ? "FAIL" : "PASS", pg_checks);
    return pg_failed ? 1 : 0;
}
