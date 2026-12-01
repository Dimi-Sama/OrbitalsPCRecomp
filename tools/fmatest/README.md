# FMA differential test

`fma_diff.c` builds the module's own fused multiply-add paths (`cpu.h`, `cpu_helpers.c`, compiled without `-mfma` as setup builds
the module) and compares them with the CPU's FMA instruction, which rounds once as the console does: random values, cancellations
(`c` close to `-a*b`), signed zeros, infinities, subnormals and the largest and smallest exponents. The second argument forces the
path of a CPU without FMA (`swr_fma_hw=0`). Needs an x86-64 CPU with FMA for the reference.

    x86_64-w64-mingw32-gcc -O2 -fno-strict-aliasing -fwrapv -w -I runtime tools/fmatest/fma_diff.c -o fma_diff.exe -lm
    fma_diff.exe 20000000      # hardware path
    fma_diff.exe 20000000 0    # emulated path
