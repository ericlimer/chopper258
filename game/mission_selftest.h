#pragma once
//
// Headless checks for missions as data (Phase 5 part A, issue #7):
//   ./bin/chopper258 --mission-selftest      (run by tests/missions.sh)
//
// #included at the end of chopper2.c. The goldens fly three of the twenty
// missions, so the other seventeen are proven here instead: the old mission
// code is kept, verbatim, in tests/legacy/missions_legacy.h, and every check
// runs it and the data-driven replacement from the same state and demands the
// same result --
//
//   setup     every mission x every d10 roll: the state MissionSet() leaves
//   selection every SELECT MISSION choice x every d5 roll: which mission
//   outcomes  a seeded sweep of end-of-mission states per mission: score, hate,
//             roster status, and every line of text (where and what)
//   office    the General's "base lost" scene for every mission
//   triggers  mission 8's capsule (pickup + redraw), mission 6's device
//             transfer, mission 18's fallout, mission 3's strafing helis
//
// and the loadout every mission gets is what level '1' (WIMP) gave, which is
// what every golden was recorded at. It also lists the catalogue and checks
// that every briefing fits its box.

#include <stdarg.h>

static void legacy_text(int16_t x, int16_t y, const char *s);
#include "tests/legacy/missions_legacy.h"

static int ms_failures, ms_checks, ms_mark;

// ( A section's summary line: "ok" only if none of its checks failed. )
static const char *ms_section(void)
{
    const char *tag = ms_failures > ms_mark ? "FAIL" : "ok  ";
    ms_mark = ms_failures;
    return tag;
}

static void ms_check(bool ok, const char *fmt, ...)
{
    ms_checks++;
    if (ok) return;
    ms_failures++;
    va_list ap;
    va_start(ap, fmt);
    printf("FAIL ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

// --- text recorder (both sides write here) ---------------------------------
#define MS_MAX_TEXT 64
static struct { int16_t x, y; char s[64]; } ms_text[2][MS_MAX_TEXT];
static int ms_ntext[2], ms_side;

static void ms_record(int16_t x, int16_t y, const char *s)
{
    int n = ms_ntext[ms_side];
    if (n >= MS_MAX_TEXT) return;
    ms_text[ms_side][n].x = x;
    ms_text[ms_side][n].y = y;
    snprintf(ms_text[ms_side][n].s, sizeof ms_text[ms_side][n].s, "%s", s);
    ms_ntext[ms_side] = n + 1;
}
static void legacy_text(int16_t x, int16_t y, const char *s) { ms_record(x, y, s); }

static bool ms_text_same(void)
{
    if (ms_ntext[0] != ms_ntext[1]) return false;
    for (int i = 0; i < ms_ntext[0]; i++)
        if (ms_text[0][i].x != ms_text[1][i].x || ms_text[0][i].y != ms_text[1][i].y ||
            strcmp(ms_text[0][i].s, ms_text[1][i].s)) return false;
    return true;
}

static uint64_t ms_rng = 0x6d697373696f6e73ULL;   // ( the sweep's own generator, not rng_world )
static uint32_t ms_rand(uint32_t n)
{
    ms_rng ^= ms_rng << 13; ms_rng ^= ms_rng >> 7; ms_rng ^= ms_rng << 17;
    return (uint32_t) (ms_rng % n);
}

// --- setup ------------------------------------------------------------------
typedef struct {
    int16_t step, curreheli, roll_next;
    char    scene[8];
    bool    eheli[11];
    bool    ha, ca, pa;
    double  hx, hy, hxv, hyv, cx, cy, cxv, cyv, px, py;
    int16_t htag;
} SetupSnap;

static void ms_dirty(void)   // ( the same "before" state for both sides )
{
    for (int i = 1; i <= 10; i++) eheli[i] = (i % 3) == 0;
    curreheli = 7;
    scene = "day";
    step = 9;
    enemyheli->alive = false; enemyheli->x = 11; enemyheli->y = 12; enemyheli->xv = 1; enemyheli->yv = 2; enemyheli->tag = 5;
    cruise->alive = true; cruise->x = 21; cruise->y = 22; cruise->xv = 3; cruise->yv = 4;
    pl->alive = false; pl->x = -900; pl->y = 20;
}

static SetupSnap ms_snap(void)
{
    SetupSnap s;
    memset(&s, 0, sizeof s);
    s.step = step; s.curreheli = curreheli;
    snprintf(s.scene, sizeof s.scene, "%s", scene);
    for (int i = 1; i <= 10; i++) s.eheli[i] = eheli[i];
    s.ha = enemyheli->alive; s.hx = enemyheli->x; s.hy = enemyheli->y; s.hxv = enemyheli->xv; s.hyv = enemyheli->yv;
    s.htag = enemyheli->tag;
    s.ca = cruise->alive; s.cx = cruise->x; s.cy = cruise->y; s.cxv = cruise->xv; s.cyv = cruise->yv;
    s.pa = pl->alive; s.px = pl->x; s.py = pl->y;
    s.roll_next = (int16_t) world_random(1000);   // ( same number of rng_world draws? )
    return s;
}

static void ms_setup_checks(void)
{
    int checked = 0;
    for (int i = 0; i < world_missions->n; i++) {
        const Mission *m = &world_missions->m[i];
        if (m->id < 1 || m->id > 20) continue;   // ( the oracle knows the original twenty )
        for (int roll = 0; roll < 10; roll++) {
            uint64_t seed = 1;
            for (;; seed++) { rng_set_seeds(seed, 1); if (world_random(10) == roll) break; }
            ms_dirty(); rng_set_seeds(seed, 1);
            legacy_MissionSet((int16_t) m->id);
            SetupSnap a = ms_snap();
            ms_dirty(); rng_set_seeds(seed, 1);
            cur_mission = m;
            MissionSet();
            SetupSnap b = ms_snap();
            ms_check(memcmp(&a, &b, sizeof a) == 0 && mission_roll == roll,
                     "setup: mission %d, roll %d differs from the old MissionSet()", m->id, roll);
            checked++;
        }
    }
    printf("%s setup: 20 missions x 10 rolls match MissionSet() (%d states)\n", ms_section(), checked);
}

// --- selection, flags, loadout -----------------------------------------------
static void ms_pick_checks(void)
{
    for (char d = '1'; d <= '4'; d++)
        for (int16_t r = 0; r < 5; r++) {
            const Mission *m = mission_in_bucket(world_missions, d - '0', r);
            ms_check(m && m->id == legacy_pick(d, r), "selection: choice %c roll %d gives mission %d, was %d",
                     d, r, m ? m->id : 0, legacy_pick(d, r));
        }
    for (int id = 1; id <= 20; id++) {
        const Mission *m = mission_by_id(world_missions, id);
        ms_check(m != NULL, "mission %d is missing", id);
        if (!m) continue;
        ms_check(m->helis_strafe_base == legacy_helis_strafe_base((int16_t) id), "mission %d: helis_strafe_base", id);
        ms_check(m->keeps_curreheli == legacy_keeps_curreheli((int16_t) id), "mission %d: keeps_curreheli", id);
        ms_check(m->loadout.ammo == LEGACY_L1_AMMO && m->loadout.rearm == LEGACY_L1_REARM &&
                 m->loadout.eject_recovery == LEGACY_L1_EJECT && m->loadout.pickup == LEGACY_L1_PICKUP &&
                 m->fire_cadence == LEGACY_L1_LVL, "mission %d: loadout isn't level '1' (WIMP)", id);
    }
    printf("%s selection: 4 choices x 5 rolls; strafing, curreheli quirk and loadout for missions 1-20\n", ms_section());
}

// --- outcomes -----------------------------------------------------------------
static const char *const ms_ranks[] = { "Private", "2nd Liut.", "1st Liut.", "Captain", "Major" };

static void ms_outcome_checks(int per_mission)
{
    static const int16_t screens[] = { 3, 4, 7, 8, 9, 10, 11, 12, 15, 16 };
    static const int16_t conds[]   = { -3, -1, 0, 1, 2, 3 };
    static const double  times[]   = { 0, 30, 59.99, 60, 60.01, 119.99, 120, 300 };
    static const int16_t steps[]   = { 0, 1, 2, 4, 5 };
    static const int16_t xvs[]     = { 0, -4, -32 };
    long states = 0;
    for (int i = 0; i < world_missions->n; i++) {
        const Mission *m = &world_missions->m[i];
        if (m->id < 1 || m->id > 20) continue;
        for (int k = 0; k < per_mission; k++) {
            int pb = (int) ms_rand(5);   // ( dead-building density: none .. all )
            for (int b = 1; b <= NumofBuildings; b++) building[b] = ms_rand(4) >= (uint32_t) pb;
            for (int h = 1; h <= 10; h++) deheli[h] = ms_rand(2);
            cruise->alive = ms_rand(2); cruise->xv = xvs[ms_rand(3)];
            tank->alive = ms_rand(2); pl->alive = ms_rand(2);
            step = steps[ms_rand(5)];
            onscreen = screens[ms_rand(10)];
            man.cond = conds[ms_rand(6)];
            double t = times[ms_rand(8)];
            pilottype p0;
            memset(&p0, 0, sizeof p0);
            pstrcpy(p0.rank, ms_ranks[ms_rand(5)]);
            pstrcpy(p0.status, "missing");

            pilottype pa = p0, pb2 = p0;
            int16_t sa, ha, sb, hb;
            ms_side = 0; ms_ntext[0] = 0;
            legacy_results(&pa, onscreen, t, man.cond, (int16_t) m->id, building, deheli,
                           cruise->alive, tank->alive, pl->alive, i16(cruise->xv), step, &sa, &ha);
            ms_side = 1; ms_ntext[1] = 0;
            MissionVerdict(&pb2, m, onscreen, t, man.cond, &sb, &hb, ms_record);
            bool same = sa == sb && ha == hb && ms_text_same() && !memcmp(pa.status, pb2.status, sizeof pa.status);
            ms_check(same, "outcome: mission %d differs (screen %d cond %d step %d t %.2f): score %d/%d hate %d/%d",
                     m->id, onscreen, man.cond, step, t, sa, sb, ha, hb);
            states++;
            if (!same && ms_failures > 40) return;
        }
    }
    printf("%s outcomes: %ld end states x 20 missions match MissionResults() (score, hate, status, text)\n", ms_section(), states);
}

static void ms_office_checks(void)
{
    for (int id = 1; id <= 20; id++) {
        const Mission *m = mission_by_id(world_missions, id);
        stattype sa, sb;
        pstrcpy(sa, "alive"); pstrcpy(sb, "alive");
        ms_side = 0; ms_ntext[0] = 0;
        legacy_general_base_lost((int16_t) id, sa);
        ms_side = 1; ms_ntext[1] = 0;
        GeneralBaseLost(m, sb, ms_record);
        ms_check(ms_text_same() && !strcmp(sa + 1, sb + 1), "office: mission %d's base-lost scene differs", id);
    }
    printf("%s office: the General's base-lost scene for missions 1-20\n", ms_section());
}

// --- triggers -------------------------------------------------------------------
typedef struct { int16_t step; uint64_t fb; double calc; } TrigSnap;
static TrigSnap ms_tsnap(void) { TrigSnap s = { step, harness_hash_fb(), CalcDif }; return s; }

// ( Start the mission clock `secs` ago: align to a centisecond, as the clock
//   reads in centiseconds and both sides must see the same reading, then let
//   the virtual clock run. delay() takes a uint16_t, so in chunks. )
static void ms_start_clock(double secs)
{
    int64_t ns = harness_sim_now_ns() % 10000000LL;
    if (ns) udelay((uint32_t) ((10000000LL - ns) / 1000));
    gettime(&time1, &time22, &time3, &time4);
    long ms = (long) (secs * 1000 + 0.5);
    for (; ms > 1000; ms -= 1000) delay (1000);
    delay ((uint16_t) ms);
}

static void ms_trigger_checks(int samples)
{
    // ( capsule: every mission, so nothing else fires either )
    long n = 0;
    for (int i = 0; i < world_missions->n; i++) {
        const Mission *m = &world_missions->m[i];
        if (m->id < 1 || m->id > 20) continue;
        for (int k = 0; k < samples; k++) {
            static const int16_t scr[] = { 10, 11, 12 };
            int16_t os = scr[ms_rand(3)], ej = (int16_t) ms_rand(3), st = (int16_t) ms_rand(2);
            double mx = 44 + ms_rand(130) / 10.0, my = 165 + ms_rand(100) / 10.0;
            double hx = 35 + ms_rand(300) / 10.0, hy = 145 + ms_rand(100) / 10.0;
            for (int side = 0; side < 2; side++) {
                cleardevice();
                onscreen = os; eject = ej; step = st; man.x = mx; man.y = my; x = hx; y = hy;
                if (side == 0) {   // ( the arrival draw sat in Doscreen()'s case 11 )
                    legacy_capsule_tick((int16_t) m->id);
                    if (onscreen == 11) legacy_capsule_drawn((int16_t) m->id);
                }
                else { cur_mission = m; mission_event(EV_TICK); mission_event(EV_SCREEN_DRAWN); }
                static TrigSnap a;
                TrigSnap b = ms_tsnap();
                if (side == 0) a = b;
                else ms_check(a.step == b.step && a.fb == b.fb, "capsule: mission %d (screen %d eject %d step %d "
                              "man %.1f,%.1f heli %.1f,%.1f) differs", m->id, os, ej, st, mx, my, hx, hy);
            }
            n++;
        }
    }
    printf("%s capsule: %ld tick + arrival states x 20 missions match Main()/Doscreen()\n", ms_section(), n);

    // ( rearm: which pads still ask "Are you returning?", and the device transfer )
    static const double elapsed[] = { 10, 100, 119.5, 119.99, 120, 120.5, 200 };
    for (int i = 0; i < world_missions->n; i++) {
        const Mission *m = &world_missions->m[i];
        if (m->id < 1 || m->id > 20) continue;
        cur_mission = m;
        for (int16_t s = -1; s <= 19; s++) {
            onscreen = s;
            ms_check(legacy_rearm_prompts((int16_t) m->id) == !mission_claims_rearm(s),
                     "rearm: mission %d screen %d prompt differs", m->id, s);
            if (!mission_claims_rearm(s)) continue;
            for (int e = 0; e < 7; e++)
                for (int16_t st = 0; st <= 2; st++) {
                    static TrigSnap a;
                    for (int side = 0; side < 2; side++) {
                        cleardevice();
                        step = st;
                        ms_start_clock(elapsed[e]);
                        CalcDif = -1;
                        if (side == 0) legacy_rearm_transfer(); else mission_event(EV_REARM);
                        TrigSnap b = ms_tsnap();
                        if (side == 0) a = b;
                        if (side == 0 && st == 0)   // ( and the gate itself: delivered inside 120 s or not )
                            ms_check(a.step == (elapsed[e] < 120 ? 2 : 1), "rearm: the oracle's gate at %.2fs gave step %d",
                                     elapsed[e], a.step);
                        if (side == 1) ms_check(a.step == b.step && a.fb == b.fb && a.calc == b.calc,
                                      "rearm: mission %d step %d after %.2fs differs (step %d/%d, clock %.3f/%.3f)", m->id, st, elapsed[e], a.step, b.step, a.calc, b.calc);
                    }
                }
        }
    }
    printf("%s rearm: the prompt on screens -1..19 x 20 missions; mission 6's transfer around 120 s\n", ms_section());

    // ( cruise crash: mission 18's flash and step, nothing for the others )
    n = 0;
    for (int i = 0; i < world_missions->n; i++) {
        const Mission *m = &world_missions->m[i];
        if (m->id < 1 || m->id > 20) continue;
        for (int k = 0; k < samples; k++) {
            int16_t os = (int16_t) (1 + ms_rand(10)), st = (int16_t) ms_rand(2);
            double cxp = (double) ((int) ms_rand(2400) - 1200), hx = ms_rand(320);
            static TrigSnap a;
            for (int side = 0; side < 2; side++) {
                cleardevice();
                bkcolor = 1; setbkcolor (1); palette (2);
                onscreen = os; step = st; cruise->x = cxp; x = hx;
                if (side == 0) legacy_cruise_crash((int16_t) m->id);
                else { cur_mission = m; mission_event(EV_CRUISE_DESTROYED); }
                TrigSnap b = ms_tsnap();
                if (side == 0) a = b;
                else ms_check(a.step == b.step && a.fb == b.fb, "cruise crash: mission %d (screen %d cruise %.0f "
                              "heli %.0f) differs", m->id, os, cxp, hx);
            }
            n++;
        }
    }
    printf("%s cruise crash: %ld states x 20 missions match CruiseCrash()\n", ms_section(), n);
}

// --- catalogue and briefings ------------------------------------------------------
static void ms_catalogue(void)
{
    for (int i = 0; i < world_missions->n; i++) {
        const Mission *m = &world_missions->m[i];
        int lines = text_line_count(4, MISSION_BRIEFING_W, m->briefing);
        int room = (m->briefing_bottom - 15 - 4 - MISSION_BRIEFING_Y) / 8;
        printf("mission %2d  choice %d slot %d  %-14s %-18s briefing %2d/%2d lines  %d setup, %d triggers, %d outcome rules\n",
               m->id, m->advisory_difficulty, m->offer_slot, m->name, m->verb, lines, room,
               m->setup.n, m->ntriggers, m->noutcomes);
        ms_check(lines <= room, "briefing: mission %d needs %d lines, its box has room for %d", m->id, lines, room);
    }
    for (int d = 1; d <= 4; d++) printf("choice %d offers %d missions\n", d, mission_bucket_size(world_missions, d));
}

int mission_selftest(void)
{
    // ( the legacy vehicle slots and the craters, as a mission start makes them;
    //   st_free_holes() is entity_selftest.h's )
    clrscr();
    sounds = 2;
    LegacyInit();
    ResetVars();
    st_holes = true;
    setgraphmode (2);
    ms_catalogue();
    ms_setup_checks();
    ms_pick_checks();
    ms_outcome_checks(20000);
    ms_office_checks();
    ms_trigger_checks(3000);

    st_free_holes();
    printf("%s %d checks, %d failed\n", ms_failures ? "FAIL" : "ok  ", ms_checks, ms_failures);
    return ms_failures ? 1 : 0;
}
