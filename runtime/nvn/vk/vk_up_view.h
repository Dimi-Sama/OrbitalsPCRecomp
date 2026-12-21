#pragma once
#include <stdint.h>
#include <string.h>

// The temporal filter owns one history per view. A moving divider, a missing
// view or a change of provider breaks that history even at the same resolution.
typedef struct {
    uint64_t frame;
    int32_t rect[9];
    unsigned stable;
    int seen, rendered;
} up_view_state;

static inline int up_view_ready(up_view_state *s, uint64_t frame, const int32_t rect[9]) {
    int same = s->seen && !memcmp(s->rect, rect, sizeof s->rect);
    if (same && frame == s->frame) return 0; // never advance twice for one picture
    if (!same || frame != s->frame + 1) {
        memcpy(s->rect, rect, sizeof s->rect);
        s->stable = 0;
        s->rendered = 0;
    } else if (s->stable < 10) s->stable++;
    s->seen = 1;
    s->frame = frame;
    return s->stable >= 10;
}
