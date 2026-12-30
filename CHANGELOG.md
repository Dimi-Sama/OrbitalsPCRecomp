# Changelog — Liftoff (Orbitals PC Recomp)

The upstream recompiler's own history is in [CHANGELOG.txt](CHANGELOG.txt).

## Unreleased

## v0.2.3 — 2026-12-30

[Release notes](docs/RELEASE_NOTES_v0.2.3.md)

- **More FPS on the Steam Deck: the GPU uses the game's memory directly instead of copying it.** 7 to 11 % more in the four places its author measured on a Steam Deck LCD, about 5 % in an uncapped co-op scene on a Steam Deck OLED. The longest pause while a level loads gets about 0.2 s longer. Only the Steam Deck uses it by default ([#136](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/136), PR #137; thanks to @orbitaldecomper-code).
- On the Steam Deck, some sessions ran up to 13 % slower than others in the same place. On Linux, memory pages that change often now stay writable longer, which fixes it ([#134](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/134), PR #135; thanks to @orbitaldecomper-code).
- On Linux and the Steam Deck, the graphics code is built with a recording of real play, so its busy parts run faster: 2 to 4 % more FPS on a Steam Deck LCD as measured by its author, about 2 % in a co-op scene on a Steam Deck OLED ([#100](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/100), PR #138; thanks to @orbitaldecomper-code).
- On Windows, playing from the NUP did not start when the folder or the name of the NUP had letters such as é or 游: the game said the file was not there any more. It opens now ([#139](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/139), PR #140; thanks to @asomimlrxd).
- Coming from v0.2.2, the game code is not compiled again.

## v0.2.2 — 2026-12-29

[Release notes](docs/RELEASE_NOTES_v0.2.2.md)

- **LAN co-op has a lobby.** One player selects Create a game, it shows up by itself on the other machine with the host's name, and one press joins it. Both compare a six-digit number and the games start together: no address or key to type. Loading screens and cutscenes now wait for both players.
- When the host's game or connection is gone for a minute, the other player's game closes and Liftoff says why, instead of a black screen. Shorter cuts heal by themselves.
- **LAN co-op at different frame rates.** The drone of the Rewire Circuits puzzle moves by time instead of by frames, as fast as at the original 30 FPS, and its position follows the host's. Physics keep their speed below 30 FPS.
- **LAN co-op from RecompLauncher and Quiver.** Turn the new LAN co-op setting on and press Play: Liftoff's lobby opens in its own window, then the game starts. The other player can use Liftoff, RecompLauncher or Quiver.
- **Each player sees their own buttons.** With the Automatic button layout, the prompts of player 1 and player 2 follow what each one plays with: PlayStation, Xbox, Nintendo, or the keyboard and mouse, in split screen and in LAN co-op. They change during play when a player takes another controller. Choosing Nintendo, Xbox or PlayStation still shows that one to both.
- The game's window and Orbitals.exe have the Liftoff icon, on Windows and Linux.
- **On Linux and the Steam Deck, this update compiles the game code again once.** The compiled files no longer hold debug records and take about 2.5 GB less ([#102](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/102), PR #105; thanks to @k1yr5). On Windows the compiled files of v0.2.1 and of the earlier betas are used again: the update took 4 minutes on an i7-14650HX instead of a full recompilation, and Liftoff announces it as a short one.
- On Linux and the Steam Deck, comparing blocks of memory is faster ([#95](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/95), PR #96), and the renderer reads the table of memory ranges ahead of its use ([#97](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/97), PR #98; both thanks to @orbitaldecomper-code).
- A rare crash or hang while a level loads is fixed: a list of memory pools could be freed while another thread was still reading it ([#106](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/106), PR #107; thanks to @orbitaldecomper-code).
- On Linux and the Steam Deck, memory pages that change often stay writable longer, which saves work on each frame: about 2 to 3 % more FPS in an uncapped co-op scene on a Steam Deck LCD ([#109](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/109), PR #110; thanks to @orbitaldecomper-code).
- Rare pauses of about 0.35 s, seen on a Steam Deck, are fixed: the GPU could keep old data after the game had written new data ([#111](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/111), PR #112; thanks to @orbitaldecomper-code).
- On Linux and the Steam Deck, the game no longer waits for the GPU in every frame to know which objects are hidden: 7 % more FPS in an uncapped co-op scene on a Steam Deck LCD. Something that comes into view is drawn one frame later ([#113](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/113), PR #114; thanks to @orbitaldecomper-code).
- Checking which objects are hidden costs less, most of all in scenes with many of them: 4 % more FPS in an uncapped co-op scene on a Steam Deck LCD, and up to 9 % in the heaviest area its author measured. No change on an RTX 5070 Laptop ([#123](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/123), PR #124; thanks to @orbitaldecomper-code).
- On Linux and the Steam Deck, memory pages that are still written cost fewer write faults after each check, about 1 % more FPS as measured by its author ([#125](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/125), PR #126; thanks to @orbitaldecomper-code).
- **Shorter freezes when a new area or effect loads.** What the graphics driver has to prepare for it is now prepared on several processor cores at once instead of one piece after the other. In the same co-op scene started with empty caches, the time lost went from 17.5 to 7.9 seconds on a Steam Deck LCD, and the longest wait from 2.5 to 0.7 seconds ([#55](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/55)).
- Fewer slow frames: the buffer for uploads to the GPU no longer counts as full while it has room ([#117](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/117), PR #118; thanks to @orbitaldecomper-code).
- In the Steam Deck's Gaming Mode, opening the F10 settings a second time no longer crashes the game ([#119](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/119), PR #120; thanks to @orbitaldecomper-code).
- Settings changed with F10 are kept when Steam closes the game ([#121](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/121), PR #122; thanks to @orbitaldecomper-code).
- A 3D resolution chosen with F10 in handheld mode no longer switches the next start to TV mode. Liftoff offers these three smaller handheld sizes too ([#115](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/115), PR #116; thanks to @orbitaldecomper-code).
- Liftoff says "Checking game files…" while it checks the game code before a start ([#102](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/102), PR #127; thanks to @orbitaldecomper-code).
- On Linux, the F10 settings say "Handheld resolution" in handheld mode ([#130](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/130), PR #131), and Liftoff closes when the system asks it to while its menu is open ([#132](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/132), PR #133; both thanks to @orbitaldecomper-code).
- Advanced graphics switches are no longer ignored when there are more than 64 of them ([#128](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/128), PR #129; thanks to @orbitaldecomper-code).
- A NUP whose update is stored under the base game's own title ID is accepted ([#86](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/86); thanks to alexanderberman for the report).
- **Play from the NUP.** The game can read its large files from your NUP instead of keeping a second copy on the disk, which saves about 10 GB. Choose it during setup, or later in GAME FILES for an installed game. Liftoff tests the speed of the drive first and recommends extracting the files when it is too slow. The NUP has to stay where it is; if you move it, GAME FILES lets you choose its new place, and the files can be extracted again at any time. Not available for compressed NUPs, which are extracted as before, nor from RecompLauncher's own setup.
- **Choose between Stable and Beta** in SETTINGS > Update channel. Stable, the default, never offers a test version. Beta offers the test versions of the next update, which are now made and published automatically.
- Quiver's "Open the app's own launcher first" opens Liftoff instead of the game ([#88](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/88), PR #89; thanks to @orbitaldecomper-code).
- On Linux and the Steam Deck, the check of the most used memory pages is spread over 240 frames instead of one, for fewer slow frames ([#90](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/90), PR #91; thanks to @orbitaldecomper-code).
- New **Handheld resolution** setting: 1080p as before, or 1280×800 for the Steam Deck's screen, which is faster and softer ([#87](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/87), PR #92; thanks to @orbitaldecomper-code).
- On the Steam Deck, Liftoff now uses "30 (async replay)" when no frame rate was chosen: more FPS in co-op, with slightly less even frames. SETTINGS > Graphics > Frame rate brings "30 (reference)" back ([#93](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/93), PR #94; thanks to @orbitaldecomper-code).
- **Updates stay in the same folder** ([#77](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/77)). Liftoff downloads and checks the new version, closes, replaces its own files and opens again, instead of adding a second folder. The game, saves, settings and downloaded tools are not touched, a file of Liftoff that you changed is copied to `kept-files` first, and the old version comes back if anything fails, even after a power cut. This starts with the update that follows this one: the update from v0.2.1 still makes one last new folder, and folders of older versions are left alone. RecompLauncher keeps managing its own updates. On Linux, the AppImage of v0.2.1 keeps asking for the update ([#56](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/56)): download the new AppImage once.
- **Crackling or slowed-down sound on a busy processor** ([#36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36)). The game's sound engine can mix on several threads, but the game leaves it at one, and in co-op that thread could not always keep up, even at a steady 30 FPS. Liftoff now lets it use up to 4 (2 with fewer than 4 processor threads). The game also mixes ahead of its other work, Liftoff fetches the sound a little earlier, and a gap that is left is bridged at the same pitch. Each time that happens the reserve grows by 10 ms, from 50 up to 100 ms, so that the next one is not heard (suggested by crutch12). Beta 1 played gaps slower and beta 2 bridged up to a fifth of the sound on a reporter's PC; both could be heard. With the game held to four processor threads, beta 2's method missed 370 to 760 ms of sound in the co-op test and this version none, with the same FPS. Priority works on Windows only. Not yet confirmed on a reporter's PC.
- **Less delay between the controller and the picture after a hitch.** When a frame came late, the next ones could keep waiting for their turn on screen until the next hitch. On an RTX 5070 Laptop at 30 FPS this wait stayed at about 29 ms for over a minute; it now goes away in about a second. Scenes without this leftover wait are unchanged, and the game's own delay at 30 FPS remains. The log now has a `present delay` line; `NXRT_VK_PACE_TRIM=0` brings the old behaviour back.
- **The game can start on PCs where Windows gives a program nothing below 2 GB** ([#85](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/85), Windows 11 26H2). Setup checks the game's memory addresses before compiling and, on such a PC only, compiles the game for other addresses. A game that is already installed there is compiled again once; everyone else keeps their game code. When neither range is available, the installation stops at the start and names what is in the way. Tested with the range blocked on Windows 11 25H2, not on 26H2 itself.
- A NUP refused because its update does not match the base game now says which title IDs it holds, and whether the update is marked standalone ([#86](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/86)). The rule itself has not changed.
- On Linux, an installation from GitHub's "Source code" archive on a computer without GCC now says to download the Linux archive or the AppImage, which include the runtime ([#48](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/48)).

## v0.2.1 — 2026-12-23

A maintenance update for v0.2.0: a fix for a freeze of the picture, a faster installation, and fixes for the first reports after the release. **An installation of v0.2.0 compiles only the files that changed** (81 of 1,030; 3 min 25 s on an i7-14650HX with the tools already downloaded); one from v0.1.7.x still recompiles once.

**Faster installation.** On an i7-14650HX laptop with 32 GB (Clang, no shaders, one run per scenario), the game code of 1.0.5 now builds in **9 min 32 s** with 16 compilers. v0.2.0 took 28 min 23 s with 8 compilers and was not measured with 16; an earlier build of v0.2.1 took 21 min 22 s with 8 and 14 min 03 s with 16. What changed:
- On Windows, setup downloads a faster Clang (23.1.8, from llvm-mingw, about 90 MB of its archive, checked against a pinned SHA-256) that compiles the game's files; Zig still links them, and compiles them as before if the download fails.
- The translation of the game to C is spread over several processes, and the files are compiled while the others are still being written (`SWR_PIPELINE_COMPILE=0` turns that off).
- LLVM's SLP vectorizer and the debugging records are off for the game code.
- The number of compilers follows the free RAM during the whole build.

The same two-player scene runs at 63.8 FPS with the new game code and 63.7 FPS with the previous one (three runs each, RTX 5070 Laptop, 540p, unlimited). On Linux and the Steam Deck the faster Clang is not used, and the other changes were not measured there. Shader preparation reads the archives through an index and keeps its translators alive; their number follows your free RAM and the processors the process may use. Earlier measurements: [docs/GENERATION_PARALLELE_021.md](docs/GENERATION_PARALLELE_021.md), [docs/BENCH_INSTALLATION_021.md](docs/BENCH_INSTALLATION_021.md), [docs/MIGRATION_0175_021.md](docs/MIGRATION_0175_021.md).

**Fixes.**
- **The picture froze while the sound went on** ([#83](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/83)). The game waits for a lock by reading a word of memory again and again. The compilers read it once and then spun for ever on that value, so a lock released a moment later was never seen. It depended on timing, on every platform and with every compiler. The report's log and a freeze reproduced here have a thread stuck in the same function. Every loop of the game that only waits on memory now reads it again on each turn.
- The title screen no longer offers **Optimize now** by itself ([#79](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/79)): it proposed a full recompilation again and again. Optimizing stays available in Tools. The discovery data is also kept when a compatible module is published or restored.
- **Black screen at start with accents or non-Latin characters in the path of the caches** ([#80](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/80)): the runtime read the cache paths in the Windows code page instead of UTF-16, so shaders went missing. Not yet confirmed on the reporter's RX 6750 XT.
- **Quit to desktop** in the F10 panel, with a confirmation, on Windows and Linux ([#78](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/78)).
- **Python setup failing with "access denied"** while moving the runtime into place, when an antivirus still holds the folder ([#81](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/81)): the move is retried.
- Ten shaders that failed on NVIDIA Ampere are retried with two isolated fixes, once.
- FSR temporal and DLSS restart their history per view after an interruption and when the split-screen boundary moves.
- FSR temporal and DLSS could read the depth buffer of a split screen that had just ended, after its memory was freed. This is a possible cause of the GPU crash of [#82](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/82); **that crash is not confirmed fixed.** A crash report now also names the upscaling passes.
- **Very slow recompilation when little RAM is free at the start** ([#84](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/84)): the number of compilers was fixed once, from the RAM free when the installation began. It now follows the free RAM during the whole build, and the installation screen says when low memory is the limit. This is the likely cause of that report, not a confirmed one.

[Known issues](KNOWN_ISSUES.md)

## v0.2.0 — 2026-12-18

The big update after v0.1.7: LAN co-op, a faster translation of the game's graphics, recompiled game code that builds quicker, controllers that follow the pad you hold, and experimental temporal upscaling and frame generation. **The game code has to be recompiled once** (Liftoff offers it; saves, settings and shader caches are kept). It supports game update 1.0.5 only. The release candidates that led here are listed below it.

**Performance.** The same two-player co-op scenes, v0.1.7.5 against v0.2.0, each installed from scratch and run in turn: an RTX 5070 Laptop at 540p, frame rate unlocked, goes from 54.3 to 63.7 FPS (+17 %), with 1 % lows from 29.5 to 50.6 FPS (+71 %) and a 99th percentile frame time from 32.8 to 18.9 ms. The Steam Deck OLED at 15 W with automatic clocks goes from 22.0 to 28.5 FPS in unlimited co-op (+30 %), from 22.4 to 27.5 FPS under the game's 30 FPS cap (+23 %) and from 25.2 to 29.2 FPS in the Deep Matter Caves (+16 %, 1 % lows from 9.5 to 17.4 FPS). **The Steam Deck still dips below 30 FPS in heavy co-op scenes** (25 to 28 FPS in the hub route). Clang compiles the game code 40 % faster (761 s against 1,276 s), and the complete installation takes about the same time as v0.1.7.5 (24 min 51 s against 24 min 48 s on the laptop). Textures are read straight into the staging buffer, shaders are prepared in larger batches, the Clang (Zig) compiler is the default for the game code, and game code optimization no longer needs a manual step (the kit ships the functions the interpreter reached on a co-op route; **Optimize now** is offered on the title screen). Method, tables and conditions: [docs/PERFORMANCE_v0.2.0.md](docs/PERFORMANCE_v0.2.0.md).

**Controllers.** Automatic button layout (default): the prompts follow player 1's pad (PlayStation, Xbox, Nintendo; the Steam Deck counts as Xbox) and a PlayStation or Xbox pad confirms with the bottom button. A more natural keyboard and mouse layout, the keyboard joins as player 2 when only one pad is connected, and hold L + R + Plus + Minus for 3 seconds to quit with a controller only.

**Upscaling and frame generation (experimental).** FSR temporal (AMD FSR 3.1 / 4.1.2) and DLSS rebuild the picture from the game's depth and motion, with a Quality / Balanced / Performance setting; frame generation shows an extra picture between two drawn ones (AMD or NVIDIA on Windows, Liftoff's own interpolation on any GPU). They work when the game's depth buffer is larger than the view, restart their history on a camera cut, and leave the game's own enlargement alone while a split screen is opening. The F10 menu switches the temporal upscaler live (DLSS only when it was loaded at start) and the FPS counter counts the pictures Liftoff interpolates. AMD's and NVIDIA's files are not shipped: setup downloads them from the vendors' repositories and checks each against a pinned SHA-256, the launcher offers to download them when you choose FSR temporal or DLSS without them, and **FSR 4 on Linux is built on your PC** from AMD's own DLL with the Zig compiler (fsr4up-vk, MIT). See [docs/UPSCALING_AND_FRAME_GENERATION.md](docs/UPSCALING_AND_FRAME_GENERATION.md).

**F10 menu on Linux** now has the same rows as Windows (frame rate, keyboard player, right stick, mouse sensitivity, vibration).

**LAN co-op (experimental, Windows and Linux/SteamOS; not available from RecompLauncher or Quiver)**: Liftoff's LAN CO-OP page links two PCs (host or join, the other PC's IPv4 address, a session key); the command-line LAN launcher of the kit adds lobby discovery, loading and story cutscene synchronisation, the Smooth frame profile and 16:10 output ([#67](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/67), PRs #70, #71, #72; thanks to MoHazemZ).

**Fixes.** A skipped movie (Hold B) shows the full width again as soon as its frames stop ([#8](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8)); on Intel's Windows driver pipeline cache saves wait for pipeline creation ([#65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65)); `scene_resolution` takes any height from 270 to 1080; the Linux crash report names the library and offset. Quiver can start the game with `--data` and its session settings when it omits `--play`.

[Release notes](docs/RELEASE_NOTES_v0.2.0.md) · [Known issues](KNOWN_ISSUES.md)

## Release candidates of v0.2.0

## v0.2.0-rc6 — Release Candidate

Same as rc5 (below), plus:

- **DLSS and FSR temporal: a view whose size changes from one picture to the next is left to the game's own enlargement until its size has settled** (10 pictures). When the split screen's divider slides open, a view grows by a few pixels each picture. DLSS through NGX waits for the device to be idle and makes its feature again at every size. On Linux with an NVIDIA RTX 5080 that ended with a submission that never completed and a frozen picture (about 100 seconds into a co-op session with DLSS and frame generation). The upscaler now waits for a stable view size before it runs. A retest of the reported freeze on NVIDIA under Linux is pending.
- Documentation: Liftoff's LAN CO-OP page only links the two PCs (host or join, the other PC's address, a key); the lobby discovery, the synchronised loading and cutscenes and the Smooth profile are in the command-line LAN launcher.

## v0.2.0-rc5 — Release Candidate

Same as rc4 (below), plus the work of the performance campaign. **The game code has to be recompiled once** (an rc4 module is not compatible).

- Graphics translation: texture copies are read from cached memory and only the changed part of a texture is sent again (the 0.4 to 0.6 s freezes of a co-op area loading on the Steam Deck); a map of committed pages replaces `VirtualQuery` on Linux; the pool table uses a reader/writer lock; shorter pipeline keys, per-thread pipeline caches, a larger staging queue; colour render targets declare their view formats (AMD keeps colour compression, DCC); a render pass only gets a barrier when work was recorded since the last one.
- Recompiled game code: the guest's registers and condition flags live in C local variables within each function (+2 % FPS on the laptop, −5 % CPU on the Steam Deck); FRINT and 32-bit FCVT run inline. The translation to C caches its per-instruction analysis: 594 to 435 s for the game, byte-identical output.
- Compilation: the number of compiler jobs leaves room for the recompiler's own memory (a 16 GB PC with 11 GB available gets 11 jobs, a 32 GB PC keeps 16), and a new compiler waits while less than 1.5 GB of RAM is available (`SWR_COMPILE_MEM_FLOOR_MB` sets the floor, 0 turns it off).
- **Fixed: a game module built with Clang was always offered a recompilation.** **Check installed code** compared a Clang module's saved compile options with GCC's, so it said **Recompilation required** even when the module was current, and Windows setup generated the C again before finding the compiled module. It now compares with the options of the compiler that built the module (Windows Clang, native Linux Clang, and the Steam Deck's cross build). A module built by an earlier 0.2.0 build still has to be recompiled once.
- RecompLauncher and Quiver: the manifest (`recomplauncher.json`) now offers FSR temporal and DLSS, the upscaler quality, frame generation, the unlocked frame rate and the two advanced switches below, and explains the **Automatic** button layout. A test checks that every choice of the manifest is a setting the launcher accepts.
- Launcher: two advanced switches in **Settings → General → Diagnostics**, **Turn off colour compression formats (DCC)** and **Barrier at every render pass**, undo the two Vulkan optimizations above one by one. Both are off by default.
- Documentation: the benchmark of v0.1.7.5 against v0.2.0 ([docs/PERFORMANCE_v0.2.0.md](docs/PERFORMANCE_v0.2.0.md)), refreshed README, release notes and known issues.

## v0.2.0-rc4 — Release Candidate

Same as rc3 (below), plus:

- **FSR 4 on Linux is made on the player's PC**: setup (and Tools > Performance > Upscaler files) downloads AMD's `amd_fidelityfx_upscaler_vk.dll` from AMD's repository, pins it by SHA-256, reads AMD's shaders out of it and builds `amd_fidelityfx_upscaler_vk.so` with the Zig compiler the launcher already uses for the game code (about a minute; [fsr4up-vk](https://github.com/auz466/fsr4up-vk), MIT, in `tools/fsr4up-vk`). Nothing of AMD's is shipped.
- Choosing `FSR temporal` or `DLSS` in the launcher when their files are not beside the game yet offers to download them right away.

## v0.2.0-rc3 — Release Candidate

Same as rc2 (below), plus:

- FSR temporal and DLSS (and so frame generation) now work when the game's depth buffer is larger than the view, which is the usual case: before, such a view was never upscaled and no picture was generated. A view that is still tiny (a split screen opening) keeps the game's own enlargement instead of making DLSS fail every frame.

## v0.2.0-rc2 — Release Candidate

Same as rc1 (below), plus:

- Controllers: **Automatic** is now the real default even without a line in `Orbitals.ini` (a DualSense kept the Switch prompts). The game code has to be recompiled once more.
- Graphics: **Upscaler quality** (Quality 1.5x, Balanced 1.7x, Performance 2x) sets the 3D size FSR temporal and DLSS start from. The upscalers' history restarts on a camera cut or when a view changes size (the flash when player 2 gets a camera after a cutscene).
- F10 menu: Temporal upscaler row (FSR / the game's own, DLSS when loaded at start), and on Linux the same rows as on Windows (frame rate, keyboard player, right stick, mouse sensitivity, vibration).
- The FPS counter counts the pictures Liftoff interpolates itself. The log says why a view is not upscaled (`upscale dlss: view N not upscaled: ...`).

## v0.2.0-rc1 — Release Candidate

A test build for testers. **The game code has to be recompiled once** (Liftoff offers it; saves, settings and shader caches are kept). Frame generation, FSR temporal, DLSS and the Linux libraries are experimental.

- Controllers: **Automatic** button layout (default). The prompts follow player 1's controller (PlayStation, Xbox, Nintendo; the Steam Deck counts as Xbox), and with a PlayStation or Xbox pad as the first controller the bottom button confirms (X on PlayStation) while jump stays on it (`button_accept_bottom=auto`, decided at start from the first controller found). Hold L + R + Plus + Minus for 3 seconds to quit with a controller only.
- Keyboard and mouse: a more natural layout (Space jump, Shift dash, E interact, F, R, Q, Tab = Minus, mouse aims; left button ZR, right button ZL). `keyboard_layout=classic` keeps the old one.
- With one controller connected and a second player asked, the keyboard and mouse join as player 2 (the same as F10 > Keyboard player) instead of the controller applet closing again and again.
- Upscaling (experimental, off by default): AMD FSR 3.1 / FSR 4.1.2 and NVIDIA DLSS rebuild the picture from the game's depth and motion, and FSR or DLSS frame generation shows an extra picture between two drawn ones (Windows). The launcher's Graphics page has `FSR temporal`, `DLSS` and a Frame generation switch; AMD's and NVIDIA's files are not shipped. See `docs/UPSCALING_AND_FRAME_GENERATION.md`.
- Frame generation on Linux and for any GPU (experimental): Liftoff draws the picture half way between two game pictures from the replay's camera motion and shows it first in a second swapchain image (`NXRT_VK_FG=native`; the launcher's Frame generation switch ends up there on Linux). Also experimental and untested on NVIDIA: DLSS on Linux through NVIDIA's NGX (`liftoff_dlss.so`, `tools/dlss/build_linux.py`) with DLSS-G, and AMD's frame interpolation with optical flow built for Linux (`libliftoff_fg.so`, `tools/fsr3-linux`; it crashes RADV on the Steam Deck for now). See `docs/UPSCALING_AND_FRAME_GENERATION.md`.
- **Upscaler files**: AMD's and NVIDIA's files for FSR temporal, DLSS and frame generation are not shipped. Setup (the launcher and RecompLauncher's prepare step) downloads them from AMD's and NVIDIA's own GitHub repositories (about 145 MB on Windows), checks each against a pinned SHA-256 and puts them beside the game; Tools > Performance > Upscaler files does it again, `LIFTOFF_NO_UPSCALER_FILES=1` turns it off. Without them the game keeps its own picture. Liftoff's own modules (`liftoff_dlss.dll` / `.so`, `libliftoff_fg.so`) ship in `bin/upscalers`.
- LAN co-op (experimental, Windows and Linux/SteamOS): Liftoff's LAN CO-OP page links two PCs; the command-line LAN launcher adds lobby discovery, loading and story cutscene synchronisation, the Smooth frame profile and 16:10 output ([#67](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/67), PRs #70, #71, #72; thanks to MoHazemZ).
- Clang (Zig) is the default compiler for the game code, with a cap on LLVM's time in very large functions; GCC -O2 leaves out five costly passes (24 % faster builds) ([#62](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/62)).
- Textures are read straight into the staging buffer by default (`NXRT_VK_TEX_DIRECT_STAGE=0` turns it off); shaders are prepared in larger batches and RecompLauncher prepares them by default.
- A skipped movie (Hold B) shows the full width again as soon as its frames stop ([#8](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8)); on Intel's Windows driver pipeline cache saves wait for pipeline creation ([#65](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/65)); `scene_resolution` takes any height from 270 to 1080; the Linux crash report names the library and offset.
- `tools/bench/compare_versions.py`: runs the same two-player scene on several installs (for example 0.1.7.5 against this build) with the frame rate unlocked and prints FPS, p95/p99 and CPU/GPU times. On an RTX 5070 Laptop (540p, unlocked): 55 FPS on 0.1.7.5, 63 FPS now, p99 32.7 to 21.0 ms.
- Steam Deck: about +3 to +7 % in co-op (GPU time 36 to 33.8 ms); the Deck stays power-bound near 25 FPS.

- Game code optimization no longer needs a manual step. The kit ships the 1,244 functions the interpreter reached on a co-op route (guest code addresses only, for game update 1.0.5) and every compilation takes them with the ones found in the executable and the ones this PC recorded. When the installed game code lacks some, the title screen offers **Optimize now** (same processor level and compiler as the installed code). Tools > Optimize compiled game is now **Recompile game code**, for changing the processor level or compiler.

## v0.1.7.6-rc1 — Release Candidate (performance)

A test build focused on CPU performance, for the testers of [#11](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/11). **The game code has to be recompiled once** (Liftoff offers it; saves, settings and shader caches are kept).

- Graphics translation: the second recording thread now hands its work over in blocks, and descriptor sets are reused by their contents. On an RTX 5070 Laptop the translation thread went from 14.8 to 10.7 ms per frame. The second thread is on from 8 processors.
- Recompiled game code: scalar SIMD floating point and some vector forms run inline, reciprocal (square root) estimates come from tables, the game's memcpy/memset run as host calls, and condition flags stay in local variables when only the next instructions read them. On 2 cores of the laptop: 41.6 → about 44 FPS; with all cores the game threads are the limit (no change).
- Unlocked frame rate: the console display's vsync events now follow the unlocked rate; before, they stayed at 60 Hz and capped the game near 60 FPS.
- Installation from a NUP extracts its files side by side, largest first: −14 % on an SSD ([#63](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/63)).
- Recompilation compiles the largest generated files first, so the last core is not left with a big file ([#62](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/62)).
- Not in this build: FSR / DLSS (coming later). Steam Deck: the GPU is the limit there, expect little change.

## v0.1.7.5

- The game no longer closes itself after the window stays minimized for about two minutes ([#64](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/64)). With nothing shown while minimized, the game waited for its frames to be displayed and its own watchdog stopped it (`svcBreak`). Frames dropped while minimized now count as shown. Checked on an RTX 5070 Laptop: minimized for 200 s, then restored with a correct picture.
- Esc no longer closes the game: it was too easy to press by accident. Close the window or press Alt+F4 to quit; Esc still closes the F1 and F10 menus.
- Quick Update is enough from v0.1.7: the recompiled game code is unchanged.

## v0.1.7.4

- AMD GPUs on Windows: fragment shaders that read their quad neighbour (light lines along triangle edges, speckles) now use the quad operations the driver guarantees, as on Intel ([#49](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/49), [#57](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/57)). Checked on an RX 6750 XT and another AMD card; not validated on an RX 9070 XT. `NXRT_VK_QUAD_SHUFFLE=0/1` forces it off or on.
- AMD GPUs whose driver cannot run fragment shaders on 32 lanes: shuffles stay inside each 32-lane group instead of reading out of range ([#49](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/49)). `NXRT_VK_LANES32=0/1` overrides.
- Ultrawide: full-screen movies are shown at 16:9 of the same height, so the subtitles, "Hold B" and the loading icon are no longer squeezed ([#8](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8)). Tested at 2560x1080 and 3440x1440; not on a real ultrawide monitor. `NXRT_MOVIE_16X9=0` turns it off.
- Audio: when the output device stalls and the queue fills up, playback now runs up to 5 % faster until the backlog is gone, instead of staying seconds behind ([#36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36)). The log line once a second also shows how many frames the device played in the wall time, to spot a device clock that is not 48000 Hz. The cause of a slow device is not known and external DACs are not tested.
- Quick Update is enough from v0.1.7: the recompiled game code is unchanged.

## v0.1.7.3

- Windows: the game and its code no longer stay locked after Liftoff was run as administrator ([#50](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/50)). Setup, updates, save restores and portable data moves build in folders that keep the destination's permissions. An installation already affected can be repaired from an administrator terminal with `icacls "<file>" /reset` on `Orbitals.exe` and `Orbitals_code.dll`, or reinstalled.
- "Optimize for this processor" works with Clang again: Zig refused the way the processor level was written ([#49](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/49)).
- `launcher.log` says why an operation failed (shader preparation, background jobs, menu actions), with local folders masked. A failed shader preparation only logged `phase=error` ([#56](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/56)).
- A Switch 2 game started without the Vulkan renderer now says to start it from Liftoff or `Play-Orbitals.ps1`, instead of stopping with `svcBreak` ([#48](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/48)).
- Two test switches under General > Diagnostics, off by default: write-back snapshots in video memory ([#11](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/11)) and precise multiply-add in shaders ([#15](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/15), [#49](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/49)). Neither is validated as a fix yet.
- The frame rate no longer drops with the water gun ([#51](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/51)): a range written by several dispatches is compared once per submission, not after each one. One run each on an RTX 5070 Laptop at the largest arc: 6.8 to 30.0 FPS. `NXRT_VK_WB_COALESCE=0` turns it off for diagnosis. Vulkan also logs write-back ring statistics, and `NXRT_VK_WB_RING_MB` sets the ring's size.

## v0.1.7.2

- A complete Orbitals package that a dump marks as a standalone update is now accepted as the game when it carries both ExeFS and RomFS ([#54](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/54)). Archive integrity, size and SHA-256 checks are unchanged, and a patch-only update is still refused. The main build ID is checked as soon as `exefs/main` is extracted, so an unsupported build stops before the RomFS is written, and the message names the build found. Orbitals PC Recomp still needs main build D6EFCC0A51C1C792E1A83D986077CE97; another build needs its own validated recompilation.
- Windows waits up to about 10 s (was 1 s) for antivirus or indexing software to release the freshly built folder before it fails to publish the installation ([#50](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/50)). A permanent lock still fails with the staged build and compiler cache kept.
- Game update 1.0.5 now ships its Vulkan pipeline seed (`tools/nxshader/pipeline_seeds/d6efcc0a….tsv`: shader keys and pipeline states only). A fresh installation makes its 1437 known pipelines on background threads while the game boots, instead of at their first draw. In a 3-minute co-op session with an empty pipeline cache this removed 601 on-the-spot pipeline creations (1.6 s in total, up to 11 ms each) on an RTX laptop ([#55](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/55)). Whether this explains the reporter's stutter is not confirmed.

## v0.1.7.1

- Windows setup checks the destination for permissions, locks and directory rename support before recompiling. Liftoff and RecompLauncher keep the staged game code and compiler cache when finalization fails. Close any apps using the folder and retry with the same source, destination and compiler. [#50](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/50)
- Windows setup checks directory junctions before compiling. If the check fails, move the kit and installation folder to a writable local NTFS drive. [#52](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/52)
- On Linux and Steam Deck, Easy Setup and Liftoff install .NET 10 and SPIRV-Tools locally without `sudo`. Setup uses Zig if GCC is unavailable. The Linux archive and AppImage support Quick Update from v0.1.7 with compatible game code, saves and shader caches.

## v0.1.7

v0.1.7 fixes the Deep Matter Caves door, makes the game's floating-point maths match the console's, adds field of view and a real ultrawide
camera, and cuts the time the game code takes to recompile. Game update 1.0.5 only. The game code is recompiled once after updating.
[Release notes](docs/RELEASE_NOTES_v0.1.7.md) · [Validation and settings compatibility](docs/VALIDATION_v0.1.7.md)

**Fixed**

- The glowing cut trail around the door of the Deep Matter Caves never appeared, so the door could not be opened ([#31](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/31)). The Niagara ribbon's index generator reads a two-value table that the game binds as a buffer texture and the shader reads as a 2D texture; the renderer returned zeros, so every triangle had no area. Buffer textures read as images are now copied into small images.
- Vulkan validation is off by default on Windows and Linux. It used about three quarters of the translation thread's time in one profiled scene. Thanks to [overling](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/45).
- Undefined colours where a shader writes a float colour into an integer render target ([#47](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/47)).
- Controllers: a device that sends nothing gives up its slot after 30 s and a controller that is used takes player 1; the Windows log lists every gamepad SDL offers ([#34](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/34)).
- Xbox and PlayStation icons and menu buttons work with game update 1.0.5. RecompLauncher and Quiver can choose the layout for a session.
- RecompLauncher setup retries a transient Windows directory lock when moving the new installation into place.
- Quick update reuses compatible Linux game code compiled locally with Clang, including through RecompLauncher.
- The renderer adds a Vulkan query pool when its 4,096 occlusion queries are all in use and keeps the results in order.
- Saves show their real date instead of 01/01/1970. Thanks to [pherrymason](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/46).
- AMD proprietary Windows drivers with at least 6 GiB of device-local memory retain Vulkan command pool memory at reset. Thanks to [pherrymason](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/37).
- Fixed the installation folder picker. Thanks to [pherrymason](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/25).
- Liftoff accepts NUP package metadata stored between the table of contents and the file data ([#28](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/28)). Thanks to [mario841859784](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/30).
- Shader preparation retries interrupted downloads, checks each against its pinned digest and keeps the decoder source for offline rebuilds ([#22](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/22)).

**Floating-point fidelity**

- Fused multiply-add is rounded once, as on the console (hardware FMA when present, an exact integer emulation otherwise), and the compiler no longer fuses operations the console would not. Hence the one recompilation after updating.
- The SIMD and floating-point helpers honour FPCR flush-to-zero and ARM's NaN order where the host differs. A test suite runs random AArch64 instructions on the QEMU CPU and compares them with the generated code.

**New**

- Field of view setting (70-150 %) in Liftoff and F10, applied while playing.
- Ultrawide (Hor+): the gameplay camera keeps its vertical view and shows more at the sides. The title screen, the main menu and full-screen movies are shown at 16:9, centred.
- The TV resolution works on game update 1.0.5 and can change while playing from F10, without recompiling.
- F10 on Windows and Linux lists the window, TV and 3D resolutions and shows a timed confirmation for window and TV previews.
- F10 switches between Standard, Sharp and FSR 1 upscaling while playing on Windows and Linux.
- Opening F10 on Linux keeps keyboard focus on the game window and avoids an X11 error in Steam Deck Desktop Mode.
- Liftoff > Tools > **Optimize compiled game**: recompiles with the functions this PC ran in the interpreter and a processor level of your choice (x86-64-v3 where the CPU and OS allow it); it can be stopped and keeps the old code until the new code passes its checks.
- Optional **Clang** (zig cc) for the game code, on Windows and Linux (also on the Steam Deck, which has no compiler): about 2-3 times faster to compile, the same speed in game. GCC stays the default.
- First setup lets players choose GCC or Clang in Liftoff, including when Quiver opens it. RecompLauncher offers **Compile with Clang** in Easy Setup.
- **Game update 1.0.5 only.** Setup refuses the base game 1.0.0 and says what to do (install your own 1.0.5 update, or stay on v0.1.6); saves belong to the profile and are kept.
- Liftoff previews a NUP's game, publisher and packages and explains when the base game is required. Thanks to [pherrymason](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/26).
- Unlocked frame rate (benchmark) in Diagnostics, two opt-in GPU synchronization tests, and the optional FPS counter with four corners. The FPS counter was initially contributed by KingsmanZer0.
- Added launcher checks on Windows and Linux with Python 3.12 and 3.14. Thanks to [pherrymason](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/27).

**Faster**

- Function discovery at setup: about 66,000 game functions that the analysis misses are found in your own executable and compiled (+8 % FPS on a 4-core test, about 16 % less work on the game thread). Liftoff keeps the functions each session still had to interpret for the next compile.
- NVIDIA on Windows: device-memory write-back snapshots are enabled by default on qualifying cards (1080p co-op 54.6 → 58.4 FPS on an RTX 5070 Laptop). Linux uses host snapshots while the slowdown report is investigated.
- Recompilation uses one compiler job per usable logical processor within free RAM (25-37 % less compile time in constrained runs).
- Measurements: [docs/PERFORMANCE_v0.1.7.md](docs/PERFORMANCE_v0.1.7.md) · other recompilations: [docs/REFERENCE_PROJECTS_v0.1.7.md](docs/REFERENCE_PROJECTS_v0.1.7.md).

**Diagnostics**

- Where an AMD GPU stopped is recorded in stall and device-lost reports (VK_AMD_buffer_marker), for [#35](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/35).
- Guest threads are named "guest N" for profilers; audio output reopens the default device when the backend stalls, and logs show the device format, queue depth and underruns.

## v0.1.6

Liftoff adds quick updates, base-game installation from mixed NUP archives, portable profiles, new controller layouts and Windows gyro aiming.
TV mode adds high-resolution and experimental ultrawide output through 5120×1440. The runtime includes rendering fixes for NVIDIA and
RADV RDNA1, as well as a fix for long RomFS paths when launching through RecompLauncher or Quiver on Windows. [Release notes](docs/RELEASE_NOTES_v0.1.6.md)

## v0.1.5 — first public release

The first release in the public repository. It gathers the private developer previews v0.1.5-preview.1 to .3 on top of v0.1.0;
details in [docs/RELEASE_NOTES_v0.1.5.md](docs/RELEASE_NOTES_v0.1.5.md).

- **Launcher**: a new title screen, a demoscene screen for the recompile and another for the shader preparation, the installation
  bar following the recompile, outdated-game detection with a recompile that keeps the saves, update checks and downloads (checked
  against the release's SHA-256), Linux dependency messages per distribution.
- **Linux AppImage** (`tools/release/make_appimage.sh`).
- **Prepare shaders**: the 23,134 shaders translated before the first session; no console windows on Windows.
- **Rendering**: fires, smoke, exhaust, thrusters and the rainbow curtain drawn; the flashes after the opening film fixed; on AMD,
  Intel and the Steam Deck, 32-lane subgroups and shared memory kept in order (the space scene's sprites, the cutscene's curtain).
- **Linux**: memory checks without `/proc/self/maps` (the stutter, and movies behind their sound).
- **Performance**: the Performance preset (720p 3D), long submissions handed to the GPU every 4 ms, the flight recorder off for
  players.

The entries below are the private history before v0.1.5.

## v0.1.0 — Private Developer Preview

- Includes the RC4 runtime, launcher, installer and AOT function discovery.
- Adds optional offline shader prewarm for existing NVN2 captures. It verifies capture keys, validates SPIR-V, reuses verified cache entries and reports progress as JSON. [Offline shader prewarm](docs/SHADER_PREWARM.md)
- 30 FPS is recommended. 60 FPS is experimental. First-session shader pauses, graphics differences and Linux or Steam Deck limitations remain possible. Network play is unavailable. [Known issues](KNOWN_ISSUES.md)
- The planned GitHub distribution is a prerelease in the private repository. The archives contain the runtime, launcher and tools. Installation requires the player's own game data. [Building and installation](BUILDING.md)

## v0.1.0-rc4 — Private Release Candidate (2026-11-23)

- The recompiler discovers more native entry points from packed relative relocations in the game executable, before the first launch.
- A transient Windows file lock can be retried by the live shader translator. The retry keeps the original shader and cache format.
- Vulkan preserves copies into storage-backed 3D textures across later uploads and groups the synchronization around GPU memory readbacks.
- The runtime skips the interpreter bookkeeping lock for previously recorded entry points and logs the native module's entry count.
- Existing Windows installations can rebuild the game module with `-RebuildCode`.


## v0.1.0-rc3 — Private Release Candidate (2026-11-23)

- The launcher's **Controls** tab lists gamepads, saves the keyboard and mouse player, and configures the mouse camera and sensitivity per profile.
- Both players can receive rumble on compatible controllers. The runtime converts Switch HD Rumble commands to PC motor intensities.
- Keyboard and mouse take over Player 1 when its controller is absent. Assign them to Player 2 for co-op with one controller.
- Mouse camera and trigger clicks work through the desktop backends. F2 toggles capture during play.


## v0.1.0-rc2 — Private Release Candidate (2026-11-23)

- Linux x86-64 can install from ExeFS and RomFS in the launcher with a native GCC build and the runtime included in the archive.
- The launcher opens the signed-in GitHub release page for private previews and offers separate scene and output resolutions.
- Windows offers live 3D resolution in the F1 menu. The 30 FPS async replay mode is available in Graphics.
- CPU work is reduced in Vulkan descriptor binding and write-back bookkeeping, and in selected ARM vector instructions.
- Live shader translation prioritizes requests from the current session, publishes ready shaders sooner and handles Windows cache replacements.
- Windows audio output retains packet deadlines when a busy CPU delays a wakeup.


## v0.1.0-rc1 — Private Release Candidate (2026-11-22)

The candidate for v0.1.0, for a fresh-install test on other PCs. Everything below under v0.1.0, plus:

- First session validated on a fresh install with the stepped test (`tools/visual_suite/stepper.py`, each input sent when the game shows
  the screen it expects; its clock leaves out the shader waits): title to the colony corridor in co-op, 0 draws skipped, the corridor lit
  as in the next session (player 2's view: mean luma 53.9 vs 51.9), 134 s of shader pauses in 392 s; 202 s and no pause with the cache.
- Launcher in English (values saved by the earlier French interface still load), `Orbitals-Launcher.bat`, the monitor's native
  resolution first in the output sizes, the release / commit / Vulkan device in bug reports and on the home page.
- The runtime's log names the release and the commit it was built from (`switchrecomp.py release_id`, a `COMMIT` file in archives).
- Graphics settings: the user layer's `DeviceProfiles.ini` is ignored by the game; individual quality variables through `Scalability.ini`
  apply but changed nothing measurable (Intel UHD 4.0 vs 4.0 FPS): no new setting offered (GRAPHICS_SETTINGS.md).
- The French development logs and the first PC settings prototype leave the public tree; their findings are in
  docs/DEVELOPMENT_NOTES.md.

## Developer Preview baseline before RC1

These are the features and measurements that preceded the release candidates. [Known issues](KNOWN_ISSUES.md)

### What works

- Windows 10/11 x64 and Linux x64 / Steam Deck: boot, menus, intro video, character select, the opening chapter, two-player local co-op
  in split screen, controllers and keyboard, audio, Bink cutscenes, saves.
- The 30 FPS reference mode (the game's own pacing) and an **experimental** 60 FPS mode (`ue_fps=60`, real frames, game speed preserved).
- NVN2 → Vulkan renderer with shaders translated while the game runs, shader and pipeline caches per game folder.
- A reproducible build from your own copy of the game: `tools/release/setup-windows.ps1` (Windows) and the Linux / Steam Deck cross
  build (BUILDING.md), every build tool downloaded from its official source and checked against a pinned SHA-256.
- A desktop launcher (profiles, settings, bug reports) and a command-line bug report exporter that never includes saves or game files.
- Launcher **Install from my files** (Windows): the player's own `exefs/` + `romfs/` go through the setup (official build tools,
  pinned SHA-256, the game's code recompiled on the PC), with step progress and a log; the new installation is selected at the end.
- Launcher **Graphics** tab: presets High (the game's own rendering, 3D 1920×1080) and Low (the game's handheld 3D resolution,
  1600×900: +30 % co-op FPS on an Intel UHD), Custom; 30 FPS reference / 60 FPS experimental with its warning; output size kept apart
  from the 3D resolution; display mode, VSync; reset; saved per profile and applied per session. Unreal's scalability groups,
  `r.ScreenPercentage` and the game's dynamic resolution were measured and are not offered (GRAPHICS_SETTINGS.md).
- The SwitchRECOMP startup screen (required by NOTICE.txt) is now shown by the Vulkan renderer too; it was only drawn by the OpenGL
  one. The window title is the game's name (the credit stays on the startup screen and in the README).
- Clean-install test of the Windows archive (fresh folder, launcher path, the player's own files): it found and fixed a setup that could
  not start `Install.bat` from the launcher; the full install then took 36 minutes on the laptop (downloads 30 s, recompilation the rest).
- First session on a fresh install: before a command list is replayed, the shaders it binds that are not translated yet are sent to the
  translator in one batch and the renderer waits for them (`NXRT_SHADER_WAIT_MS`, 15 s cap, on when the live translator runs). Measured
  on a clean install: 350,318 draws skipped and a much darker colony corridor before; 0 skipped, 88 s of pauses in a 9-minute first session
  after. Later sessions are unchanged (cache).
- Linux: the game stops on SIGTERM again (Steam's Stop, the launcher, `orbitals-deck.sh`): SDL's signal handlers had turned it into a
  quit event nobody read. The launcher's first session reuses the game folder's shader cache (a Steam Deck cannot translate shaders).

### Graphics fixes included (since the first playable builds)

- Main menu: the illustrated planes and the logo were invisible (vertex fetch buffers taken for 2D images by a SPIR-V edit).
- High-five cutscene: Maki and Omura disappeared for 18 frames (same cause).
- Left half of the menu darkened, pink title screen (layered render targets: every layer is now rendered).
- Black views inside environments (walls not rendered: same vertex fetch defect).
- NVN2 buffer reads: bindless storage images and buffer textures bound (`img_ubo`, `tbuf_ubo`, `tex_ubo`).
- Translator SPIR-V edits: wrapped bindless fetches as texel buffers (`5b84511`), size queries of bound volume textures (`6925916`),
  vertex fetch buffers whose id equals a capability number (`0ac42cb`: the 59 corrected modules of the reference cache, about 45
  vertex shaders with Unreal's manual vertex fetch and 4 compute shaders, all passing `spirv-val`; `tools/nxshader/nxs_reedit.py`
  applies the current edits to an existing cache without retranslating).
- **New in v0.1 — Intel GPUs:** white triangle edges on dark surfaces. Fragment shaders compute derivatives with subgroup shuffles across
  the 2×2 quad; Intel's driver leaves helper invocations out of plain shuffles. In-quad shuffles now go through
  `OpGroupNonUniformQuadSwap` (helpers take part) on Intel; `NXRT_VK_QUAD_SHUFFLE=0|1` overrides. Same pictures on NVIDIA with the
  path forced on (GRAPHICS_ACCURACY.md).
- **New in v0.1 — devices without `shaderStorageImageReadWithoutFormat`:** compute shaders reading storage texel buffers declared
  without a format get a variant that declares the bound view's format when the device cannot read that format without one
  (`VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT`); `NXRT_VK_TBUF_TYPED=0|1|2`. `tools/vk_format_probe.c` prints what a GPU
  supports.

### Performance (measured, see PERFORMANCE_ROADMAP.md)

- Lazy write-back shadows (`NXRT_VK_SHADOW_LAZY`, on): laptop co-op at 60 mode 46.6 → 51.7 FPS, translation thread 18.8 → 16.2 ms CPU a
  frame, no image change (check mode: 0 differences).
- GPU comparison of write-backs (`NXRT_VK_WB_GPU=1`, on in the launch scripts): +4.9 % co-op FPS on the Steam Deck, 534,027 ranges
  checked against the CPU comparison with 0 differences.
- Linux: `GetCurrentThreadId` cached per thread (a system call each time before): +19 % co-op FPS on the Steam Deck.
- NVN translation on its own thread, inline AdvSIMD floating point forms in the recompiled code, Steam Deck GPU clock policy with a
  validated restore on exit.

### Not included

Online and LAN play (postponed; experimental branches are kept apart), temporal FSR, DLSS, XeSS, frame generation, 120 FPS.
