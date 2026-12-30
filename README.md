# Liftoff — Orbitals PC Recomp

**Liftoff is a native PC port of *Orbitals* for Windows and Linux / Steam Deck, made by static recompilation.**
Co-op space adventure, split screen, controllers, the game's own rendering — running natively on Vulkan, built on your PC from your own copy.

**Experimental LAN co-op (Windows and Linux / SteamOS)** · [Build, connect two PCs and test the Smooth profile](docs/NATIVE_LAN.md). Each PC runs its own copy. Liftoff's **LAN CO-OP** page has a lobby: a game created on one machine shows up on the other, and loading screens and cutscenes wait for both players. The Smooth profile is in the command-line LAN launcher. RecompLauncher and Quiver do not offer LAN. Ordinary offline and local play keep LAN disabled.

**[Download v0.2.3](https://github.com/Dimi-Sama/OrbitalsPCRecomp/releases/tag/v0.2.3)** · [Getting started](#getting-started) · [Release notes](docs/RELEASE_NOTES_v0.2.3.md) · [RecompLauncher and Quiver](#recomplauncher-and-quiver) · [Public releases](https://github.com/Dimi-Sama/OrbitalsPCRecomp/releases)

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/orbitalspcrecomp)
[![Verified developer on RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/dimi-sama)
[![Listed on PlayPorted](https://playported.com/badge.svg)](https://playported.com/ports/3695-orbitals/)

[![Windows setup](https://img.shields.io/badge/Windows-Setup-0078D4?style=for-the-badge)](#windows)
[![Linux setup](https://img.shields.io/badge/Linux-Setup-1A9FFF?style=for-the-badge&logo=linux&logoColor=white)](#linux)

Built on [SwitchRecomp by MZ Labs](docs/SWITCH2RECOMP.md).

**v0.2.3.** A faster Steam Deck: 24 to 63 % more FPS than v0.2.1 on a Steam Deck LCD, depending on the place and the setting. On Windows, playing from a NUP works when its path has letters such as é or 游. Coming from v0.2.2, nothing is compiled again. [Benchmarks](#performance-benchmarks) · [Release notes](docs/RELEASE_NOTES_v0.2.3.md)

**v0.2.2.** LAN co-op with a lobby, sound without cuts, shorter freezes in new areas, a faster Steam Deck, updates that stay in the same folder, and a game that can be read from your NUP to save about 10 GB. **On Linux and the Steam Deck, this update compiles the game again once.** [Release notes](docs/RELEASE_NOTES_v0.2.2.md) · [Changelog](CHANGELOG.md)

**v0.2.1.** Fixes a freeze where the picture stopped while the sound went on (#83). Faster installation on Windows (the game code builds in about 9 min 30 s on an i7-14650HX with 16 compilers), no more automatic "Optimize now" card, a Quit to desktop action in F10, and fixes for the first v0.2.0 reports. On Windows, an installation of v0.2.0 compiles only the files that changed (a few minutes). [Release notes](docs/RELEASE_NOTES_v0.2.1.md) · [Changelog](CHANGELOG.md#v021--2026-12-23)

**v0.2.0.** Faster co-op on PC and Steam Deck, experimental LAN co-op, automatic controller prompts, and experimental FSR / DLSS upscaling with frame generation. [What's new](#whats-new-in-020) · [Benchmarks](#performance-benchmarks) · [Changelog](CHANGELOG.md#v020--2026-12-18)

**v0.1.7.5.** Fixed the shutdown after minimizing the game for a few minutes (#64) and removed the Esc shortcut for quitting. [Changelog](CHANGELOG.md#v0175)

> [!IMPORTANT]
> **Liftoff v0.2.0 requires Orbitals with game update 1.0.5.** For the base game 1.0.0, use [Liftoff v0.1.6](https://github.com/Dimi-Sama/OrbitalsPCRecomp/releases/tag/v0.1.6).
>
> **Updating from v0.1.7.x to v0.2.0 requires one recompilation.** Open your existing installation in Liftoff and choose **Recompilation required** when prompted. Liftoff keeps your saves, profiles, settings and compatible shader caches. [How to update](docs/RELEASE_NOTES_v0.2.0.md#how-to-update)

![Two players in split screen outside the ship, the rainbow curtain behind the bay](docs/images/game-space-coop.jpg)

> This project is independent. It is not affiliated with, endorsed or sponsored by Nintendo or by the developers or publishers of
> *Orbitals*. It contains **no game files, no game code, no keys and no firmware**, and downloads none. You need your own legally
> obtained copy of the game; everything specific to it is generated on your PC from your copy. "Nintendo Switch 2" and "Orbitals" are
> trademarks of their respective owners, used here only to say what this software is compatible with. The screenshots below show the
> game running with this project; the game's art belongs to its owners.

## What's new in 0.2.0

- **Faster.** The same two-player co-op scene runs at 54.3 FPS on 0.1.7.5 and 63.7 FPS on 0.2.0 on an RTX 5070 Laptop (+17 %, 540p, unlimited), with 71 % higher 1 % lows. On the Steam Deck at 15 W it gains 16 to 30 %, and the 1 % lows in the Deep Matter Caves rise by 84 %. The Steam Deck still dips below 30 FPS in heavy co-op scenes. [Benchmarks](#performance-benchmarks)
- **Recompiling is faster with Clang.** Clang (Zig) is the default compiler for the game code and compiles 40 % faster than GCC did; the complete installation takes about the same time as before (about 25 minutes on a recent laptop). **Optimize now** on the title screen replaces a manual step.
- **Controllers follow your pad.** Each player sees the prompts of their own controller (PlayStation, Xbox, Nintendo) or of the keyboard and mouse. A more natural keyboard and mouse layout. Hold L + R + Plus + Minus for 3 seconds to quit with a controller.
- **FSR temporal and DLSS (experimental).** Rebuild the picture from the game's depth and motion, with Quality / Balanced / Performance. Switch them live in F10. Setup downloads AMD's and NVIDIA's files from their own repositories, offers them when you pick FSR or DLSS without them, and builds FSR 4 for Linux on your PC. [Upscaling guide](docs/UPSCALING_AND_FRAME_GENERATION.md)
- **Frame generation (experimental).** AMD or NVIDIA on Windows, Liftoff's own interpolation on any GPU. The FPS counter counts the pictures it shows.
- **LAN co-op (experimental, Windows and Linux / SteamOS).** Two PCs, one copy of the game each. **Liftoff's LAN CO-OP page** links them: one player creates a game, it shows up on the other machine, both compare a six-digit number, then Play Local on both title screens and the game's own lobby shows Play Online. The player who loads faster waits for the other. **The command-line LAN launcher** (`tools/native_lan`) adds the Smooth frame profile and 16:10 output. RecompLauncher and Quiver open the lobby with their **LAN co-op** setting. [Build, connect two PCs and test the Smooth profile](docs/NATIVE_LAN.md).
  In [MoHazemZ's two-PC Windows test](docs/LAN_WORLD_WAIT.md#two-pc-test-on-windows), the opening cutscene started together and the desktop returned to the launcher after the host left the game.
- **Linux and Steam Deck.** The F10 menu has the same rows as on Windows, FSR 4 is built on your PC from AMD's own library, Liftoff's own frame interpolation runs on any GPU, and the half-second freezes the Steam Deck had when a co-op area loaded are fixed.
- **Two advanced switches.** **Settings → General → Diagnostics** can turn off the new colour compression formats (DCC) and the barrier-saving render passes, for a driver that dislikes them. Both are on by default.

[Release notes](docs/RELEASE_NOTES_v0.2.0.md) · [Known issues](KNOWN_ISSUES.md)

## Performance benchmarks

### v0.2.3 on the Steam Deck

| Steam Deck LCD, 1280×800 handheld | v0.2.1 | v0.2.3 | Improvement |
|---|---|---|---|
| Co-op scene, 30 FPS cap | 19.9 FPS | 30.0 FPS | **+51 %** |
| Co-op scene, unlocked | 25.2 FPS | 33.7 FPS | **+33 %** |
| Episode 6, unlocked | 20.7 FPS | 33.6 FPS | **+63 %** |
| Episode 9, unlocked | 29.2 FPS | 38.6 FPS | **+33 %** |
| Episode 3, unlocked | 31.5 FPS | 41.7 FPS | **+33 %** |

Measured by **`orbitaldecomper-code`** over 90 runs. In TV mode the gain is 25 to 52 % at 1280×800 and 24 to 32 % at 1080p, where the same places run at 21 to 28 FPS. [All the results](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/108)

Game update 1.0.5, 15 W with automatic clocks, Desktop Mode, 3D at 1068×668, three runs of each version in turn. The v0.2.3 side is their own build of the same Linux code. With the 30 FPS cap, each version ran its default setting: "30 (reference)" in v0.2.1, "30 (async replay)" in v0.2.3.

On an RTX 5070 Laptop at 1080p, unlocked, v0.2.3 is as fast as v0.2.1: about 62 FPS in the co-op scene (three runs of each, measured with v0.2.3-beta.2, the same code).

### v0.2.0

The same two-player co-op scenes on v0.1.7.5 and v0.2.0, each installed from scratch through its own launcher and run in turn. Higher is better.

| Configuration / Scene | v0.1.7.5 | v0.2.0 | Improvement |
|---|---|---|---|
| RTX 5070 Laptop — Co-op Unlimited | 54.3 FPS | 63.7 FPS | **+17 %** |
| Steam Deck — Co-op Unlimited | 22.0 FPS | 28.5 FPS | **+30 %** |
| Steam Deck — Co-op 30 FPS cap | 22.4 FPS | 27.5 FPS | **+23 %** |
| Steam Deck — Deep Matter Caves (30 FPS cap) | 25.2 FPS | 29.2 FPS | **+16 %** |

![Average frame rate, v0.1.7.5 and v0.2.0](docs/images/benchmark-fps.svg)

The slowest frames improve even more, which is what you feel as hitches:

![1 % low frame rate, v0.1.7.5 and v0.2.0](docs/images/benchmark-lows.svg)

- **+71 % on the 1 % lows of the laptop** (29.5 to 50.6 FPS). The 99th percentile frame time drops from 32.8 to 18.9 ms, and frames slower than 20 ms from 16.7 % to 0.3 %.
- **The 1 % lows nearly double in The Deep Matter Caves on the Steam Deck** (9.5 to 17.4 FPS, +84 %, three runs of each version), and the Deck's co-op 1 % lows rise by 51 to 54 %.
- **The Steam Deck gains were measured at 15 W with automatic clocks.** No power limit and no frequency was changed.
- **Clang compiles the game code 40 % faster** (761 s against 1,276 s), and **the complete installation takes about the same time**: 24 min 51 s against 24 min 48 s on the same laptop, because the recompiled code that makes the game faster takes longer to generate.

**Test conditions.** Game update 1.0.5. Laptop: i7-14650HX, RTX 5070 Laptop, 32 GB, Windows 11, **540p internal 3D resolution**, frame rate unlocked, three runs of each version. Steam Deck: OLED, SteamOS, handheld, 540p internal 3D resolution, **15 W with automatic clocks**, interleaved runs with the order swapped each round. *Unlimited* is the launcher's "Unlocked frame rate (benchmark)" mode; *30 FPS cap* is the game's own pacing. Shader caches were warm. FSR, DLSS, frame generation and LAN were off. The charts and every figure come from these measurements only.

> [!NOTE]
> **In v0.2.0, the Steam Deck did not hold 30 FPS everywhere.** Menus, cutscenes and lighter areas did, and the Deep Matter Caves came close (29.2 FPS on average over three runs, with about 44 % of the frames slower than 33 ms and a wide spread from run to run). Heavy co-op scenes such as the hub route and the Secret Gardens ran at 25 to 28 FPS.

Measurements on an RTX 5080 and an RX 9070 XT will be added here once they have been made on both versions. Until then they are listed as "not measured" in [the full benchmark report](docs/PERFORMANCE_v0.2.0.md), which also gives the frame-time percentiles, memory use, startup, cold-cache runs and the installation times step by step.

## What's new in 0.1.7

- **The Deep Matter Caves door opens.** The laser now draws the cut trail around the door. The fix was checked on the reported checkpoint.
  [Issue #31](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/31)
- **Faster out of the box.** The Vulkan validation layer, which v0.1.6 shipped enabled, is off by default (it used about three quarters of the
  translation thread's time in a heavy scene). Setup also finds about 66,000 game functions the analysis misses, from your own executable.
  [Issue #45](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/45)
- **Floating-point accuracy.** Fused multiply-add rounds once as on the console, and the helpers follow the console's flush-to-zero and NaN rules.
- **Display settings while playing.** F10 lists window, TV and 3D resolutions on Windows and Linux. **Keep** and **Revert** are shown during display
  previews. The menu works in Steam Deck Desktop Mode. Gameplay supports a 70–150% field of view and a wider view at 21:9 and 32:9.
- **Live upscaling.** Switch between Standard, Sharp and FSR 1 in F10 on Windows and Linux. FSR 1 applies when the window enlarges the game's picture.
- **Choose GCC or Clang before setup.** GCC is the default. Clang also works on Steam Deck with the prebuilt runtime. **Optimize compiled game**
  in Liftoff's Tools can rebuild using code paths recorded on your PC and target x86-64-v3 where supported.
- **Controllers.** A silent device gives up its player slot. With the Xbox layout, A confirms and B goes back. With PlayStation, Cross confirms and Circle goes back.
  [Issue #34](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/34)
- **RecompLauncher and Quiver.** Choose Nintendo, Xbox or PlayStation controls for a session. RecompLauncher can reuse compatible game code during setup.
  [External launcher setup](#recomplauncher-and-quiver)
- **Installation and saves.** Liftoff previews NUP contents, accepts metadata between the contents table and the file data, and shows the real save date.
  [Release notes and credits](docs/RELEASE_NOTES_v0.1.7.md)

## What was new in 0.1.6

- **Quick updates.** Liftoff checks the installed module before updating and shows **Quick update** or **Recompilation required**.
  Compatible updates keep `Orbitals_code.dll` or `Orbitals_code.so` in place. When a new module is needed, GCC can reuse matching
  object files from the build cache. **Restore previous version** brings back the previous runtime and module after an update.
  [Updating an installation](launcher/README.md#updating-an-installation)
- **Liftoff launcher.** Navigate with a controller, change settings that save automatically, stop supported background tasks, and
  add Liftoff to Steam. The refreshed interface scales on high-DPI displays.
- **Install from your `.nup`.** Liftoff and RecompLauncher Easy Setup accept NUP v1 archives that contain the base game with the 1.0.5
  update (from v0.1.7 the only supported version), including archives with DLC. Setup extracts the base game's ExeFS and RomFS. You can also install from an extracted folder.
  [External launcher setup](#recomplauncher-and-quiver)
- **Portable and moved installations.** Create `portable.txt` next to Liftoff or its AppImage to store profiles, saves and the shader
  cache in `portable-data/`. When a move breaks the links to your extracted game, Liftoff can reconnect the original files and keep a
  compatible module. [Launcher guide](launcher/README.md#install-and-play)
- **Windows setup.** The installer verifies the downloaded Python package and extracts it with .NET's ZIP support. Build-tool downloads
  with pinned checksums can retry with Windows curl if Python rejects the TLS certificate.
- **Windows launches from deep folders.** The runtime can open long RomFS paths in the session folders created when launching through
  RecompLauncher and Quiver. Both Windows launchers reached the title screen with the fix, with Quiver launching through Liftoff.
- **TV resolution and ultrawide.** The default output is 1080p. TV mode offers up to 2160p at 16:9, experimental 2560×1080 and 3440×1440
  at 21:9, and experimental 3840×1080 and 5120×1440 at 32:9. Use **Settings → Graphics → Display → TV aspect ratio** to select a group.
  Some menus and videos retain their original framing. Internal 3D resolution has its own setting.
  [Graphics settings](GRAPHICS_SETTINGS.md) · [Issue #8](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8)
- **Controller layouts and gyro.** Xbox and PlayStation layouts show their own prompts. Bottom-button accept requires the generated
  configuration overlay to load from directory-backed RomFS. Nintendo controls remain the default. Windows supports opt-in gyro aiming
  per player with a motion-capable SDL3 controller. [PlayStation screenshot](#playstation-button-prompts) · [Button layouts](docs/BUTTON_LAYOUT.md) · [Gyro guide](docs/gyro.md)
- **Vulkan rendering and diagnostics.** The runtime includes fixes for NVIDIA cockpit flashes and hull outlines, expanded shader
  precision handling, and targeted buffer robustness on RADV GFX10. It keeps GPU write-back snapshots alive until completion and offers
  device-local snapshots on qualifying NVIDIA cards on Windows. Linux uses host snapshots by default. Reports include the driver,
  Mesa version when available, subgroup sizes and renderer options. [Vulkan write-backs](docs/vulkan-writeback.md) · [NVN replay comparison](TEST-ISSUE11.md)
- **RDNA1 support.** On RADV NAVI10 and NAVI14, the runtime requests 32-lane subgroups for fragment shaders and the three particle-sort compute
  passes. **Settings → General → Diagnostics** offers a **GPU write-back comparison** switch (`wb_gpu`) that applies on the next launch.

## Issue status

| Issue | GitHub status | In v0.1.7 |
|---|---|---|
| [#4 · Startup logo colours](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/4) | Closed | The required game update 1.0.5 supplies the corrected startup movie. |
| [#8 · Ultrawide support](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8) | Closed | Native 21:9 and 32:9 gameplay with a Hor+ camera, centred menus and live F10 display settings. |
| [#22 · Shader decoder download](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/22) | Closed | Shader preparation retries interrupted downloads and caches the verified decoder source. |
| [#23 · Optional FPS counter](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/23) | Closed | F10 toggles the counter and changes its corner on Windows and Linux. |
| [#24 · NUP and extracted-folder differences](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/24) | Closed | Closure cites fixes for startup colours, the tether and PlayStation prompts. A same-profile comparison of shader counts is still pending. |
| [#28 · NUP metadata](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/28) | Closed | Setup accepts metadata between the table of contents and the file data. |
| [#31 · Deep Matter Caves door](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/31) | Closed | The door opens on the reporter's checkpoint. |
| [#32 · Missing grappling hook tether](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/32) | Closed | Reported fixed at closure. The original scene still needs a matched retest. |
| [#34 · Controllers do nothing](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/34) | Closed | The reporter confirmed detection with six controllers. The final build also fixes Xbox and PlayStation menu buttons. |
| [#45 · Validation layer on by default](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/45) | Closed | Vulkan validation is off by default on Windows and Linux. |
| [#11 · Low frame rate](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/11) | Open | Follow-up reports on AMD and NVIDIA performance go here. |
| [#35 · Co-op freeze on RX 9070 XT](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/35) | Open | New diagnostics record where the GPU stops. The affected scene still needs a retest. |
| [#36 · Audio gaps and distortion](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36) | Open | Audio output can reopen a stalled device, and v0.1.7.4 works off the delay it left. Gaps and distortion are still under investigation. |
| [#47 · Reactor cassette glitches](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/47) | Open | The shader now preserves the bits written to the integer target. The reported mission still needs a retest. |
| [#48 · Steam Deck launch report](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/48) | Open | Awaiting a retest on v0.1.7 with game update 1.0.5. |

The campaign opening reached playable co-op on an RTX 5070 Laptop and on Steam Deck. The successful Deck session used VSync off.
The Debian launcher and native runtime checks used synthetic game data. [Known issues from earlier builds](KNOWN_ISSUES.md)

## Community credits

- **[MoHazemZ](https://github.com/MoHazemZ)** built the experimental LAN co-op for two Windows PCs, including Smooth frame pacing, lobby discovery, and synchronised loading and story cutscenes.
  [Issue #67](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/67) · [PR #70](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/70) · [PR #71](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/71)
- **Vinicius Stanula (`ViniciusStanula`)** contributed the launcher refresh, controller navigation, high-DPI support and settings improvements.
  [PR #3](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/3)
- **Leonardo Zerpa (`leonardozerpa2497`)** contributed the TV resolution hook and launcher setting that underpin native ultrawide, the
  gyro implementation, Vulkan write-back lifetime fixes and device-local snapshots, and the controller layout and menu button support.
  [PR #5](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/5) · [PR #6](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/6) ·
  [PR #12](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/12) · [PR #16](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/16) ·
  [PR #17](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/17)
- **Xarishark** contributed the RecompLauncher setup and play integration. [PR #10](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/10)
- **KingsmanZer0** diagnosed the NVIDIA cockpit flashes and hull outlines, shared the shader patch and tested it on RTX 4090. The shader
  precision work for AMD builds on that patch. KingsmanZer0 also reported the startup logo colours. **`youdeend3`** reported the ship
  rendering glitches, **`rodrigeoBR`** confirmed the original patch on RTX 4060, and **`gabriel26101995-art`** reported the remaining glitch on RTX 4080.
  **`slimx`** pointed to **`pete842`**'s shared-memory work in Lichii.
  [Lichii PR #2082](https://github.com/zortos293/Lichii/pull/2082) · [Issue #4](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/4)
- **`justifun`** reported the Python setup failure. **`asdad3mgg-boop`** requested ultrawide and explained how recurring rebuilds made
  updates impractical. **Trasterin** reported the broken links after moving an installation and proposed portable data.
  [Update feedback](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8#issuecomment-7210859167)
- **`lustrousdragon`** offered to test 32:9 at 5120×1440 and suggested 3840×1080 as a lower-resolution option.
  [Issue #8 · Testing offer](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8#issuecomment-7214740602) ·
  [Issue #8 · 3840×1080 suggestion](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8#issuecomment-7215991143)
- **`xTuniKx`** tested every RDNA1 build and validated the fix on an RX 5700 XT. They shared the crash and validation logs.
  **Grazorus** provided diagnostics for the low-frame-rate report, and **`mayacaalahussle-cmd`** reported the RX 9070 XT contours and missing prompts.
  [Issue #11](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/11)

- **`pherrymason`** fixed the installation folder picker, added the NUP preview and the launcher checks, kept command pool memory at reset on AMD's
  Windows driver and fixed the save dates, and **`mario841859784`** fixed the NUP metadata offsets.
  [PR #25](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/25) · [PR #26](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/26) · [PR #27](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/27) ·
  [PR #30](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/30) · [PR #37](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/37) · [PR #46](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/46)
- **`KingsmanZer0`** added the in-game FPS counter with a corner choice and made it visible in borderless fullscreen.
  [Issue #23](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/23)
- **`overling`** found and measured the validation layer that v0.1.6 shipped enabled. **`Gertjan777`** reported the Deep Matter Caves door with a
  checkpoint and a detailed reproduction. **`ViniciusStanula`** gathered diagnostics for the RX 9070 XT freeze.
  [Issue #45](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/45) · [Issue #31](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/31) · [Issue #35](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/35)
- **`Gustavoxmv`**, **`ShayneVi`**, **`Kendoismebutmaybenot`**, **`gsorrelm`**, **`slimx`**, **`rodrigeoBR`**, **`xxpenetratorxx12-source55`** and **`nyle1910`** reported problems
  with the reactor cassette mission, controllers, performance, the grappling hook, shader preparation, NUP installations and audio. The full list is in the
  [v0.1.7 release notes](docs/RELEASE_NOTES_v0.1.7.md#credits).
- **`pherrymason`** proposed the compilation speed-ups that became the largest-files-first recompilation and the parallel NUP extraction.
  [Issue #62](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/62) · [Issue #63](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/63)
- **`lynxsenpai`** reported the Intel crash that led to the pipeline cache fix. [Issue #65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65)
- **`orbitaldecomper-code`** made most of the Steam Deck and Linux improvements in v0.2.2 and v0.2.3: a faster and steadier frame rate, the 1280×800 handheld
  resolution, F10 settings that work and stay in Gaming Mode, many fixes in the graphics code, and the Steam Deck benchmarks of v0.2.3.
  [Pull requests](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pulls?q=is%3Apr+is%3Amerged+author%3Aorbitaldecomper-code)
- **`k1yr5`** made the compiled game about 2.5 GB smaller on Linux. [PR #105](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/105)
- **`asomimlrxd`** found and fixed the NUPs that Windows could not open when their path has letters such as é or 游. [PR #140](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/140)
- **`auz466`** wrote [fsr4up-vk](https://github.com/auz466/fsr4up-vk) (MIT), the native Linux Vulkan port of FSR 4 that Liftoff builds on your PC from AMD's own DLL. **AMD** (FidelityFX SDK, MIT) and **NVIDIA** (Streamline, DLSS, NGX) make the upscalers and frame generation that Liftoff downloads from their repositories.
- The testers who ran the release candidates and sent bug reports and frame-rate data on AMD, NVIDIA and Steam Deck made the performance and upscaler fixes of 0.2.0 possible.

[Release notes for v0.1.7](docs/RELEASE_NOTES_v0.1.7.md) · [v0.1.6](docs/RELEASE_NOTES_v0.1.6.md) · [v0.1.5](docs/RELEASE_NOTES_v0.1.5.md).

## Screenshots

| | |
|---|---|
| ![The main menu with the crew](docs/images/game-main-menu.jpg) | ![The burning ship seen from the cockpit after the opening film](docs/images/game-burning-ship.jpg) |
| Main menu | The burning ship, right after the opening film: fire, smoke and the curtain |
| ![Split-screen co-op in the colony corridor](docs/images/game-corridor-coop.jpg) | ![Thrusters in front of the rainbow curtain](docs/images/game-space-curtain.jpg) |
| Local co-op in the colony | Space: thruster trails and the rainbow curtain |

<p align="center"><img src="docs/images/game-character-select-deck.jpg" width="49%" alt="Character select on the Steam Deck"><br>Character select, on the Steam Deck</p>

All captured on an RTX 5070 Laptop at 1080p, except the character select (Steam Deck OLED).

### PlayStation button prompts

![Both players see a PlayStation Triangle prompt in split-screen co-op](docs/images/game-playstation-prompts.png)

## The launcher

<table>
<tr>
<td width="50%"><img src="docs/images/launcher-title.png" alt="The launcher's title screen: PLAY, SETTINGS, SAVES, GAME FILES, TOOLS, QUIT"></td>
<td width="50%"><img src="docs/images/launcher-settings.png" alt="The launcher's settings, graphics tab"></td>
</tr>
<tr>
<td>The title screen shows the next step for your installation. Navigate with a mouse, keyboard or controller.</td>
<td>Settings: graphics, controls and the launcher, each change explained.</td>
</tr>
<tr>
<td><img src="docs/images/demo-recompile.png" alt="The recompile demo: an ARM64 to C listing and a vector wireframe"></td>
<td><img src="docs/images/demo-shaders.png" alt="The shader demo: a plasma under a ball of dots"></td>
</tr>
<tr>
<td><b>Recompiling the game</b> (20–60 minutes for a full build): an ARM64-to-C listing scrolls beside a vector wireframe, with the real
progress of the compile.</td>
<td><b>Preparing the shaders</b> (about 15 minutes, once): a plasma under a ball of lit dots, with the real count of shaders.</td>
</tr>
</table>

The demos are drawn by the launcher itself, in the spirit of the 90s demoscene — copper bars, sine scrollers and all.

## Getting started

From v0.1.7 the supported game version is **update 1.0.5**: a NUP v1 archive with the base game and the 1.0.5 update, or a folder with
`exefs/` and `romfs/` with the update applied. The base game 1.0.0 alone is refused at setup; to keep playing 1.0.0, stay on v0.1.6. Saves
belong to the Liftoff profile, so installing 1.0.5 keeps them. You also need 16 GB of RAM, a Vulkan 1.3 GPU,
and an internet connection for the initial tool downloads. Allow about 5 GB for the build, plus room for the extracted game when
installing from a `.nup`. Liftoff lets you choose the installation folder. [Launcher guide](launcher/README.md#install-and-play)

To update an installation you already have, open the new kit and follow [Updating an installation](launcher/README.md#updating-an-installation).

**Updating to v0.2.0 from v0.1.7.x.** The generated game code changed, so the title screen shows **Recompilation required** instead of **Quick update**: choose it once and let it finish. Saves, profiles, settings and shader translations are kept. A complete recompilation took about 25 minutes on an i7-14650HX laptop with 16 compiler jobs, and takes longer on smaller PCs and on a Steam Deck. After the update run **Prepare shaders** once (about 14 minutes on that laptop). Liftoff picks the number of compiler jobs from your processors and free RAM, and new compilers wait while less than 1.5 GB of RAM is free. `ORBITALS_COMPILE_JOBS=<1-64>` sets it by hand.

**Recommended configurations.**

| | Minimum | Recommended |
|---|---|---|
| PC | 16 GB of RAM, a Vulkan 1.3 GPU, Windows 10/11 x64 or Linux x64 | 32 GB of RAM and many cores for a fast recompilation (16 compiler jobs; with 16 GB Liftoff uses fewer) |
| Disk | about 6 GB for the build, plus about 4 GB for the shader cache | an SSD |
| Graphics | a 3D resolution your GPU holds: lower it in Settings if co-op is slow | an RTX 5070 Laptop runs the heaviest measured co-op scene at 63.7 FPS at 540p |
| Steam Deck | Desktop Mode for setup, the **Performance** preset (measured on the OLED model) | 15 W, automatic clocks |

These are the configurations this project was measured on, not guarantees. Reports from other hardware are welcome.

### Windows

1. Extract the Windows x64 ZIP for your version into an empty folder. [Public releases](https://github.com/Dimi-Sama/OrbitalsPCRecomp/releases)
2. Double-click **`Orbitals-Launcher.bat`** (it needs Python 3.12+ with Tk and offers to install it with winget if it is missing).
3. Open **SET UP ORBITALS** and choose your `.nup` containing the base game and its 1.0.5 update, or your updated `exefs/` and `romfs/` folder.
   Choose **GCC** or **Clang** under **Game-code compiler**, then select **INSTALL**. Liftoff verifies the build tools and compiles your copy locally.
4. **Prepare now** on the card about the shaders (recommended), then **PLAY**. Plug in a second controller for co-op.

To install from an extracted game folder without the launcher, run these commands from the kit directory.

```powershell
powershell -ExecutionPolicy Bypass -File tools\release\setup-windows.ps1 -GameData D:\path\to\your\Orbitals -Jobs 4
powershell -ExecutionPolicy Bypass -File games\Orbitals\Play-Orbitals.ps1
```

### Linux

Extract the Linux x64 archive for your version and open **`Orbitals-Launcher.sh`**. If your release includes an AppImage, make that
file executable and open it. The AppImage copies the kit to `~/.local/share/OrbitalsPCRecomp/` on its first start.

Setup downloads verified local copies of **SPIRV-Tools** and the **.NET 10 runtime**. It uses Zig's Clang automatically
when GCC is unavailable. Downloads are reused across launcher updates. [Linux build guide](BUILDING.md#on-linux)

### Steam Deck

**Recommended: [RecompLauncher](https://recomplauncher.com/game/orbitalspcrecomp).** It installs the game through **Easy Setup** and handles the updates.
Use Liftoff itself (the AppImage or the Linux archive) for LAN co-op. [RecompLauncher setup](#recomplauncher-and-quiver)

Open the Linux kit in Desktop Mode. Setup uses the included runtime and downloads Zig when needed to compile your copy. You can also reuse
a compatible module. The **Performance** preset uses 720p internal 3D, and **3D resolution** can be changed in F10. v0.2.3 holds 30 FPS at 1280×800 in
the co-op scene we measure on a Steam Deck LCD at 15 W. More demanding scenes, and TV mode at 1080p, can still run below 30 FPS.
[Steam Deck build guide](BUILDING.md#linux--steam-deck) · [Performance benchmarks](#performance-benchmarks)

## RecompLauncher and Quiver

**RecompLauncher.** In **Easy Setup**, choose your game files with update 1.0.5 and optionally enable **Compile with Clang** and
**Prepare the shaders**. Easy Setup reuses an installed module when it is compatible. [RecompLauncher setup](launcher/README.md#external-launchers)

**Quiver.** With a version that reads the kit's play manifest, **Play** opens Liftoff when setup is needed. Pick your compiler there.
After setup, Quiver's **When you press Play** setting decides: **Open the app's own launcher first** opens Liftoff, **Go straight into the app** starts the
selected installation. Both frontends can pass a controller layout, the upscaler and a few graphics settings for a game they start directly.

**LAN co-op.** Set **LAN co-op (experimental)** to **On** in RecompLauncher or Quiver and press Play: the lobby opens first, then the game starts with the other player, who can use Liftoff or either frontend ([guide](docs/NATIVE_LAN.md)). Set it back to **Off** to play on one machine. On Windows the lobby needs Python with Tk, as Liftoff does.
[Quiver setup](launcher/README.md#external-launchers)

## Status

| | Windows 10/11 x64 | Linux x64 | Steam Deck (SteamOS) |
|---|---|---|---|
| Menus, opening film, cutscenes, saves | yes | yes | yes |
| Local co-op (2 players, split screen) | yes | yes | yes |
| Controllers (XInput / SDL), keyboard and mouse | yes | yes | yes (Steam Deck controls) |
| 30 FPS, the game's own pacing | yes | yes | below 30 in heavy co-op scenes |
| 60 FPS mode | **experimental** | **experimental** | not recommended |
| FSR / DLSS temporal upscaling, frame generation | experimental | experimental (FSR, Liftoff's own interpolation) | experimental (FSR, Liftoff's own interpolation) |
| LAN co-op between two PCs | experimental | experimental | experimental |
| Online play | no | no | no |

Performance varies by scene, hardware and settings. In v0.2.0's scripted co-op scene an RTX 5070 Laptop runs at 63.7 FPS at 540p with the frame rate
unlocked (54.3 FPS on v0.1.7.5), and a Steam Deck at 15 W reaches 27.5 to 29.2 FPS under the game's 30 FPS cap
([benchmarks](#performance-benchmarks)). Demanding co-op on the Steam Deck can still dip below 30 FPS and have audio gaps.

[Rendering checks by GPU](GRAPHICS_ACCURACY.md)

## How it works

The game's ARM64 code (ExeFS) is translated to C and compiled with GCC or Clang into a native module (`Orbitals_code.dll` / `.so`). A C
runtime emulates the console's operating system services; the game's graphics API calls (NVN2) are replayed with **Vulkan**, and its
GPU shaders are translated to SPIR-V (a Ryujinx-derived translator on .NET), ahead of time with **Prepare shaders** or as the game first
uses them. The game's data (RomFS) is read as it is from your copy. Unreal Engine, its audio (Wwise) and its movies (Bink) run as the
game's own recompiled code.

## Settings

The launcher's **SETTINGS** set the graphics (preset, frame rate, 3D resolution, display, output size, upscaling, VSync), the controls
and the launcher. On Windows, the game's own **Settings** screen (main and pause menus) also opens **PC settings** in the game window:
window mode, 3D resolution, volume, keyboard player, mouse camera and vibration apply during play.

To quit, open **F10** (or **L + R + Plus** on a controller). On Windows click **Quit game** at the top or choose
**Game → Quit game**. On Linux select **Quit game** at the bottom of the list. Choose **Quit to desktop** to confirm.
**Cancel** is selected first. Unsaved progress will be lost if you quit.

| Setting | Where | Values |
|---|---|---|
| Frame pacing | SETTINGS → GRAPHICS, `Orbitals.ini` `ue_fps` | `0` reference (30 FPS, default), `30` async replay (Liftoff's default on the Steam Deck), `60` experimental |
| Internal 3D resolution | presets High / Performance / Low / Custom, F1 during play on Windows | TV 1080p, handheld 900p, 720p, custom ([GRAPHICS_SETTINGS.md](GRAPHICS_SETTINGS.md)) |
| TV aspect ratio and resolution | SETTINGS → GRAPHICS → Display, `Orbitals.ini` `display_resolution` | 1080p by default, up to 2160p in 16:9, experimental 21:9 and 32:9 |
| Output size, window / borderless | SETTINGS → GRAPHICS, `SWR_WINDOW_SIZE=WxH`, `--fullscreen` | the picture scaled to the window, never a change of 3D resolution |
| Ultrawide stretch | SETTINGS → GRAPHICS → Display, `NXRT_VK_STRETCH_WIDE=1` | experimental horizontal stretch to fill a wider window, off by default |
| VSync | SETTINGS → GRAPHICS, `NXRT_VK_PRESENT=fifo|immediate` | |
| Upscale filter | SETTINGS → GRAPHICS or F10 → Upscaling filter | Standard, Sharp, or FSR 1 EASU when the picture is enlarged |
| Keyboard player, volume | `keyboard_player=1|2`, `SWR_AUDIO_VOLUME=0..100` | |
| GPU write-back comparison | SETTINGS → GENERAL → Diagnostics | On compares write-backs on the GPU. Off compares them on the CPU. |
| Temporal upscaler, quality, frame generation | SETTINGS → GRAPHICS, F10 | FSR temporal or DLSS with Quality / Balanced / Performance, experimental ([guide](docs/UPSCALING_AND_FRAME_GENERATION.md)) |
| Colour compression formats (DCC), render-pass barriers | SETTINGS → GENERAL → Diagnostics, `NXRT_VK_DCC_LIST=0`, `NXRT_VK_PASS_BARRIER=1` | Advanced, both optimizations are on by default; the switches turn them off one by one |

For native ultrawide, select the matching **Window size** or use **Borderless** on an ultrawide display. Some menus and videos retain
their 16:9 framing. [Graphics settings](GRAPHICS_SETTINGS.md)

Renderer switches for troubleshooting (all off unless stated): `NXRT_VK_DEVICE=<index or name>` picks the GPU,
`NXRT_VK_QUAD_SHUFFLE=0|1` (default on for Intel only), `NXRT_VK_SUBGROUP32=0`, `NXRT_VK_SHARED_VOLATILE=0|1` (default on except on
NVIDIA's driver), `NXRT_VK_TBUF_TYPED=0|1|2`, `NXRT_VK_SHADOW_LAZY=0`, `NXRT_VK_WB_GPU=0`, `NXRT_VK_VALIDATION=1` (Vulkan validation
layers, slow), `NXRT_VK_DCC_LIST=0` (no colour compression formats), `NXRT_VK_PASS_BARRIER=1` (a barrier at every render pass). The runtime writes everything it does to `Orbitals.log` beside the executable.

## Reporting a problem

Use the issue templates (graphics bug, crash, build problem, performance regression). Attach a report made with the launcher's
**TOOLS → Report a problem**. The ZIP can include logs with local paths masked, system and GPU information, and settings. Saves are
included only when you select them explicitly. Preview the contents before posting. The command-line report tool is
`python -B tools/release/bugreport.py --game-dir games/Orbitals`.

## Contributing

Pull requests are welcome. Keep changes small and measurable: a graphics fix comes with before/after captures of the visual suite
(`tools/visual_suite`), a performance change with an A/B of the same scripted path (`tools/claude_laptop/ab_stats.py`). Never commit game
data, shader caches, saves, logs or recompiled code (`tools/release/make_public_tree.py --dry-run` audits a tree).

## License

The code is GNU AGPL v3 ([LICENSE.txt](LICENSE.txt)) with the additional terms of [NOTICE.txt](NOTICE.txt): forks and derived works
keep the credit "SwitchRecomp by MZ Labs", `NOTICE.txt` and the SwitchRECOMP startup screen. Third-party components keep their own
licenses (Ryujinx's shader translator: MIT; Vulkan headers: Apache 2.0/MIT; Opus, OpenH264, SDL, FidelityFX FSR 1 and the others listed
in [README.txt](README.txt) and NOTICE.txt). The game itself, its code, its data and its art are not covered by any of this and remain
the property of their owners.

## Star history

<a href="https://www.star-history.com/?repos=Dimi-Sama%2FOrbitalsPCRecomp&amp;type=date">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/svg?repos=Dimi-Sama/OrbitalsPCRecomp&amp;type=Date&amp;theme=dark">
    <img alt="GitHub star history for Orbitals PC Recomp" src="https://api.star-history.com/svg?repos=Dimi-Sama/OrbitalsPCRecomp&amp;type=Date">
  </picture>
</a>
