# Liftoff v0.2.3

A faster Steam Deck, and a fix for playing from the NUP on Windows. Orbitals game update 1.0.5 only, as before.

## Before you update

- **From v0.2.2: a short update.** The game code is not compiled again, on Windows or on Linux.
- **From v0.2.1:** Windows uses its compiled files again (a few minutes). Linux and the Steam Deck compile the game once.
- **From v0.2.0 or v0.1.7.x:** some or all of the game code is compiled again.
- Saves, settings and shaders are kept.

## Steam Deck

**24 to 63 % more FPS than v0.2.1**, depending on the place and the setting, measured by @orbitaldecomper-code on a Steam Deck LCD over 90 runs. This counts the gains of v0.2.2 as well.

| Steam Deck LCD, 1280×800 handheld | v0.2.1 | v0.2.3 | Improvement |
|---|---|---|---|
| Co-op scene, 30 FPS cap | 19.9 FPS | 30.0 FPS | **+51 %** |
| Co-op scene, unlocked | 25.2 FPS | 33.7 FPS | **+33 %** |
| Episode 6, unlocked | 20.7 FPS | 33.6 FPS | **+63 %** |
| Episode 9, unlocked | 29.2 FPS | 38.6 FPS | **+33 %** |
| Episode 3, unlocked | 31.5 FPS | 41.7 FPS | **+33 %** |

In TV mode, the gain is 25 to 52 % at 1280×800 and 24 to 32 % at 1080p. [All the results](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/108)

Game update 1.0.5, 15 W with automatic clocks, Desktop Mode, 3D at 1068×668, three runs of each version in turn. The v0.2.3 side is @orbitaldecomper-code's own build of the same Linux code. With the 30 FPS cap, each version ran its default setting: "30 (reference)" in v0.2.1, "30 (async replay)" in v0.2.3.

What is new since v0.2.2:

- The GPU uses the game's memory directly instead of copying it ([#136](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/136)).
- Some sessions ran up to 13 % slower than others in the same place. That is fixed, on Linux as well ([#134](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/134)).
- The graphics code is built with a recording of real play, on Linux as well ([#100](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/100)).

The longest pause while a level loads gets about 0.2 s longer. The speed was measured in Desktop Mode, not in Gaming Mode. Heavy scenes can still go below 30 FPS.

## Windows

- Playing from the NUP works when its folder or its name has letters such as é or 游 ([#139](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/139)).
- On an RTX 5070 Laptop at 1080p, unlocked, v0.2.3 is as fast as v0.2.1: about 62 FPS in the co-op scene (three runs of each, measured with v0.2.3-beta.2, the same code).

LAN co-op is still experimental and has not changed since v0.2.2.

Everything else is in the [changelog](../CHANGELOG.md). Problems we know of: [KNOWN_ISSUES.md](../KNOWN_ISSUES.md).

## Thanks

@orbitaldecomper-code for the Steam Deck and Linux work and all the Steam Deck measurements, and @asomimlrxd for the NUP fix.
