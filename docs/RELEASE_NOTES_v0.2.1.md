# Liftoff v0.2.1

v0.2.1 is a maintenance update for v0.2.0: it fixes a freeze of the picture, the game code builds faster, the title screen stops proposing a recompilation by itself, and a few first reports are fixed. Orbitals game update 1.0.5 only, as in v0.2.0.

## Before you update

- **From v0.2.0: a short game code update.** The freeze fix is in the game code. On Windows, 81 of the 1,030 files are compiled again and the others are reused: 3 min 25 s on an i7-14650HX, with the kit's tools already downloaded. The whole game code is compiled again if you deleted `Orbitals_build`, used GCC, or chose game code for your processor in Tools. The same reuse on Linux was not tested.
- **From v0.1.7.x: one recompilation**, as for v0.2.0. Your saves, profiles, settings and shader caches are kept.
- **Prepare shaders** is not needed again if the shader cache of v0.2.0 is intact.

## Faster installation

The game code of 1.0.5 (without shaders), on an i7-14650HX laptop with 32 GB, Clang, empty object cache, one run each:

| | v0.2.0 | v0.2.1 |
|---|---:|---:|
| 8 compilers | 28 min 23 s | not measured (21 min 22 s with an earlier build) |
| 16 compilers | not measured | **9 min 32 s** (14 min 03 s with an earlier build) |

- On Windows, setup downloads a faster Clang (23.1.8, from [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), about 90 MB of its archive, checked against a pinned SHA-256). It compiles the game's files; Zig still links them, and compiles them as before if the download fails.
- The translation to C runs in several processes, and the files are compiled while the others are still being written.
- LLVM's SLP vectorizer and the debugging records (CodeView) are off for the game code.
- The number of compilers follows the free RAM during the whole build. Close other programs during the installation if the screen says memory is low.
- Shader preparation reads the archives through an index and keeps its translators alive; their number follows the free RAM.
- On Linux and the Steam Deck the faster Clang is not used. **Gains there, and on PCs with fewer cores or less RAM, were not measured.**

The game runs as fast as before: 63.8 FPS with the new game code against 63.7 FPS with the previous one in the same two-player scene (three runs each, RTX 5070 Laptop, 540p, unlimited).

Earlier measurements: [BENCH_INSTALLATION_021.md](BENCH_INSTALLATION_021.md), [GENERATION_PARALLELE_021.md](GENERATION_PARALLELE_021.md), [MIGRATION_0175_021.md](MIGRATION_0175_021.md) (in French).

## Fixed

- **The picture froze while the sound went on** ([#83](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/83)). The game waits for a lock by reading a word of memory again and again. The compilers read it once and then spun for ever on that value, so a lock released a moment later was never seen. It depended on timing, on every platform and with every compiler. The report's log and a freeze reproduced here have a thread stuck in the same function. Every loop of the game that only waits on memory now reads it again on each turn.
- [#79](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/79): the title screen no longer offers **Optimize now** by itself. It proposed a full recompilation again and again. Optimizing is still available in Tools. The discovery data is also kept when a compatible module is published or restored.
- [#80](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/80): black screen at start. The runtime read the cache paths in the Windows code page instead of UTF-16, so some shaders went missing when a path had accents or non-Latin characters. **Not yet confirmed on the reporter's RX 6750 XT.**
- [#78](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/78): **Quit to desktop**, with a confirmation, in the F10 panel on Windows and Linux.
- [#81](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/81): Python setup failing with "access denied" when an antivirus still holds the unpacked folder. The move is retried.
- Ten shaders that failed on NVIDIA Ampere GPUs are retried once with two isolated fixes.
- FSR temporal and DLSS restart their history per view after an interruption and when the split-screen boundary moves.
- FSR temporal and DLSS could read the depth buffer of a split screen that had just ended, after its memory was freed. This is a possible cause of the GPU crash of [#82](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/82); **that crash is not confirmed fixed.** A crash report now also names the upscaling passes.
- **Very slow recompilation when little RAM is free at the start** ([#84](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/84)): the number of compilers was fixed once, from the RAM free when the installation began. It now follows the free RAM during the whole build, and the installation screen says when low memory is the limit. This is the likely cause of that report, not a confirmed one.

## Not changed

Heavy Steam Deck co-op scenes, audio on the Steam Deck ([#36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36)), the Intel and AMD reports waiting for confirmation, and the experimental status of upscaling, frame generation and LAN co-op are as in v0.2.0. See [KNOWN_ISSUES.md](../KNOWN_ISSUES.md).
