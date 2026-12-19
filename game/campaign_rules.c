//
// The campaign layer's rules (Phase 7, issue #9). See game/campaign_rules.h.
//

#include "campaign_rules.h"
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

static bool read_rules(Rd *r, CampaignRules *cr)
{
    static const char *const keys[] = { "map", "start", "victory_front_line", "offers", "push_reach",
                                        "stipend_per_screen", "recruit_price", "replacement_price",
                                        "crates", "upgrade_prices", "pilot_survival", "pool", NULL };
    static const char *const start_keys[] = { "funds", "bombs", "missiles", "megabombs", NULL };
    static const char *const crate_keys[] = { "rounds", "price", NULL };
    static const char *const upg_keys[] = { "armor", "capacity", "engine", NULL };
    static const char *const surv_keys[] = { "per_sortie", "max", NULL };
    static const char *const pool_keys[] = { "mission", "theatre", "push", "reward", NULL };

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

    int a = need(r, 0, "campaign", "pool");
    if (a < 0) return false;
    if (json_kind(r->j, a) != JSON_ARRAY || json_len(r->j, a) < 1 || json_len(r->j, a) > RULES_MAX_POOL)
        return fail(r, "campaign.pool: expected a list of 1 to %d missions", RULES_MAX_POOL);
    cr->npool = json_len(r->j, a);
    for (int i = 0; i < cr->npool; i++) {
        char where[32];
        snprintf(where, sizeof where, "pool[%d]", i);
        int e = json_at(r->j, a, i);
        PoolEntry *p = &cr->pool[i];
        if (!only_keys(r, e, where, pool_keys)) return false;
        if (!get_int(r, e, where, "mission", 1, 30000, &p->mission)) return false;
        if (!get_int(r, e, where, "theatre", -100, 100, &p->theatre)) return false;
        if (!get_int(r, e, where, "reward", 0, 100000, &p->reward)) return false;
        n = need(r, e, where, "push");
        if (n < 0) return false;
        if (!json_bool(r->j, n, &p->push)) return fail(r, "%s.push: expected true or false", where);
        for (int k = 0; k < i; k++)
            if (cr->pool[k].mission == p->mission)
                return fail(r, "%s: mission %d is in the pool twice", where, p->mission);
    }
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
    } else {
        snprintf(err, errlen, "%s: %s", path, cr ? rerr : "out of memory");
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

void campaign_draw_offers(Campaign *c, const CampaignRules *r, uint16_t (*rnd)(uint16_t))
{
    int front = c->maps[c->current_map].front_line;
    int push[RULES_MAX_POOL], any[RULES_MAX_POOL], np = 0, na = 0;
    for (int i = 0; i < r->npool; i++) {
        if (!rules_eligible(r, &r->pool[i], front)) continue;
        any[na++] = i;
        if (r->pool[i].push) push[np++] = i;
    }
    int want = r->offers < CAMPAIGN_MAX_OFFERED ? r->offers : CAMPAIGN_MAX_OFFERED;
    int pick[CAMPAIGN_MAX_OFFERED], n = 0;
    if (np > 0 && want > 0) pick[n++] = push[rnd((uint16_t) np)];
    while (n < want) {
        int left[RULES_MAX_POOL], nl = 0;
        for (int i = 0; i < na; i++) {
            bool taken = false;
            for (int k = 0; k < n; k++) taken |= pick[k] == any[i];
            if (!taken) left[nl++] = any[i];
        }
        if (nl == 0) break;
        pick[n++] = left[rnd((uint16_t) nl)];
    }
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
    if (st.won) {
        if (c->won < INT32_MAX) c->won++;
        if (e && e->push && e->theatre >= m->front_line) m->front_line = (int16_t) (e->theatre + 1);
    }
    st.front_to = m->front_line;
    if (c->state == CAMPAIGN_ONGOING && m->front_line >= r->victory_front_line) {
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

static void sim_new(Campaign *c, const CampaignRules *r)
{
    CampaignDefaults d;
    memset(&d, 0, sizeof d);
    d.name = "Sim";
    d.rng_world = 1;
    d.rng_play = 2;
    d.map_id = r->map;
    d.front_line = 4;
    d.nbases = 2;
    d.base_screens[0] = 3;
    d.base_screens[1] = 15;
    d.nbuildings = 12;
    d.funds = r->start_funds;
    d.bombs = r->start_stock[0];
    d.missiles = r->start_stock[1];
    d.megabombs = r->start_stock[2];
    campaign_new(c, &d, NULL);
}

// Do the offers keep the rules? Every one in the pool, eligible, no repeats,
// and a push mission among them whenever one is eligible.
static bool sim_offers_ok(const Campaign *c, const CampaignRules *r, char *why, size_t n)
{
    int front = c->maps[c->current_map].front_line;
    bool push_possible = false, push_offered = false;
    for (int i = 0; i < r->npool; i++) push_possible |= r->pool[i].push && rules_eligible(r, &r->pool[i], front);
    if (c->noffered < 1) { snprintf(why, n, "nothing on offer (front line %d)", front); return false; }
    for (int i = 0; i < c->noffered; i++) {
        const PoolEntry *e = rules_pool_entry(r, c->offered[i]);
        if (!e) { snprintf(why, n, "offered mission %d isn't in the pool", c->offered[i]); return false; }
        if (!rules_eligible(r, e, front)) { snprintf(why, n, "offered mission %d out of reach of front line %d", e->mission, front); return false; }
        for (int k = 0; k < i; k++)
            if (c->offered[k] == c->offered[i]) { snprintf(why, n, "mission %d offered twice", e->mission); return false; }
        push_offered |= e->push;
    }
    if (push_possible && !push_offered) { snprintf(why, n, "no push mission offered at front line %d", front); return false; }
    return true;
}

int campaign_sim(const CampaignRules *r, bool (*mission_ok)(int))
{
    static Campaign c;
    char why[160];
    int failed = 0, checks = 0;
    int ids[19];
    for (int i = 0; i < 19; i++) ids[i] = i - 1;   // map1's screens, -1..17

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
        int take = c.offered[0];
        for (int i = 0; i < c.noffered; i++) if (rules_pool_entry(r, c.offered[i])->push) { take = c.offered[i]; break; }
        SortieReport s = { take, 0, 60, false, { 0 }, rules_screens_held(&c.maps[0], ids, 19) };
        Settlement st = campaign_settle(&c, r, &s);
        if (st.front_to != st.front_from) printf(" %d", st.front_to);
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
        SortieReport s = { c.offered[0], 2, -10, true, { 0 }, rules_screens_held(&c.maps[0], ids, 19) };
        Settlement st = campaign_settle(&c, r, &s);
        (void) st;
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
                               rules_screens_held(&c.maps[0], ids, 19) };
            campaign_settle(&c, r, &s);
            if (c.funds < 0) { printf("FAIL random %d: funds went negative\n", k); broke = 1; break; }
            if (c.maps[0].front_line < front) { printf("FAIL random %d: the front line retreated\n", k); broke = 1; break; }
            front = c.maps[0].front_line;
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
    printf("%s campaign sim (%d checks)\n", failed ? "FAIL" : "PASS", checks);
    return failed ? 1 : 0;
}
