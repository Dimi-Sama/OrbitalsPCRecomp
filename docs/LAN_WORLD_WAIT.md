# Experimental game and story movie wait

This mode extends [native LAN](NATIVE_LAN.md) with automatic story and loading waits in the Vulkan runtime. Use the same **Playback update** on both PCs. The [controls-only test](LAN_TRANSITIONS.md) remains available separately. Normal starts and offline split-screen have no coordinated waits.

## Try it on two PCs

**[Use the lobby browser](LAN_LOBBIES.md)** for automatic pairing and a joint countdown. Choose **H** on the host and **J** on the other PC instead of the manual entry in step 2.

1. Use matching Orbitals 1.0.5 Full builds and the same updated runtime and launcher on both PCs. Back up saves before testing a progression change. For the Windows update, extract it beside `Start Orbitals Dev.cmd` and open `Test World Wait.cmd`. In a source checkout with a built game, run the command below on both PCs.
2. Choose **5** on the host and **4** on the other PC. Enter the other machine's IPv4 address and the same private key as usual. Wait for both title screens, then choose **Play Local** in each game. The connected lobby should show **Play Online**. Start from the host.
3. Leave the first movie unskipped for 15 seconds. Compare its opening shots and dialogue. Check whether either character can move before both screens finish loading, then try a checkpoint restart and a level change. Repeat with the other PC hosting. Record any difference in the first visible action and listen for skipped dialogue.
4. Exit normally, leaving the launchers open until they write both reports in `games/Orbitals/LAN Reports`. No F9 or F12 is needed. Keep both files. Local timestamps start independently, so compare paired IDs and elapsed durations. Check for a queue overflow, a cancellation or a missed movie. A release message alone cannot establish that the same game frame was displayed.

```sh
python -B tools/native_lan/launch.py menu --frames smooth --wait-world
```

Return to ordinary LAN by using the original launcher or omitting the flag. The Windows update keeps the original executable and reuses the existing game, saves and shader cache. Use **R** for optional 1920×1200.

## What waits

Both peers must exchange game traffic and observe overlapping loading cards. Only authenticated type 5 status messages with matching mode versions are eligible. Status version 3 carries a story number in byte 2, a first-draw flag in byte 3, a local card ID and the associated remote ID. Status version 1 is reserved for controls only. The lobby version was also advanced to keep older launchers out of this pairing mode. A peer cannot initiate a local pause on its own.

* During a paired card, the first read of a recognized `BK2_Orbitals_Snn_Animatics.bk2` story file can stop before returning the movie data. It resumes when the peer requests the same movie or has already cleared the paired card. The game may need to read that file to finish loading. Waiting for both cards to disappear before allowing those reads could block both games.
* The Vulkan replay code already recognizes the Bink output shader. Once armed by a paired story read, the next such draw marks the following presentation for a wait. The present worker waits outside the GPU and present queue locks. The game clock and guest audio queue pause while the peer catches up. This hold ends when the peer signals the matching draw or has already become ready. An eight-second limit protects the present worker if either side misses the signal.
* A movie can start drawing while the loading overlay is still visible. The two events stay independent. When the card disappears, the faster game waits again. If the card clears before the expected draw, allow up to six seconds for the decoder before falling back to the card signal. The host releases after both report ready and acknowledge the pairing. The joining game waits for that release. Active peers repeat snapshots every 150 ms. None of these waits needs a guest socket read to unblock.
* Guest threads stop cooperatively at timer reads and system calls. The game clock and movie end timers exclude the wait. The audio worker sends silence while preserving its software queue. The front end pumps networking on wall time, and already submitted GPU work can drain. A busy socket can grow from 64 to 1,024 datagrams during a hold. Check the reports for drops.
* The faster PC waits up to **120 seconds per pause**. There is also a **180-second total limit** from detection of the local loading card. This includes loading time and both pauses. For example, if the card clears after 100 seconds, the game can wait another 80 seconds. The earlier deadline applies even if the network pump stalls. A successful match releases the game immediately.
* A long pause can stop the renderer from presenting new frames. This mode keeps the confirmed card across that gap and still requires two fresh observations before declaring that the card cleared. The controls-only mode retains its shorter limits.
* Both endpoints must continue to send status while loading. Four seconds without fresh peer status, a mismatched story, disconnect, lost observation or a changed pairing cancels the wait. The game can continue separately after cancellation. If the session diverges, return to the lobby and retry.

A still picture during a hold is expected. A paired card exit is a visible marker, not an Unreal map-ready callback. Prefetching, a delayed GPU readback, queued audio or video and packet latency can shift the start. There is no rollback or continuous clock correction. Unmatched loads, startup movies, UI and unrelated movie paths do not trigger the movie wait. In-engine scenes can benefit from the card exit wait only.

## Leaving the game

A return to the main menu can leave the host process and LAN transport alive. After observed gameplay on a released transition, the host requires the existing menu-only camera signal, a responsive transport, no active transition, at least a second without a gameplay send on UDP 7777 and then 3.5 seconds of continuous confirmation. The host repeats an authenticated end message every 250 ms. A normal host window close also sends a session goodbye. The joining game releases any hold, waits 1.5 seconds and follows its standard window-close cleanup. The launcher collects the report. A client leaving does not close the host.

This menu check is a heuristic. A host that keeps sending gameplay traffic in the menu may need to close its window. A cable or Wi-Fi drop alone cannot request application exit. For another session, close the host game and open a fresh lobby.

The reports include movie request, first draw queued, first present submitted, fallback, timeout and session-end events. Presentation means the swapchain submission succeeded. The movie may still be behind an overlay, and the report does not measure display latency or sound. Compare events relative to the paired release on each machine.

## Reproduce the build and checks

Use the project dependencies, including Python, MinGW-w64 GCC, Vulkan headers and glslang on PATH. The patch includes the controls-only changes and applies directly to upstream dev at `42a1cc0`. Use a clean checkout or the included source ZIP.

```powershell
python -B tools/build_nvn.py --jobs 3
$env:RT_EXTRA = '-DSWR_LAN_TEST_SIDECAR'
python -B -c "import switchrecomp as s; s.build_runtime('x86_64-w64-mingw32-gcc','build/Orbitals_Wait.exe',True,'win32',print)"
Remove-Item Env:RT_EXTRA
python -B tests/native_lan/test_native_lan.py -v
```

For the Windows side-by-side build, place the executable in `games/Orbitals` alongside the installed game. Run the command under **Try it on two PCs** after setting `$env:SWR_LAN_TEST_SIDECAR = '1'` in that PowerShell session. The Windows update includes a separate launcher with this setting. A standard runtime build uses the normal game name and needs no sidecar variable. Set `ORBITALS_LAN_TEST_EXE` to the path to an installed updated runtime with its matching module and data to include the optional SDK test. See [the test guide](LAN_TRANSITIONS.md#reproduce-the-checks) for Linux prerequisites.

## Playback update evidence

The 1.0.5 Full Windows reports from December 13 recorded load 3 release at 278.81 and 278.84 seconds on separate process clocks. The earlier runtime had no first-presentation marker. The player saw the desktop start late. The host returned to the menu and the client stayed on a loading screen until closed manually.

With the new runtime, a diagnostic local split-screen sequence ran against a delayed test peer. The S01 read held for 968 ms, the first draw for 1,720 ms and the card exit for 1,395 ms. All three holds kept the guest clock fixed in the samples. The first present was submitted after the draw wait, and the opening movie was visible after the loading screen cleared. The result demonstrates separate waits on one machine. It does not measure when two physical displays show the same frame.

The Windows automated suite passed 53 tests, including late draw, draw before visible fade, missing draw and host session-end handling. Recheck the first visible shot, first line of dialogue and host menu exit with the updated build on both PCs. The Windows package contains a source snapshot and a patch against upstream dev at `42a1cc0`.

## Earlier HDD build evidence and remaining tests

Windows x64, Full 1.0.5, build ID `d6efcc0a51c1c792e1a83d986077ce97`. All 39 automated checks passed, including the installed SDK test. A pair of Windows runtimes passed the SDK datagram check on loopback. The two-process fixture changed which side finished first and simulated a parked guest during both waits. Synthetic clock tests checked release at 119,999 ms, cancellation at 120,000 ms, the 180-second total limit, a 120-second presentation gap and peer status expiry.

One instrumented game ran a scripted local split-screen start with a delayed test peer. The diagnostic runtime established its test session with the SDK probe and recorded the game clock and frame number during waits. With long waits enabled, the S01 read paused for 20,028 ms at frame 5389. The game paused again for 24,047 ms at frame 5413. The combined loading time was 52,432 ms. Both counters stayed fixed at every sample within each hold. The opening movie was visible after release. Audio was muted for this run. The shipped runtime excludes that diagnostic setup.

Two full games on separate machines still need to verify these waits, dialogue, subsequent checkpoints and any networking timeouts. There is no Windows–Linux or VPN gameplay result for this mode yet.
