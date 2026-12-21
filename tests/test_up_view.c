/* cc -std=c17 -Iruntime/nvn/vk tests/test_up_view.c */
#include <assert.h>
#include <stdio.h>
#include "vk_up_view.h"

int main(void) {
    up_view_state left = {0}, right = {0};
    int32_t rect[] = {0,0,480,540,0,0,960,1080,0};
    for (uint64_t t = 0; t < 10; ++t) {
        assert(!up_view_ready(&left,t,rect));
        assert(!up_view_ready(&left,t,rect));
    }
    assert(up_view_ready(&left,10,rect) && !left.rendered);
    left.rendered = 1;
    assert(up_view_ready(&left,11,rect) && left.rendered);
    // A view that disappeared cannot reuse its old history on return.
    assert(!up_view_ready(&left,13,rect) && !left.rendered);
    for (int i = 0; i < 9; ++i) {
        up_view_state tmp = {0};
        for (int f = 0; f <= 10; ++f) up_view_ready(&tmp,f,rect);
        tmp.rendered = 1;
        rect[i]++;
        assert(!up_view_ready(&tmp,11,rect) && !tmp.rendered);
        rect[i]--;
    }
    for (int t = 14; t <= 34; ++t) {
        assert(up_view_ready(&left,t,rect) == (t >= 23));
        int32_t moving[] = {480,0,480,540,960+t,0,960,1080,1};
        assert(!up_view_ready(&right,t,moving));
    }
    puts("Temporal split, frame gaps, duplicate draws, camera isolation and provider changes OK");
}
