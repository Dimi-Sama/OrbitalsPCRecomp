# Liftoff v0.1.6.1 release candidate

## Installer and archive support

- Choosing a custom installation folder works on Windows and Linux. Liftoff previews NUP game, publisher and package information and explains when a base game is required.
- Liftoff accepts NUP v1 package metadata in the gap between the table of contents and the blob region. Setup extracts the base package and explains that it leaves bundled updates and DLC out.
- Installation logs record the source method and the main executable build ID. Diagnostic reports include the selected controller icon layout.
- Shader preparation retries interrupted dependency downloads and verifies each download against its pinned digest. The decoder source is cached for offline rebuilds.

## Runtime and settings

- The FPS counter is off by default. Enable it in Liftoff or F10 and choose one of four corners. It counts successful Vulkan presents and works through the shared Windows and X11 present path.
- F10 opens PC Settings on Windows and X11. On a controller, press L + R + Plus. Window mode and size changes revert after 15 seconds unless kept. VSync changes recreate the presentation swapchain.
- The renderer retains occlusion query results when one Vulkan query pool fills. Confirmation of the Deep Matter Caves fix requires a checkpoint run with the game data.
- Audio output attempts to reopen the default device if the backend stops consuming samples or rejects a write. Logs include device format, queue depth and underruns. The reported Bluetooth, cinematic timing and gameplay echo problems remain open.

## Updating an existing installation

Compatible v0.1.6 game modules can use the quick update. Liftoff checks the executable build, module fingerprint and runtime contract before reusing compiled code. Installations from v0.1.5 can require the same one-time recompilation introduced in v0.1.6. Existing compatible shader translations can be reused. A changed runtime can rebuild driver pipelines as needed.

## Credits

- **pherrymason** contributed the installation folder fix, NUP preview and cross-platform launcher checks. [PR #25](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/25) · [PR #26](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/26) · [PR #27](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/27)
- **mario841859784** diagnosed and fixed the NUP metadata offset handling. [PR #30](https://github.com/Dimi-Sama/OrbitalsPCRecomp/pull/30)
- **KingsmanZer0** contributed the in-game FPS settings and Vulkan present overlay. [Issue #23](https://github.com/Dimi-Sama/OrbitalsPCRecomp/issues/23)
