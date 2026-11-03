# src/hle — the game's hot routines as C (fast-inaccuracy builds only)

rules.md « Game HLE », docs/design.md D13 (owner, 2026-11-03, on the model of
daytona-arcade-recomp's coprocessor HLE): at most **20** routines; compiled only
into the fast-inaccuracy builds; each checked call by call against its lifted
code before it ships, and kept only with a measured gain. Written from what each
routine computes; no instruction of the game is copied here.

- `game_hle.h`: forced into the exe's lift (`-include`) with `SR2_GAME_HLE`. It
  defines pcrecomp's entry hook `RECOMP_ENTER_EXTRA(va)`: for an address of the
  list (`SR2_HLE_EXE_HAS`) the machine goes to `sr2_hle_exe()`, which runs the
  routine and returns 1 (the lifted function returns at once), or declines (0)
  and the lifted code runs. `va` is a constant in every lifted function, so the
  test folds away in all the others.
- `exe_hle.c`: the exe's routines. With `SR2_GAME_HLE_CHECK` each call runs the
  routine, puts the machine back, runs the lifted code and compares registers,
  flags, the x87 window and the frames' memory; the lifted result is kept;
  `[hle] exe check: N calls, D declined, B differ` in the log (at powers of two
  and every 2^20 calls: the game ends in `_exit`).

Builds: Linux `make -C platform/linux OUT=../../build/linux_hle GAMEHLE=1`
(`GAMEHLE=check` for the check); the Vita's `FAST=1`
(`scripts/build_vita.py --fast-inaccuracy`). Not with the hot probe, which owns
the same hook.

## The routines

| entry | what it computes | calls | check | gain |
|---|---|---|---|---|
| `exe:0x478390` (with `0x478350` inlined) | the node's first triangle under a point on the x/z plane, or 0: the point in the node's circle (`0x478350`: centre +0x40/+0x48, radius +0x4c, `r² ≥ dx² + dz²`), then for each of the node's triangles (count +0x3c, array +0x38 of 32-byte entries: a vertex base and three 16-bit indices of 32-byte vertices, x +0, z +8) three edge tests by cross products. Its frame: ebp-0x10 the triangles left, -0xc the last verdict, -8/-4 and the first argument's slot the last triangle's vertices. The x87 code goes five deep: st(3)..st(7) zeroed as the lifted pops leave them | 31 a race step; 28.75 % of a race on the console (2026-11-02, before PCR-32), ~2.8 ms a frame now 🔶 | see below | ARM, static: 1 878 instructions, 58 calls, 693 loads/stores lifted (both functions) → 256, 2 `memset`; console ❓ |

Check of `0x478390` (2026-11-03, `GAMEHLE=check` with the Vita's lift options):
probe 8 192 calls, arcade more than 262 144, SALU more than 131 072: 0 declined,
0 differ. With `GAMEHLE=1`: the traces of arcade, SALU and menus equal to the exact
build's (`traces/gc_*`).
