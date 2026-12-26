# Button layouts

## Automatic: each player's own buttons

`button_layout=auto` (the default) shows each player the prompts of what they play with: a PlayStation, Xbox or Nintendo controller, or the
keyboard and mouse. A player with both a controller and the keyboard sees the one used last. Prompts already on screen change with it. In LAN
co-op each machine tells the other what its player uses. The code is `runtime/orbitals_prompts.c`; it replaces the hooks described below and
needs no recompilation. `SWR_PROMPT_DEVICES=1,4` fixes the devices for a test (1 PlayStation, 2 Xbox, 3 Nintendo, 4 keyboard).

- A keyboard prompt shows the key of Liftoff's own layout (`keyboard_layout`), not the PC version's. Keys without a picture in the game's files
  are drawn as an empty key with their letter.
- Where the game only has room for a picture (an icon inside a text, the ring around a held button), a letter key keeps the controller's icon.
  So does the left stick, which is four keys.
- The controller drawings of the join screen stay Nintendo ones.
- When the first controller at start is a PlayStation or Xbox one, menus confirm with the bottom button. That is Shift on the keyboard, and the
  keyboard player's prompts say so.

Tests: `python3 -m unittest tests.test_prompts`.

## One layout for both players

Orbitals.ini supports two opt-in settings (restart after changing them):

```ini
button_layout=playstation
button_accept_bottom=1
```

`button_layout` accepts `nintendo`, `xbox`, or `playstation`. Nintendo
installs no button hooks and creates no overlay. `button_accept_bottom` defaults
to `0`; with Xbox or PlayStation, `1` uses bottom accept and right back without
moving jump from the bottom button. Other runtime defaults are unchanged.
Controller drawings on the join screen remain Nintendo; this changes prompts,
not controller artwork. Keyboard prompts are preserved.

## Build and integration

The hooks target game update 1.0.5. Rebuild the runtime **and regenerate the game
code module** with this checkout's `switchrecomp.py`. Both icon lookups use
`CALLDYN`, including tail calls. Before installing the hooks, the runtime verifies
the game build and instruction signatures. The icon hooks also check the module's
`swr_dynamic_calls` export. Liftoff requires a matching module at startup, so
existing installations need a one-time recompilation.

The dedicated `runtime/orbitals_buttons.c` API is independent of gyro. Its private
helper header is compiled by the real-C regression fixtures. The action wrapper
collects bounded, validated icon pairs before calling the game and subsequently
touches only the caller's output slot. Missing, NULL, ambiguous or malformed
replacements retain the original icon. The separate per-key lookup falls back to
the original platform when the selected layout has no usable texture.

Bottom acceptance swaps the checked EKeys accept/back copies after their static
initializer; it does not swap physical face-button input. Enhanced Input redirects
are made identity mappings before the original virtual call, excluding destructors,
with no object reads after that call. A generated Game.ini overlay supplies the PC
UI contexts only when bottom acceptance and a non-Nintendo layout are both enabled.
Selecting Nintendo on restart stops applying that overlay.

Bottom acceptance requires directory-backed RomFS and permission to write the generated
overlay beside the executable. The runtime verifies that the generated `Game.ini`
was mounted before enabling the accept/back and input redirect hooks. With
`romfs.bin` or a failed overlay, it keeps the original button positions and can
still use the selected prompt graphics.

**Limitation:** the redirect wrappers cover shared UObject virtual functions, so
unrelated objects also pay the receiver check. This is the original implementation's
broad hook, not a verified narrow Enhanced Input consumer hook. The observed paths
worked, but that does not prove every future context is covered.

## Evidence and limits

Extracted from `d393b41` on `night/orbitals-20261126`. The original implementation's
`docs/dev4k/BUTTON_LAYOUT.md` records live PlayStation/Xbox prompts, bottom accept,
right back, both players' pause/settings flows, seat exits and bottom-button jumps.
That source also records the unsuccessful controller-artwork experiment; its hook
is excluded here. Historical screenshots and benchmark logs are not distributed
with this extraction.

The source's `docs/dev4k/LAYOUT_BENCH.md` records eight alternating Nintendo/PlayStation
co-op runs: mean FPS differences of approximately +0.14% at 1800p and -0.21% at 2160p,
within repeated-run variation. These are historical results for the original full
runtime, not performance measurements of this branch or evidence of stable 60 FPS.

Asset-free tests exercise real C wrappers and generated A64 caller fixtures,
including fallback, malformed maps, object retirement, preserved registers and
outputs, and bounded trace logging.
Run `python3 -m unittest discover -s tests -p test_button_layout.py -v`.
Set `ORBITALS_MAIN_BIN` to your own decompressed 1.0.5 main.bin to verify the icon
and menu key signatures against the game image. That check skips when the local
file is unavailable. `SWR_ICON_TRACE=1` enables bounded prompt diagnostics.

Review confirmed the default/build-ID guards, capability refusal and destructor
exclusion by inspection (and destructor addresses against the binary). The current
tests do not independently catch removal of each of those installation guards or
the NULL Switch-texture skip; these remain coverage gaps, not live-game validation.
