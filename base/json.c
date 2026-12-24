//
// Thin typed accessors over jsmn. See base/json.h.
//

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <math.h>

struct Json {
    const char *src;
    jsmntok_t  *tok;
    int         n;
};

Json *json_parse(const char *src, size_t len, char *err, size_t errlen)
{
    jsmn_parser p;
    jsmn_init(&p);
    int n = jsmn_parse(&p, src, len, NULL, 0);    // count pass
    if (n < 0) {
        snprintf(err, errlen, "%s",
                 n == JSMN_ERROR_PART ? "JSON ends early (unclosed bracket or string)"
                                      : "malformed JSON");
        return NULL;
    }
    if (n == 0) { snprintf(err, errlen, "empty JSON document"); return NULL; }

    Json *j = calloc(1, sizeof *j);
    if (j) j->tok = calloc((size_t) n, sizeof *j->tok);
    if (!j || !j->tok) { snprintf(err, errlen, "out of memory"); json_free(j); return NULL; }
    jsmn_init(&p);
    j->n = jsmn_parse(&p, src, len, j->tok, (unsigned) n);
    j->src = src;
    if (j->n != n) { snprintf(err, errlen, "malformed JSON"); json_free(j); return NULL; }
    return j;
}

void json_free(Json *j)
{
    if (!j) return;
    free(j->tok);
    free(j);
}

static bool valid(const Json *j, int node) { return j && node >= 0 && node < j->n; }

bool json_span(const Json *j, int node, const char **start, size_t *len)
{
    if (!valid(j, node)) return false;
    *start = j->src + j->tok[node].start;
    *len = (size_t) (j->tok[node].end - j->tok[node].start);
    return true;
}

// Index of the first token after the subtree rooted at `node`.
static int skip(const Json *j, int node)
{
    int pending = 1;
    while (pending > 0 && node < j->n) {
        const jsmntok_t *t = &j->tok[node++];
        pending--;
        if (t->type == JSMN_OBJECT) pending += 2 * t->size;
        else if (t->type == JSMN_ARRAY) pending += t->size;
    }
    return node;
}

JsonKind json_kind(const Json *j, int node)
{
    if (!valid(j, node)) return JSON_OTHER;
    const jsmntok_t *t = &j->tok[node];
    switch (t->type) {
    case JSMN_OBJECT: return JSON_OBJECT;
    case JSMN_ARRAY:  return JSON_ARRAY;
    case JSMN_STRING: return JSON_STRING;
    case JSMN_PRIMITIVE: {
        char c = j->src[t->start];
        return (c == '-' || (c >= '0' && c <= '9')) ? JSON_NUMBER : JSON_OTHER;
    }
    default: return JSON_OTHER;
    }
}

int json_len(const Json *j, int node)
{
    if (!valid(j, node)) return 0;
    const jsmntok_t *t = &j->tok[node];
    return (t->type == JSMN_OBJECT || t->type == JSMN_ARRAY) ? t->size : 0;
}

int json_at(const Json *j, int array, int k)
{
    if (json_kind(j, array) != JSON_ARRAY || k < 0 || k >= j->tok[array].size) return -1;
    int node = array + 1;
    while (k-- > 0) node = skip(j, node);
    return node;
}

int json_key_at(const Json *j, int object, int k)
{
    if (json_kind(j, object) != JSON_OBJECT || k < 0 || k >= j->tok[object].size) return -1;
    int node = object + 1;
    while (k-- > 0) node = skip(j, skip(j, node));   // key, then value
    return node;
}

bool json_eq(const Json *j, int node, const char *s)
{
    if (json_kind(j, node) != JSON_STRING) return false;
    const jsmntok_t *t = &j->tok[node];
    size_t L = (size_t) (t->end - t->start);
    return strlen(s) == L && memcmp(j->src + t->start, s, L) == 0;
}

int json_get(const Json *j, int object, const char *key)
{
    int n = json_len(j, object);
    for (int k = 0; k < n; k++) {
        int kn = json_key_at(j, object, k);
        if (json_eq(j, kn, key)) return kn + 1;
    }
    return -1;
}

bool json_long(const Json *j, int node, long *out)
{
    if (json_kind(j, node) != JSON_NUMBER) return false;
    const jsmntok_t *t = &j->tok[node];
    char buf[32];
    size_t L = (size_t) (t->end - t->start);
    if (L == 0 || L >= sizeof buf) return false;
    memcpy(buf, j->src + t->start, L);
    buf[L] = 0;
    char *end;
    errno = 0;
    long v = strtol(buf, &end, 10);
    if (errno || *end) return false;      // fractions, exponents, overflow
    *out = v;
    return true;
}

bool json_double(const Json *j, int node, double *out)
{
    if (json_kind(j, node) != JSON_NUMBER) return false;
    const jsmntok_t *t = &j->tok[node];
    char buf[64];
    size_t L = (size_t) (t->end - t->start);
    if (L == 0 || L >= sizeof buf) return false;
    memcpy(buf, j->src + t->start, L);
    buf[L] = 0;
    char *end;
    double v = strtod(buf, &end);
    if (*end || !isfinite(v)) return false;
    *out = v;
    return true;
}

bool json_bool(const Json *j, int node, bool *out)
{
    if (!valid(j, node) || j->tok[node].type != JSMN_PRIMITIVE) return false;
    const jsmntok_t *t = &j->tok[node];
    size_t L = (size_t) (t->end - t->start);
    if (L == 4 && memcmp(j->src + t->start, "true", 4) == 0)  { *out = true;  return true; }
    if (L == 5 && memcmp(j->src + t->start, "false", 5) == 0) { *out = false; return true; }
    return false;
}

char *json_strdup(const Json *j, int node)
{
    if (json_kind(j, node) != JSON_STRING) return NULL;
    const jsmntok_t *t = &j->tok[node];
    const char *s = j->src + t->start, *e = j->src + t->end;
    char *out = malloc((size_t) (e - s) + 1), *o = out;
    if (!out) return NULL;
    while (s < e) {
        char c = *s++;
        if (c == '\\' && s < e) {
            c = *s++;
            switch (c) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case '"': case '\\': case '/': break;
            case 'u': {
                // \u00XX only: one byte. Campaign saves (game/campaign.c) write
                // a pilot name's non-ASCII key codes this way.
                unsigned v = 0;
                if (e - s < 4 || s[0] != '0' || s[1] != '0' || sscanf(s + 2, "%2x", &v) != 1 ||
                    !isxdigit((unsigned char) s[2]) || !isxdigit((unsigned char) s[3]) || v == 0) {
                    free(out); return NULL;
                }
                s += 4;
                c = (char) v;
                break;
            }
            default: free(out); return NULL;  // anything unknown
            }
        }
        *o++ = c;
    }
    *o = 0;
    return out;
}
