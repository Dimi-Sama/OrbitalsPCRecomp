# Performance of v0.2.0 compared with v0.1.7.5

Measured on 17 and 18 December 2026, game update 1.0.5. Everything here is a measurement made for this comparison: no figure is carried over from an earlier test, and nothing is estimated.

![Average frame rate, v0.1.7.5 and v0.2.0](images/benchmark-fps.svg)

![1 % low frame rate, v0.1.7.5 and v0.2.0](images/benchmark-lows.svg)

## Summary

| Configuration / scene | v0.1.7.5 | v0.2.0 | Improvement |
|---|---|---|---|
| RTX 5070 Laptop, co-op, unlimited, 540p | 54.3 FPS | 63.7 FPS | **+17 %** |
| Steam Deck, co-op, unlimited | 22.0 FPS | 28.5 FPS | **+30 %** |
| Steam Deck, co-op, 30 FPS cap | 22.4 FPS | 27.5 FPS | **+23 %** |
| Steam Deck, Deep Matter Caves (30 FPS cap) | 25.2 FPS | 29.2 FPS | **+16 %** |

- **The slowest frames improve more than the average.** The laptop's 1 % low goes from 29.5 to 50.6 FPS (**+71 %**), and the Steam Deck's in the Deep Matter Caves from 9.5 to 17.4 FPS (**+84 %**).
- **The Steam Deck gains were measured at 15 W with automatic clocks.** No power limit or frequency was changed for any run.
- **The Steam Deck does not hold 30 FPS everywhere.** Menus, cutscenes and lighter areas do. The Deep Matter Caves come close (29.2 FPS on average over three runs, but about 44 % of the frames are slower than 33 ms, and the share varies from 19 % to 61 % between runs). Heavy co-op scenes, such as the hub route and the Secret Gardens, still run at 25 to 28 FPS.
- **Compiling with Clang is 40 % faster** (761 s against 1,276 s on the laptop), but the full installation takes **about the same time** as v0.1.7.5: 24 min 51 s against 24 min 48 s, because the new recompiled code takes longer to generate (see [Installation](#installation-and-recompilation)).

## How it was measured

| | |
|---|---|
| **Versions** | v0.1.7.5 as published (commit `2aafb751f49d`), and the v0.2.0 release candidate built from `dev`. Both were installed from scratch, each through its own launcher (`stage_install`, 16 compiler jobs on the laptop), with the same copy of the game. |
| **Scene** | The scripted two-player co-op route of `tools/bench/compare_versions.py`: about 4,400 draws and 434 render passes per frame, in a heavy co-op area. The window measured is seconds 172 to 198 of the route on the laptop and 270 to 320 on the Steam Deck. |
| **Laptop** | i7-14650HX, RTX 5070 Laptop, 32 GB, Windows 11. **540p internal 3D resolution**, frame rate unlocked. Three runs of each version, alternated, after the shaders of each version were prepared by its own launcher. |
| **Steam Deck** | OLED model, SteamOS, **15 W with automatic clocks** (the GPU clock policy is set back to `auto` before every run, and no TDP is changed), handheld mode, 540p internal 3D resolution. Runs alternate between the versions and the order is swapped each round. |
| **Frame rate modes** | *Unlimited* is the launcher's "Unlocked frame rate (benchmark)": no 60 FPS cap from the runtime or the game, to measure what the PC can make. *30 FPS cap* is the game's own pacing, to look at stability. |
| **Caches** | Warm shader and pipeline caches for all the figures above, except where stated (cold caches below). |
| **Statistics** | Average FPS is frames over time. *1 % low* and *0.1 % low* are the FPS of the mean of the slowest 1 % and 0.1 % of frame intervals. Percentiles are frame times. |
| **Not enabled** | FSR, DLSS, frame generation and LAN are off in every run. They do not exist in v0.1.7.5. |

Run-to-run spread on the laptop: 53.6 to 54.9 FPS for v0.1.7.5 and 63.5 to 63.9 FPS for v0.2.0. On the Steam Deck: 20.7 to 23.0 and 28.0 to 29.0 FPS (unlimited co-op).

## RTX 5070 Laptop, co-op, unlimited, 540p

| | v0.1.7.5 | v0.2.0 | Change |
|---|---|---|---|
| Average FPS | 54.3 | **63.7** | +17 % |
| 1 % low | 29.5 | **50.6** | +71 % |
| 0.1 % low | 28.2 | **46.9** | +66 % |
| Frame time p50 | 17.2 ms | 15.5 ms | −10 % |
| Frame time p95 | 25.7 ms | 17.6 ms | −32 % |
| Frame time p99 | 32.8 ms | 18.9 ms | −42 % |
| Frame time p99.9 | 34.9 ms | 21.0 ms | −40 % |
| Frames slower than 20 ms | 16.7 % | 0.3 % | |
| Translation thread (CPU, per frame) | 15.0 ms | 12.2 ms | −19 % |
| GPU time (per frame) | 9.1 ms | 7.3 ms | −19 % |

Over a whole run, loading included, the pauses longer than one second go from 2 to 1 per run, and the total time spent in pauses longer than 100 ms from 4.7–6.1 s to 3.7–3.8 s.

## Steam Deck OLED, 15 W, automatic clocks

| Scene | Metric | v0.1.7.5 | v0.2.0 | Change |
|---|---|---|---|---|
| Co-op, unlimited (3 pairs) | Average FPS | 22.0 | **28.5** | +30 % |
| | 1 % low / 0.1 % low | 9.4 / 4.7 | **14.6 / 11.7** | +54 % / +152 % |
| | p99 / p99.9 | 77 / 177 ms | 61 / 81 ms | −21 % / −55 % |
| | Frames slower than 33.3 ms | 82 % | 52 % | |
| Co-op, 30 FPS cap (2 pairs) | Average FPS | 22.4 | **27.5** | +23 % |
| | 1 % low / 0.1 % low | 9.3 / 3.7 | **14.0 / 8.6** | +51 % / +133 % |
| | p99 / p99.9 | 78 / 121 ms | 59 / 81 ms | |
| Deep Matter Caves, 30 FPS cap (3 pairs, the #31 checkpoint) | Average FPS | 25.2 | **29.2** | +16 % |
| | 1 % low / 0.1 % low | 9.5 / 4.4 | **17.4 / 11.2** | +84 % / +155 % |
| | p99 / p99.9 | 71 / 157 ms | 45 / 109 ms | |
| | Frames slower than 33.3 ms | 69 % | 44 % | |
| Deep Matter Caves, unlimited (1 pair) | Average FPS | 27.9 | **37.3** | +34 % |
| Secret Gardens (#51 save), 30 FPS cap (1 pair) | Average FPS | 21.2 | 25.7 | +21 % |

In the Secret Gardens both versions show pauses of 0.5 to 0.9 s in the measured window. The run used the caches built on the co-op route, so the shaders of this area were most likely translated while playing; the pauses are not specific to v0.2.0.

Over a whole co-op run (loading included) the pauses longer than 100 ms go from 44–67 to 17–19 per run, and the time spent in them from 12.6–16.4 s to 6.8–8.5 s. The longest pause, almost always a loading screen, goes from about 3.7 s to 2.9–3.1 s.

**Cold caches** (no shader or pipeline cache at all, one pair, unlimited co-op): 16.5 FPS on v0.1.7.5 and 20.3 FPS on v0.2.0 in the measured window, with a similar number of long pauses on both (39 and 43 pauses over one second, about 135 s in all). Without a cache the first session is dominated by shader translation, on both versions: run **Prepare shaders** once.

**Where the Steam Deck stands against 30 FPS.** The game's cap is 30 FPS. With v0.2.0 on this hardware: menus, cutscenes and light areas hold it; the Deep Matter Caves almost do (29.2 FPS on average, with a wide spread between runs); the heavy co-op hub and the Secret Gardens run at 25 to 28 FPS. In the hub route the translation thread (32 ms a frame) and the GPU (31 ms) are each near the limit of a 33 ms frame.

## Memory and startup

| | v0.1.7.5 | v0.2.0 |
|---|---|---|
| Laptop, game RAM (resident, maximum) | 6.8 to 6.9 GB | 6.7 GB |
| Laptop, device memory counted by the runtime | 2.2 to 2.3 GB | 2.2 GB |
| Laptop, first picture after launch | 10.1 to 11.2 s | 9.4 to 9.5 s |
| Steam Deck, game RAM (RSS, maximum, co-op) | 5.2 to 5.3 GB | 5.1 to 5.2 GB |
| Steam Deck, video memory / GTT | about 0.96 GB / 3.3 to 3.4 GB | about 0.96 GB / 3.4 GB |
| Steam Deck, first picture after launch | 7.9 to 9.2 s | 8.5 to 11.0 s (within the scene-to-scene spread) |

Memory use and startup are equivalent on both versions.

## Installation and recompilation

Clean installations on the laptop (i7-14650HX, 32 GB), each through its own launcher, with the launcher choosing 16 compiler jobs:

| | v0.1.7.5 (GCC) | v0.2.0 (Clang) | Change |
|---|---|---|---|
| **Complete installation** | **1,488 s (24 min 48 s)** | **1,491 s (24 min 51 s)** | about the same |
| Function discovery and analysis | 51 s | 52 s | |
| Generating the C code | 64 s | 435 s | +371 s |
| **Compiling the C code** | 1,276 s | **761 s** | **−40 %** |
| Preparing the shaders | 845 s | 811 s | −4 % |
| `Orbitals_code.dll` | 845 MB | 720 MB | −15 % |
| Generated C | 1.83 GB | 2.25 GB | +23 % |

Compiling is 40 % faster with Clang and the LLVM time caps, but the recompiler now writes 23 % more C: the guest's registers and condition flags live in local variables of each function, which is what makes the game run faster. Writing that C takes 435 s against 64 s in v0.1.7.5. It took 594 s before this release candidate cached the analysis it repeated for every instruction (the generated C is byte-identical). Running the C generation on several processes is the next lead.

Liftoff chooses the number of compiler jobs from your processors and the RAM available: 16 jobs when 13.5 GB or more is available, fewer otherwise (11 jobs with 11 GB, which is typical of a 16 GB PC), and new compilers wait while less than 1.5 GB is available. On a 24-thread laptop one compiler job holds about 0.5 GB of RAM (1 to 1.5 GB committed) and the recompiler itself about 2.5 GB.

The Linux modules for the Steam Deck were cross-compiled on the laptop (8 jobs): 980 s for v0.1.7.5 and 1,156 s for v0.2.0. Compiling on the Steam Deck itself was not timed.

## Not measured yet

These rows stay empty until the machines have been measured on both versions. Nothing is filled in by estimate.

| Machine | Scene | v0.1.7.5 | v0.2.0 | Improvement |
|---|---|---|---|---|
| RTX 5080 | Co-op, unlimited | not measured | not measured | |
| RX 9070 XT | Co-op, unlimited | not measured | not measured | |
| Steam Deck, solo | Solo, unlimited | not measured (the scripted solo route stays in the menu) | not measured | |

To measure a machine, install both versions and prepare their shaders from their own launcher, then:

```
python -B tools/bench/compare_versions.py --install v0.1.7.5=<its games/Orbitals> --install v0.2.0=<its games/Orbitals> --rounds 3
```

It prints the average FPS, the 1 % and 0.1 % lows, the p95 and p99 frame times and the CPU and GPU times, and writes `results.json` and `results.csv`. Add the rows to `RESULTS` in `tools/release/make_benchmark_charts.py` and run it to redraw the two charts.

## Where the gains come from

- The thread that turns the game's NVN graphics commands into Vulkan does less work per frame.
- Texture copies are read from cached memory, and only the changed part of a texture is sent again. This removes freezes of 0.4 to 0.6 s on the Steam Deck when a co-op area loads.
- On AMD, colour render targets keep their colour compression (DCC), and render passes skip barriers that have nothing to wait for. Both can be turned off in **Settings → General → Diagnostics** ("Turn off colour compression formats (DCC)" and "Barrier at every render pass").
- The recompiled game code keeps the guest's registers and flags in local variables.
