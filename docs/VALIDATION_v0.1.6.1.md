# v0.1.6.1 validation and settings compatibility

The integration starts at GitHub `dev` commit `8cc1c08`, which retains four original PR merges and five original contributor commits. The local release branch is `dev/v0.1.6.1`. The GitHub integration run passed Ruff and the four Windows and Ubuntu Python jobs. [Launcher checks](https://github.com/Dimi-Sama/OrbitalsPCRecomp/actions/runs/46182550069)

## Issue status

| Issue | Finding and remaining validation |
| --- | --- |
| #31 Deep Matter Caves | The test report uses main build `d6efcc0a51c1c792e1a83d986077ce97`. The runtime reached the capacity of 4,096 occlusion queries near the affected scene. The previous allocator omitted further queries until slots became available. The local fix adds capacity when needed. A synthetic stress check proved that the 4,097th query gets a slot, results keep their pool identity and freed slots are reused. The report archive contains a checkpoint. The corresponding game files were unavailable, so the door cut and checkpoint reload still need a gameplay test. The renderer logged zero unusable shaders in the supplied session. The launcher counted ten preparation failures and did not identify a scene-specific missing shader. |
| #24 NUP and folder installs | Setup extracts the same base files from a synthetic mixed NUP as are present in the matching loose fixture. The report records the `0f8ef52cf4eee37628f366a539d5d6ad` executable for one run and two different shader inventories. For context, the alternate build in #31 has the larger inventory of 23,427 discovered and 23,417 prepared. That supports checking for content differences. A paired manifest, build ID and launch profile for each #24 installation would establish whether the files and icon settings matched. |
| #28 NUP metadata offsets | The integrated tests cover valid gap metadata, in-blob metadata, mixed packages, invalid extents, overlaps, hash failures and truncation. The contributor verified that the original archive installs. Real archive validation on this machine awaits the original game data. |
| #7 Campaign loading | The reported RDNA1 crash was resolved in v0.1.6 according to the reporter's two follow-up runs. No newer crash report appeared in the issue. Local RDNA1 campaign validation requires matching hardware and game data. |
| #22 Shader decoder | The failure path was the one-shot download of the pinned decoder source from GitHub Raw. Retries, progress, digest validation and cached offline rebuilds are in place. The Windows decoder rebuilt offline and exported the expected function. The original CachyOS network failure still needs confirmation on the reported system. |
| #8 Ultrawide and Skip Intro | The requested TV resolution, the actual source and the presented viewport are logged for comparison. The TV resolution hook is specific to the verified base build. Confirmation of the camera projection, HUD and split-screen at 21:9 and 32:9 requires side-by-side runs. Skip Intro requires identifying the startup clips and their initialization dependencies. It remains deferred. |
| #23 FPS counter | Both contributor commits are in local history with original author metadata. Launcher settings round-trip. The common overlay counts accepted swapchain presents. Actual corner placement, full-screen visibility, repeated resize behavior and Steam Deck Gaming Mode still need gameplay checks. |
| Audio report | A dedicated output worker already decoupled audio delivery from rendering in v0.1.6. Recovery and extra diagnostics now cover rejected output and stalled queues. Resolving the reported cinematic delay, movement echo and Bluetooth choppiness requires a comparable playback setup. |
| #4 Startup logo colors | Still open. The available logs do not identify a verified fix. Keep this separate from NUP parity until a matched input and profile test is available. |
| #2 Spaceship colors and #15 AMD corruption | Prior community fixes remain in the baseline. A new AMD gameplay replay is pending. |
| #11 AMD performance | Comparable frame-time and memory measurements require physical AMD hardware and the same scene and settings. No new performance numbers are claimed. |
| #1 Python, #13 moved installs, #14 portable data and #21 NUP setup | The earlier fixes remain in the baseline. The launcher suite exercises running from moved and portable profile layouts, compatible upgrades, failed setup rollback and NUP setup fixtures. The original Windows Python bootstrap failure remains closed. |

Sources for the most recent reports. [Deep Matter Caves](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/31) · [NUP versus folders](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/24) · [NUP offsets](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/28) · [Campaign loading](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/7) · [Shader decoder](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/22) · [Ultrawide](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/8) · [FPS counter](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/23) · [Audio report](https://www.reddit.com/r/SwitchPirates2/comments/1y5gh4h/release_orbitals_pc_recomp_v015_liftoff_first/)

## Settings compatibility

F10 changes saved by Liftoff sessions are imported when that game session exits. Steam Deck uses the Linux X11 path through Xwayland. Gaming Mode requires a test on the device.

| Setting | Windows | Linux and Steam Deck | Live application | Validation and limits |
| --- | --- | --- | --- | --- |
| Window mode | Liftoff and F10 | Liftoff and F10 | Swapchain resized with a 15-second rollback | Full-screen and minimized gameplay testing pending |
| Window resolution | Liftoff and F10 | Liftoff and F10 | Swapchain resize with rollback | F10 uses the 16:9 size presets. Wider and custom output sizes are selected in Liftoff |
| TV resolution and aspect ratio | Liftoff | Liftoff | Restart required | Guest hook is build-specific. Console-style, 21:9 and 32:9 viewport and camera comparisons remain pending |
| Internal 3D resolution | Liftoff and F10 | Liftoff and F10 | Live on the verified guest build | The game reads the updated screen percentage during viewport preparation. Resource and gameplay stress tests remain pending |
| TV and Portable mode | Liftoff | Liftoff | Restart required | The mode is selected during guest startup |
| Graphics preset | Liftoff | Liftoff | Restart required | Presets seed Unreal settings at launch |
| Output upscaling and wide stretch | Liftoff | Liftoff | Restart required | Stretch changes presentation only |
| VSync | Liftoff and F10 | Liftoff and F10 | Swapchain recreated by the present thread | Unsupported immediate presentation falls back to FIFO. Repeated real-GPU switching remains pending |
| Frame rate and pacing mode | Liftoff and F10 | Liftoff | Restart required | F10 on Windows stores the choice for the next run. 60 FPS remains experimental |
| FPS counter and corner | Liftoff and F10 | Liftoff and F10 | Immediate | Launcher round-trip passed. Physical display and Gaming Mode checks pending |
| Master volume | Liftoff and F10 | Liftoff and F10 | Immediate | Queue accounting tested. Playback hardware checks pending |
| Audio output device | System default | System default | Reopened on output failure | There is no in-game device picker. Live default-device changes on physical devices require validation |
| Keyboard player and mouse right stick | Liftoff and F10 | Liftoff, with capture toggle in game | Windows F10 updates immediately. Linux player assignment applies at launch | Linux F2 toggles mouse capture |
| Mouse sensitivity | Liftoff and F10 | Liftoff | Windows F10 updates immediately. Linux applies at launch | Settings persist in the launcher profile |
| Vibration | Liftoff and F10 | Runtime default | Immediate on Windows | Linux F10 has no vibration row |
| Controller icons | Liftoff | Liftoff | Restart required | Icon and button convention patches depend on the guest build |
| Gyro, pause button, sensitivities and calibration | Liftoff with SDL3 controller | Unavailable | Next launch | Linux gyro support remains unavailable |
| GPU write-back comparison | Liftoff | Liftoff | Restart required | Existing diagnostic switch |
| Skip Intro | Unavailable | Unavailable | Unavailable | Startup flow and save checks remain pending |

## Reports for maintainers

- **#31.** The report includes the checkpoint. The logs show the renderer ran out of occlusion query slots. The candidate fixes that allocator failure. Replaying the cut and the checkpoint reload on the reported executable build will establish whether it resolves progression.
- **#24.** Compare both installs with the same base-only ExeFS and RomFS and the same Liftoff profile. The candidate records each install method and executable build ID, and reports the selected controller icon layout.
- **#22.** The candidate retries failed downloads and caches verified decoder source. If preparation still stops, the new launcher log names the failing component and server.
