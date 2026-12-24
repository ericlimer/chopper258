#pragma once
//
// Entity kinds as data (Phase 4, issue #6). One JSON file per kind in
// data/entities/; see data/README.md for the format.
//
// A kind's id is its index in the table, 1-based, and is what Entity.kind
// holds. The legacy kinds (the ones the translated code drives: soldier,
// cruise, tank, plane, heli) are put first, in the order the caller names
// them, so their ids are fixed; every other kind follows in file-name order.
//
// I-2 says every kind must be tellable apart by silhouette, movement and sound
// alone, never by colour. So "identity" with all three is required of every
// kind, and a kind that isn't legacy must also bring the art and the tones that
// make the first and third real: a sprite and at least one tone.
//
// What the loader does NOT know is which AI functions exist; those are
// registered in C (game/chopper2.c). The game checks every `ai` name against
// its registry at startup and refuses to run with an unknown one.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ENTDEF_MAX_SPRITE  32   // sprite rows / columns
#define ENTDEF_MAX_TONES   8

typedef struct {
    char *key;
    long  val;
} EntityParam;

typedef struct EntityDef {
    char   *name;            // what map placements and the game call it
    char   *ai;              // name of a registered AI function
    char   *silhouette;      // identity triple (I-2): prose, all required
    char   *movement;
    char   *sound;
    char   *death_text;      // optional status-line text when it is destroyed
    bool    legacy;          // driven by translated code at its historic tick slot
    // Art: rows of '.' (nothing drawn) or '1'-'3' (CGA ink). Row 0 is the top.
    char    sprite[ENTDEF_MAX_SPRITE][ENTDEF_MAX_SPRITE + 1];
    int     w, h;            // 0 x 0 for legacy kinds without data art
    int16_t tones[ENTDEF_MAX_TONES];   // Hz, played one per tick
    int     ntones;
    EntityParam *params;     // "params": { "name": integer, ... }
    int     nparams;
    // Phase 9: the file as read, so a recording can hash just the kinds it can meet
    char   *file;            // "flak.json"
    char   *src;
    size_t  srclen;
    int     order;           // place in load (file-name) order
} EntityDef;

typedef struct EntityDefs {
    EntityDef *defs;         // defs[0] is kind 1
    int        n;
    uint64_t   hash;         // FNV-1a over every file's name and bytes, in load order
} EntityDefs;

// Load every *.json in `dir`. `legacy` names the kinds the C code drives, in
// the id order it expects (kind 1, 2, ...); each must have a file. Returns NULL
// and fills `err` (naming the file and the problem) on any error.
EntityDefs *entity_defs_load(const char *dir, const char *const *legacy, int nlegacy,
                             char *err, size_t errlen);
void        entity_defs_free(EntityDefs *d);

// The hash of only the kinds `used[kind]` marks (1..n), folded exactly as `hash`
// folds them all. Phase 9: a recording stores the hash of the kinds its map can
// meet, so a kind that only another map places can be added or edited without
// failing every golden.
uint64_t    entity_defs_hash_of(const EntityDefs *d, const bool *used);

// Kind id for `name`, or 0.
int16_t          entity_kind(const EntityDefs *d, const char *name);
const EntityDef *entity_def(const EntityDefs *d, int16_t kind);   // NULL if out of range

// Integer parameter `key`, or `fallback` when the kind doesn't set it.
long entity_param(const EntityDef *def, const char *key, long fallback);
