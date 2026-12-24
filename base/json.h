#pragma once
//
// Thin typed accessors over the vendored jsmn tokenizer (base/jsmn.h, MIT).
//
// jsmn turns a JSON text into a flat array of tokens; nodes are referred to by
// token index. Everything here is read-only over a parsed document. Errors are
// reported as text so loaders can name the file and the bad node.
//
// Content files under data/ (I-6) are read through this.

#include <stdbool.h>
#include <stddef.h>

typedef struct Json Json;

typedef enum { JSON_OTHER, JSON_OBJECT, JSON_ARRAY, JSON_STRING, JSON_NUMBER } JsonKind;

// Parse `len` bytes of `src`. The document keeps a pointer into `src`, which must
// outlive it. Returns NULL and fills `err` on malformed JSON. Node 0 is the root.
Json    *json_parse(const char *src, size_t len, char *err, size_t errlen);
void     json_free(Json *j);

JsonKind json_kind(const Json *j, int node);
// Elements of an array, or key/value pairs of an object.
int      json_len(const Json *j, int node);
// Index of the k-th element of an array (k < json_len), or -1.
int      json_at(const Json *j, int array, int k);
// Value node for `key` in an object, or -1 if absent.
int      json_get(const Json *j, int object, const char *key);
// Key node of the k-th pair of an object (its value is the next node), or -1.
int      json_key_at(const Json *j, int object, int k);
// True if `node` is a string equal to `s`.
bool     json_eq(const Json *j, int node, const char *s);
// An integral number that fits in a long. False for anything else.
bool     json_long(const Json *j, int node, long *out);
// Any finite number.
bool     json_double(const Json *j, int node, double *out);
// The literal true or false. False for anything else.
bool     json_bool(const Json *j, int node, bool *out);
// Newly malloc'd, unescaped copy of a string node, or NULL if it isn't a string
// (or uses a \u escape other than \u0001-\u00ff, which reads as that one byte;
// content is ASCII, the CGA font has nothing else).
char    *json_strdup(const Json *j, int node);
// The node's own text in the source (an object or array with its brackets, a
// string without its quotes), so a loader can hand a sub-document to another
// loader as it is (Phase 10: a generated theatre inside a campaign save).
// False for a bad node.
bool     json_span(const Json *j, int node, const char **start, size_t *len);
