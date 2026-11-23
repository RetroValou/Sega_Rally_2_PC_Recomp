# The game's text fields and the PS Vita's keyboard (exe 0x47ecd0)

Owner, 2026-11-20 (TODO.md « The PS Vita's on-screen keyboard where the game asks for text »).
Not a Game HLE routine: an `[[outside]]` entry of `analysis/hle/registry.toml`, not counted, not in
check builds (`src/hle/exe/textentry.c`; the platform side `platform/vita/screens/ime.c`).

## What the game does

- The input object (exe vtable `0x4a158c`) has at `+0x48` the function `0x47ecd0`, which returns
  `[this+0x128]` ✅ (lifted code read, generated/pcrecomp).
- `[this+0x128]` is made by the keyboard update `0x47f5c0` once a frame ✅ (same): the index of the
  first key down in a 39-entry table of DirectInput keys at `0x4cfef8`, edge-detected against the
  last index `[this+0x12c]` (a key held gives one index; a frame without a key resets it), -1 when
  none. The table, read on the patched exe (2026-11-20): indices 0-25 the keys A-Z, 26-35 the keys
  0-9 (0 first), 36 « . », 37 BACKSPACE, 38 RETURN ✅ (DirectInput's own codes for those keys).
- ReplayGallery's name field (`0x10001b50`, a state machine, `this+0x28` the text, `+0x18` its
  length, `+0x14` the most) asks `+0x48` in its waiting state each frame ✅ (Ghidra, patched DLL): an
  index under 37 appends the character set's letter (`A-Z0-9.`, a string of the DLL) and plays a
  short animation (the alpha `+0x20` up by 0x20 a frame to 0x100: 8 frames without reading); 37
  removes the last letter (or cancels when empty); 38 confirms. The name saves as `<name>.SR2`
  (`0x10005340`).
- Who asks `+0x48`: no scenario of the PC (arcade, arcade_v2, champ10_1, attract, SALU's replay:
  hot probes traces/lay_*, 0 calls) nor the console's run75 probe ✅. The exe's own text field
  (`0x41fe20`, WM_CHAR, `0x4d3d1c`) serves the network screens (IP, phone, MPDATA.DAT) ✅ (strings
  of 0x436000-0x43e100): M7, left alone.

## What the port does

`0x47ecd0`'s entry calls `hal_text_wanted()` and declines (the lifted code runs): the game's state
does not change (menus trace and shots equal, 2026-11-20, traces/ime_menus). The PS Vita opens its
keyboard dialog while asks go on, and types the confirmed text as keys: each key down for two reads
then up for ten (past the animation), then RETURN. Lower case raised; characters outside `A-Z0-9.`
dropped. Cancel types nothing. The pad is hidden from the game while the dialog is open.
❓ Whether the field starts empty (the widget's reset `0x100019d0`, not read): if it keeps an older
name, the typed letters are added to it.
