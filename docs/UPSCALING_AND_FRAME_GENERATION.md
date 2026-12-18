# FSR, DLSS and frame generation (experimental, environment switches)

Everything here is **off by default**. The launcher's Graphics page has an **Upscaling filter** row with `FSR temporal` and `DLSS`
(next to Standard, Sharp and FSR1) and a **Frame generation** switch (needs one of those two); they set the environment variables of the
Vulkan renderer below (`NXRT_VK_UPSCALE`, `NXRT_VK_FG`), which you can also set yourself. The libraries are not shipped: you supply
AMD's or NVIDIA's files, next to the game's executable or in the folders named below. Without them the game keeps its own enlargement.

## Upscaling: `NXRT_VK_UPSCALE`

The game draws each view small and enlarges it in two full-screen draws. With `NXRT_VK_UPSCALE` the runtime replaces them:

| Value | What | Needs |
|---|---|---|
| `blit` | one linear blit (a check of the hook) | nothing |
| `fsr` | AMD FSR through AMD's loader (Windows, FidelityFX SDK 2.4 `signedbin` folder, `NXRT_VK_FSR_DIR`). AMD chooses FSR 4 on the GPUs that have it and FSR 3.1 elsewhere | `amd_fidelityfx_loader_vk.dll` and its providers |
| `fsr` on Linux | `amd_fidelityfx_upscaler_vk.so` (FSR 4.1.2, built on the player's PC by the launcher's setup (Tools > Upscaler files does it again) from AMD's own DLL with [fsr4up-vk](https://github.com/auz466/fsr4up-vk), MIT, in tools/fsr4up-vk) is used when it is next to the executable or in `NXRT_VK_FSR_DIR`; else `libamd_fidelityfx_vk.so` (FSR 3.1, `tools/fsr3-linux`) | the `.so`; `VK_KHR_compute_shader_derivatives` is enabled when the device has it |
| `dlss` | NVIDIA DLSS through the optional MIT module `liftoff_dlss.dll` (`tools/dlss`), NVIDIA's Streamline 2.14 DLLs in `NXRT_VK_DLSS_DIR` | an RTX GPU |
| `dlss` on Linux | the same idea through NVIDIA's NGX Vulkan API (Streamline has no Linux Vulkan support): `liftoff_dlss.so` built with `python tools/dlss/build_linux.py --sdk <checkout of github.com/NVIDIA/DLSS>`, plus `libnvidia-ngx-dlss.so.<version>` from that checkout's `lib/Linux_x86_64/rel`, both next to the executable or in `NXRT_VK_DLSS_DIR`. The module asks the runtime to enable NGX's Vulkan extensions (`liftoff_dlss_extensions`) | an RTX GPU and a current NVIDIA driver. **Not run on NVIDIA hardware yet** (built and loaded only; on an AMD GPU it logs why it is off and the game goes on without) |

Inputs come from the runtime: the view's colour, a depth copy, and the camera's motion computed from the view uniform buffer
(`upscale_prep.comp`); the scene is jittered by moving the views' viewports.

**FSR sharpening is off** (it flattened the picture: contrast -9 %, a little less red). `NXRT_VK_FSR_SHARP=<0..100>` turns it on.
FSR 3.1 and DLSS gave 61.5-63.4 FPS against 62.3 native on the RTX 5070 Laptop (the co-op route is CPU-bound there).

Steam Deck (RDNA2, 540p co-op, 1080p output): FSR 4.1.2 "Lite" (`FSR4L-i8`) costs 7.6 ms of GPU a frame and lowering the render
resolution to 360p saves about the same: **no frame rate gain** (24.3 native, 20.8 at 540p with FSR, 22.7 at 360p).
The FSR 3.1 library for Linux made the Deck's GPU hang as soon as the upscaler ran.

## Frame generation: `NXRT_VK_FG=fsr|dlss|native`

It needs `NXRT_VK_UPSCALE=fsr` or `dlss` too: the upscaler's step produces the depth and motion that frame generation reads.

* **`fsr`**: AMD FSR frame generation (`amd_fidelityfx_framegeneration_vk.dll` next to the loader, `NXRT_VK_FSR_DIR`). The present
  path goes through AMD's frame generation swapchain (the device is made with four queues of the graphics family). The HUD is
  taken out of the interpolation with a copy of the game's picture before its HUD pass (`NXRT_VK_FG_HUDLESS=0` turns that off).
  Measured on the RTX 5070 Laptop (1920x1080): 58 game pictures a second, 116 shown (also 56 / 113 with DLSS).
  The cost is 6 to 10 % of the game's own frame rate.
* **`dlss`**: NVIDIA DLSS frame generation through Streamline (Reflex on, PCL markers, the same inputs). Streamline reports the
  interpolation as enabled; the displayed rate was not measured. No cost in the game's frame rate was seen.
* `NXRT_VK_FG_ONLY_GENERATED=1` shows only the interpolated pictures (a way to look at them).

* **`native`** (any GPU, Windows and Linux, `vk_fgn.c`): Liftoff's own interpolation, no vendor library. The present thread keeps a
  copy of each finished picture and, before showing the real one, draws the picture half way between the previous copy and this one
  into a second swapchain image (`shaders/interp.frag`) and presents it first. The replay's camera motion places each point at the
  middle of its way; where the two pictures disagree (something that moves by itself: the game has no velocity buffer) the current
  picture is shown as it is, so such parts keep the game's own rate instead of being doubled. The HUD is taken from the current
  picture when the hudless copy exists. With a swapchain that does not wait for the display (mailbox, immediate) the real picture
  waits half a game frame after the interpolated one. It needs `NXRT_VK_UPSCALE=fsr` or `dlss` too. On Linux `NXRT_VK_FG=fsr` and
  `dlss` end up here when AMD's or NVIDIA's own path is not there (AMD publishes its frame generation only as a Windows DLL).
* **`amd` on Linux (experimental)**: AMD's own frame interpolation and optical flow (FidelityFX SDK 1.1.4, MIT) built for Linux by `tools/fsr3-linux/gen_permutations_fg.py` and
  `build_fg_linux.py` into `libliftoff_fg.so`, next to the executable (or in `NXRT_VK_FSR_DIR`). The launcher picks it for `FSR temporal` + Frame generation when the file is in
  the game folder; otherwise `fsr` uses `native`. It uses the game's motion plus the optical flow, so it also moves what moves by itself. **State (2026-12-16)**: it builds and loads;
  on a Steam Deck (RADV) the game crashed inside the driver while the optical flow's compute pipelines were created (`vkCreateComputePipelines`, same address with and without the wave64 / 16-bit
  permutations). **2026-12-18:** it did not work either on an RTX 5080 under Linux (reported, no log yet). Without the file in the game folder `fsr` uses `native` (Liftoff's own interpolation), which is the working choice on Linux for now.
* **`dlss` on Linux**: NVIDIA DLSS-G through NGX (`libnvidia-ngx-dlssg.so.<version>` next to the executable, with the DLSS module above):
  NGX makes the interpolated picture and the same second swapchain image shows it; when NGX does not offer DLSS-G (an RTX 40 series
  or newer is needed) or fails, `native` is used. Not run on NVIDIA hardware yet.

Known limits: the vendor paths were tested only on an NVIDIA GPU (AMD and Intel untested); camera matrices are identities for DLSS-G; fast camera moves
show smeared limbs and a black band at the top of a view in the interpolated picture; the generation stops by itself when there
are no split-screen views (loading, cinematics: no depth or motion). `native` moves only what the camera moves.

A window resize rebuilds AMD's swapchain and contexts from scratch (a size change on the live context crashed AMD's DLL).
While frame generation runs the runtime waits only for its own queue, not `vkDeviceWaitIdle`: AMD's swapchain submits on queues
of its own, and waiting for all of them raced with it (an intermittent device loss when the views changed size).
