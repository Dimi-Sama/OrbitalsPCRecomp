/* gcc -O2 -I runtime/nvn/vk tests/test_vk_pace.c -o test_vk_pace && ./test_vk_pace
   A game at 30 or 60 FPS, a hitch, then even frames again: what each frame waits for its slot. */
#include <stdio.h>
#include <stdlib.h>
#include "vk_pace.h"

static double run(uint64_t per, uint64_t hitch, int trim, double *worst_step) {
    vk_pace p = {0}; uint64_t t0 = 1000000000ull, shown = 0, last = 0; double delay = 0; *worst_step = 0; srand(1);
    for (int i = 0; i < 600; i++) {
        uint64_t due = t0 + i * per + rand() % 1500000;
        uint64_t arrive = i >= 100 && due < t0 + 100 * per + hitch ? t0 + 100 * per + hitch : due;   /* the frames of the hitch come together */
        uint64_t now = arrive > shown ? arrive : shown, slot = pace_slot(&p, per, now);
        uint64_t at = slot > now ? slot : now;
        pace_done(&p, per, now, trim);
        last = shown; shown = at; delay = (double)(at - arrive) / 1e6;
        if (i > 150) { double d = (double)(at - last) / (double)per; if (d < 1 && 1 - d > *worst_step) *worst_step = 1 - d; }
    }
    return delay;
}
int main(void) {
    int bad = 0; uint64_t pers[2] = {33333333, 16666667};
    for (int k = 0; k < 2; k++) {
        double s0, s1, keep = run(pers[k], pers[k] * 3, 0, &s0), trim = run(pers[k], pers[k] * 3, 1, &s1);
        printf("period %.1f ms: delay after a hitch %.1f ms without the trim, %.1f ms with it; shortest interval -%.1f %%\n", pers[k] / 1e6, keep, trim, s1 * 100);
        if (keep < pers[k] / 1e6 * 0.5 || trim > 6 || s1 > 0.13) bad = 1;
        double calm = run(pers[k], 0, 1, &s1); if (calm > 6) { printf("a run without a hitch waits %.1f ms\n", calm); bad = 1; }
    }
    puts(bad ? "FAIL" : "OK"); return bad;
}
