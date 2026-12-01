# v0.1.7 performance pass (laptop measurements)

Measured 2026-11-30 to 12-01 on the owner's laptop: Intel Core i7-14650HX (8 P-cores with two threads, 8 E-cores: 24 logical
processors), RTX 5070 Laptop GPU (driver 621.1), 31.7 GB RAM, Windows 11, mains power. Game update 1.0.5, the co-op checkpoint
save, the scripted route of `longrun.py` (title, two players, the corridor walk loop), the shader cache already prepared. A run
is 2 minutes of gameplay after a 20 s settle; numbers are the frames between gameplay + 20 s and the end of the run
(`perfstats.py`, frames.csv of the runtime). Runs of the same build vary by about ±3 %: compare means of alternating runs.
None of this is Steam Deck or AMD data.

## Where a frame goes

Per-thread CPU (`threadcpu.py`, 60 s of gameplay, threads named by the runtime): the NVN translation (replay) thread 60-74 %
of a core, the game thread (guest 82) 64-76 %, two Unreal workers ~53 %, three more ~31 %; about 4 cores in all. **No thread is
saturated**: the frame is a chain (`SWR_TRACE`): the game submits, the replay records the main submission (7-12 ms), the GPU
finishes 3-4 ms later, the game waits for that (`nvnSyncWait`) and for the swap chain, then starts the next frame. Low total
CPU use with a low frame rate is this chain, not idle hardware.

Three limits held every run to 60 FPS whatever the "uncapped" switches said: the emulated display's 60 Hz grid (a presented
texture stayed busy until replaced at the next vsync), the present thread's cadence, and Unreal's own frame limit. The new
benchmark mode (`fps_unlocked`, Liftoff > Settings > General > Diagnostics > Unlocked frame rate) lifts all three.

## Runtime results (co-op, 1.0.5)

| Build / setting | 1080p FPS | 540p FPS | 1 % low (540p) | p99 ms (540p) |
|---|---|---|---|---|
| v0.1.6 (validation off by env) | 55.9 | (no 3D scale on 1.0.5) | | |
| dev ec2f316, 60 FPS mode without vblank pacing | 54.6 (3 runs) | 57.5 | 30.3 | 29.6 |
| + dispatch snapshots in device memory (default on NVIDIA now) | 58.4 (2 runs) | 58.9 | 32.3 | 23.5 |
| + completion thread wake / GPU target fence | 58.9 / 58.6 | | | |
| unlocked benchmark mode (all limits off) | | **68.7** | 39.5 | 21.0 |

The device-memory snapshot removes the CPU copy of ~47 MB of guest memory a frame (the base each compute dispatch's write-back
is compared with) and its trip over PCIe: GPU load 69 → 54 %. Its GPU comparison agreed with the CPU's on 3.9 M ranges.

## Recompilation

A full setup of game 1.0.5 (`gen.log` of a laptop build): analysis and C generation about 1-2 minutes on one thread (the C itself
59 s, 948 files, 1.65 GB), then GCC -O2 on 949 files, which is ~95 % of the time (1,165 s with 8 jobs), then the link. The compile is
CPU-bound and scales with jobs until the cores run out; each `cc1` peaked at 0.35-0.4 GB. Liftoff used half the logical processors, at
most 6.

48 evenly spread files of the module, `tools/compile_bench.py` (`compile_all` and the same flags as setup), the laptop held to some of its
P-cores by affinity to stand in for smaller CPUs (these are not measurements of those PCs):

| CPU (affinity) | Old rule | Time | One job per thread | Time | Change |
|---|---|---|---|---|---|
| 4 cores / 4 threads (0x55) | 2 jobs | 258 s | 4 jobs | 162 s | -37 % |
| 4 cores / 8 threads (0xFF) | 4 jobs | 161 s | 8 jobs | 107 s | -33 % |
| 6 cores / 6 threads (0x555) | 3 jobs | 195 s | 6 jobs | 125 s | -36 % |
| 6 cores / 12 threads (0xFFF) | 6 jobs | 125 s | 12 jobs | 94 s | -25 % |
| 24 threads | 6 jobs | ~125 s (the 6c/12t run's 6 jobs) | 16 jobs | 87 s | about -30 % |

Liftoff now starts one job per logical processor the process may use, as many as free RAM holds at 0.5 GB each with 3 GB left over,
at most 16 (22 jobs gave 85 s against 87 s at 16); `ORBITALS_COMPILE_JOBS=<n>` fixes the count. The generated code and the module's
manifest do not change, so this does not affect quick updates.

## Constrained CPUs (the laptop held to some P-cores by affinity)

Stand-ins for smaller processors, not measurements of them: the laptop's cache, clock and memory stay those of an i7-14650HX. The same
co-op route at 1080p, the 60 FPS mode with vblank pacing off (`SWR_PACE=0`; the game is still held to 60 by its display), one run each; dev `ec2f316` against the new build
(device-memory snapshots on, the other changes of this pass):

| Affinity | dev FPS | new FPS | change | 1 % low dev → new | p99 ms dev → new |
|---|---|---|---|---|---|
| 4 cores / 4 threads (0x55) | 46.95 | 48.75 | +3.8 % | 28.7 → 25.9 | 30.6 → 35.9 |
| 4 cores / 8 threads (0xFF) | 50.60 | 55.65 | +10.0 % | 27.7 → 28.2 | 31.4 → 32.0 |
| 6 cores / 6 threads (0x555) | 53.41 | 57.79 | +8.2 % | 32.2 → 28.8 | 29.0 → 32.2 |
| 6 cores / 12 threads (0xFFF) | 54.29 | 58.20 | +7.2 % | 29.2 → 29.1 | 31.8 → 29.4 |

The mean frame rate rises in every configuration; the slowest 1 % of frames does not improve, and at 4c/4t it is worse in this one run
(the run-to-run spread is about ±3 % on the mean and wider on the tail): repeat runs and real 4-core machines are still needed.
