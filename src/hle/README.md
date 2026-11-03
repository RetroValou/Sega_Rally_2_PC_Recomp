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
- `<stem>_hle.c`: a module's routines and their table (`exe_hle.c`,
  `MGameGL_hle.c`); a DLL's file is linked into that DLL's own object (its
  `BASE_<stem>`), and only a DLL with such a file gets the header (the build's
  `-DSR2_HLE_MODULE_<stem>` keeps the modules' addresses apart: every DLL's are
  `0x1000xxxx`).
- `hle_common.h`: the helpers and the dispatcher `HLE_DISPATCH`. With
  `SR2_GAME_HLE_CHECK` each call runs the routine, puts the machine back, runs
  the lifted code and compares registers, flags, MXCSR, the x87 window, the xmm
  registers and the frames' memory; the lifted result is kept;
  `[hle] <stem> check: N calls, D declined, B differ` in the log (at powers of
  two and every 2^20 calls: the game ends in `_exit`).

Routines: 12 of 20. Each is provisional until the console measures its gain
(TODO.md M6 « Console tests waiting »); one without a gain is removed.

Builds: Linux `make -C platform/linux OUT=../../build/linux_hle GAMEHLE=1`
(`GAMEHLE=check` for the check); the Vita's `FAST=1`
(`scripts/build_vita.py --fast-inaccuracy`). Not with the hot probe, which owns
the same hook.

## The routines

| entry | what it computes | calls | check | gain |
|---|---|---|---|---|
| `exe:0x478390` (with `0x478350` inlined) | the node's first triangle under a point on the x/z plane, or 0: the point in the node's circle (`0x478350`: centre +0x40/+0x48, radius +0x4c, `r² ≥ dx² + dz²`), then for each of the node's triangles (count +0x3c, array +0x38 of 32-byte entries: a vertex base and three 16-bit indices of 32-byte vertices, x +0, z +8) three edge tests by cross products. Its frame: ebp-0x10 the triangles left, -0xc the last verdict, -8/-4 and the first argument's slot the last triangle's vertices. The x87 code goes five deep: st(3)..st(7) zeroed as the lifted pops leave them | 31 a race step; 28.75 % of a race on the console (2026-11-02, before PCR-32), ~2.8 ms a frame now 🔶 | see below | ARM, static: 1 878 instructions, 58 calls, 693 loads/stores lifted (both functions) → 256, 2 `memset`; console ❓ |

| `exe:0x477700` (with `0x479bd0`, a float's `fsqrt`, inlined) | (out, triangle, point): the triangle's normal (B - A) x (A - C), two of A - C's components rounded to float in its frame, stored at out+0xc..+0x14, scaled by 1.0/sqrt(the float |n|²), turned upwards when its y is below the float at 0x4952f4, set to (0, 1, 0) above 1.0; out+8 the point's height over the plane. The x87 code goes six deep: st(2)..st(7) zeroed; flags of the final `add esp, 0x10` | 35 a step 🔶 | 0 differ: arcade more than 268 183 calls, SALU more than 57 941 | ARM, static: 1 980 instructions, 63 calls lifted → 268, 3 |
| `exe:0x4785a0` | (object, to, from): the triangle holding `to`, by a walk from the object's current triangle (+0x30, when it holds `from`): at most 16 triangles, each left by the edge (0-2, 2-1, 1-0; neighbours at +0x10, +0xc, +0x8) the segment crosses with a parameter in [0x4952f4's float, 1.0]; 0 otherwise. The segment's dx/dz rounded to float in its frame; the same three edge tests as `0x478390` (`tri_holds`) | 35 a step 🔶 | 0 differ: arcade more than 176 623 calls, SALU more than 80 827 | — |
| `exe:0x479990` | (x, y, z, &ox, &oy, &oz): the point through the matrix at [0x54de20] (3x3 then the translation at +0x24), each output a float, the x87 sums in the lift's grouping: ox = (z m2 + y m1) + (x m0 + t0), oy alike, oz = (x m6 + t2) + (z m8 + y m7). No flag written | 55 a step 🔶 | 0 differ: arcade more than 153 308 calls, SALU more than 144 798 | — |
| `exe:0x4797b0`, `0x479850`, `0x4798f0` | (angle): the matrix at [0x54de20] turned about one axis by the negated angle (its low 16 bits, an integer, times the float at 0x4cf3b4; cos and sin by libm as the lift's fsincos, stored as floats): columns +4/+8, +0/+8, +0/+4 of each row; the argument's slot keeps the negated value, flags are neg's | 14 a step each 🔶 | 0 differ: arcade more than 38 298 calls each, SALU more than 35 697 | — |
| `MGameGL:0x1000c5f0` | a vertex's packed colour: its normal (+0xc/+0x10/+0x14) dotted with the light direction at [BASE+0x1288c], plus the parameters' +0x34, absolute, minus +0xc, times +0x1c, broadcast, plus four bases, floored by four minima (parameters at [BASE+0x129ac]), three of them converted and packed with +0x30. SSE in `float`; cvtss2si without libm in MXCSR's default mode (`hle_cvt_i32`: all 2^32 floats equal to `sse_cvt_i32`, 27 s on the PC) | 1 460 a frame 🔶 | see below | ARM, static: 479 instructions, 17 calls lifted |
| `MGameGL:0x10003e30` | a sphere (x, y, z, radius) through the matrix at [BASE+0x12c68], stored with its radius at [BASE+0x1292c]; 0 when its near z is at or past the third argument or its far z at or before the near distance [BASE+0x128e0]; else `0x10003bf0` on it. ret 0xc | 1 010 a frame 🔶 | see below | — |
| `MGameGL:0x10003bf0` | ecx a view-space sphere: 0 outside one of the four side planes (two floats each at [BASE+0x1289c], [+0x128a0], [+0x12898], [+0x12894], chosen by the sign of x and y against BASE+0x12940), else 2 if it crosses the near distance, 1 if not; `comiss` flags as the lift packs them | (in `0x10003e30`) | see below | — |
| `MGameGL:0x1000c850` | `0x1000c5f0` (esi) stored at edi+0x10, 0 at edi+0x14 | 1 410 a frame 🔶 | see below | ARM, static: 239 instructions, 6 calls lifted |
| `Title:0x10131000` | not the game's code: sr2-patcher's `.bg` row copy (bgrow.asm, MIT, in Title.dll's `.sr2` section), the title picture's 640x480 rows into the locked back buffer: at the surface's width a copy (16 bits) or each 565 pixel expanded to XRGB8888, the high bits repeated in the low ones (32 bits; the lifted code calls 0x10131622 per pixel); another width (the composite with side bars) declined. Leaves the pushes' and the last call's stack slots, ebp the rows left, ebx past the row, flags of `add ebx, eax` | ~480 a title frame, ~308 000 calls of 0x10131622 behind them; the title at 5.7 frames/s on the console, 70 % of core 0 there (hot probe run7) | menus: more than 131 072 calls, 0 declined, 0 differ; GAMEHLE=1 menus 9/9 shots and trace equal | console ❓ |

Check of `0x478390` (2026-11-03, `GAMEHLE=check` with the Vita's lift options):
probe 8 192 calls, arcade more than 262 144, SALU more than 131 072: 0 declined,
0 differ. With `GAMEHLE=1`: the traces of arcade, SALU and menus equal to the exact
build's (`traces/gc_*`).

Check of the MGameGL pair (2026-11-03, with `sse_cvt_i32` first): probe more than
1 048 576 calls, arcade more than 20 971 520, SALU more than 17 825 792: 0 differ.

All five with `hle_cvt_i32` (2026-11-03, `GAMEHLE=check`; the log's counts are per
routine): arcade 42 991 616 calls, SALU 97 517 568 (`0x10003e30` 20.7 M and 76.8 M,
`0x1000c850` 14.5 M and 18.4 M, `0x10003bf0` 1.0 M and 2.1 M, `0x1000c5f0` alone
6.7 M and 0.2 M; `0x478390` as above): 0 declined, 0 differ. With `GAMEHLE=1`: the
traces of arcade, SALU and menus equal to the exact build's and every shot equal
(5/5, 5/5, 9/9).
