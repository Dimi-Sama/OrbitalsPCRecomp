# Liftoff v0.2.0

v0.2.0 adds LAN co-op, a faster graphics translation, automatic controller prompts and experimental FSR / DLSS upscaling with frame generation. It supports game update 1.0.5 only.

## Before you update

- **One recompilation.** The generated game code changed (controller layouts, accuracy and speed work), so Liftoff recompiles your copy of the game once. It says whether the installed code needs **Quick update** or **Recompilation required**. Saves, profiles and shader translations are kept.
- **Game update 1.0.5 only**, as in v0.1.7.
- Nothing of the game is included or downloaded. AMD's and NVIDIA's upscaler files are not shipped either: setup downloads them from the vendors' own repositories and checks each against a pinned SHA-256.

## What is new

| Area | What changed |
|---|---|
| Speed | The graphics translation is faster (about 55 to 63 FPS on the same two-player scene on an RTX 5070 Laptop at 540p). Setup uses Clang (Zig) by default and ships the list of game functions the interpreter reaches, so **Optimize now** is offered on the title screen instead of a manual step. |
| Controllers | **Automatic** layout is the default: PlayStation, Xbox or Nintendo prompts follow player 1's controller. New keyboard and mouse layout. Hold L + R + Plus + Minus for 3 seconds to quit with a controller. |
| Upscaling | FSR temporal (AMD FSR 3.1 / 4.1.2) and DLSS, with Quality / Balanced / Performance, switchable in the F10 menu. Experimental. |
| Frame generation | AMD or NVIDIA frame generation on Windows, and Liftoff's own interpolation on any GPU and on Linux. The FPS counter counts the generated pictures. Experimental. |
| Linux | FSR 4 is built on your PC from AMD's own DLL with the Zig compiler. The F10 menu has the same rows as on Windows. |
| LAN co-op | Experimental lobby, synchronised loading and cutscenes ([docs/NATIVE_LAN.md](NATIVE_LAN.md)). |

## Fixed

[#8](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8) a skipped movie keeps the wide picture too long; [#65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65) pipeline cache saves on Intel's Windows driver; DualSense pads kept Switch prompts; the FPS counter ignored generated pictures; a depth buffer larger than the view stopped FSR and DLSS from running at all.

## Known issues

See [KNOWN_ISSUES.md](../KNOWN_ISSUES.md#open-in-v020). Upscaling and frame generation are experimental, DLSS on Linux has not been run on an NVIDIA card by us, and heavy co-op scenes can still run below 60 FPS on fast CPUs.

## Credits

- **`MoHazemZ`** built the experimental LAN co-op: the Windows two-PC mode with Smooth frame pacing, the lobby discovery and the synchronised loading and story cutscenes.
  [Issue #67](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/67) · [PR #70](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/70) · [PR #71](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/71)
- **`pherrymason`** proposed the compilation speed-ups that became the largest-files-first recompilation and the parallel NUP extraction.
  [Issue #62](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/62) · [Issue #63](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/63)
- **`lynxsenpai`** reported the Intel crash that led to the pipeline cache fix. [Issue #65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65)
- **`auz466`** wrote [fsr4up-vk](https://github.com/auz466/fsr4up-vk) (MIT), the native Linux Vulkan port of FSR 4 that Liftoff builds on your PC from AMD's own DLL. **AMD** (FidelityFX SDK, MIT) and **NVIDIA** (Streamline, DLSS, NGX) make the upscalers and frame generation that Liftoff downloads from their repositories.
- The testers who ran the release candidates and sent bug reports and frame-rate data on AMD, NVIDIA and Steam Deck made the performance and upscaler fixes of 0.2.0 possible.

The earlier community credits are in the [README](../README.md#community-credits).
