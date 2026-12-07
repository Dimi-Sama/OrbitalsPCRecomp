#pragma once
#include <stddef.h>
#include <stdint.h>

// Return a replacement module owned by the caller, or NULL. Return counts of zero
// for unchanged modules and leave the input untouched.
// fma: GLSL.std.450 Fma results too, so that a driver computes them fused and as written (#15, #49: AMD).
uint32_t *vkspv_no_contraction(const uint32_t *words, size_t n, size_t *out_n, unsigned *count, int fma);
uint32_t *vkspv_warp_sync(const uint32_t *words, size_t n, size_t *out_n, unsigned *control, unsigned *memory);
