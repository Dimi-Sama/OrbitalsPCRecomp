// C | Orbitals | SwitchRecomp 0.4.1 Vulkan, Windows/Linux | Unreal Engine 5, minor unknown
#ifndef ORBITALS_LOAD_WATCH_H
#define ORBITALS_LOAD_WATCH_H
#include <stdint.h>
#include "../../lan_transition.h"

// Sample sparse horizontal lines of the *game viewport*. The first two are
// black-background checks, the remainder cover the mascot and localized text.
enum { LOAD_ROWS = 26, LOAD_WIDTH = 2048 };
enum { LOAD_RGBA8, LOAD_BGRA8, LOAD_RGB10 };
static inline unsigned load_row(unsigned h, unsigned i) {
    if (i == 0) return h * 36 / 100;
    if (i == 1) return h * 55 / 100;
    return h * (695 + 6 * (i - 2)) / 1000;
}

static inline int load_visible(const uint8_t *pixels, unsigned width, int format) {
    unsigned outside = 0, left = 0, right = 0, text_rows = 0;
    if (!pixels || width < 80 || width > LOAD_WIDTH) return 0;
    for (unsigned y = 0; y < LOAD_ROWS; ++y) {
        unsigned ink = 0;
        for (unsigned x = 0; x < width; ++x) {
            const uint8_t *p = pixels + (y * width + x) * 4;
            unsigned r = p[format == LOAD_BGRA8 ? 2 : 0], g = p[1], b = p[format == LOAD_BGRA8 ? 0 : 2];
            if (format == LOAD_RGB10) {
                // Little-endian A2B10G10R10. Keep the upper eight bits per channel.
                r = (p[0] >> 2) | ((p[1] & 3u) << 6);
                g = (p[1] >> 4) | ((p[2] & 15u) << 4);
                b = (p[2] >> 6) | ((p[3] & 63u) << 2);
            }
            if ((r | g | b) <= 15) continue;
            // Dark padding on both sides and above distinguishes the loading
            // card from dialogue, title logos, subtitles and the split HUD.
            if (y < 2 || x < width / 9 || x >= width - width / 9) {
                if (++outside > width / 16) return 0;
            } else if (x < width * 45 / 100) {
                if (r + g + b > 100) ++left;
            } else if (r >= 45 && g >= 32 && b >= 20 && r + 6 >= g && g + 8 >= b) {
                ++ink;
            }
        }
        if (ink >= width / 90 + 1) ++text_rows;
        right += ink;
    }
    return left > width / 30 && right > width / 14 && text_rows >= 2 && text_rows <= 10;
}

typedef struct {
    uint64_t last_ns, first_ns, first_present;
    unsigned changes;
    int active;
} LoadWatch;

// Confirm a change twice. A pipeline stall can interrupt a genuine load
// for seconds. Discard partial evidence across a gap, never treat missing
// frames as ready. World wait can intentionally stop presentation during a
// movie read. Keep the active card until the transition's own time limit.
static inline int load_update(LoadWatch *s, uint64_t ns, uint64_t present, int visible, int world) {
    const uint64_t max_gap = world ? TR_WORLD_LIMIT_MS * 1000000ull : 15000000000ull;
    int lost = 0;
    if (s->last_ns && ns - s->last_ns > 1500000000ull) {
        s->changes = 0;
        if (ns - s->last_ns > max_gap) {
            lost = s->active;
            s->active = 0;
        }
    }
    s->last_ns = ns;
    if (visible == s->active) s->changes = 0;
    else if (!s->changes++) { s->first_ns = ns; s->first_present = present; }
    else {
        s->active = visible;
        s->changes = 0;
        return visible ? 1 : -1;
    }
    return lost ? -2 : 0;
}
#endif
