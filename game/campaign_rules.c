//
// The campaign layer's rules (Phase 7, issue #9). See game/campaign_rules.h.
//

#include "campaign_rules.h"
#include "crater.h"
#include "base/json.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// -------------------------------------------------------------- loading ----

typedef struct {
    const Json *j;
    char       *err;
    size_t      errlen;
} Rd;

static bool fail(Rd *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->err, r->errlen, fmt, ap);
    va_end(ap);
    return false;
}

static bool only_keys(Rd *r, int obj, const char *where, const char *const *keys)
{
    if (json_kind(r->j, obj) != JSON_OBJECT) return fail(r, "%s: expected an object", where);
    for (int k = 0; k < json_len(r->j, obj); k++) {
        int kn = json_key_at(r->j, obj, k);
        bool known = false;
        for (const char *const *s = keys; *s && !known; s++) known = json_eq(r->j, kn, *s);
        if (!known) {
            char *name = json_strdup(r->j, kn);
            fail(r, "%s: unknown key \"%s\"", where, name ? name : "?");
            free(name);
            return false;
        }
    }
    return true;
}

static int need(Rd *r, int obj, const char *where, const char *key)
{
    int n = json_get(r->j, obj, key);
    if (n < 0) fail(r, "%s: missing \"%s\"", where, key);
    return n;
}

static bool get_int(Rd *r, int obj, const char *where, const char *key, long lo, long hi, int *out)
{
    long v;
    int n = need(r, obj, where, key);
    if (n < 0) return false;
    if (!json_long(r->j, n, &v) || v < lo || v > hi)
        return fail(r, "%s.%s: expected a whole number from %ld to %ld", where, key, lo, hi);
    *out = (int) v;
    return true;
}

static const char *const muni_key[MUNI_COUNT] = { "bombs", "missiles", "megabombs" };

// { "bombs": n, "missiles": n, "megabombs": n }
static bool get_munis(Rd *r, int obj, const char *where, long lo, long hi, int out[MUNI_COUNT])
{
    static const char *const keys[] = { "bombs", "missiles", "megabombs", NULL };
    if (!only_keys(r, obj, where, keys)) return false;
    for (int i = 0; i < MUNI_COUNT; i++)
        if (!get_int(r, obj, where, muni_key[i], lo, hi, &out[i])) return false;
    return true;
}

static const char *const fn_names[BLD_FUNCTION_COUNT] = { "target", "base", "emplacement", "radar", "factory" };

const char *rules_function_name(BuildingFunction f)
{
    return f >= 0 && f < BLD_FUNCTION_COUNT ? fn_names[f] : "?";
}

static bool get_bool(Rd *r, int obj, const char *where, const char *key, bool *out)
{
    int n = need(r, obj, where, key);
    if (n < 0) return false;
    if (!json_bool(r->j, n, out)) return fail(r, "%s.%s: expected true or false", where, key);
    return true;
}

// "buildings": one per slot, in order. On map 1 a building names its screen;
// on a later map (Phase 9) it names the map placement that is the building
// ("tag"), and the game fills in the screen from the map.
static bool read_buildings(Rd *r, int a, const char *where0, CampaignRules *cr, bool later)
{
    static const char *const bkeys[] = { "slot", "screen", "tag", "function", "name", NULL };
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_BUILDINGS)
        return fail(r, "%s: expected a list of at most %d", where0, CAMPAIGN_MAX_BUILDINGS);
    cr->nbuildings = json_len(r->j, a);
    for (int i = 0; i < cr->nbuildings; i++) {
        char where[64];
        snprintf(where, sizeof where, "%s[%d]", where0, i);
        int b = json_at(r->j, a, i);
        BuildingDef *d = &cr->buildings[i];
        memset(d, 0, sizeof *d);
        if (!only_keys(r, b, where, bkeys)) return false;
        if (!get_int(r, b, where, "slot", 1, CAMPAIGN_MAX_BUILDINGS, &d->slot)) return false;
        if (d->slot != i + 1) return fail(r, "%s.slot: expected %d (one entry per slot, in order)", where, i + 1);
        int t = json_get(r->j, b, "tag");
        if (t >= 0) {
            if (!later) return fail(r, "%s.tag: map 1's buildings are its slots; give a \"screen\"", where);
            if (json_get(r->j, b, "screen") >= 0) return fail(r, "%s: a \"tag\" or a \"screen\", not both", where);
            char *tg = json_strdup(r->j, t);
            if (!tg || !*tg || strlen(tg) >= sizeof d->tag) {
                free(tg);
                return fail(r, "%s.tag: expected a map placement's tag (1 to %d letters)", where, (int) sizeof d->tag - 1);
            }
            snprintf(d->tag, sizeof d->tag, "%s", tg);
            free(tg);
            d->screen = NO_SCREEN;
        } else if (later) return fail(r, "%s: a later map's building is a map placement: give its \"tag\"", where);
        else if (!get_int(r, b, where, "screen", -100, 100, &d->screen)) return false;
        int f = need(r, b, where, "function");
        if (f < 0) return false;
        d->fn = BLD_FUNCTION_COUNT;
        for (int k = 0; k < BLD_FUNCTION_COUNT; k++) if (json_eq(r->j, f, fn_names[k])) d->fn = (BuildingFunction) k;
        if (d->fn == BLD_FUNCTION_COUNT)
            return fail(r, "%s.function: expected target, base, emplacement, radar or factory", where);
        if ((f = json_get(r->j, b, "name")) >= 0) {
            char *nm = json_strdup(r->j, f);
            if (!nm || !*nm || strlen(nm) >= sizeof d->name) {
                free(nm);
                return fail(r, "%s.name: expected a name of 1 to %d letters", where, (int) sizeof d->name - 1);
            }
            snprintf(d->name, sizeof d->name, "%s", nm);
            free(nm);
        }
    }
    return true;
}

static bool read_enemy(Rd *r, int o, const char *where, EnemyRules *e)
{
    static const char *const ekeys[] = { "repair_chance", "repairs_per_turn", "reinforce_chance",
                                         "max_reinforcements", "raid_size", "attack_base",
                                         "attack_per_reinforcement", "attack_per_radar", "attack_max",
                                         "min_front_line", NULL };
    if (o < 0 || !only_keys(r, o, where, ekeys)) return false;
    if (!get_int(r, o, where, "repair_chance", 0, 100, &e->repair_chance)) return false;
    if (!get_int(r, o, where, "repairs_per_turn", 0, CAMPAIGN_MAX_BUILDINGS, &e->repairs_per_turn)) return false;
    if (!get_int(r, o, where, "reinforce_chance", 0, 100, &e->reinforce_chance)) return false;
    if (!get_int(r, o, where, "max_reinforcements", 0, CAMPAIGN_MAX_REINFORCE, &e->max_reinforcements)) return false;
    if (!get_int(r, o, where, "raid_size", 0, 8, &e->raid_size)) return false;
    if (!get_int(r, o, where, "attack_base", 0, 100, &e->attack_base)) return false;
    if (!get_int(r, o, where, "attack_per_reinforcement", 0, 100, &e->attack_per_reinforcement)) return false;
    if (!get_int(r, o, where, "attack_per_radar", 0, 100, &e->attack_per_radar)) return false;
    if (!get_int(r, o, where, "attack_max", 0, 100, &e->attack_max)) return false;
    if (!get_int(r, o, where, "min_front_line", -100, 100, &e->min_front_line)) return false;
    return true;
}

// Phase 8: "buildings", "craters", "enemy", "build".
static bool read_world(Rd *r, CampaignRules *cr)
{
    static const char *const ckeys[] = { "persist", "min_radius", "max_per_map", "smooth_per_turn", NULL };
    static const char *const pkeys[] = { "emplacement", "repair", "recapture", NULL };

    int a = need(r, 0, "campaign", "buildings");
    if (a < 0 || !read_buildings(r, a, "buildings", cr, false)) return false;

    int o = need(r, 0, "campaign", "craters");
    if (o < 0 || !only_keys(r, o, "craters", ckeys)) return false;
    if (!get_bool(r, o, "craters", "persist", &cr->craters.persist)) return false;
    if (!get_int(r, o, "craters", "min_radius", 0, CRATER_MAX_RADIUS, &cr->craters.min_radius)) return false;
    if (!get_int(r, o, "craters", "max_per_map", 0, CAMPAIGN_MAX_CRATERS, &cr->craters.max_per_map)) return false;
    if (!get_int(r, o, "craters", "smooth_per_turn", 0, CRATER_MAX_RADIUS, &cr->craters.smooth_per_turn)) return false;

    o = need(r, 0, "campaign", "enemy");
    if (o < 0 || !read_enemy(r, o, "enemy", &cr->enemy)) return false;

    o = need(r, 0, "campaign", "build_prices");
    if (o < 0 || !only_keys(r, o, "build_prices", pkeys)) return false;
    if (!get_int(r, o, "build_prices", "emplacement", 0, 100000, &cr->emplacement_price)) return false;
    if (!get_int(r, o, "build_prices", "repair", 0, 100000, &cr->repair_price)) return false;
    if (!get_int(r, o, "build_prices", "recapture", 0, 100000, &cr->recapture_price)) return false;
    return true;
}

// Every "defends" / "recaptures" names a base. A later map's buildings get
// their screens from the map, so the game checks those once it has them.
static bool check_bases(Rd *r, const CampaignRules *cr)
{
    for (int i = 0; i < cr->npool; i++) {
        const PoolEntry *p = &cr->pool[i];
        int bases[2] = { p->defends, p->recaptures };
        for (int k = 0; k < 2; k++) {
            if (bases[k] == NO_SCREEN) continue;
            bool found = false;
            for (int q = 0; q < cr->nbuildings; q++)
                found |= cr->buildings[q].fn == BLD_BASE && cr->buildings[q].screen == bases[k];
            if (!found) return fail(r, "pool[%d]: there's no base on screen %d (buildings)", i, bases[k]);
        }
    }
    return true;
}

bool rules_check_bases(const CampaignRules *cr, char *err, size_t errlen)
{
    Rd r = { NULL, err, errlen };
    return check_bases(&r, cr);
}

static bool read_pool(Rd *r, int a, const char *where0, CampaignRules *cr)
{
    static const char *const pool_keys[] = { "mission", "theatre", "push", "reward",
                                             "needs", "defends", "recaptures", "on_demand", NULL };
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) < 1 || json_len(r->j, a) > RULES_MAX_POOL)
        return fail(r, "%s: expected a list of 1 to %d missions", where0, RULES_MAX_POOL);
    cr->npool = json_len(r->j, a);
    for (int i = 0; i < cr->npool; i++) {
        char where[64];
        snprintf(where, sizeof where, "%s[%d]", where0, i);
        int e = json_at(r->j, a, i), n;
        PoolEntry *p = &cr->pool[i];
        if (!only_keys(r, e, where, pool_keys)) return false;
        if (!get_int(r, e, where, "mission", 1, 30000, &p->mission)) return false;
        if (!get_int(r, e, where, "theatre", -100, 100, &p->theatre)) return false;
        if (!get_int(r, e, where, "reward", 0, 100000, &p->reward)) return false;
        n = need(r, e, where, "push");
        if (n < 0) return false;
        if (!json_bool(r->j, n, &p->push)) return fail(r, "%s.push: expected true or false", where);
        // Phase 8: optional
        p->nneeds = 0;
        p->defends = p->recaptures = NO_SCREEN;
        p->on_demand = false;
        if ((n = json_get(r->j, e, "needs")) >= 0) {
            if (json_kind(r->j, n) != JSON_ARRAY || json_len(r->j, n) > RULES_MAX_NEEDS)
                return fail(r, "%s.needs: expected a list of at most %d building slots", where, RULES_MAX_NEEDS);
            p->nneeds = json_len(r->j, n);
            for (int k = 0; k < p->nneeds; k++) {
                long v;
                if (!json_long(r->j, json_at(r->j, n, k), &v) || v < 1 || v > cr->nbuildings)
                    return fail(r, "%s.needs[%d]: expected a building slot from 1 to %d", where, k, cr->nbuildings);
                p->needs[k] = (int) v;
            }
        }
        if (json_get(r->j, e, "defends") >= 0 && !get_int(r, e, where, "defends", -100, 100, &p->defends)) return false;
        if (json_get(r->j, e, "recaptures") >= 0 && !get_int(r, e, where, "recaptures", -100, 100, &p->recaptures))
            return false;
        if (json_get(r->j, e, "on_demand") >= 0 && !get_bool(r, e, where, "on_demand", &p->on_demand)) return false;
        if (p->defends != NO_SCREEN && p->recaptures != NO_SCREEN)
            return fail(r, "%s: a mission can't both defend and recapture", where);
        if (p->recaptures != NO_SCREEN) p->on_demand = true;
        if (p->on_demand && p->defends == NO_SCREEN && p->recaptures == NO_SCREEN)
            return fail(r, "%s.on_demand: only for a mission that defends or recaptures a base", where);
        if (p->push && p->on_demand) return fail(r, "%s: an on-demand operation can't be a push", where);
        for (int k = 0; k < i; k++)
            if (cr->pool[k].mission == p->mission)
                return fail(r, "%s: mission %d is in the pool twice", where, p->mission);
    }
    return true;
}

static bool get_name(Rd *r, int obj, const char *where, const char *key, char *out, size_t n, bool required)
{
    int v = json_get(r->j, obj, key);
    if (v < 0) {
        if (required) return fail(r, "%s: missing \"%s\"", where, key);
        return true;
    }
    char *s = json_strdup(r->j, v);
    if (!s || !*s || strlen(s) >= n) { free(s); return fail(r, "%s.%s: expected a name of 1 to %d letters", where, key, (int) n - 1); }
    snprintf(out, n, "%s", s);
    free(s);
    return true;
}

// One map after the first (Phase 9): the first map's rules with its own map,
// buildings, pool and lines. Appended to the root's arc (and owned by it from
// then on, even on failure).
static bool read_expansion(Rd *r, CampaignRules *cr, int o, const char *where, int min_wins, CampaignRules **out)
{
    static const char *const xkeys[] = { "map", "title", "after_wins", "price", "front_line",
                                         "victory_front_line", "buildings", "pool", "enemy", NULL };
    if (!only_keys(r, o, where, xkeys)) return false;
    if (cr->nmaps >= CAMPAIGN_MAX_MAPS) return fail(r, "%s: an arc holds at most %d maps", where, CAMPAIGN_MAX_MAPS);
    CampaignRules *x = malloc(sizeof *x);
    if (!x) return fail(r, "out of memory");
    *x = *cr;
    x->nmaps = 0;
    x->generated = false;
    x->depth = 0;
    cr->maps[cr->nmaps++] = x;   // ( owned by the root from here, even on failure )
    *out = x;
    x->map_index = cr->nmaps - 1;
    x->title[0] = 0;
    if (!get_name(r, o, where, "map", x->map, sizeof x->map, true)) return false;
    for (int k = 0; k < cr->nmaps - 1; k++)
        if (strcmp(cr->maps[k]->map, x->map) == 0) return fail(r, "%s.map: \"%s\" is in the arc twice", where, x->map);
    if (!get_name(r, o, where, "title", x->title, sizeof x->title, false)) return false;
    if (!get_int(r, o, where, "after_wins", 0, 10000, &x->after_wins)) return false;
    if (x->after_wins < min_wins) return fail(r, "%s.after_wins: the maps open in order (at least %d)", where, min_wins);
    if (!get_int(r, o, where, "price", 0, 1000000, &x->open_price)) return false;
    if (!get_int(r, o, where, "front_line", -100, 100, &x->start_front_line)) return false;
    if (!get_int(r, o, where, "victory_front_line", -100, 100, &x->victory_front_line)) return false;
    int n = need(r, o, where, "buildings");
    char w2[64];
    snprintf(w2, sizeof w2, "%s.buildings", where);
    if (n < 0 || !read_buildings(r, n, w2, x, true)) return false;
    snprintf(w2, sizeof w2, "%s.pool", where);
    n = need(r, o, where, "pool");
    if (n < 0 || !read_pool(r, n, w2, x)) return false;
    if ((n = json_get(r->j, o, "enemy")) >= 0) {
        snprintf(w2, sizeof w2, "%s.enemy", where);
        if (!read_enemy(r, n, w2, &x->enemy)) return false;
    }
    for (int k = 0; k < cr->nmaps - 1; k++)
        for (int q = 0; q < x->npool; q++)
            if (rules_pool_entry(cr->maps[k], x->pool[q].mission))
                return fail(r, "%s.pool: mission %d is already in %s's pool", where, x->pool[q].mission,
                            cr->maps[k]->map);
    return true;
}

// "expansions": the maps after the first (Phase 9).
static bool read_expansions(Rd *r, CampaignRules *cr)
{
    int a = json_get(r->j, 0, "expansions");
    if (a < 0) return true;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) > CAMPAIGN_MAX_MAPS - 2)
        return fail(r, "campaign.expansions: expected a list of at most %d maps (one more is kept for the "
                    "endless theatre)", CAMPAIGN_MAX_MAPS - 2);
    int prev_wins = 0;
    for (int i = 0; i < json_len(r->j, a); i++) {
        char where[40];
        snprintf(where, sizeof where, "expansions[%d]", i);
        CampaignRules *x = NULL;
        if (!read_expansion(r, cr, json_at(r->j, a, i), where, prev_wins, &x)) return false;
        prev_wins = x->after_wins;
    }
    return true;
}

// Phase 10: a generated theatre's rules, an "expansions" entry held as text.
CampaignRules *rules_add_theatre(CampaignRules *root, const char *src, size_t len, int depth,
                                 char *err, size_t errlen)
{
    rules_drop_theatre(root);
    char jerr[128];
    Json *j = json_parse(src, len, jerr, sizeof jerr);
    if (!j) { snprintf(err, errlen, "theatre: %s", jerr); return NULL; }
    char rerr[256] = "";
    Rd r = { j, rerr, sizeof rerr };
    CampaignRules *x = NULL;
    // ( the root's own fields are what an expansion copies: keep the last map's
    //   flag off the copy, then put it back )
    bool ok = read_expansion(&r, root, 0, "theatre", 0, &x);
    json_free(j);
    if (!ok) {
        snprintf(err, errlen, "%s", rerr);
        if (x) { root->nmaps--; free(x); }
        return NULL;
    }
    x->generated = true;
    x->depth = depth;
    x->last_map = false;
    x->hash = root->hash;
    return x;
}

void rules_drop_theatre(CampaignRules *root)
{
    if (root->nmaps > 1 && root->maps[root->nmaps - 1]->generated) {
        free(root->maps[root->nmaps - 1]);
        root->maps[--root->nmaps] = NULL;
    }
}

bool campaign_open_theatre(Campaign *c, const CampaignRules *root)
{
    const CampaignRules *x = rules_theatre(root);
    if (!x || campaign_map_index(c, x) >= 0) return false;
    int slot = c->nmaps;
    if (c->nmaps > 1 && !rules_map(root, c->maps[c->nmaps - 1].id)) slot = c->nmaps - 1;   // ( the old theatre )
    if (slot >= CAMPAIGN_MAX_MAPS) return false;
    c->funds = c->funds > x->open_price ? c->funds - x->open_price : 0;
    rules_map_init(x, &c->maps[slot]);
    c->nmaps = slot + 1;
    c->current_map = slot;
    c->noffered = 0;
    return true;
}

const CampaignRules *rules_theatre(const CampaignRules *root)
{
    return root && root->nmaps > 1 && root->maps[root->nmaps - 1]->generated ? root->maps[root->nmaps - 1] : NULL;
}

static bool read_rules(Rd *r, CampaignRules *cr)
{
    static const char *const keys[] = { "map", "title", "start", "victory_front_line", "offers", "push_reach",
                                        "stipend_per_screen", "recruit_price", "replacement_price",
                                        "crates", "upgrade_prices", "pilot_survival", "pool",
                                        "buildings", "craters", "enemy", "build_prices", "expansions", NULL };
    static const char *const start_keys[] = { "funds", "bombs", "missiles", "megabombs", NULL };
    static const char *const crate_keys[] = { "rounds", "price", NULL };
    static const char *const upg_keys[] = { "armor", "capacity", "engine", NULL };
    static const char *const surv_keys[] = { "per_sortie", "max", NULL };

    if (!only_keys(r, 0, "campaign", keys)) return false;

    int n = need(r, 0, "campaign", "map");
    if (n < 0) return false;
    char *s = json_strdup(r->j, n);
    if (!s || !*s || strlen(s) > CAMPAIGN_ID_MAX) { free(s); return fail(r, "campaign.map: expected a map id"); }
    snprintf(cr->map, sizeof cr->map, "%s", s);
    free(s);

    int o = need(r, 0, "campaign", "start");
    if (o < 0 || !only_keys(r, o, "start", start_keys)) return false;
    int v, m[MUNI_COUNT];
    if (!get_int(r, o, "start", "funds", 0, 1000000, &v)) return false;
    cr->start_funds = v;
    for (int i = 0; i < MUNI_COUNT; i++) {
        if (!get_int(r, o, "start", muni_key[i], 0, 30000, &v)) return false;
        cr->start_stock[i] = (int16_t) v;
    }

    if (!get_int(r, 0, "campaign", "victory_front_line", -100, 100, &cr->victory_front_line)) return false;
    if (!get_int(r, 0, "campaign", "offers", 1, CAMPAIGN_MAX_OFFERED, &cr->offers)) return false;
    if (!get_int(r, 0, "campaign", "push_reach", 1, 100, &cr->push_reach)) return false;
    if (!get_int(r, 0, "campaign", "stipend_per_screen", 0, 10000, &cr->stipend_per_screen)) return false;
    if (!get_int(r, 0, "campaign", "recruit_price", 0, 100000, &cr->recruit_price)) return false;
    if (!get_int(r, 0, "campaign", "replacement_price", 0, 100000, &cr->replacement_price)) return false;

    o = need(r, 0, "campaign", "crates");
    if (o < 0 || !only_keys(r, o, "crates", crate_keys)) return false;
    n = need(r, o, "crates", "rounds");
    if (n < 0 || !get_munis(r, n, "crates.rounds", 1, 1000, cr->crate)) return false;
    n = need(r, o, "crates", "price");
    if (n < 0 || !get_munis(r, n, "crates.price", 0, 100000, cr->crate_price)) return false;

    o = need(r, 0, "campaign", "upgrade_prices");
    if (o < 0 || !only_keys(r, o, "upgrade_prices", upg_keys)) return false;
    for (int a = 0; a < CAMPAIGN_UPGRADES; a++) {
        const char *k = campaign_upgrade_key(a);
        n = need(r, o, "upgrade_prices", k);
        if (n < 0) return false;
        if (json_kind(r->j, n) != JSON_ARRAY || json_len(r->j, n) != CAMPAIGN_UPGRADE_MAX)
            return fail(r, "upgrade_prices.%s: expected %d prices, one per level", k, CAMPAIGN_UPGRADE_MAX);
        for (int l = 0; l < CAMPAIGN_UPGRADE_MAX; l++) {
            long p;
            if (!json_long(r->j, json_at(r->j, n, l), &p) || p < 0 || p > 100000)
                return fail(r, "upgrade_prices.%s[%d]: expected a price from 0 to 100000", k, l);
            cr->upgrade_price[a][l] = (int) p;
        }
    }

    o = need(r, 0, "campaign", "pilot_survival");
    if (o < 0 || !only_keys(r, o, "pilot_survival", surv_keys)) return false;
    if (!get_int(r, o, "pilot_survival", "per_sortie", 0, 100, &cr->survival_per_sortie)) return false;
    if (!get_int(r, o, "pilot_survival", "max", 0, 100, &cr->survival_max)) return false;

    if (!read_world(r, cr)) return false;

    int a = need(r, 0, "campaign", "pool");
    if (a < 0 || !read_pool(r, a, "pool", cr) || !check_bases(r, cr)) return false;

    // Phase 9: the arc. This file's top level is its first map.
    cr->title[0] = 0;
    if (!get_name(r, 0, "campaign", "title", cr->title, sizeof cr->title, false)) return false;
    cr->map_index = 0;
    cr->after_wins = cr->open_price = 0;
    cr->start_front_line = NO_SCREEN;   // ( map 1's comes from its first base, as it always did )
    for (int i = 0; i < cr->nbuildings && cr->start_front_line == NO_SCREEN; i++)
        if (cr->buildings[i].fn == BLD_BASE) cr->start_front_line = cr->buildings[i].screen + 1;
    cr->nmaps = 1;
    cr->maps[0] = cr;
    if (!read_expansions(r, cr)) return false;
    for (int i = 0; i < cr->nmaps; i++) cr->maps[i]->last_map = i == cr->nmaps - 1;
    (void) m;
    return true;
}

CampaignRules *campaign_rules_load(const char *path, char *err, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "can't open %s", path); return NULL; }
    size_t cap = 16384, len = 0, got;
    char *src = malloc(cap);
    while (src && (got = fread(src + len, 1, cap - len, f)) > 0) {
        len += got;
        if (len == cap) { char *nb = realloc(src, cap *= 2); if (!nb) free(src); src = nb; }
    }
    fclose(f);
    if (!src) { snprintf(err, errlen, "out of memory"); return NULL; }

    char jerr[256];
    Json *j = json_parse(src, len, jerr, sizeof jerr);
    if (!j) { snprintf(err, errlen, "%s: %s", path, jerr); free(src); return NULL; }
    CampaignRules *cr = calloc(1, sizeof *cr);
    char rerr[256] = "";
    Rd r = { j, rerr, sizeof rerr };
    bool ok = cr && read_rules(&r, cr);
    if (ok) {
        uint64_t h = 0xcbf29ce484222325ULL;
        for (size_t i = 0; i < len; i++) { h ^= (unsigned char) src[i]; h *= 0x100000001b3ULL; }
        cr->hash = h;
        for (int i = 1; i < cr->nmaps; i++) cr->maps[i]->hash = h;
    } else {
        snprintf(err, errlen, "%s: %s", path, cr ? rerr : "out of memory");
        for (int i = 1; cr && i < cr->nmaps; i++) free(cr->maps[i]);
        free(cr);
        cr = NULL;
    }
    json_free(j);
    free(src);
    return cr;
}

// ---------------------------------------------------------------- rules ----

const PoolEntry *rules_pool_entry(const CampaignRules *r, int mission)
{
    for (int i = 0; i < r->npool; i++) if (r->pool[i].mission == mission) return &r->pool[i];
    return NULL;
}

int rules_screens_held(const CampaignMap *m, const int *ids, int nids)
{
    int held = 0;
    for (int i = 0; i < nids; i++) held += ids[i] < m->front_line;
    return held;
}

bool rules_eligible(const CampaignRules *r, const PoolEntry *e, int front_line)
{
    if (!e->push) return true;
    return e->theatre >= front_line && e->theatre < front_line + r->push_reach;
}

bool rules_standing(const CampaignMap *m, int slot)
{
    return slot < 1 || slot > m->nbuildings || m->building_damage[slot - 1] == 0;
}

CampaignBase *campaign_base_at(CampaignMap *m, int screen)
{
    for (int i = 0; i < m->nbases; i++) if (m->bases[i].screen == screen) return &m->bases[i];
    return NULL;
}

static CampaignBaseState base_state(const CampaignMap *m, int screen)
{
    for (int i = 0; i < m->nbases; i++) if (m->bases[i].screen == screen) return m->bases[i].state;
    return BASE_DESTROYED;   // no such base: nothing to defend, nothing to retake
}

bool rules_offerable(const CampaignRules *r, const Campaign *c, const PoolEntry *e)
{
    return rules_offerable_on(r, c, c->current_map, e);
}

bool rules_offerable_on(const CampaignRules *r, const Campaign *c, int mi, const PoolEntry *e)
{
    const CampaignMap *m = &c->maps[mi];
    if (!rules_eligible(r, e, m->front_line)) return false;
    for (int k = 0; k < e->nneeds; k++) if (!rules_standing(m, e->needs[k])) return false;
    if (e->recaptures != NO_SCREEN) return base_state(m, e->recaptures) == BASE_DESTROYED;
    if (e->defends != NO_SCREEN) {
        CampaignBaseState st = base_state(m, e->defends);
        if (st == BASE_DESTROYED) return false;
        if (e->on_demand) return st == BASE_THREATENED;
    }
    return true;
}

void campaign_draw_offers(Campaign *c, const CampaignRules *r, uint16_t (*rnd)(uint16_t))
{
    const CampaignMap *m = &c->maps[c->current_map];
    int any[RULES_MAX_POOL], na = 0;
    for (int i = 0; i < r->npool; i++) if (rules_offerable(r, c, &r->pool[i])) any[na++] = i;
    int want = r->offers < CAMPAIGN_MAX_OFFERED ? r->offers : CAMPAIGN_MAX_OFFERED;
    int pick[CAMPAIGN_MAX_OFFERED], n = 0;

    // Draw one of the offerable entries that `match` accepts (and isn't picked).
    #define DRAW_ONE(match) do { \
        int cand_[RULES_MAX_POOL], nc_ = 0; \
        for (int i_ = 0; i_ < na; i_++) { \
            const PoolEntry *e = &r->pool[any[i_]]; \
            bool taken_ = false; \
            for (int k_ = 0; k_ < n; k_++) taken_ |= pick[k_] == any[i_]; \
            if (!taken_ && (match)) cand_[nc_++] = any[i_]; \
        } \
        if (nc_ > 0 && n < want) pick[n++] = cand_[rnd((uint16_t) nc_)]; \
    } while (0)

    for (int b = 0; b < m->nbases; b++)          // defend every threatened base
        if (m->bases[b].state == BASE_THREATENED) { int sc = m->bases[b].screen; DRAW_ONE(e->defends == sc); }
    DRAW_ONE(e->push);                            // one push
    for (int b = 0; b < m->nbases; b++)          // retake every fallen base
        if (m->bases[b].state == BASE_DESTROYED) { int sc = m->bases[b].screen; DRAW_ONE(e->recaptures == sc); }
    while (n < want) {                            // then anything (but not operations nobody needs)
        int before = n;
        DRAW_ONE(!e->on_demand);
        if (n == before) break;
    }
    #undef DRAW_ONE

    // cheapest reward first (it tracks the advisory difficulty), then pool order
    for (int i = 1; i < n; i++)
        for (int k = i; k > 0; k--) {
            const PoolEntry *a = &r->pool[pick[k - 1]], *b = &r->pool[pick[k]];
            if (a->reward > b->reward || (a->reward == b->reward && pick[k - 1] > pick[k])) {
                int t = pick[k]; pick[k] = pick[k - 1]; pick[k - 1] = t;
            }
        }
    c->noffered = n;
    for (int i = 0; i < n; i++) c->offered[i] = (int16_t) r->pool[pick[i]].mission;
}

// ------------------------------------------------------------------ arc ----

const CampaignRules *rules_map(const CampaignRules *root, const char *id)
{
    for (int i = 0; root && id && i < root->nmaps; i++)
        if (strcmp(root->maps[i]->map, id) == 0) return root->maps[i];
    return NULL;
}

const CampaignRules *rules_for_mission(const CampaignRules *root, int mission)
{
    for (int i = 0; root && i < root->nmaps; i++)
        if (rules_pool_entry(root->maps[i], mission)) return root->maps[i];
    return NULL;
}

int campaign_map_index(const Campaign *c, const CampaignRules *mr)
{
    for (int i = 0; mr && i < c->nmaps; i++) if (strcmp(c->maps[i].id, mr->map) == 0) return i;
    return -1;
}

const CampaignRules *rules_next_map(const CampaignRules *root, const Campaign *c)
{
    for (int i = 0; root && i < root->nmaps; i++)
        if (campaign_map_index(c, root->maps[i]) < 0) return root->maps[i];
    return NULL;
}

bool campaign_can_expand(const CampaignRules *root, const Campaign *c)
{
    const CampaignRules *x = rules_next_map(root, c);
    return x && c->won >= x->after_wins && c->nmaps < CAMPAIGN_MAX_MAPS && c->state != CAMPAIGN_LOST;
}

void rules_map_init(const CampaignRules *mr, CampaignMap *m)
{
    memset(m, 0, sizeof *m);
    snprintf(m->id, sizeof m->id, "%s", mr->map);
    m->front_line = (int16_t) mr->start_front_line;
    for (int i = 0; i < mr->nbuildings && m->nbases < CAMPAIGN_MAX_BASES; i++)
        if (mr->buildings[i].fn == BLD_BASE && mr->buildings[i].screen != NO_SCREEN)
            m->bases[m->nbases++] = (CampaignBase) { (int16_t) mr->buildings[i].screen, BASE_INTACT };
    m->nbuildings = mr->nbuildings;
}

bool campaign_expand(Campaign *c, const CampaignRules *root)
{
    const CampaignRules *x = rules_next_map(root, c);
    if (!campaign_can_expand(root, c) || c->funds < x->open_price) return false;
    c->funds -= x->open_price;
    rules_map_init(x, &c->maps[c->nmaps]);
    c->current_map = c->nmaps++;
    c->noffered = 0;
    return true;
}

void campaign_world_offers(Campaign *c, const CampaignRules *root, uint16_t (*rnd)(uint16_t))
{
    int front = c->nmaps - 1;
    const CampaignRules *fr = rules_map(root, c->maps[front].id);
    if (!fr) fr = root;
    c->current_map = front;
    campaign_draw_offers(c, fr, rnd);
    int cap = fr->offers + 1 < CAMPAIGN_MAX_OFFERED ? fr->offers + 1 : CAMPAIGN_MAX_OFFERED;
    for (int i = 0; i < front && c->noffered < cap; i++) {
        const CampaignRules *mr = rules_map(root, c->maps[i].id);
        const CampaignMap *m = &c->maps[i];
        for (int b = 0; mr && b < m->nbases && c->noffered < cap; b++) {
            if (m->bases[b].state == BASE_INTACT) continue;
            int sc = m->bases[b].screen, cand[RULES_MAX_POOL], nc = 0;
            for (int k = 0; k < mr->npool; k++) {
                const PoolEntry *e = &mr->pool[k];
                bool fits = m->bases[b].state == BASE_THREATENED ? e->defends == sc : e->recaptures == sc;
                bool dup = false;
                for (int q = 0; q < c->noffered; q++) dup |= c->offered[q] == e->mission;
                if (fits && !dup && rules_offerable_on(mr, c, i, e)) cand[nc++] = k;
            }
            if (nc > 0) c->offered[c->noffered++] = (int16_t) mr->pool[cand[rnd((uint16_t) nc)]].mission;
        }
    }
}

// ---------------------------------------------------------------- world ----

const BuildingDef *rules_building(const CampaignRules *r, int slot)
{
    return slot >= 1 && slot <= r->nbuildings ? &r->buildings[slot - 1] : NULL;
}

int rules_base_slot(const CampaignRules *r, int screen)
{
    for (int i = 0; i < r->nbuildings; i++)
        if (r->buildings[i].fn == BLD_BASE && r->buildings[i].screen == screen) return r->buildings[i].slot;
    return 0;
}

const char *rules_building_name(const BuildingDef *d, char *out, size_t n)
{
    if (d->name[0]) snprintf(out, n, "%s", d->name);
    else if (d->fn == BLD_TARGET) snprintf(out, n, "the building on screen %d", d->screen);
    else snprintf(out, n, "the %s on screen %d", fn_names[d->fn], d->screen);
    return out;
}

const char *rules_base_name(const CampaignRules *r, int screen, char *out, size_t n)
{
    const BuildingDef *d = rules_building(r, rules_base_slot(r, screen));
    if (d) return rules_building_name(d, out, n);
    snprintf(out, n, "the base on screen %d", screen);
    return out;
}

void campaign_set_base(CampaignMap *m, const CampaignRules *r, int screen, CampaignBaseState st)
{
    CampaignBase *b = campaign_base_at(m, screen);
    if (b) b->state = st;
    int slot = rules_base_slot(r, screen);
    if (slot >= 1 && slot <= m->nbuildings) m->building_damage[slot - 1] = st == BASE_DESTROYED ? 1 : 0;
}

static void crater_box(const CampaignCrater *c, int *x1, int *y1, int *x2, int *y2)
{
    crater_bounds(c->kind, c->x, c->y, c->r, x1, y1, x2, y2);
}

int campaign_keep_craters(CampaignMap *m, const CampaignRules *r, const CampaignCrater *in, int n)
{
    if (!r->craters.persist) return m->ncraters;
    static CampaignCrater keep[CAMPAIGN_MAX_CRATERS * 2];
    int nk = 0;
    for (int i = 0; i < n && nk < (int) (sizeof keep / sizeof keep[0]); i++) {
        if (in[i].r < r->craters.min_radius || in[i].r < 1) continue;
        // wholly inside a crater kept so far, or one still to come: nothing to add
        int ax1, ay1, ax2, ay2;
        crater_box(&in[i], &ax1, &ay1, &ax2, &ay2);
        bool inside = false;
        for (int k = 0; k < n && !inside; k++) {
            if (k == i || in[k].screen != in[i].screen || in[k].r < r->craters.min_radius) continue;
            int bx1, by1, bx2, by2;
            crater_box(&in[k], &bx1, &by1, &bx2, &by2);
            bool within = ax1 >= bx1 && ay1 >= by1 && ax2 <= bx2 && ay2 <= by2;
            bool same = ax1 == bx1 && ay1 == by1 && ax2 == bx2 && ay2 == by2;
            inside = within && (!same || k > i);   // of two identical, keep the later
        }
        if (!inside) keep[nk++] = in[i];
    }
    int cap = r->craters.max_per_map;
    int from = nk > cap ? nk - cap : 0;   // the oldest go first
    m->ncraters = nk - from;
    for (int i = 0; i < m->ncraters; i++) m->craters[i] = keep[from + i];
    return m->ncraters;
}

void campaign_clear_craters(CampaignMap *m, int screen)
{
    int k = 0;
    for (int i = 0; i < m->ncraters; i++) if (m->craters[i].screen != screen) m->craters[k++] = m->craters[i];
    m->ncraters = k;
}

static int enemy_radars(const CampaignRules *r, const CampaignMap *m)
{
    int n = 0;
    for (int i = 0; i < r->nbuildings; i++)
        n += r->buildings[i].fn == BLD_RADAR && !rules_friendly(m, r->buildings[i].screen) &&
             rules_standing(m, r->buildings[i].slot);
    return n;
}

bool rules_has_radar(const CampaignRules *r, const CampaignMap *m)
{
    for (int i = 0; i < r->nbuildings; i++)
        if (r->buildings[i].fn == BLD_RADAR && rules_friendly(m, r->buildings[i].screen) &&
            rules_standing(m, r->buildings[i].slot)) return true;
    return false;
}

int rules_attack_chance(const CampaignRules *r, const CampaignMap *m)
{
    long p = (long) r->enemy.attack_base + (long) r->enemy.attack_per_reinforcement * m->reinforcements +
             (long) r->enemy.attack_per_radar * enemy_radars(r, m);
    return (int) (p > r->enemy.attack_max ? r->enemy.attack_max : p);
}

static bool all_bases_down(const CampaignMap *m)
{
    for (int i = 0; i < m->nbases; i++) if (m->bases[i].state != BASE_DESTROYED) return false;
    return true;
}

// Phase 9: every base on every open map (and at least one map has bases).
static bool every_base_down(const Campaign *c)
{
    bool any = false;
    for (int i = 0; i < c->nmaps; i++) {
        if (!all_bases_down(&c->maps[i])) return false;
        any |= c->maps[i].nbases > 0;
    }
    return any;
}

static EnemyTurn enemy_turn_on(Campaign *c, const CampaignRules *r, int mi, bool count, uint16_t (*rnd)(uint16_t));

EnemyTurn campaign_enemy_turn(Campaign *c, const CampaignRules *r, uint16_t (*rnd)(uint16_t))
{
    return enemy_turn_on(c, r, c->current_map, true, rnd);
}

void campaign_world_turn(Campaign *c, const CampaignRules *root, uint16_t (*rnd)(uint16_t),
                         EnemyTurn out[CAMPAIGN_MAX_MAPS])
{
    bool counted = false;
    for (int i = 0; i < c->nmaps; i++) {
        const CampaignRules *mr = rules_map(root, c->maps[i].id);
        memset(&out[i], 0, sizeof out[i]);
        out[i].threatened = NO_SCREEN;
        out[i].front_from = out[i].front_to = c->maps[i].front_line;
        out[i].craters_from = out[i].craters_to = c->maps[i].ncraters;
        out[i].reinforcements = c->maps[i].reinforcements;
        if (!mr) continue;   // ( a map the rules no longer have: it keeps still )
        out[i] = enemy_turn_on(c, mr, i, !counted, rnd);
        counted = true;
    }
}

static EnemyTurn enemy_turn_on(Campaign *c, const CampaignRules *r, int mi, bool count, uint16_t (*rnd)(uint16_t))
{
    EnemyTurn t;
    memset(&t, 0, sizeof t);
    t.threatened = NO_SCREEN;
    CampaignMap *m = &c->maps[mi];
    t.front_from = t.front_to = m->front_line;
    t.craters_from = t.craters_to = m->ncraters;
    t.reinforcements = m->reinforcements;
    if (c->state == CAMPAIGN_LOST) return t;
    if (count && c->enemy_turns < INT32_MAX) c->enemy_turns++;
    const EnemyRules *er = &r->enemy;

    // 1. A threat nobody answered: the base falls.
    for (int b = 0; b < m->nbases; b++)
        if (m->bases[b].state == BASE_THREATENED) {
            campaign_set_base(m, r, m->bases[b].screen, BASE_DESTROYED);
            t.fallen[t.nfallen++] = m->bases[b].screen;
        }

    // 2. Repairs, on the screens it holds. A rebuilt site is cleared of craters.
    for (int i = 0; i < r->nbuildings && t.nrepaired < er->repairs_per_turn; i++) {
        const BuildingDef *d = &r->buildings[i];
        if (rules_standing(m, d->slot) || rules_friendly(m, d->screen)) continue;
        if (d->fn == BLD_BASE || d->fn == BLD_EMPLACEMENT) continue;   // ours: never the enemy's to rebuild
        if (rnd(100) >= er->repair_chance) continue;
        m->building_damage[d->slot - 1] = 0;
        campaign_clear_craters(m, d->screen);
        t.repaired[t.nrepaired++] = d->slot;
    }

    // 3. Reinforcements, from the factories it holds.
    for (int i = 0; i < r->nbuildings; i++) {
        const BuildingDef *d = &r->buildings[i];
        if (d->fn != BLD_FACTORY || rules_friendly(m, d->screen) || !rules_standing(m, d->slot)) continue;
        if (m->reinforcements >= er->max_reinforcements) break;
        if (rnd(100) >= er->reinforce_chance) continue;
        m->reinforcements++;
        t.reinforced++;
    }

    // 4. The counterattack: the line gives a screen, the reinforcements are
    //    spent, and the friendly base nearest the line is threatened (one at a
    //    time; none while one already is, or one just fell).
    t.attack_chance = rules_attack_chance(r, m);
    if (rnd(100) < t.attack_chance) {
        t.attacked = true;
        if (m->front_line > er->min_front_line) m->front_line--;
        m->reinforcements = 0;
        bool busy = t.nfallen > 0;
        for (int b = 0; b < m->nbases; b++) busy |= m->bases[b].state == BASE_THREATENED;
        int best = -1, bestd = 0;
        for (int b = 0; b < m->nbases && !busy; b++) {
            if (m->bases[b].state != BASE_INTACT) continue;
            int d = m->bases[b].screen - m->front_line;
            if (d < 0) d = -d;
            if (best < 0 || d < bestd) { best = b; bestd = d; }
        }
        if (best >= 0) {
            m->bases[best].state = BASE_THREATENED;
            t.threatened = m->bases[best].screen;
        }
    }
    t.front_to = m->front_line;
    t.reinforcements = m->reinforcements;

    // 5. The ground settles: every crater shrinks, the smallest close up.
    if (r->craters.persist && r->craters.smooth_per_turn > 0) {
        int k = 0;
        for (int i = 0; i < m->ncraters; i++) {
            CampaignCrater h = m->craters[i];
            h.r = (int16_t) (h.r - r->craters.smooth_per_turn);
            if (h.r >= r->craters.min_radius && h.r >= 1) m->craters[k++] = h;
        }
        m->ncraters = k;
    }
    t.craters_to = m->ncraters;

    // 6. Every base gone (Phase 9: on every map): the campaign is lost.
    if (m->nbases > 0 && every_base_down(c)) {
        c->state = CAMPAIGN_LOST;
        t.defeat = true;
    }
    return t;
}

static int16_t add16(int16_t a, int b)
{
    long v = (long) a + b;
    return (int16_t) (v > INT16_MAX ? INT16_MAX : v < 0 ? 0 : v);
}

Settlement campaign_settle(Campaign *c, const CampaignRules *r, const SortieReport *s)
{
    Settlement st;
    memset(&st, 0, sizeof st);
    CampaignMap *m = &c->maps[c->current_map];
    const PoolEntry *e = rules_pool_entry(r, s->mission);

    st.won = s->hate == 0;
    int reward = e ? e->reward : 0;
    st.pay = st.won ? reward : s->hate == 1 ? reward / 2 : 0;
    st.score_pay = s->score > 0 ? s->score : 0;
    st.stipend = r->stipend_per_screen * s->screens_held;
    st.replacement = s->chopper_lost ? r->replacement_price : 0;
    long funds = (long) c->funds + st.pay + st.score_pay + st.stipend - st.replacement;
    c->funds = (int32_t) (funds < 0 ? 0 : funds > INT32_MAX ? INT32_MAX : funds);

    int16_t *pile[MUNI_COUNT] = { &c->bombs, &c->missiles, &c->megabombs };
    for (int i = 0; i < MUNI_COUNT; i++) {
        st.returned[i] = s->returned[i] > 0 ? s->returned[i] : 0;
        *pile[i] = add16(*pile[i], st.returned[i]);
    }

    st.front_from = st.front_to = m->front_line;
    st.relieved = st.recaptured = NO_SCREEN;
    if (st.won) {
        if (c->won < INT32_MAX) c->won++;
        if (e && e->push && e->theatre >= m->front_line) m->front_line = (int16_t) (e->theatre + 1);
        // Phase 8: a defended base is safe again, and the attack is spent
        CampaignBase *b = e && e->defends != NO_SCREEN ? campaign_base_at(m, e->defends) : NULL;
        if (b && b->state == BASE_THREATENED) {
            b->state = BASE_INTACT;
            m->reinforcements = 0;
            st.relieved = e->defends;
        }
        // ...and a retaken one is ours, cleared and paid for
        b = e && e->recaptures != NO_SCREEN ? campaign_base_at(m, e->recaptures) : NULL;
        if (b && b->state == BASE_DESTROYED) {
            campaign_set_base(m, r, e->recaptures, BASE_INTACT);
            campaign_clear_craters(m, e->recaptures);
            st.recaptured = e->recaptures;
            st.recapture_cost = r->recapture_price < c->funds ? r->recapture_price : (int) c->funds;
            c->funds -= st.recapture_cost;
        }
    }
    st.front_to = m->front_line;
    st.map_won = st.front_from < r->victory_front_line && m->front_line >= r->victory_front_line;
    // Phase 9: only the last map of the arc wins the campaign
    if (c->state == CAMPAIGN_ONGOING && m->front_line >= r->victory_front_line && r->last_map) {
        c->state = CAMPAIGN_WON;
        st.victory = true;
    }
    return st;
}

bool campaign_check_defeat(Campaign *c, const CampaignRules *r)
{
    if (c->state == CAMPAIGN_LOST) return false;
    for (int i = 0; i < CAMPAIGN_PILOTS; i++)
        if (strcmp(c->pilots[i].status, "alive") == 0) return false;
    if (c->funds >= r->recruit_price) return false;
    c->state = CAMPAIGN_LOST;
    return true;
}

int rules_survival_chance(const CampaignRules *r, int sorties)
{
    long p = (long) r->survival_per_sortie * (sorties > 0 ? sorties : 0);
    return (int) (p > r->survival_max ? r->survival_max : p);
}

// ------------------------------------------------------------ campaign sim ----
// Its own xorshift, never rng_world or rng_play (I-5).

static uint64_t s_rng = 0x2545F4914F6CDD1DULL;
static uint16_t sim_rnd(uint16_t n)
{
    s_rng ^= s_rng << 13; s_rng ^= s_rng >> 7; s_rng ^= s_rng << 17;
    return n ? (uint16_t) (s_rng % n) : 0;
}

// A fresh campaign on `r`'s map alone (Phase 9: any map of the arc, its bases
// and front line from the rules, as campaign_expand() would open it).
static void sim_new(Campaign *c, const CampaignRules *r)
{
    CampaignDefaults d;
    memset(&d, 0, sizeof d);
    d.name = "Sim";
    d.rng_world = 1;
    d.rng_play = 2;
    d.map_id = r->map;
    d.front_line = 4;
    d.nbuildings = 12;
    d.funds = r->start_funds;
    d.bombs = r->start_stock[0];
    d.missiles = r->start_stock[1];
    d.megabombs = r->start_stock[2];
    campaign_new(c, &d, NULL);
    rules_map_init(r, &c->maps[0]);
}

// Do the offers keep the rules? Every one in the pool, eligible, no repeats,
// and a push mission among them whenever one is eligible.
static bool sim_offers_ok(const Campaign *c, const CampaignRules *r, char *why, size_t n)
{
    int front = c->maps[c->current_map].front_line;
    bool push_possible = false, push_offered = false;
    for (int i = 0; i < r->npool; i++) push_possible |= r->pool[i].push && rules_offerable(r, c, &r->pool[i]);
    if (c->noffered < 1) { snprintf(why, n, "nothing on offer (front line %d)", front); return false; }
    for (int i = 0; i < c->noffered; i++) {
        const PoolEntry *e = rules_pool_entry(r, c->offered[i]);
        if (!e) { snprintf(why, n, "offered mission %d isn't in the pool", c->offered[i]); return false; }
        if (!rules_offerable(r, c, e)) { snprintf(why, n, "offered mission %d can't be offered (front line %d)", e->mission, front); return false; }
        for (int k = 0; k < i; k++)
            if (c->offered[k] == c->offered[i]) { snprintf(why, n, "mission %d offered twice", e->mission); return false; }
        push_offered |= e->push;
    }
    if (push_possible && !push_offered) { snprintf(why, n, "no push mission offered at front line %d", front); return false; }
    return true;
}

// What a sensible commander takes: a base under threat first, then a fallen
// base, then a push, then whatever is first.
static int sim_pick(const Campaign *c, const CampaignRules *r)
{
    const CampaignMap *m = &c->maps[c->current_map];
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < c->noffered; i++) {
            const PoolEntry *e = rules_pool_entry(r, c->offered[i]);
            if (!e) continue;
            if (pass == 0 && e->defends != NO_SCREEN && base_state(m, e->defends) == BASE_THREATENED) return e->mission;
            if (pass == 1 && e->recaptures != NO_SCREEN) return e->mission;
            if (pass == 2 && e->push) return e->mission;
        }
    return c->offered[0];
}

// Is the world in bounds? (The soak and the random commanders.)
static bool sim_world_ok(const Campaign *c, const CampaignRules *r, int front_max, char *why, size_t n)
{
    const CampaignMap *m = &c->maps[c->current_map];
    if (m->front_line < r->enemy.min_front_line || m->front_line > front_max) {
        snprintf(why, n, "front line %d outside %d..%d", m->front_line, r->enemy.min_front_line, front_max);
        return false;
    }
    if (m->reinforcements < 0 || m->reinforcements > r->enemy.max_reinforcements) {
        snprintf(why, n, "%d reinforcements (max %d)", m->reinforcements, r->enemy.max_reinforcements);
        return false;
    }
    if (r->craters.persist && m->ncraters > r->craters.max_per_map) {
        snprintf(why, n, "%d craters (max %d)", m->ncraters, r->craters.max_per_map);
        return false;
    }
    for (int k = 0; k < m->ncraters; k++)
        if (r->craters.persist && m->craters[k].r < r->craters.min_radius) {
            snprintf(why, n, "a crater of radius %d (min %d)", m->craters[k].r, r->craters.min_radius);
            return false;
        }
    int threatened = 0;
    for (int b = 0; b < m->nbases; b++) {
        int slot = rules_base_slot(r, m->bases[b].screen);
        bool down = m->bases[b].state == BASE_DESTROYED;
        threatened += m->bases[b].state == BASE_THREATENED;
        if (slot && down == rules_standing(m, slot)) {
            snprintf(why, n, "base on screen %d is %s but its building isn't", m->bases[b].screen,
                     down ? "destroyed" : "up");
            return false;
        }
    }
    if (threatened > 1) { snprintf(why, n, "%d bases threatened at once", threatened); return false; }
    if ((c->state == CAMPAIGN_LOST) != (all_bases_down(m) || c->state == CAMPAIGN_LOST)) {
        snprintf(why, n, "every base is down but the campaign isn't lost");
        return false;
    }
    return true;
}

// Every check below, on one map of the arc played as if it were the whole war
// (`r` is a copy marked last_map, so winning it wins).
static int sim_map(const CampaignRules *r, bool (*mission_ok)(int), int *nchecks)
{
    static Campaign c;
    char why[160];
    int failed = 0, checks = 0;
    const int *ids = r->screens;
    const int nids = r->nscreens;

    // The pool names real missions, and the victory line is reachable.
    int furthest = -1000;
    for (int i = 0; i < r->npool; i++) {
        if (!mission_ok(r->pool[i].mission)) {
            printf("FAIL pool: mission %d doesn't exist\n", r->pool[i].mission);
            failed++;
        }
        if (r->pool[i].push && r->pool[i].theatre + 1 > furthest) furthest = r->pool[i].theatre + 1;
    }
    if (furthest < r->victory_front_line) {
        printf("FAIL no push mission can carry the line to %d (furthest: %d)\n", r->victory_front_line, furthest);
        failed++;
    }
    checks++;

    // 1. A commander who always takes the push mission and always wins.
    sim_new(&c, r);
    int sorties = 0;
    printf("perfect commander: front line");
    while (c.state == CAMPAIGN_ONGOING && sorties < 200) {
        campaign_draw_offers(&c, r, sim_rnd);
        if (!sim_offers_ok(&c, r, why, sizeof why)) { printf("\nFAIL perfect: %s\n", why); failed++; break; }
        int take = sim_pick(&c, r);
        SortieReport s = { take, 0, 60, false, { 0 }, rules_screens_held(&c.maps[0], ids, nids) };
        Settlement st = campaign_settle(&c, r, &s);
        if (st.front_to != st.front_from) printf(" %d", st.front_to);
        EnemyTurn et = campaign_enemy_turn(&c, r, sim_rnd);
        if (et.front_to != et.front_from) printf(" (%d)", et.front_to);
        sorties++;
    }
    printf("; %s after %d sorties, $%d\n", campaign_state_name(c.state), sorties, (int) c.funds);
    if (c.state != CAMPAIGN_WON) { printf("FAIL a commander who wins every push didn't win the map\n"); failed++; }
    checks++;

    // 2. A commander who loses every chopper and every pilot.
    sim_new(&c, r);
    sorties = 0;
    while (c.state == CAMPAIGN_ONGOING && sorties < 500) {
        campaign_draw_offers(&c, r, sim_rnd);
        int alive = -1;
        for (int i = 0; i < CAMPAIGN_PILOTS && alive < 0; i++) if (!strcmp(c.pilots[i].status, "alive")) alive = i;
        if (alive < 0) {   // recruit into the first empty slot, if it can be paid for
            if (campaign_check_defeat(&c, r)) break;
            c.funds -= r->recruit_price;
            snprintf(c.pilots[0].status, sizeof c.pilots[0].status, "alive");
            alive = 0;
        }
        SortieReport s = { c.offered[0], 2, -10, true, { 0 }, rules_screens_held(&c.maps[0], ids, nids) };
        Settlement st = campaign_settle(&c, r, &s);
        (void) st;
        campaign_enemy_turn(&c, r, sim_rnd);
        snprintf(c.pilots[alive].status, sizeof c.pilots[alive].status, "dead");
        campaign_check_defeat(&c, r);
        sorties++;
    }
    printf("hopeless commander: %s after %d sorties\n", campaign_state_name(c.state), sorties);
    if (c.state != CAMPAIGN_LOST) { printf("FAIL a commander who loses everyone never lost\n"); failed++; }
    checks++;

    // 3. A thousand commanders flipping coins.
    int wins = 0, losses = 0, broke = 0;
    for (int k = 0; k < 1000 && !broke; k++) {
        sim_new(&c, r);
        int front = c.maps[0].front_line;
        for (int t = 0; t < 300 && c.state == CAMPAIGN_ONGOING; t++) {
            campaign_draw_offers(&c, r, sim_rnd);
            if (!sim_offers_ok(&c, r, why, sizeof why)) { printf("FAIL random %d: %s\n", k, why); broke = 1; break; }
            int take = c.offered[sim_rnd((uint16_t) c.noffered)];
            int hate = (int) sim_rnd(4) - 1;
            SortieReport s = { take, hate, (int) sim_rnd(200) - 40, sim_rnd(3) == 0,
                               { (int16_t) sim_rnd(150), (int16_t) sim_rnd(5), (int16_t) sim_rnd(5) },
                               rules_screens_held(&c.maps[0], ids, nids) };
            campaign_settle(&c, r, &s);
            if (c.funds < 0) { printf("FAIL random %d: funds went negative\n", k); broke = 1; break; }
            if (c.maps[0].front_line < front) { printf("FAIL random %d: the front line retreated in a sortie\n", k); broke = 1; break; }
            front = c.maps[0].front_line;
            campaign_enemy_turn(&c, r, sim_rnd);
            if (c.maps[0].front_line < front - 1) { printf("FAIL random %d: the enemy took two screens in a turn\n", k); broke = 1; break; }
            front = c.maps[0].front_line;
            if (!sim_world_ok(&c, r, 100, why, sizeof why)) { printf("FAIL random %d: %s\n", k, why); broke = 1; break; }
            if (hate < 0 && sim_rnd(2)) {   // a pilot down
                for (int i = 0; i < CAMPAIGN_PILOTS; i++)
                    if (!strcmp(c.pilots[i].status, "alive")) { snprintf(c.pilots[i].status, 11, "dead"); break; }
                if (!campaign_check_defeat(&c, r)) {
                    bool any = false;
                    for (int i = 0; i < CAMPAIGN_PILOTS; i++) any |= !strcmp(c.pilots[i].status, "alive");
                    if (!any) { c.funds -= r->recruit_price; snprintf(c.pilots[1].status, 11, "alive"); }
                }
            }
        }
        wins += c.state == CAMPAIGN_WON;
        losses += c.state == CAMPAIGN_LOST;
    }
    failed += broke;
    checks++;
    printf("coin-flip commanders: %d won the map, %d lost the campaign, %d still fighting after 300 sorties\n",
           wins, losses, 1000 - wins - losses);

    // 3b. A thousand steady commanders (Phase 8): answer every threat first,
    //     retake what fell, push otherwise, and win seven sorties in ten. The
    //     enemy fights back now, but a steady hand should still win the map.
    int steady_won = 0;
    for (int k = 0; k < 1000; k++) {
        sim_new(&c, r);
        for (int t = 0; t < 300 && c.state == CAMPAIGN_ONGOING; t++) {
            campaign_draw_offers(&c, r, sim_rnd);
            int roll = (int) sim_rnd(10);
            SortieReport s = { sim_pick(&c, r), roll < 7 ? 0 : roll < 9 ? 1 : 2, 40, roll == 9,
                               { 0 }, rules_screens_held(&c.maps[0], ids, nids) };
            campaign_settle(&c, r, &s);
            campaign_enemy_turn(&c, r, sim_rnd);
        }
        steady_won += c.state == CAMPAIGN_WON;
    }
    printf("steady commanders: %d of 1000 won the map\n", steady_won);
    if (steady_won < 800) { printf("FAIL the enemy beats a commander who wins seven sorties in ten\n"); failed++; }
    checks++;

    // 4. A base taken and retaken (Phase 8): Ocale is threatened, nobody
    //    defends it, it falls at the enemy's turn; a recapture is offered, won,
    //    and paid for; it stands again.
    {
        sim_new(&c, r);
        CampaignMap *m = &c.maps[0];
        bool ok = true;
        int base = m->bases[0].screen;
        m->bases[0].state = BASE_THREATENED;
        campaign_draw_offers(&c, r, sim_rnd);
        int defend = 0, retake = 0;
        for (int i = 0; i < c.noffered; i++) {
            const PoolEntry *e = rules_pool_entry(r, c.offered[i]);
            if (e && e->defends == base) defend = e->mission;
        }
        ok &= defend != 0;
        if (!defend) printf("FAIL retake: nothing on offer defends the threatened base on screen %d\n", base);
        SortieReport ignore = { c.offered[c.noffered - 1], 2, 0, false, { 0 }, rules_screens_held(m, ids, nids) };
        if (ignore.mission == defend) ignore.mission = c.offered[0];
        campaign_settle(&c, r, &ignore);
        EnemyTurn et = campaign_enemy_turn(&c, r, sim_rnd);
        bool fell = et.nfallen == 1 && et.fallen[0] == base && base_state(m, base) == BASE_DESTROYED &&
                    !rules_standing(m, rules_base_slot(r, base));
        ok &= fell;
        if (!fell) printf("FAIL retake: the undefended base didn't fall\n");
        campaign_draw_offers(&c, r, sim_rnd);
        for (int i = 0; i < c.noffered; i++) {
            const PoolEntry *e = rules_pool_entry(r, c.offered[i]);
            if (e && e->recaptures == base) retake = e->mission;
            if (e && e->nneeds) for (int q = 0; q < e->nneeds; q++)
                if (!rules_standing(m, e->needs[q])) { ok = false; printf("FAIL retake: mission %d offered without slot %d\n", e->mission, e->needs[q]); }
        }
        ok &= retake != 0;
        if (!retake) printf("FAIL retake: no recapture offered for the fallen base\n");
        int32_t funds = c.funds = 1000;
        m->craters[0] = (CampaignCrater) { (int16_t) base, CRATER_BLAST, 100, 150, 20 };
        m->ncraters = 1;
        SortieReport win = { retake, 0, 80, false, { 0 }, rules_screens_held(m, ids, nids) };
        Settlement st = campaign_settle(&c, r, &win);
        bool back = st.recaptured == base && base_state(m, base) == BASE_INTACT &&
                    rules_standing(m, rules_base_slot(r, base)) && st.recapture_cost == r->recapture_price &&
                    c.funds == funds + st.score_pay + st.stipend - st.recapture_cost && m->ncraters == 0;
        ok &= back;
        if (!back) printf("FAIL retake: winning the recapture didn't restore, clear and charge for the base\n");
        printf("base taken and retaken: %s\n", ok ? "threatened, fell, recaptured" : "broken");
        failed += !ok;
        checks++;

        // ...and defended: the threat is lifted and nothing falls.
        sim_new(&c, r);
        m = &c.maps[0];
        m->bases[0].state = BASE_THREATENED;
        m->reinforcements = 3;
        campaign_draw_offers(&c, r, sim_rnd);
        SortieReport def = { sim_pick(&c, r), 0, 60, false, { 0 }, rules_screens_held(m, ids, nids) };
        st = campaign_settle(&c, r, &def);
        et = campaign_enemy_turn(&c, r, sim_rnd);
        ok = st.relieved == base && et.nfallen == 0 && base_state(m, base) != BASE_DESTROYED;
        printf("base defended: %s\n", ok ? "the attack broken, the base standing" : "broken");
        if (!ok) printf("FAIL defend: winning the defence didn't save the base\n");
        failed += !ok;
        checks++;
    }

    // 5. The soak (Phase 8 exit criterion): 50 enemy turns, no sorties at all,
    //    from a battered world (every enemy building down, the crater cap
    //    reached). Every turn must leave the world in bounds; the enemy must
    //    rebuild, mass, attack and let the ground settle; bases fall one at a
    //    time, never in the first few turns; once the campaign is lost the
    //    world keeps still.
    {
        int turns = 50, repairs = 0, attacks = 0, falls = 0, lost_at = 0;
        bool ok = true, quick = false;
        int soaks = 100;
        int min_lost = 1000, max_lost = 0, never_lost = 0, sum_lost = 0;
        for (int run = 0; run < soaks && ok; run++) {
            sim_new(&c, r);
            CampaignMap *m = &c.maps[0];
            int start_front = m->front_line;
            for (int i = 0; i < r->nbuildings; i++)
                if (r->buildings[i].fn != BLD_BASE && r->buildings[i].fn != BLD_EMPLACEMENT)
                    m->building_damage[r->buildings[i].slot - 1] = 1;
            m->ncraters = r->craters.max_per_map;
            for (int k = 0; k < m->ncraters; k++)
                m->craters[k] = (CampaignCrater) { (int16_t) (nids ? ids[k % nids] : k % 17), (uint8_t) (1 + k % 3), (int16_t) (k * 7 % 300),
                                                   (int16_t) (120 + k % 60), (int16_t) (r->craters.min_radius + k % 20) };
            int craters0 = m->ncraters;
            lost_at = 0;
            for (int t = 1; t <= turns && ok; t++) {
                Campaign before = c;
                EnemyTurn et = campaign_enemy_turn(&c, r, sim_rnd);
                repairs += et.nrepaired;
                attacks += et.attacked;
                falls += et.nfallen;
                if (et.nfallen > 1) { printf("FAIL soak: two bases fell in one turn\n"); ok = false; }
                if (!sim_world_ok(&c, r, start_front, why, sizeof why)) { printf("FAIL soak turn %d: %s\n", t, why); ok = false; }
                if (et.defeat) lost_at = t;
                if (before.state == CAMPAIGN_LOST && !campaign_equal(&before, &c)) {
                    printf("FAIL soak: the world moved after the campaign was lost\n");
                    ok = false;
                }
            }
            // threatened, fell, threatened, fell: four turns at the very least
            if (lost_at && lost_at < 2 * c.maps[0].nbases) quick = true;
            if (lost_at) {
                sum_lost += lost_at;
                if (lost_at < min_lost) min_lost = lost_at;
                if (lost_at > max_lost) max_lost = lost_at;
            }
            else never_lost++;
            if (run == 0)
                printf("soak: 50 turns, no sorties: craters %d -> %d, front line %d -> %d, %s\n", craters0,
                       m->ncraters, start_front, m->front_line,
                       lost_at ? "lost" : "still holding");
            if (m->ncraters >= craters0 && r->craters.persist && r->craters.smooth_per_turn > 0) {
                printf("FAIL soak: the ground never settled\n");
                ok = false;
            }
        }
        if (quick) { printf("FAIL soak: bases fell faster than one threat and one turn each\n"); ok = false; }
        int mean = soaks > never_lost ? sum_lost / (soaks - never_lost) : turns;
        if (mean < 10) { printf("FAIL soak: with nobody flying the campaign is lost in %d turns on average\n", mean); ok = false; }
        if (repairs == 0 || attacks == 0 || falls == 0) {
            printf("FAIL soak: the enemy never %s\n", repairs == 0 ? "rebuilt" : attacks == 0 ? "attacked" : "took a base");
            ok = false;
        }
        printf("soak: %d runs: %d repairs, %d attacks, %d bases fell; lost after %d-%d turns (mean %d), %d held out\n",
               soaks, repairs, attacks, falls, never_lost == soaks ? 0 : min_lost, max_lost, mean, never_lost);
        failed += !ok;
        checks++;
    }
    *nchecks += checks;
    return failed;
}

// The arc (Phase 9): one campaign from the first map to the last. A commander
// who wins every sortie opens each map as soon as the rules allow and pays for
// it; winning a map that isn't the last doesn't end the war, and the last one
// does. Then a thousand steady commanders try the same.
static int sim_arc(const CampaignRules *root, int *nchecks)
{
    static Campaign c;
    int failed = 0;
    EnemyTurn turns[CAMPAIGN_MAX_MAPS];
    for (int steady = 0; steady < 2; steady++) {
        int won_arc = 0, runs = steady ? 1000 : 1;
        for (int k = 0; k < runs; k++) {
            sim_new(&c, root);
            int sorties = 0;
            bool early = false, ended_early = false;
            int opened_at[CAMPAIGN_MAX_MAPS] = { 0 }, map_won_at[CAMPAIGN_MAX_MAPS] = { 0 };
            while (c.state == CAMPAIGN_ONGOING && sorties < 600) {
                const CampaignRules *nx = rules_next_map(root, &c);
                if (nx && c.won < nx->after_wins && campaign_can_expand(root, &c)) early = true;
                if (nx && campaign_can_expand(root, &c) && c.funds >= nx->open_price) {
                    int before = c.won;
                    if (!campaign_expand(&c, root)) early = true;
                    else opened_at[c.nmaps - 1] = before;
                }
                campaign_world_offers(&c, root, sim_rnd);
                if (c.noffered < 1) break;
                const CampaignRules *mr = NULL;
                int take = c.offered[0];
                for (int pass = 0; pass < 3 && !mr; pass++)   // threats anywhere, then retakes, then pushes
                    for (int i = 0; i < c.noffered && !mr; i++) {
                        const CampaignRules *r = rules_for_mission(root, c.offered[i]);
                        int mi = campaign_map_index(&c, r);
                        const PoolEntry *e = r ? rules_pool_entry(r, c.offered[i]) : NULL;
                        if (!e || mi < 0) continue;
                        bool hit = pass == 0 ? e->defends != NO_SCREEN && base_state(&c.maps[mi], e->defends) == BASE_THREATENED
                                 : pass == 1 ? e->recaptures != NO_SCREEN : e->push;
                        if (hit) { mr = r; take = e->mission; }
                    }
                if (!mr) mr = rules_for_mission(root, take);
                int mi = campaign_map_index(&c, mr);
                if (mi < 0) { printf("FAIL arc: mission %d is offered from a map that isn't open\n", take); failed++; break; }
                c.current_map = mi;
                int roll = steady ? (int) sim_rnd(10) : 0;
                SortieReport s = { take, roll < 7 ? 0 : roll < 9 ? 1 : 2, 40, roll == 9, { 0 },
                                   rules_screens_held(&c.maps[mi], mr->screens, mr->nscreens) };
                Settlement st = campaign_settle(&c, mr, &s);
                if (st.map_won && !map_won_at[mi]) map_won_at[mi] = sorties + 1;
                if (c.state == CAMPAIGN_WON && !mr->last_map) ended_early = true;
                campaign_world_turn(&c, root, sim_rnd, turns);
                sorties++;
            }
            won_arc += c.state == CAMPAIGN_WON;
            if (early || ended_early) {
                printf("FAIL arc: %s\n", early ? "a map opened before enough missions were won"
                                                : "winning a map that isn't the last won the war");
                failed++;
                break;
            }
            if (!steady) {
                printf("arc commander:");
                for (int m = 0; m < c.nmaps; m++) {
                    const CampaignRules *mr = rules_map(root, c.maps[m].id);
                    printf(" %s", mr && mr->title[0] ? mr->title : c.maps[m].id);
                    if (m) printf(" opened at %d wins,", opened_at[m]);
                    printf(map_won_at[m] ? " won at sortie %d;" : " not won;", map_won_at[m]);
                }
                printf(" %s after %d sorties, %d maps of %d\n", campaign_state_name(c.state), sorties, c.nmaps,
                       root->nmaps);
                if (c.state != CAMPAIGN_WON || c.nmaps != root->nmaps) {
                    printf("FAIL a commander who wins every sortie didn't win the arc\n");
                    failed++;
                }
            }
        }
        if (steady) {
            printf("steady arc commanders: %d of 1000 won the war\n", won_arc);
            if (won_arc < 700) { printf("FAIL the arc beats a commander who wins seven sorties in ten\n"); failed++; }
        }
        (*nchecks)++;
    }
    return failed;
}

int campaign_sim(const CampaignRules *r, bool (*mission_ok)(int))
{
    int failed = 0, checks = 0;
    for (int i = 0; i < r->nmaps; i++) {
        static CampaignRules solo;
        solo = *r->maps[i];
        solo.last_map = true;
        if (r->nmaps > 1) printf("== %s%s%s ==\n", solo.map, solo.title[0] ? ": " : "", solo.title);
        failed += sim_map(&solo, mission_ok, &checks);
    }
    if (r->nmaps > 1) {
        printf("== the arc ==\n");
        failed += sim_arc(r, &checks);
    }
    printf("%s campaign sim (%d checks)\n", failed ? "FAIL" : "PASS", checks);
    return failed ? 1 : 0;
}
