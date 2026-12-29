// When the present thread hands a frame over (vk_present.c): one slot per period, so a producer that runs ahead is held to the game's rate.
// After a hitch the cadence starts again from the late frame. The game runs at the same rate as the slots, so without the trim below every later
// frame would wait as long as the frames queued during the hitch: a delay between the controller and the picture that never went away.
#pragma once
#include <stdint.h>

enum { PACE_WINDOW = 30, PACE_STEP = 32 };
#define PACE_MARGIN 3000000ull   // what a frame may still wait for its slot (ns): absorbs the jitter of the frames' arrival
typedef struct { uint64_t slot, least, debt; int n; } vk_pace;

// The time to hand over a frame seen now (0: at once), then pace_done
static inline uint64_t pace_slot(vk_pace *p, uint64_t period, uint64_t now) {
    if (!p->slot || now > p->slot + 2 * period) { p->slot = now; p->least = UINT64_MAX; p->debt = 0; p->n = 0; return 0; }
    return p->slot;
}
// ready: when the frame could have been shown (it was taken from the queue and the GPU had drawn it). Every frame of a window waited at least
// `least`: that much, less the margin, comes off the next slots, at most 1/PACE_STEP of a period each so that the motion stays even
static inline void pace_done(vk_pace *p, uint64_t period, uint64_t ready, int trim) {
    uint64_t slack = p->slot > ready ? p->slot - ready : 0;
    p->slot += period;
    if (!trim) return;
    if (p->debt) { uint64_t s = period / PACE_STEP; if (s > p->debt) s = p->debt; p->slot -= s; p->debt -= s; return; }
    if (slack < p->least) p->least = slack;
    if (++p->n < PACE_WINDOW) return;
    if (p->least > PACE_MARGIN + 500000) p->debt = p->least - PACE_MARGIN;
    p->least = UINT64_MAX; p->n = 0;
}
