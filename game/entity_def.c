//
// Entity kinds as data (Phase 4, issue #6). See game/entity_def.h.
//

#include "entity_def.h"
#include "base/json.h"
#include "base/harness.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool fail(char *buf, size_t len, const char *file, const char *fmt, ...)
{
    int n = snprintf(buf, len, "%s: ", file);
    if (n < 0 || (size_t) n >= len) return false;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + n, len - (size_t) n, fmt, ap);
    va_end(ap);
    return false;
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = NULL;
    size_t cap = 0, n = 0, r;
    do {
        if (n == cap) {
            cap = cap ? cap * 2 : 4096;
            char *nb = realloc(buf, cap + 1);
            if (!nb) { free(buf); fclose(f); return NULL; }
            buf = nb;
        }
        r = fread(buf + n, 1, cap - n, f);
        n += r;
    } while (r > 0);
    bool err = ferror(f);
    fclose(f);
    if (err) { free(buf); return NULL; }
    buf[n] = 0;
    *len = n;
    return buf;
}

// A required, non-empty string. Prose fields have to say something.
static bool need_str(const Json *j, int obj, const char *key, char **out,
                     char *err, size_t errlen, const char *file, const char *what)
{
    int v = json_get(j, obj, key);
    char *s = v >= 0 ? json_strdup(j, v) : NULL;
    if (!s || !*s) {
        free(s);
        return fail(err, errlen, file, "%s \"%s\" is required and must be a non-empty string",
                    what, key);
    }
    *out = s;
    return true;
}

static bool load_def(const char *file, const char *src, size_t len, EntityDef *d,
                     bool legacy, char *err, size_t errlen)
{
    char jerr[128];
    Json *j = json_parse(src, len, jerr, sizeof jerr);
    if (!j) return fail(err, errlen, file, "%s", jerr);
    bool ok = true;
    if (json_kind(j, 0) != JSON_OBJECT) { ok = fail(err, errlen, file, "expected an object"); goto done; }

    d->legacy = legacy;
    if (!need_str(j, 0, "name", &d->name, err, errlen, file, "") ||
        !need_str(j, 0, "ai", &d->ai, err, errlen, file, "")) { ok = false; goto done; }

    // The identity triple (I-2). Every kind, no exceptions.
    int id = json_get(j, 0, "identity");
    if (json_kind(j, id) != JSON_OBJECT) {
        ok = fail(err, errlen, file, "\"identity\" is required: an object with \"silhouette\", "
                  "\"movement\" and \"sound\" (I-2: tell kinds apart without colour)");
        goto done;
    }
    if (!need_str(j, id, "silhouette", &d->silhouette, err, errlen, file, "identity") ||
        !need_str(j, id, "movement", &d->movement, err, errlen, file, "identity") ||
        !need_str(j, id, "sound", &d->sound, err, errlen, file, "identity")) { ok = false; goto done; }

    int dt = json_get(j, 0, "death_text");
    if (dt >= 0 && !(d->death_text = json_strdup(j, dt))) {
        ok = fail(err, errlen, file, "\"death_text\" must be a plain ASCII string");
        goto done;
    }

    // Sprite: required unless the translated code draws this kind.
    int sp = json_get(j, 0, "sprite");
    if (sp < 0 && !legacy) {
        ok = fail(err, errlen, file, "\"sprite\" is required: its silhouette has to be drawable");
        goto done;
    }
    if (sp >= 0) {
        if (json_kind(j, sp) != JSON_ARRAY || json_len(j, sp) < 1 || json_len(j, sp) > ENTDEF_MAX_SPRITE) {
            ok = fail(err, errlen, file, "\"sprite\" must be 1-%d rows", ENTDEF_MAX_SPRITE);
            goto done;
        }
        d->h = json_len(j, sp);
        for (int r = 0; r < d->h && ok; r++) {
            char *row = json_strdup(j, json_at(j, sp, r));
            int w = row ? (int) strlen(row) : 0;
            if (!row || w < 1 || w > ENTDEF_MAX_SPRITE || (r > 0 && w != d->w))
                ok = fail(err, errlen, file, "sprite row %d: every row must be a string of the "
                          "same width, 1-%d characters", r, ENTDEF_MAX_SPRITE);
            for (int c = 0; ok && c < w; c++)
                if (!strchr(".123", row[c]))
                    ok = fail(err, errlen, file, "sprite row %d column %d: use '.' or the CGA "
                              "inks '1'-'3' (strict CGA, I-2)", r, c);
            if (ok) { d->w = w; memcpy(d->sprite[r], row, (size_t) w + 1); }
            free(row);
        }
        if (!ok) goto done;
    }

    // Tones: required unless the translated code makes this kind's noise.
    int tn = json_get(j, 0, "tones");
    if (tn < 0 && !legacy) {
        ok = fail(err, errlen, file, "\"tones\" is required: at least one frequency in Hz, "
                  "so it can be told apart by ear");
        goto done;
    }
    if (tn >= 0) {
        int n = json_kind(j, tn) == JSON_ARRAY ? json_len(j, tn) : -1;
        if (n < (legacy ? 0 : 1) || n > ENTDEF_MAX_TONES) {
            ok = fail(err, errlen, file, "\"tones\" must be an array of 1-%d frequencies", ENTDEF_MAX_TONES);
            goto done;
        }
        for (int k = 0; k < n; k++) {
            long hz;
            if (!json_long(j, json_at(j, tn, k), &hz) || hz < 37 || hz > 20000) {
                ok = fail(err, errlen, file, "tone %d must be a whole number of Hz, 37-20000", k);
                goto done;
            }
            d->tones[d->ntones++] = (int16_t) hz;
        }
    }

    int pm = json_get(j, 0, "params");
    if (pm >= 0) {
        if (json_kind(j, pm) != JSON_OBJECT) { ok = fail(err, errlen, file, "\"params\" must be an object"); goto done; }
        d->nparams = json_len(j, pm);
        d->params = calloc((size_t) (d->nparams ? d->nparams : 1), sizeof *d->params);
        if (!d->params) { ok = fail(err, errlen, file, "out of memory"); goto done; }
        for (int k = 0; k < d->nparams; k++) {
            int key = json_key_at(j, pm, k);
            d->params[k].key = json_strdup(j, key);
            if (!d->params[k].key || !json_long(j, key + 1, &d->params[k].val)) {
                ok = fail(err, errlen, file, "params: every value must be a whole number");
                goto done;
            }
        }
    }

done:
    json_free(j);
    return ok;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(char *const *) a, *(char *const *) b);
}

EntityDefs *entity_defs_load(const char *dir, const char *const *legacy, int nlegacy,
                             char *err, size_t errlen)
{
    DIR *dp = opendir(dir);
    if (!dp) { fail(err, errlen, dir, "cannot open the entity directory"); return NULL; }
    char **files = NULL;
    int nfiles = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(dp))) {
        size_t l = strlen(de->d_name);
        if (l < 6 || strcmp(de->d_name + l - 5, ".json") != 0) continue;
        if (nfiles == cap) {
            cap = cap ? cap * 2 : 16;
            char **nf = realloc(files, (size_t) cap * sizeof *files);
            if (!nf) break;
            files = nf;
        }
        files[nfiles++] = strdup(de->d_name);
    }
    closedir(dp);
    qsort(files, (size_t) nfiles, sizeof *files, cmp_str);   // load order is deterministic

    EntityDefs *d = calloc(1, sizeof *d);
    bool ok = d && (d->defs = calloc((size_t) (nfiles ? nfiles : 1), sizeof *d->defs));
    if (!ok) fail(err, errlen, dir, "out of memory");
    EntityDef *tmp = ok ? calloc((size_t) (nfiles ? nfiles : 1), sizeof *tmp) : NULL;
    if (ok && !tmp) ok = fail(err, errlen, dir, "out of memory");
    uint64_t h = harness_fnv_init();

    for (int i = 0; ok && i < nfiles; i++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, files[i]);
        size_t len = 0;
        char *src = read_file(path, &len);
        if (!src) { ok = fail(err, errlen, path, "cannot read"); break; }
        h = harness_fnv(h, files[i], strlen(files[i]) + 1);
        h = harness_fnv(h, src, len);
        // Legacy-ness is decided by name, so peek at it before the full load.
        bool is_legacy = false;
        for (int k = 0; k < nlegacy; k++) {
            char want[64];
            snprintf(want, sizeof want, "%s.json", legacy[k]);
            if (strcmp(files[i], want) == 0) is_legacy = true;
        }
        ok = load_def(path, src, len, &tmp[i], is_legacy, err, errlen);
        tmp[i].file = strdup(files[i]);
        tmp[i].src = src;
        tmp[i].srclen = len;
        tmp[i].order = i;
        if (ok && strncmp(files[i], tmp[i].name, strlen(tmp[i].name)) != 0)
            ok = fail(err, errlen, path, "\"name\" is \"%s\" but the file must be called %s.json",
                      tmp[i].name, tmp[i].name);
        if (ok && strlen(files[i]) != strlen(tmp[i].name) + 5)
            ok = fail(err, errlen, path, "the file must be called %s.json", tmp[i].name);
    }

    // Order: legacy kinds first, at the ids the C code expects; the rest after.
    for (int k = 0; ok && k < nlegacy; k++) {
        int found = -1;
        for (int i = 0; i < nfiles; i++)
            if (tmp[i].name && strcmp(tmp[i].name, legacy[k]) == 0) found = i;
        if (found < 0) { ok = fail(err, errlen, dir, "no %s.json: the game drives a \"%s\" kind and "
                                   "needs its definition", legacy[k], legacy[k]); break; }
        d->defs[d->n++] = tmp[found];
        tmp[found].name = NULL;   // moved
    }
    for (int i = 0; ok && i < nfiles; i++)
        if (tmp[i].name) { d->defs[d->n++] = tmp[i]; tmp[i].name = NULL; }

    for (int i = 0; i < nfiles; i++) free(files[i]);
    free(files);
    if (tmp) {
        for (int i = 0; i < nfiles; i++) {
            if (!tmp[i].name) continue;   // moved into d->defs, or never loaded
            EntityDef *e = &tmp[i];
            free(e->name); free(e->ai); free(e->silhouette); free(e->movement);
            free(e->sound); free(e->death_text); free(e->file); free(e->src);
            for (int k = 0; k < e->nparams; k++) free(e->params[k].key);
            free(e->params);
        }
        free(tmp);
    }
    if (!ok) { entity_defs_free(d); return NULL; }
    d->hash = h;
    return d;
}

void entity_defs_free(EntityDefs *d)
{
    if (!d) return;
    for (int i = 0; i < d->n; i++) {
        EntityDef *e = &d->defs[i];
        free(e->name); free(e->ai); free(e->silhouette); free(e->movement);
        free(e->sound); free(e->death_text); free(e->file); free(e->src);
        for (int k = 0; k < e->nparams; k++) free(e->params[k].key);
        free(e->params);
    }
    free(d->defs);
    free(d);
}

uint64_t entity_defs_hash_of(const EntityDefs *d, const bool *used)
{
    uint64_t h = harness_fnv_init();
    for (int o = 0; o < d->n; o++)
        for (int i = 0; i < d->n; i++) {
            const EntityDef *e = &d->defs[i];
            if (e->order != o || !used[i + 1]) continue;
            h = harness_fnv(h, e->file, strlen(e->file) + 1);
            h = harness_fnv(h, e->src, e->srclen);
        }
    return h;
}

int16_t entity_kind(const EntityDefs *d, const char *name)
{
    for (int i = 0; d && i < d->n; i++)
        if (strcmp(d->defs[i].name, name) == 0) return (int16_t) (i + 1);
    return 0;
}

const EntityDef *entity_def(const EntityDefs *d, int16_t kind)
{
    if (!d || kind < 1 || kind > d->n) return NULL;
    return &d->defs[kind - 1];
}

long entity_param(const EntityDef *def, const char *key, long fallback)
{
    for (int k = 0; def && k < def->nparams; k++)
        if (strcmp(def->params[k].key, key) == 0) return def->params[k].val;
    return fallback;
}
