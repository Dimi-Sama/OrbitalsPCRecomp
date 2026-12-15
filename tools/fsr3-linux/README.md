# FSR 3.1 for Linux (libamd_fidelityfx_vk.so)

AMD ships its FSR libraries for Windows only. This folder builds FSR 3.1 upscaling for Linux from the FidelityFX SDK 1.1.4
(github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, tag v1.1.4, MIT): the same `ffx*` API as AMD's Windows loader, so the runtime's
FSR path (runtime/nvn/vk/vk_upscale.inc, `NXRT_VK_UPSCALE=fsr`) loads it with no other change.

1. `python gen_permutations.py <SDK> <permutations>` runs the SDK's own shader compiler (`sdk/tools/binary_store/FidelityFX_SC.exe`,
   Windows) on FSR 3.1's GLSL passes, with the arguments of the SDK's CMake files (4 variants of each of 10 passes).
2. `python build_linux.py <SDK> <permutations> <out>` compiles the FSR 3.1 provider, the Vulkan backend and the API layer with the
   project's zig cross compiler (tools/steamdeck/cross) into `<out>/libamd_fidelityfx_vk.so`.

Local changes to AMD's code, all for the build only: `ffx_provider_fsr3only.cpp` replaces the provider registry (FSR 3.1 alone, no
D3D12 driver providers); `ffx_linux_compat.h` supplies MSVC spellings (`_countof`, `wcscpy_s`, `sprintf_s`, ...); `override/` holds
AMD's `ffx_fsr3upscaler.h` with a context twice as large (wchar_t is 4 bytes on Linux); `ui64` literal suffixes become `ull`.
FSR 4 is not available this way: AMD ships it only as signed Windows binaries.

The cross compiler is looked for in `tools/linux-cross`, or in the folder `ORBITALS_LINUX_CROSS` names (it holds `zig-x86_64-windows-0.15.2` and `sysroot`).

`gen_permutations_fg.py` and `build_fg_linux.py` build `libliftoff_fg.so` (FSR 3.1 frame interpolation with its optical flow, SDK 1.1.4) the same way; `fg_wrapper.cpp` is its C interface. Experimental: see `docs/UPSCALING_AND_FRAME_GENERATION.md`.
