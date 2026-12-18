# Liftoff v0.2.0

v0.2.0 is the big update after v0.1.7. It brings experimental LAN co-op, a much faster graphics translation (especially on the Steam Deck), game code that compiles 40 % faster with Clang (the complete installation takes about as long as before), controller prompts that follow the pad you hold, and experimental FSR / DLSS upscaling with frame generation. It supports game update **1.0.5** only.

## Before you update

- **One recompilation.** The generated game code changed, so Liftoff recompiles your copy of the game once: the title screen says **Recompilation required**. Saves, profiles, settings and shader translations are kept.
- **How long it takes.** On an i7-14650HX laptop, Liftoff's install takes about **25 minutes**, about the same as v0.1.7.5: compiling with Clang is 40 % faster, but the new code generation that makes the game run faster takes longer to write. Liftoff picks the number of compiler jobs from your processors and free RAM: about 16 GB of free RAM gives 16 jobs, a 16 GB PC with a browser open gets fewer. New compilers wait when less than 1.5 GB of RAM is free, so the PC doesn't start swapping.
- **Prepare shaders** (Tools → Performance) once after updating, as before: about 14 minutes on that laptop.
- **Game update 1.0.5 only.** Nothing of the game is included or downloaded. AMD's and NVIDIA's upscaler files aren't shipped either: setup downloads them from the vendors' own repositories and checks each one against a pinned SHA-256.

## Performance

The same two-player co-op scenes on v0.1.7.5 and v0.2.0, each installed from scratch through its own launcher and run in turn. Game update 1.0.5. Higher is better.

| Configuration / Scene | v0.1.7.5 | v0.2.0 | Improvement |
|---|---|---|---|
| RTX 5070 Laptop — Co-op Unlimited | 54.3 FPS | 63.7 FPS | **+17 %** |
| Steam Deck — Co-op Unlimited | 22.0 FPS | 28.5 FPS | **+30 %** |
| Steam Deck — Co-op 30 FPS cap | 22.4 FPS | 27.5 FPS | **+23 %** |
| Steam Deck — Deep Matter Caves (30 FPS cap) | 25.2 FPS | 29.2 FPS | **+16 %** |

![Average frame rate, v0.1.7.5 and v0.2.0](images/benchmark-fps.svg)

![1 % low frame rate, v0.1.7.5 and v0.2.0](images/benchmark-lows.svg)

- **1 % lows: +71 % on the laptop** (29.5 to 50.6 FPS), and **+84 % in the Deep Matter Caves on the Steam Deck** (9.5 to 17.4 FPS). On the laptop the 99th percentile frame time falls from 32.8 to 18.9 ms.
- **The Steam Deck gains were measured at 15 W with automatic clocks.**
- **Clang compiles the game code 40 % faster** (761 s against 1,276 s). **The complete installation takes about the same time as v0.1.7.5**: 24 min 51 s against 24 min 48 s on the laptop.
- **Test conditions.** Laptop: i7-14650HX, RTX 5070 Laptop, Windows 11, **540p** internal 3D resolution, frame rate unlocked, three runs of each version. Steam Deck OLED: handheld, 540p, 15 W, automatic clocks, interleaved runs. Warm shader caches. FSR, DLSS, frame generation and LAN off.
- **The Steam Deck does not hold 30 FPS everywhere.** Menus, cutscenes and lighter areas do, and the Deep Matter Caves come close, but heavy co-op scenes such as the hub route and the Secret Gardens still run at 25 to 28 FPS.

Full tables, percentiles, memory, cold caches and installation times: [the performance report](PERFORMANCE_v0.2.0.md). RTX 5080 and RX 9070 XT measurements will be added when they exist.

Where it comes from:
- The graphics translation (the thread that turns the game's NVN commands into Vulkan) does less work per frame.
- Texture copies are read from cached memory and only the changed part of a texture is sent again. This removes the 0.4 to 0.6 s freezes on the Steam Deck when a co-op area loads.
- AMD GPUs keep colour compression on the game's render targets, and render passes skip barriers that have nothing to wait for. Both can be turned off in **Settings → General → Diagnostics**.
- The recompiled code keeps the guest's registers and flags in local variables.

## What's new

| Area | What changed |
|---|---|
| Speed | See above. Clang (Zig) is the default compiler for the game code, and the C translation step is faster. **Optimize now** on the title screen replaces the manual optimization step. |
| Controllers | **Automatic** button layout is the default: PlayStation, Xbox or Nintendo prompts follow player 1's controller, and PlayStation / Xbox pads confirm with the bottom button. There's a new keyboard and mouse layout, the keyboard joins as player 2 when only one pad is connected, and you can hold L + R + Plus + Minus for 3 seconds to quit with a controller. A layout you picked yourself in v0.1.7.x is kept. |
| Upscaling (experimental) | FSR temporal (AMD FSR 3.1 / 4.1.2) and DLSS, with Quality / Balanced / Performance, switchable in the F10 menu. |
| Frame generation (experimental) | AMD or NVIDIA frame generation on Windows, and Liftoff's own interpolation on any GPU and on Linux. The FPS counter counts the generated pictures. |
| Linux | FSR 4 is built on your PC from AMD's own DLL. The F10 menu has the same rows as on Windows. |
| **LAN co-op (experimental)** | Two PCs on the same network, Windows or Linux/SteamOS ([NATIVE_LAN.md](NATIVE_LAN.md)). Liftoff's **LAN CO-OP** page links them (host or join, the other PC's IPv4 address, a shared key). The command-line LAN launcher adds lobby discovery, synchronised loading and story cutscenes and the Smooth frame profile. RecompLauncher and Quiver don't offer LAN. It's experimental: expect rough edges and please report them. |

## Fixed

- [#65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65): crash in Intel's Windows Vulkan driver (`igvk64.dll`) when the pipeline cache was saved while pipelines were still being created.
- [#8](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8): a skipped movie kept the wide picture too long on ultrawide screens.
- Steam Deck: freezes of up to half a second when the second player joins or a co-op area loads.
- **Check installed code** offered a full recompilation for a game module built with Clang (the default compiler since this version) even when the module was current. It now recognizes it and offers a quick update when the module is compatible.
- DualSense pads kept Switch prompts.
- FSR and DLSS didn't run when the game's depth buffer was larger than the view.
- Quiver can start a session with `--data` and `--set` even when it omits `--play`.
- The FPS counter ignored generated pictures.

## Known issues

- **Steam Deck:** heavy co-op scenes still run below 30 FPS: 25 to 28 FPS in the hub route and the Secret Gardens at 15 W. Menus, cutscenes and lighter areas hold 30, and the Deep Matter Caves come close.
- **Audio** can fall behind or crackle on the Steam Deck when the frame rate drops ([#36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36), [#75](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/75)).
- **Upscaling and frame generation are experimental.** The reported split-screen freeze with DLSS and frame generation still needs a retest on NVIDIA under Linux. AMD's frame interpolation on Linux crashes RADV on the Steam Deck and also failed on an RTX 5080. To use Liftoff's own interpolation, remove `libliftoff_fg.so` from the game folder.
- **LAN co-op is experimental.** Liftoff's **LAN CO-OP** page only links the two PCs; the synchronised loading and cutscenes, the lobby discovery and the Smooth profile need the command-line LAN launcher. RecompLauncher and Quiver start the game without LAN.
- **Ten of the game's shaders** can't be translated yet ("10 failed" in Prepare shaders), on every PC. The game runs without them.
- Heavy co-op scenes can stay below 60 FPS on fast CPUs: the translation thread is the limit.

Full list: [KNOWN_ISSUES.md](../KNOWN_ISSUES.md#open-in-v020).

## How to update

1. In Liftoff, use **Check for updates**, or download `OrbitalsPCRecomp-0.2.0-windows-x64.zip` / `-linux-x64.tar.gz` / the AppImage.
2. Open the game in Liftoff: the title screen offers **Recompilation required**. Let it finish (about 25 minutes on a recent laptop, longer on a Steam Deck).
3. Run **Prepare shaders** once (Tools > Performance).
4. Optional: choose an upscaler or frame generation in the Graphics page. They're off by default.

Your saves, profiles and settings carry over from v0.1.7.x.

## Credits

- **MoHazemZ**: the experimental LAN co-op (Windows two-PC mode, Smooth frame pacing, lobby discovery, synchronised loading and cutscenes): [#67](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/67), PRs #70, #71 and #72.
- **pherrymason**: the compile-time ideas behind Clang by default, the LLVM caps, the largest-files-first order and the larger shader batches ([#62](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/62), [#63](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/63), [#69](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/69)).
- **lynxsenpai**: the Intel crash reports that led to the pipeline cache fix ([#65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65)).
- **auz466**: [fsr4up-vk](https://github.com/auz466/fsr4up-vk) (MIT), the native Linux Vulkan port of FSR 4. **AMD** (FidelityFX SDK, MIT) and **NVIDIA** (Streamline, DLSS, NGX) make the upscalers and frame generation that Liftoff downloads from their repositories.
- Everyone who tested the release candidates and sent reports and frame-rate data.

---

## Changelog since v0.1.7.5

**Performance (graphics translation)**
- The second recording thread hands its work over in blocks, and descriptor sets are reused by their contents (v0.1.7.6-rc1).
- Texture mirrors are read back from cached host memory, and partial texture re-uploads send only the changed rows.
- On Linux, a map of committed pages replaces `VirtualQuery` in pool synchronisation, and the pool table uses a reader/writer lock.
- Shorter pipeline keys, per-thread pipeline caches, a larger staging queue and a 512 MB ring when the host heap is 12 GB or more.
- Textures are read straight into the staging buffer.
- Colour render targets declare their view formats, which keeps AMD's colour compression (DCC) on.
- A render pass only gets a barrier when work was recorded since the last one.
- With an unlocked frame rate, the console display's vsync events follow it instead of staying at 60 Hz.

**Recompiled game code**
- Guest registers and condition flags live in C local variables within a function.
- Scalar SIMD floating point and FRINT / 32-bit FCVT run inline; reciprocal estimates come from tables; the SDK's memcpy and memset run as host calls.
- The translation to C caches its per-instruction analysis (byte-identical output).

**Compilation and setup**
- Clang (Zig) is the default, with caps on LLVM's time in very large functions; GCC leaves out five costly passes.
- The largest files are compiled first, and a NUP's files are extracted side by side.
- The number of compiler jobs leaves room for the recompiler, and compilers wait while RAM is short.
- Shaders are prepared in batches of 192 by a persistent translator.
- The kit ships the functions the interpreter reaches on a co-op route, and **Optimize now** is offered on the title screen.

**Controllers:** Automatic layout, the new keyboard and mouse layout, keyboard as player 2, and the quit chord.

**Upscaling and frame generation (experimental):** FSR 3.1 / 4.1.2, DLSS, AMD / NVIDIA / Liftoff frame generation, upscaler quality setting, F10 row, vendor file download with SHA-256 pinning, and FSR 4 built on Linux.

**LAN co-op (experimental):** Windows and Linux. Liftoff's LAN CO-OP page; the command-line launcher with lobby discovery, loading and cutscene sync, Smooth pacing and 16:10 output; and the end-of-session fix for a second session.

**Fixes:** #65 Intel pipeline cache, #8 ultrawide movie end, `scene_resolution` from 270 to 1080, the Linux crash report names the library and offset.
