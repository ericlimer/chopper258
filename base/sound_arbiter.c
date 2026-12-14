//
// Sound arbiter (Phase 4, issue #6). See base/sound_arbiter.h.
//

#include "sound_arbiter.h"
#include "turbo.h"

#include <stdbool.h>

static struct {
    bool   any;
    int    prio;
    int    hz;
    double dist;
} best;

void snd_request(SoundPriority prio, int hz, double dist)
{
    if (dist < 0) dist = -dist;
    if (best.any && ((int) prio > best.prio || ((int) prio == best.prio && dist >= best.dist))) return;
    best.any = true;
    best.prio = prio;
    best.hz = hz;
    best.dist = dist;
}

void snd_commit(void)
{
    if (!best.any) return;
    if (best.hz > 0) sound((uint16_t) best.hz);
    else nosound();
    best.any = false;
}

int snd_pending(int *hz)
{
    if (!best.any) return -1;
    if (hz) *hz = best.hz;
    return best.prio;
}
