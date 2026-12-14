//
// The entity pool (Phase 4, issue #6). See game/entity.h.
//

#include "entity.h"

#include <string.h>

void ent_pool_init(EntityPool *p)
{
    memset(p, 0, sizeof *p);
}

Entity *ent_spawn(EntityPool *p, int16_t kind)
{
    if (kind <= 0 || p->n >= ENT_POOL) return NULL;
    for (int s = 0; s < ENT_POOL; s++) {
        if (p->slot[s].kind != 0) continue;
        Entity *e = &p->slot[s];
        memset(e, 0, sizeof *e);
        e->kind = kind;
        p->order[p->n++] = (int8_t) s;
        return e;
    }
    return NULL;
}

void ent_free(EntityPool *p, Entity *e)
{
    int s = (int) (e - p->slot);
    if (s < 0 || s >= ENT_POOL || e->kind == 0) return;
    for (int i = 0; i < p->n; i++) {
        if (p->order[i] != s) continue;
        memmove(&p->order[i], &p->order[i + 1], (size_t) (p->n - i - 1) * sizeof p->order[0]);
        p->n--;
        break;
    }
    e->kind = 0;
    e->alive = false;
}

void ent_free_transient(EntityPool *p)
{
    for (int i = p->n - 1; i >= 0; i--) {
        Entity *e = &p->slot[p->order[i]];
        if (!(e->flags & EF_LEGACY)) ent_free(p, e);
    }
}

int ent_used(const EntityPool *p) { return p->n; }
int ent_free_slots(const EntityPool *p) { return ENT_POOL - p->n; }

Entity *ent_at(EntityPool *p, int i)
{
    if (i < 0 || i >= p->n) return NULL;
    return &p->slot[p->order[i]];
}

Entity *ent_nth(EntityPool *p, int16_t kind, int n)
{
    if (n < 1) return NULL;
    for (int i = 0; i < p->n; i++) {
        Entity *e = &p->slot[p->order[i]];
        if (e->kind == kind && --n == 0) return e;
    }
    return NULL;
}

int ent_count_kind(const EntityPool *p, int16_t kind)
{
    int c = 0;
    for (int i = 0; i < p->n; i++)
        if (p->slot[p->order[i]].kind == kind) c++;
    return c;
}

int ent_count_on_screen(const EntityPool *p, int16_t screen)
{
    int c = 0;
    for (int i = 0; i < p->n; i++) {
        const Entity *e = &p->slot[p->order[i]];
        if (e->alive && e->screen == screen) c++;
    }
    return c;
}
