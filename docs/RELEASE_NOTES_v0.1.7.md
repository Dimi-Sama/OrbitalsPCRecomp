# Liftoff v0.1.7-preview.1

## Game version: 1.0.5 only

v0.1.7 supports game update 1.0.5 only (one executable build to test, hook and cache). Setup refuses the base game 1.0.0 with an
explanation; an existing 1.0.0 installation shows "1.0.0: INSTALL 1.0.5" and asks before it starts. Install the 1.0.5 update from your
own copy (a NUP with the base game and the update, or a folder with the update applied), or stay on v0.1.6 to keep playing 1.0.0.
Saves belong to the Liftoff profile and are kept: the same save loads on 1.0.0 and 1.0.5. The 1.0.0 code paths stay in the Git history.

## Installer and archive support

- Choosing a custom installation folder works on Windows and Linux. Liftoff previews NUP game, publisher and package information and explains when a base game is required.
- Liftoff accepts NUP v1 package metadata in the gap between the table of contents and the blob region. Liftoff applies a matching bundled game update before recompilation and shows the installed game version. The installation preview reports when it skips extra packages such as DLC.
- Installation logs record the source method and the main executable build ID. Diagnostic reports include the selected controller icon layout.
- Shader preparation retries interrupted dependency downloads and verifies each download against its pinned digest. The decoder source is cached for offline rebuilds.

## Runtime and settings

- Vulkan validation is off by default for direct launches, Liftoff and RecompLauncher on Windows and Linux. Set `NXRT_VK_VALIDATION=1` in the launch environment to opt in when the validation layer is installed. [Issue #45](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/45)
- The FPS counter is off by default. Enable it in Liftoff or F10 and choose one of four corners. It counts successful Vulkan presents and works through the shared Windows and X11 present path.
- F10 opens PC Settings on Windows and X11. On a controller, press L + R + Plus. Window mode and size changes revert after 15 seconds unless kept. VSync changes recreate the presentation swapchain.
- The renderer retains occlusion query results when one Vulkan query pool fills. The Deep Matter Caves progression blocker remains open until a checkpoint run opens the door and advances the objective.
- Live 3D scale works with game update 1.0.5 and is reapplied when the game replaces its viewport setting. Graphics presets, upscale and pacing choices apply on the next launch.
- An opt-in Vulkan capture records why draws were skipped and marks whether indirect arguments came from the GPU. This helps investigate the invisible tether.
- Saves are stamped with the real date and time. The continue screen showed 01/01/1970 before. [PR #46](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/46)
- Settings > General > Diagnostics adds two opt-in tests for slow GPU synchronization: "Wait on the GPU target fence" (60 FPS experimental) and "Wake the completion thread". Both are off by default and recorded in diagnostic reports. [Issue #11](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/11)
- The Windows log lists every gamepad SDL offers, with its VID:PID, to diagnose wireless receivers. [Issue #34](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/34)
- Field of view: Liftoff (Graphics > Display) and F10 (Graphics) set it from 70 % to 150 % of the game's own. F10 changes it while playing.
- Ultrawide: with a TV resolution wider than 16:9, the game keeps its vertical view and shows more at the sides (Hor+). Before, the gameplay camera drew side bars and split screen cropped the top and bottom. Views the game letterboxes at 16:9 keep their bars.
- TV resolution while playing: F10 > Display > TV resolution switches between 1920×1080, 2560×1440, 3840×2160 and the ultrawide sizes for the session. The TV resolution now also works on game update 1.0.5. No recompilation is needed.
- When a wireless receiver or a virtual pad lists a device that sends nothing, the first controller you press takes its player slot, and the log names the controller that moved. [Issue #34](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/34)
- A shader that writes a float colour into an integer render target now writes its bits as the console does, instead of undefined values. [Issue #47](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/47)
- Known limitation: the game produces at most one audio buffer ring (2,048 frames) per game frame. Below about 24 FPS, for example co-op on a Steam Deck, the sound has short gaps. [Issue #36](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/36)
- Audio output attempts to reopen the default device if the backend stops consuming samples or rejects a write. Logs include device format, queue depth and underruns. The reported Bluetooth, cinematic timing and gameplay echo problems remain open.

## Command pool memory on AMD Windows

The preview keeps Vulkan command pool memory at reset on AMD's proprietary Windows driver when the largest device-local heap is at least 6 GiB. Other drivers release that memory by default. Set `NXRT_VK_CB_RELEASE=0` to keep it or `NXRT_VK_CB_RELEASE=1` to release it for an A/B comparison. [PR #37](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/37)

## Updating an existing installation

Compatible v0.1.6 game modules can use the quick update. Liftoff checks the executable build, module fingerprint and runtime contract before reusing compiled code. Installations from v0.1.5 can require the same one-time recompilation introduced in v0.1.6. Existing compatible shader translations can be reused. A changed runtime can rebuild driver pipelines as needed.

## Credits

- **pherrymason** contributed the installation folder fix, NUP preview and cross-platform launcher checks. [PR #25](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/25) · [PR #26](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/26) · [PR #27](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/27)
- **mario841859784** diagnosed and fixed the NUP metadata offset handling. [PR #30](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/30)
- **pherrymason** fixed the save dates. [PR #46](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/46)
- **KingsmanZer0** contributed the in-game FPS settings and Vulkan present overlay. [Issue #23](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/23)
