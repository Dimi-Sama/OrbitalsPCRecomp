# Liftoff v0.2.2

A big update: LAN co-op with a lobby, better sound, shorter freezes, a faster Steam Deck and a smaller installation. Orbitals game update 1.0.5 only, as before.

## Before you update

- **Linux and Steam Deck: the game is compiled again once.** The compiled files take about 2.5 GB less afterwards.
- **Windows, from v0.2.1: a short update.** The compiled files are used again (about 4 minutes on an i7-14650HX).
- **From v0.1.7.x or v0.2.0:** some or all of the game code is compiled again.
- Saves, settings and shaders are kept. The update from v0.2.1 still makes one new folder; the ones after it stay in the same folder.

## The main changes

- **LAN co-op has a lobby (still experimental).** One player creates a game, the other one sees it and joins: no address to type. Loading screens and cutscenes wait for both players, each machine can run at its own frame rate, and it also works from RecompLauncher and Quiver.
- **Sound.** Far fewer cuts, crackles and slow-downs on a busy processor ([#36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36)).
- **Shorter freezes in new areas** ([#55](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/55)). In the same co-op scene started with empty caches, a Steam Deck LCD lost 7.9 seconds instead of 17.5. Small freezes remain the first time you see an area.
- **Play from your NUP.** The game can read its large files from an uncompressed NUP, which saves about 10 GB. Liftoff tests the speed of the drive first. Keep the NUP where it is then; the files can be extracted again at any time.
- **Updates stay in the same folder** and leave your game, saves and settings alone ([#77](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/77)). You can choose between Stable and Beta versions.

## Steam Deck and Linux

- More FPS in uncapped co-op scenes: 7 % from the visibility checks of [#113](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/113), 4 % from [#123](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/123) and [#125](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/125) together, and 2 to 3 % from [#109](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/109). They were measured separately, so do not add them up. Heavy co-op scenes can still go below 30 FPS.
- New 1280×800 handheld resolution. "30 (async replay)" is the default on the Steam Deck.
- F10 no longer crashes Gaming Mode, and its settings are kept when Steam closes the game.

## Also fixed

- A rare crash while a level loads, rare 0.35 s pauses, and the controller delay that stayed after a hitch.
- PCs where Windows gives a program nothing below 2 GB, such as some with Windows 11 26H2 ([#85](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/85)). Not tested on 26H2 itself.
- NUPs whose update is stored under the base game's title ID ([#86](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/86)).
- Each player sees the buttons of their own controller.

Everything else is in the [changelog](../CHANGELOG.md). Problems we know of: [KNOWN_ISSUES.md](../KNOWN_ISSUES.md).

## Thanks

@orbitaldecomper-code for most of the Steam Deck and Linux work, @k1yr5 for the smaller Linux build, and crutch12, alexanderberman and everyone who sent a report.
