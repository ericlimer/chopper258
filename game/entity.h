#pragma once
//
// The entity pool (Phase 4, issue #6).
//
// More than one of anything can exist at once. Every moving or shooting thing
// in a mission -- soldiers, the cruise missile, the tank, the plane, enemy
// helicopters and the kinds that are pure data (data/entities/) -- is one flat
// Entity in one fixed pool. No inheritance, no allocation, no ECS: this is a
// 1990 game.
//
// Two things about the pool are load-bearing for replay (I-4):
//
//  * Spawn order is kept. Live entities sit in `order[]` in the order they were
//    spawned, and freeing one shifts the rest down -- exactly what the original
//    `sold[]` array and DeleteMan() did. The translated soldier code walks
//    soldiers by ordinal (ent_nth) and relies on "delete, then the next one
//    slides into this index", so iteration quirks stay byte-identical.
//  * An entity's slot and its life are separate. `alive` is game state; a slot
//    is freed only when code says so. The original tank / cruise / plane /
//    enemy-heli were single records whose fields the game kept reading after
//    they died (cruise.xv == -32 means "the base was hit"), so those four live
//    in permanent slots for the whole run (game/chopper2.c, "legacy slots").
//
// What a kind *is* lives in its definition (game/entity_def.h, loaded from
// data/entities/*.json): name, identity triple, sprite, tones, numbers. The
// plan's per-entity `ai`, `draw` and `on_death` are per kind, reached through
// `kind`: the AI function is looked up by name (game/entity_game.h), drawing is
// the kind's sprite, and death is one routine for every data kind. Copying
// three function pointers into 32 slots would buy nothing.
//
// Nothing here draws, and nothing here touches the sim digest by itself.

#include <stdbool.h>
#include <stdint.h>

// VISION §6 asks 16 or 32. 32, with a soft per-screen budget.
#define ENT_POOL           32

// Soft cap on live entities per screen for spawns that are allowed to be
// refused (map placements). 320x200 in four colours and one speaker can't say
// more than this. The translated legacy spawns ignore it (screen 2 has always
// been able to rain 25 paratroopers), so it is a tuning constant, not a law.
#define ENT_SCREEN_BUDGET  12

// The kinds the translated code drives, at fixed ids. Their definitions are
// still data (data/entities/<name>.json, for the identity triple), loaded at
// these ids; every other kind is pure data and comes after them.
enum { K_SOLDIER = 1, K_CRUISE, K_TANK, K_PLANE, K_HELI, K_LEGACY_END };
#define ENT_LEGACY_KINDS { "soldier", "cruise", "tank", "plane", "heli" }

// Flat, by design. Fields a kind doesn't use stay zero.
typedef struct Entity {
    int16_t  kind;      // index into the definition table; 0 = slot is free
    bool     alive;     // game state, not slot state (see above)
    double   x, y;      // position; screen pixels, or world-relative when roaming
    double   xv, yv;    // velocity
    int16_t  screen;    // screen it is on (helis, the plane and the cruise missile
                        // roam in screen-relative x instead; CheckScreen shifts them)
    int16_t  hp;        // soldier: cond (3 to 0); plane: status; data kinds: hit points
    uint16_t flags;     // EF_* below
    double   fall;      // helicopter: falling (0/1); plane: fall rate
    int16_t  engine;    // plane: engine power (negative is thrust west)
    int16_t  time;      // soldier: parachute timer; data kinds: AI timer
    int16_t  eject;     // soldier: 2 in air no chute, 1 in air chute, 0 on ground
    int16_t  tag;       // helicopter: its deheli[] number; placements: placement index
    int16_t  voice;     // ticks left on the sound it is making (sound arbiter)
} Entity;

enum {
    EF_LEGACY = 1 << 0, // one of the four permanent slots (never freed)
    EF_PLACED = 1 << 1, // spawned from a map placement
    EF_RAID   = 1 << 2, // a campaign reinforcement flying out to meet the sortie (Phase 8)
};

typedef struct EntityPool {
    Entity  slot[ENT_POOL];
    int8_t  order[ENT_POOL];    // slot index of the i-th live entity, spawn order
    int     n;                  // live (used) slots
} EntityPool;

void    ent_pool_init(EntityPool *p);

// A zeroed entity of `kind`, appended to spawn order. NULL if the pool is full.
Entity *ent_spawn(EntityPool *p, int16_t kind);

// Free a slot. The entities spawned after it move up one place in order.
void    ent_free(EntityPool *p, Entity *e);

// Free every slot not flagged EF_LEGACY (mission reset).
void    ent_free_transient(EntityPool *p);

int     ent_used(const EntityPool *p);
int     ent_free_slots(const EntityPool *p);

// The i-th live entity in spawn order, 0-based; NULL past the end.
Entity *ent_at(EntityPool *p, int i);

// The n-th (1-based) live entity of `kind` in spawn order; NULL if none.
Entity *ent_nth(EntityPool *p, int16_t kind, int n);
int     ent_count_kind(const EntityPool *p, int16_t kind);

// Live (alive) entities on `screen`, any kind. For the per-screen budget.
int     ent_count_on_screen(const EntityPool *p, int16_t screen);
