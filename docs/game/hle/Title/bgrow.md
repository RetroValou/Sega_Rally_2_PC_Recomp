# sr2-patcher's `.bg` row copy (Title)

What the routines compute ([how to read these pages](../README.md)).

Not the game's code: bgrow.asm of sr2-patcher (MIT) in Title.dll's `.sr2` section.

## `Title:0x10131000` — `patcher_bg_row_copy`

**Computes** ✅: not the game's code: sr2-patcher's `.bg` row copy (bgrow.asm, MIT, in Title.dll's `.sr2` section), the title picture's 640x480 rows into the locked back buffer: at the surface's width a copy (16 bits) or each 565 pixel expanded to XRGB8888, the high bits repeated in the low ones (32 bits; the lifted code calls 0x10131622 per pixel); another width (the composite with side bars) declined. Leaves the pushes' and the last call's stack slots, ebp the rows left, ebx past the row, flags of `add ebx, eax`

**Calls**: ~480 a title frame, ~308 000 calls of 0x10131622 behind them; the title at 5.7 frames/s on the console, 70 % of core 0 there (hot probe run7)

**Check** ✅: menus: more than 131 072 calls, 0 declined, 0 differ; GAMEHLE=1 menus 9/9 shots and trace equal

**Gain**: console ❓
