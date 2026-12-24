#pragma once
//
// Campaigns in the game (Phase 6, issue #8). #included into chopper2.c like the
// rest of the translated game; the state and its save format are game/campaign.h.
//
// Where saves live: one file per campaign slot,
//     ${XDG_DATA_HOME:-~/.local/share}/chopper258/campaigns/campaign<N>.json
// N = 1..6. Fixed slots rather than a folder listing, so every read is a plain
// harness_fopen_input() that a session recording keeps and its replay hands back
// (a listing would be external state the harness can't see).
//
// When: the CAMPAIGNS screen runs once per launch, the first time the roster is
// needed. From then on the campaign lives in memory and is written (ironman)
// every time the roster is saved: when a pilot is picked (he's "missing" until
// he comes back, as he always was) and after every mission. There is no other
// save and no load: quitting mid-sortie leaves him missing.
//
// Who: normal play only. A --record golden and its replays never come here
// (harness_campaigns() is false): they play the built-in roster exactly as they
// were recorded, and nothing is written.
//
// pilots.txt: the first time the screen finds every slot empty, an old
// pilots.txt in the current folder becomes campaign 1, through the version-0
// migration (its roster is a version-0 campaign). It is never written again.

#include "campaign.h"
#include "campaign_rules.h"
#include <errno.h>
#include <sys/stat.h>

#define CAMPAIGN_SLOTS 6

static Campaign *cur_campaign;       // the campaign being played; NULL in a golden
static const CampaignRules *camp_rules;   // data/campaign.json (Phase 7, game/campaign_hub.h): the
                                          // rules of the map being looked at / flown (Phase 9)
static const CampaignRules *camp_root;    // ...and of the whole arc (its first map)
static CampaignRules *camp_root_rw;       // ( Phase 10: the same, to add the endless theatre to )
static void CampaignEndlessLoad(void);     // game/campaign_endless.h
static int       cur_campaign_slot;  // 1..CAMPAIGN_SLOTS
// A save read at an older version is copied aside (campaign<N>.json.v<from>)
// the first time it is overwritten, in case the migration got something wrong.
static char     *campaign_backup;
static size_t    campaign_backup_len;
static int       campaign_backup_from;

// What a new campaign (or a migrated one) starts from: the current RNG, and the
// map's landing pads as its bases, the front line just east of the first.
static void campaign_defaults(CampaignDefaults *d, const char *name)
{
    memset(d, 0, sizeof *d);
    d->name = name;
    rng_get_state(&d->rng_world, &d->rng_play);
    d->map_id = "map1";
    for (int i = 0; i < map_screen_count(world_map) && d->nbases < CAMPAIGN_MAX_BASES; i++) {
        int id = map_screen_id(world_map, i), n = 0;
        if (map_owner(world_map, id) != 0) continue;   // ( Phase 9: a campaign starts on the first map )
        map_pads(world_map, id, &n);
        if (n > 0) d->base_screens[d->nbases++] = (int16_t) id;
    }
    d->front_line = d->nbases ? (int16_t) (d->base_screens[0] + 1) : 0;
    d->nbuildings = MapBuildings;
    if (camp_rules) {   // ( Phase 7: the starting purse and stockpile are data )
        d->funds = camp_rules->start_funds;
        d->bombs = camp_rules->start_stock[0];
        d->missiles = camp_rules->start_stock[1];
        d->megabombs = camp_rules->start_stock[2];
    }
}

// The folder (made if `create`). Never fails to name one: without HOME it is
// relative, so the reads stay in step with a recording either way.
static bool campaign_dir(char *out, size_t n, bool create)
{
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (xdg && xdg[0] == '/') snprintf(out, n, "%s/chopper258/campaigns", xdg);
    else if (home && home[0]) snprintf(out, n, "%s/.local/share/chopper258/campaigns", home);
    else snprintf(out, n, "chopper258-campaigns");
    if (!create) return true;
    for (char *p = out + 1; ; p++) {
        if (*p == '/' || *p == 0) {
            char c = *p;
            *p = 0;
            bool ok = mkdir(out, 0755) == 0 || errno == EEXIST;
            *p = c;
            if (!ok) return false;
            if (!c) break;
        }
    }
    return true;
}

static void campaign_path(int slot, char *out, size_t n)
{
    char dir[2048];
    campaign_dir(dir, sizeof dir, false);
    snprintf(out, n, "%s/campaign%d.json", dir, slot);
}

static bool write_file(const char *path, const char *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len && fflush(f) == 0 && fsync(fileno(f)) == 0;
    return (fclose(f) == 0) && ok;
}

// Ironman: written whole to a temporary file, then renamed over the old save,
// so a crash mid-write leaves the previous save, never half of one.
static void campaign_save(const Campaign *c, int slot)
{
    if (!harness_saves()) return;
    char dir[2048], path[2200], tmp[2300];
    if (!campaign_dir(dir, sizeof dir, true)) {
        fprintf(stderr, "chopper258: no folder for campaign saves (%s); not saving\n", dir);
        return;
    }
    campaign_path(slot, path, sizeof path);
    if (campaign_backup && slot == cur_campaign_slot) {
        snprintf(tmp, sizeof tmp, "%s.v%d", path, campaign_backup_from);
        if (access(tmp, F_OK) != 0) write_file(tmp, campaign_backup, campaign_backup_len);
        free(campaign_backup);
        campaign_backup = NULL;
    }
    size_t n;
    char *s = campaign_write(c, &n);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!s || !write_file(tmp, s, n) || rename(tmp, path) != 0)
        fprintf(stderr, "chopper258: could not save the campaign in %s\n", path);
    free(s);
}

// 1: read (text/len keep the file), 0: no save in the slot, -1: a save that
// doesn't read (err says why).
static int campaign_load(int slot, Campaign *c, int *from, char **text, size_t *len,
                         char *err, size_t errlen)
{
    char path[2200];
    campaign_path(slot, path, sizeof path);
    FILE *f = harness_fopen_input(path);
    if (!f) return 0;
    size_t cap = 8192, n = 0, r;
    char *buf = malloc(cap + 1);
    while (buf && (r = fread(buf + n, 1, cap - n, f)) > 0) {
        n += r;
        if (n == cap) { char *nb = realloc(buf, (cap *= 2) + 1); if (!nb) free(buf); buf = nb; }
    }
    fclose(f);
    if (!buf) { snprintf(err, errlen, "out of memory"); return -1; }
    buf[n] = 0;
    char name[32];
    snprintf(name, sizeof name, "Campaign %d", slot);
    CampaignDefaults d;
    campaign_defaults(&d, name);
    if (!campaign_read(buf, n, &d, c, from, err, errlen)) {
        fprintf(stderr, "chopper258: can't read %s: %s\n", path, err);
        free(buf);
        return -1;
    }
    *text = buf;
    *len = n;
    return 1;
}

// --- the roster ------------------------------------------------------------

static void pilot_from_campaign(struct pilottype *p, const CampaignPilot *c)
{
    memset(p, 0, sizeof *p);
    pstrcpy(p->name, c->name);
    pstrcpy(p->rank, c->rank);
    pstrcpy(p->status, c->status);
    p->totalmissions = c->missions;
    p->totalscore = c->score;
    p->dmg = c->dmg;
}

static void pilot_to_campaign(CampaignPilot *c, const struct pilottype *p)
{
    snprintf(c->name, sizeof c->name, "%.*s", CAMPAIGN_PNAME_MAX, p->name + 1);
    snprintf(c->rank, sizeof c->rank, "%.*s", CAMPAIGN_STAT_MAX, p->rank + 1);
    snprintf(c->status, sizeof c->status, "%.*s", CAMPAIGN_STAT_MAX, p->status + 1);
    c->missions = p->totalmissions;
    c->score = p->totalscore;
    c->dmg = p->dmg;
}

// --- the CAMPAIGNS screen ----------------------------------------------------
// Keyboard only (fact 18), laid out like the roster it leads to: six rows,
// arrows or 1-6 to move, ENTER to play, F1 to start a new campaign, Esc quits.

typedef struct {
    int      state;            // 1 read, 0 empty, -1 unreadable
    int      from;             // the version it was saved at
    char    *text;
    size_t   len;
    char     err[160];
    Campaign c;
} CampaignSlot;

// Cut s down (in place) until it fits in w pixels at font size 4.
static void fit_text(char *s, int w)
{
    size_t L = strlen(s);
    while (L > 0 && text_measure(4, s) > w) s[--L] = 0;
}

static void campaign_draw_slot(int i, const CampaignSlot *s)
{
    char buf[200];
    int y = 5 + (i + 1) * 25;
    setfillstyle(1, 0);
    bar(16, (i + 1) * 25 + 1, 290, (i + 1) * 25 + 24);
    setcolor(1);
    snprintf(buf, sizeof buf, "%d)", i + 1);
    outtextxy(20, y, buf);
    setcolor(1);
    if (s->state == 1) {
        int alive = 0;
        for (int k = 0; k < CAMPAIGN_PILOTS; k++) alive += strcmp(s->c.pilots[k].status, "alive") == 0;
        snprintf(buf, sizeof buf, "%s", s->c.name);
        fit_text(buf, 150 - 31);
        outtextxy(31, y, buf);
        snprintf(buf, sizeof buf, "%d", (int) s->c.sorties);
        outtextxy(160, y, buf);
        snprintf(buf, sizeof buf, "%d", (int) s->c.survived);
        outtextxy(210, y, buf);
        snprintf(buf, sizeof buf, "%d/%d", alive, CAMPAIGN_PILOTS);
        outtextxy(258, y, buf);
        setcolor(2);
        if (s->from < CAMPAIGN_VERSION)
            snprintf(buf, sizeof buf, "an older save: updated when you play it");
        else if (s->c.state == CAMPAIGN_LOST)   // ( Phase 7: where the campaign stands )
            snprintf(buf, sizeof buf, "lost, %d won first", (int) s->c.won);
        else if (s->c.state == CAMPAIGN_WON)
            snprintf(buf, sizeof buf, "$%d, the map is won, %d won", (int) s->c.funds, (int) s->c.won);
        else
            snprintf(buf, sizeof buf, "$%d, front line at screen %d, %d won", (int) s->c.funds,
                     s->c.maps[s->c.current_map].front_line, (int) s->c.won);
        fit_text(buf, 250);
        outtextxy(37, y + 10, buf);
    } else if (s->state == 0) {
        outtextxy(31, y, "-- empty --");
    } else {
        outtextxy(31, y, "-- can't read it --");
        setcolor(2);
        snprintf(buf, sizeof buf, "%s", s->err);
        fit_text(buf, 250);
        outtextxy(37, y + 10, buf);
    }
}

static void campaign_prompt(const char *msg)
{
    char buf[120];
    snprintf(buf, sizeof buf, "%s", msg);
    fit_text(buf, 276);
    setfillstyle(1, 0);
    bar(14, 178, 298, 192);
    setcolor(2);
    outtextxy(20, 180, buf);
}

static void CampaignPick(void)
{
    static CampaignSlot slot[CAMPAIGN_SLOTS];
    GraphicsState gs;
    graphics_state_get(&gs);

    bool any = false;
    for (int i = 0; i < CAMPAIGN_SLOTS; i++) {
        slot[i].text = NULL;
        slot[i].from = CAMPAIGN_VERSION;
        slot[i].state = campaign_load(i + 1, &slot[i].c, &slot[i].from, &slot[i].text,
                                      &slot[i].len, slot[i].err, sizeof slot[i].err);
        any |= slot[i].state != 0;
    }
    // An old pilots.txt becomes campaign 1, once: it is a version-0 campaign.
    if (!any && load_pilots()) {
        CampaignDefaults d;
        char err[160];
        campaign_defaults(&d, "From pilots.txt");
        memset(&slot[0].c, 0, sizeof slot[0].c);
        for (int k = 0; k < CAMPAIGN_PILOTS; k++) pilot_to_campaign(&slot[0].c.pilots[k], &t_pilot[k + 1]);
        if (campaign_migrate(&slot[0].c, 0, &d, err, sizeof err)) {
            slot[0].state = 1;
            campaign_save(&slot[0].c, 1);
        }
    }

    setgraphmode(3);
    cleardevice();
    settextstyle(2, 0, 4);
    setcolor(3);
    rectangle(8, 8, 300, 195);
    setcolor(2);
    outtextxy(10, 10, "CAMPAIGNS name, sorties, came back, alive");
    for (int i = 0; i < CAMPAIGN_SLOTS; i++) campaign_draw_slot(i, &slot[i]);
    campaign_prompt("ENTER to play, F1 to start a new campaign");

    int sel = 0, picked = -1;
    bool fresh = false;
    while (picked < 0) {
        setcolor(3);
        rectangle(15, (sel + 1) * 25, 291, 25 + (sel + 1) * 25);
        char k = readkey();
        setcolor(0);
        rectangle(15, (sel + 1) * 25, 291, 25 + (sel + 1) * 25);

        bool start_new = false;
        if (k == 72) sel--;
        else if (k == 80) sel++;
        else if (in(k, '1', '6')) sel = k - '1';
        else if (k == 27) Shutdown();
        else if (k == 13) {
            if (slot[sel].state == 1) picked = sel;
            else if (slot[sel].state == 0) start_new = true;
            else campaign_prompt("Can't read that one. F1 starts a new campaign there.");
        } else if (k == 59) {
            if (slot[sel].state == 0) start_new = true;
            else {
                char msg[80];
                snprintf(msg, sizeof msg, "Start over in slot %d? That campaign is lost. Y/N", sel + 1);
                campaign_prompt(msg);
                char yn = readkey();
                start_new = yn == 'y' || yn == 'Y';
                campaign_prompt("ENTER to play, F1 to start a new campaign");
            }
        }
        if (sel < 0) sel = 0;
        if (sel > CAMPAIGN_SLOTS - 1) sel = CAMPAIGN_SLOTS - 1;

        if (start_new) {
            CampaignDefaults d;
            char name[32];
            snprintf(name, sizeof name, "Campaign %d", sel + 1);
            campaign_defaults(&d, name);
            campaign_new(&slot[sel].c, &d, NULL);
            slot[sel].state = 1;
            slot[sel].from = CAMPAIGN_VERSION;
            free(slot[sel].text);
            slot[sel].text = NULL;
            picked = sel;
            fresh = true;
        }
    }

    cur_campaign = malloc(sizeof *cur_campaign);
    if (!cur_campaign) { fprintf(stderr, "chopper258: out of memory\n"); exit(2); }
    *cur_campaign = slot[picked].c;
    cur_campaign_slot = picked + 1;
    if (slot[picked].from < CAMPAIGN_VERSION && slot[picked].text) {
        campaign_backup = slot[picked].text;
        campaign_backup_len = slot[picked].len;
        campaign_backup_from = slot[picked].from;
        slot[picked].text = NULL;
    }
    for (int i = 0; i < CAMPAIGN_SLOTS; i++) { free(slot[i].text); slot[i].text = NULL; }

    // Resume both RNG streams where the campaign left them (a new one starts
    // from where they are now, so this changes nothing for it).
    rng_set_seeds(cur_campaign->rng_world, cur_campaign->rng_play);
    if (fresh) campaign_save(cur_campaign, cur_campaign_slot);
    CampaignEndlessLoad();   // ( Phase 10: its generated theatre, back into the world )

    graphics_state_set(&gs);
}

// --- hooks for title.h and the top-level loop ------------------------------

// Fill t_pilot from the campaign (picking one first, once per launch). False
// when this run doesn't play campaigns: the roster comes from load_pilots().
bool CampaignRosterBegin(void)
{
    if (!harness_campaigns()) return false;
    if (!cur_campaign) CampaignPick();
    for (int i = 0; i < CAMPAIGN_PILOTS; i++) pilot_from_campaign(&t_pilot[i + 1], &cur_campaign->pilots[i]);
    return true;
}

bool CampaignActive(void) { return cur_campaign != NULL; }


// Save(): the roster changed. Autosave, with the RNG as it is now.
void CampaignSaveRoster(void)
{
    if (!cur_campaign) return;
    for (int i = 0; i < CAMPAIGN_PILOTS; i++) pilot_to_campaign(&cur_campaign->pilots[i], &t_pilot[i + 1]);
    rng_get_state(&cur_campaign->rng_world, &cur_campaign->rng_play);
    campaign_save(cur_campaign, cur_campaign_slot);
}

// ( CampaignSortieEnded(): game/campaign_hub.h, Phase 7 )

// --campaign-check FILE: read a save (any version, migrating it) and print it as
// this build would write it. Exit 2, saying why, if it doesn't read.
int campaign_check(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "chopper258: can't open %s\n", path); return 2; }
    static char buf[1 << 20];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    static Campaign c;
    CampaignDefaults d;
    char err[256];
    int from;
    campaign_defaults(&d, "Campaign 1");
    if (!campaign_read(buf, n, &d, &c, &from, err, sizeof err)) {
        fprintf(stderr, "chopper258: %s: %s\n", path, err);
        return 2;
    }
    char *s = campaign_write(&c, &n);
    if (!s) return 2;
    fwrite(s, 1, n, stdout);
    free(s);
    return 0;
}
