#pragma once
//
// Missions as data, the game side (Phase 5 part A, issue #7).
//
// #included into chopper2.c after the globals (like entity_game.h), so the
// condition atoms read the game's state directly. game/mission.c loads and
// validates the files; this file decides what an atom means and runs effects.
//
// Where the old mission-id dispatch sat, the game now calls one of these:
//
//   MissionSet()               setup effects (was the MissionSet() if-chain)
//   mission_event(EV_TICK)      Main(), where `mis == 8`'s capsule check was
//   mission_event(EV_SCREEN_DRAWN)  Doscreen(), after the screen's buildings
//   mission_event(EV_REARM)     Rearm(), on a pad a rearm trigger claims
//   mission_event(EV_CRUISE_DESTROYED)  CruiseCrash(), where `mis == 18` was
//   mission_outcome()          MissionResults(), instead of its 20-case switch
//
// Every one of them runs nothing when there is no mission (practice).

#include "game/mission.h"

void CalcTime();

static const Missions *world_missions;
static const Mission  *cur_mission;      // NULL in practice; survives into the next Start()
static int16_t         mission_roll;     // the d10 MissionSet() draws (was its local rand2)
static Loadout         loadout;          // the current sortie's ammo (was `level`)
static int16_t         mission_hate;     // the last MissionResults() verdict (Phase 7's ledger reads it)

bool game_set_missions(const Missions *ms, char *err, size_t errlen);

// --- conditions -----------------------------------------------------------
typedef struct {
    bool           outcome;   // evaluating a result rule (elapsed is the mission's final time)
    double         elapsed;   // outcome: CalcDif at the end of the mission
    const int16_t *score;     // outcome: the score so far
    const char    *rank;      // outcome: the pilot's rank (Pascal string)
} MissionCtx;

static bool cond_holds(const CondList *c, const MissionCtx *cx);

static bool entity_dead(const Cond *a)
{
    switch (a->ent) {
    case ENT_REF_HELI:   return deheli[a->a[0]];
    case ENT_REF_TANK:   return !tank->alive;
    case ENT_REF_PLANE:  return !pl->alive;
    case ENT_REF_CRUISE: return !cruise->alive;
    }
    return false;
}

// The mission clock. In a trigger it reads the clock now (CalcTime(), which
// sets CalcDif -- part of the sim digest, so only evaluate it where the
// original did); in an outcome it is the time the mission ended with.
static double mission_elapsed(const MissionCtx *cx)
{
    if (cx->outcome) return cx->elapsed;
    CalcTime();
    return CalcDif;
}

static bool atom_holds(const Cond *a, const MissionCtx *cx)
{
    switch (a->op) {
    case C_SCREEN:       return onscreen == a->a[0];
    case C_STEP:         return step == a->a[0];
    case C_EJECTED:      return (eject > 0) == a->flag;
    case C_MAN_IN_RECT:  return man.x > a->a[0] && man.y > a->a[1] && man.x < a->a[2] && man.y < a->a[3];
    case C_HELI_IN_RECT: return x > a->a[0] && y > a->a[1] && x < a->a[2] && y < a->a[3];
    case C_ELAPSED_LT:   return mission_elapsed(cx) < a->a[0];
    case C_ELAPSED_LE:   return mission_elapsed(cx) <= a->a[0];
    case C_ROLL:         return mission_roll >= a->a[0] && mission_roll < a->a[1];
    case C_PILOT_ALIVE:  return (man.cond > 0) == a->flag;
    case C_ENTITY_DEAD:  return entity_dead(a);
    case C_ENTITY_ALIVE: return !entity_dead(a);
    case C_BUILDING_DEAD:  return !building[a->a[0]];
    case C_BUILDING_ALIVE: return building[a->a[0]];
    case C_BASE_HIT:     return (i16(cruise->xv) == -32) == a->flag;
    case C_BUILDINGS_DEAD: {
        long n = 0;
        for (int i = 0; i < a->nlist; i++) if (!building[a->list[i]]) n++;
        return n >= a->a[0] && n <= a->a[1];
    }
    case C_SCORE_GT:     return cx->score && *cx->score > a->a[0];
    case C_SCORE_EQ:     return cx->score && *cx->score == a->a[0];
    case C_RANK_IN:
        for (int i = 0; cx->rank && i < a->nstrs; i++) if (pstreq(cx->rank, a->strs[i])) return true;
        return false;
    case C_CRUISE_NEAR_CHOPPER: return cruise->x < x + a->a[0] && cruise->x > x - a->a[0];
    case C_CRUISE_WORLD_X_LT:   return cruise->x < a->a[0] + (3 - onscreen) * 320;
    case C_PLACED_DEAD:
        for (int i = 0; i < a->nstrs; i++) if (!PlacedDead(a->strs[i])) return false;
        return true;
    case C_PLACED_ALIVE:
        for (int i = 0; i < a->nstrs; i++) if (PlacedDead(a->strs[i])) return false;
        return true;
    case C_ANY:
        for (int i = 0; i < a->nsub; i++) if (cond_holds(&a->sub[i], cx)) return true;
        return false;
    case C_NOT:          return !cond_holds(&a->sub[0], cx);
    }
    return false;
}

// Atoms are tested in file order and stop at the first that fails, so a
// clock read ("elapsed_lt") written last is only taken when the rest hold.
static bool cond_holds(const CondList *c, const MissionCtx *cx)
{
    for (int i = 0; i < c->n; i++) if (!atom_holds(&c->atoms[i], cx)) return false;
    return true;
}

// --- effects --------------------------------------------------------------
static void effect_spawn(const Effect *e)
{
    switch (e->spawn) {
    case ENT_REF_HELI:   // ( the legacy heli slot, flying in from somewhere )
        enemyheli->alive = true;
        enemyheli->x = e->x;
        enemyheli->y = e->y;
        enemyheli->xv = 0;
        enemyheli->yv = 0;
        curreheli = (int16_t) e->tag;
        enemyheli->tag = (int16_t) e->tag;
        break;
    case ENT_REF_CRUISE:
        cruise->alive = true;
        cruise->x = i16(e->x);
        cruise->y = i16(e->y);
        cruise->xv = i16(e->xv);
        cruise->yv = i16(e->yv);
        break;
    case ENT_REF_PLANE:
        pl->alive = true;
        if (e->has_x) pl->x = e->x;
        break;
    }
}

static void effects_run(const EffectList *l, const MissionCtx *cx)
{
    for (int i = 0; i < l->n; i++) {
        const Effect *e = &l->e[i];
        if (!cond_holds(&e->when, cx)) continue;
        switch (e->op) {
        case E_SET_STEP:  step = (int16_t) e->a[0]; break;
        case E_MESSAGE:
            gotoxy (1,1);
            writeln_str(e->text);
            if (e->delay > 0) delay ((uint16_t) e->delay);
            break;
        case E_DRAW:      draw ((int16_t) e->a[0], (int16_t) e->a[1], (int16_t) e->a[2],
                                (int16_t) e->a[3], (int16_t) e->a[4]); break;
        case E_SET_SCENE: scene = strcmp(e->text, "night") == 0 ? "night" : "day"; break;
        case E_SPAWN:     effect_spawn(e); break;
        case E_CLEAR_HELI_POSTS:
            for (int k = 0; k < e->na; k++) eheli[e->a[k]] = true;
            break;
        case E_FLASH:     // ( the nuke: was mission 18's CruiseCrash() hook )
            setbkcolor (15);
            setbkcolor (bkcolor);
            palette (3);
            palette (2);
            break;
        }
    }
}

// --- the hooks the translated code calls -----------------------------------
static void mission_event(MissionEvent ev)
{
    if (!cur_mission) return;
    MissionCtx cx = { 0 };
    for (int i = 0; i < cur_mission->ntriggers; i++) {
        const Trigger *t = &cur_mission->triggers[i];
        if (t->on != ev) continue;
        if (ev == EV_REARM && t->screen != onscreen) continue;
        if (cond_holds(&t->when, &cx)) effects_run(&t->then, &cx);
    }
}

// Does a rearm trigger own this pad? Then the "Are you returning?" prompt
// doesn't appear there -- mission 6 can't be flown home from NorthCape.
static bool mission_claims_rearm(int16_t screen)
{
    for (int i = 0; cur_mission && i < cur_mission->ntriggers; i++)
        if (cur_mission->triggers[i].on == EV_REARM && cur_mission->triggers[i].screen == screen)
            return true;
    return false;
}

// Choose the sortie's ammo and enemy fire cadence: the mission's, or in
// practice the defaults with no extra fire (the old practice never set `lvl`,
// so a fresh game flew it at 0).
static void ApplyLoadout()
{
    if (cur_mission) {
        loadout = cur_mission->loadout;
        fire_cadence = (char) cur_mission->fire_cadence;
    } else {
        loadout = (Loadout) { MISSION_DEFAULT_AMMO, MISSION_DEFAULT_REARM,
                              MISSION_DEFAULT_EJECT_AMMO, MISSION_DEFAULT_PICKUP_AMMO };
        fire_cadence = 0;
    }
    ammo = (int16_t) loadout.ammo;
}

// --- outcome --------------------------------------------------------------
typedef void (*MissionTextFn)(int16_t x, int16_t y, const char *s);

typedef struct {
    int16_t     score;
    int16_t     hate;            // -3..2: how the General takes it (see General())
    const char *pilot_status;    // NULL, or a roster status the result sets
} MissionResult;

// Apply every rule whose condition holds, in order. With no rule at all
// matching, the original read an uninitialised score; it is 0 here, and the
// General is not pleased (hate 2).
static void mission_outcome(const Mission *m, const char *rank, double timedif,
                            MissionResult *r, MissionTextFn text)
{
    r->score = 0;
    r->hate = 2;
    r->pilot_status = NULL;
    MissionCtx cx = { true, timedif, &r->score, rank };
    for (int i = 0; i < m->noutcomes; i++) {
        const OutcomeRule *o = &m->outcomes[i];
        if (!cond_holds(&o->when, &cx)) continue;
        for (int k = 0; k < o->nlines; k++) text (65, (int16_t) o->lines[k].y, o->lines[k].text);
        if (o->has_score) r->score = (int16_t) o->score;
        if (o->score_is_screen) r->score = onscreen;
        if (o->has_add) inc_by(&r->score, (int16_t) o->add);
        if (o->has_hate) r->hate = (int16_t) o->hate;
        if (o->pilot_status) r->pilot_status = o->pilot_status;
    }
}

// --- validation against the engine's tables --------------------------------
static bool cond_check(const CondList *c, char *err, size_t errlen, int id)
{
    for (int i = 0; i < c->n; i++) {
        const Cond *a = &c->atoms[i];
        if ((a->op == C_BUILDING_DEAD || a->op == C_BUILDING_ALIVE) &&
            (a->a[0] < 1 || a->a[0] > NumofBuildings)) {
            snprintf(err, errlen, "mission %d: building slot %ld doesn't exist (1-%d)", id, a->a[0], NumofBuildings);
            return false;
        }
        for (int k = 0; a->op == C_BUILDINGS_DEAD && k < a->nlist; k++)
            if (a->list[k] < 1 || a->list[k] > NumofBuildings) {
                snprintf(err, errlen, "mission %d: building slot %ld doesn't exist (1-%d)", id, a->list[k], NumofBuildings);
                return false;
            }
        for (int k = 0; (a->op == C_PLACED_DEAD || a->op == C_PLACED_ALIVE) && k < a->nstrs; k++)
            if (!map_entity_by_tag(world_map, a->strs[k], NULL)) {
                snprintf(err, errlen, "mission %d: no map placement is tagged \"%s\"", id, a->strs[k]);
                return false;
            }
        for (int k = 0; k < a->nsub; k++) if (!cond_check(&a->sub[k], err, errlen, id)) return false;
    }
    return true;
}

static bool effects_check(const EffectList *l, char *err, size_t errlen, int id)
{
    for (int i = 0; i < l->n; i++) if (!cond_check(&l->e[i].when, err, errlen, id)) return false;
    return true;
}

// Every condition and effect of every mission in `ms`, against the engine's
// tables. Also run on the campaign's operations (game/campaign_hub.h).
static bool missions_check(const Missions *ms, char *err, size_t errlen)
{
    for (int i = 0; i < ms->n; i++) {
        const Mission *m = &ms->m[i];
        if (!effects_check(&m->setup, err, errlen, m->id)) return false;
        for (int t = 0; t < m->ntriggers; t++)
            if (!cond_check(&m->triggers[t].when, err, errlen, m->id) ||
                !effects_check(&m->triggers[t].then, err, errlen, m->id)) return false;
        for (int o = 0; o < m->noutcomes; o++)
            if (!cond_check(&m->outcomes[o].when, err, errlen, m->id)) return false;
    }
    return true;
}

bool game_set_missions(const Missions *ms, char *err, size_t errlen)
{
    if (!missions_check(ms, err, errlen)) return false;
    for (int d = 1; d <= 4; d++)
        if (mission_bucket_size(ms, d) == 0) {
            snprintf(err, errlen, "no mission has \"advisory_difficulty\" %d: SELECT MISSION offers "
                     "all four choices", d);
            return false;
        }
    world_missions = ms;
    return true;
}
