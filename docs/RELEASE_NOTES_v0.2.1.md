# Liftoff v0.2.1

v0.2.1 is a maintenance update for v0.2.0: the game code builds faster, the title screen stops proposing a recompilation by itself, and a few first reports are fixed. Orbitals game update 1.0.5 only, as in v0.2.0.

## Before you update

- **From v0.2.0: no recompilation is expected.** A game module built by v0.2.0 is recognised and reused. If Liftoff still asks for a recompilation, let it finish and tell us (send the diagnostic ZIP).
- **From v0.1.7.x: one recompilation**, as for v0.2.0. Your saves, profiles, settings and shader caches are kept.
- **Prepare shaders** is not needed again if the shader cache of v0.2.0 is intact.

## Faster installation

The game code (without shaders), v0.2.0 against v0.2.1, built back to back on an i7-14650HX laptop with 32 GB, Clang, `-O2`, 8 compiler jobs, empty object cache, one run each:

| | v0.2.0 | v0.2.1 |
|---|---:|---:|
| Translation of the game to C | 427 s | **99 s** |
| Clang compilation (1,030 objects) | 1,147 s | **1,087 s** |
| **Total** | **28 min 23 s** | **21 min 22 s** |

With 16 compiler jobs, which Liftoff uses when the free RAM allows it, v0.2.1 took 14 min 03 s on the same laptop (74 s of translation, 670 s of compilation). v0.2.0 was not measured with 16 jobs.

- The translation to C runs in several processes (bounded by the free RAM and the processors the installation may use).
- The generated objects no longer carry debugging records (CodeView) on Windows.
- Shader preparation reads the archives through an index and keeps its translators alive; their number follows the free RAM.
- A smaller PC gets fewer parallel processes. **Gains on PCs with fewer cores or less RAM were not measured**; expect a smaller improvement.

An early object cache that compiles while the C is still being written exists as an opt-in experiment (`SWR_PIPELINE_COMPILE=1`). It is off by default.

Details: [BENCH_INSTALLATION_021.md](BENCH_INSTALLATION_021.md), [GENERATION_PARALLELE_021.md](GENERATION_PARALLELE_021.md), [MIGRATION_0175_021.md](MIGRATION_0175_021.md) (in French).

## Fixed

- [#79](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/79): the title screen no longer offers **Optimize now** by itself. It proposed a full recompilation again and again. Optimizing is still available in Tools. The discovery data is also kept when a compatible module is published or restored.
- [#80](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/80): black screen at start. The runtime read the cache paths in the Windows code page instead of UTF-16, so some shaders went missing when a path had accents or non-Latin characters. **Not yet confirmed on the reporter's RX 6750 XT.**
- [#78](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/78): **Quit to desktop**, with a confirmation, in the F10 panel on Windows and Linux.
- [#81](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/81): Python setup failing with "access denied" when an antivirus still holds the unpacked folder. The move is retried.
- Ten shaders that failed on NVIDIA Ampere GPUs are retried once with two isolated fixes.
- FSR temporal and DLSS restart their history per view after an interruption and when the split-screen boundary moves.
- FSR temporal and DLSS could read the depth buffer of a split screen that had just ended, after its memory was freed. This is a possible cause of the GPU crash of [#82](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/82); **neither that crash nor the hangs of [#83](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/83) are confirmed fixed.** A crash report now also names the upscaling passes.
- The installation screen says when low free memory, and not the processor, limits the number of compilers running at once ([#84](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/84)). The slow build of that report is not explained yet.

## Not changed

Heavy Steam Deck co-op scenes, audio on the Steam Deck ([#36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36)), the Intel and AMD reports waiting for confirmation, and the experimental status of upscaling, frame generation and LAN co-op are as in v0.2.0. See [KNOWN_ISSUES.md](../KNOWN_ISSUES.md).
