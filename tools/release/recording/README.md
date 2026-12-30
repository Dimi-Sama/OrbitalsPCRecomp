# Recording for the Linux runtime

`nvn-linux.profdata` holds how often each function and branch of the runtime's own graphics code (libnvn) ran while the game was played on a
Steam Deck. `build_kits.sh` gives it to Clang, which then optimizes the busy code for speed. It contains function names and counts, no game
code or game files.

- **Only the Linux release build uses it.** The Windows runtime is built with GCC, which can't read this format.
- **It doesn't have to match exactly.** A function that changed since the recording is built as if there were none. The build lists these
  functions as warnings (`profile-instr-out-of-date`). When busy functions show up there, a new recording is worth it.
- **Clang's version matters:** Zig 0.15.2 contains Clang 20. After an update to a Zig with a newer Clang, check that it still reads the file.

## Make a new one

You need `libclang_rt.profile-x86_64.a` and `llvm-profdata` of Clang 20. Zig doesn't include them. conda-forge has them in
`compiler-rt_linux-64` and `llvm-tools`.

1. Build a runtime that counts:

   ```sh
   NVN_EXTRA="-fprofile-instr-generate" \
   RT_LINK_EXTRA="-Wl,-u,__llvm_profile_runtime /path/to/libclang_rt.profile-x86_64.a" \
   python tools/steamdeck/cross/build.py runtime --out build/recording
   ```

2. Play with it on Linux, with `SWR_ASYNC_SUBMIT=1` (async replay) and `LLVM_PROFILE_FILE=/path/to/recordings/%p.profraw`. The game runs
   slower than usual. Play menus, cutscenes and several levels: code that never ran counts as unimportant. The file is written when the
   game closes normally.
3. Put the recordings together, and replace the file:

   ```sh
   llvm-profdata merge /path/to/recordings/*.profraw -o tools/release/recording/nvn-linux.profdata
   ```

4. Build once with and once without `--nvn-profile`, and compare both on the Deck.

## What the current one contains

Recorded on 2026-12-29 on a Steam Deck LCD with game version 1.0.5, on the code of #137, always with async replay:

- the menus and the scripted co-op route through episode 1
- a short played piece of episodes 2 to 10 in handheld mode (1280x800)
- the start of episodes 2, 5 and 8 without pressing a button, with the short cutscenes of 2 and 8
- episodes 3 and 6 again in TV mode (1920x1080), and once more with `NXRT_VK_SHARE=0`, because other computers copy instead of sharing memory
