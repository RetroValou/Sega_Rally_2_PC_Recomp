# src/hle — the target's hot routines as C (fast-inaccuracy builds only)

rules.md « Game HLE » and « Readable layer », docs/design.md D13 and D15 (owner,
2026-11-03, on the model of daytona-arcade-recomp's coprocessor HLE; the cap 20,
then 30 and 50 on 2026-11-05, **80** since 2026-11-09, sr2-patcher's code in the
target counted like the game's): compiled only into the fast-inaccuracy builds;
each checked call by call against its lifted code before it ships, and kept
unless the console measures it slower (owner, 2026-11-06: a small or
unmeasurable gain is enough). Written from what each routine computes; no
instruction of the game is copied here. The list is `analysis/hle/registry.toml`.

- `game_hle.h`: forced into each module's lift (`-include`) with `SR2_GAME_HLE`.
  It defines pcrecomp's entry hook `RECOMP_ENTER_EXTRA(va)`: for an address of
  the module's list (`SR2_HLE_HAS`) the machine goes to the module's dispatcher
  (`sr2_hle_exe()`, `sr2_hle_MGameGL()`, ...), which runs the routine and
  returns 1 (the lifted function returns at once), or declines (0) and the
  lifted code runs. `va` is a constant in every lifted function, so the test
  folds away in all the others.
- `<stem>_hle.c`: a module's table and dispatcher; it includes the module's
  files `<stem>/*` (« Files » below): **one translation unit per module**
  (owner, 2026-11-09). A DLL's file is linked into that DLL's own object (its
  `BASE_<stem>`), and only a DLL with such a file gets the header (the build's
  `-DSR2_HLE_MODULE_<stem>` keeps the modules' addresses apart: every DLL's are
  `0x1000xxxx`).
- `hle_common.h`: the helpers and the dispatcher `HLE_DISPATCH`. With
  `SR2_GAME_HLE_CHECK` each call runs the routine, puts the machine back, runs
  the lifted code and compares registers, flags, MXCSR, the x87 window, the xmm
  registers and the frames' memory; the lifted result is kept;
  `[hle] <stem> check: N calls, D declined, B differ` in the log (at powers of
  two and every 2^20 calls: the game ends in `_exit`), per routine `calls/differ`
  and, when some differ in ecx alone, `(ecx only N)` (the draw counter of a
  routine whose device call the check runs twice, 0x1000d440 / 0x1000db40).

Routines: 32 of 50. Each is provisional until the console measures its gain
(TODO.md « NEXT SESSION »); one is removed only when it makes the game slower
(rules.md « Game HLE », owner 2026-11-06).

Builds: Linux `make -C platform/linux OUT=../../build/linux_hle GAMEHLE=1`
(`GAMEHLE=check` for the check); the Vita's `FAST=1`
(`scripts/build_vita.py --fast-inaccuracy`). The hot probe builds with them
(`--hotprobe --fast-inaccuracy`: `SR2_HLE_AFTER_PROBE`, the probe's entry first).

## Files

One folder per module, one file per subsystem, named as the readable kernels
of `src/game/` will be (D15: `src/hle/exe/terrain.c` ↔ `src/game/terrain.c`).
The subsystem files are included by their module's `<stem>_hle.c` in the order
of their dependencies and never compiled alone: everything stays `static`, the
compiler sees what it saw before the split (2026-11-09: every object of the
nine Linux and Vita configurations identical function by function, code and
data, to the single-file build's).

| file | what |
|---|---|
| `hle_common.h` | machine helpers, the dispatcher, the check |
| `gfx_native.h` | what the HLE and src/dx6 share (D14 paths, direct calls) |
| `exe/exe_shim.h` | guest calls, kept indirect-call targets, flags, the inlined vector helpers |
| `exe/terrain.c` | the ground under a point: 0x478390, 0x4785a0, 0x477700 |
| `exe/matrix.c` | the matrix at [0x54de20]: 0x479990, 0x4797b0, 0x479850, 0x4798f0 |
| `exe/visibility.c` | the scene list's and an object's sphere tests and draws: 0x452570, 0x452af0, 0x45e2f0 |
| `exe/bg.c` | sr2-patcher's bgrow by the native `.bg` picture (D14, not counted) |
| `exe/crt.c` | the library's floor 0x488a77; __ftol and floor calls |
| `exe/grid.c` | the 8-unit grid passes: 0x454360, 0x454500, 0x4547b0 |
| `exe/objects.c` | per-object scene work: 0x45d4a0, 0x46cfc0 |
| `exe/fade.c` | vertex colours: 0x491670, 0x4810b0 |
| `exe/sprites.c` | screen-space sprites: 0x454cf0 |
| `MGameGL/gl_shim.h` | the SSE helpers |
| `MGameGL/lighting.c` | vertex lighting: 0x1000c5f0, c850, c870, c700, c2d0 (and c810, c830, c840 reached from the vertex loop) |
| `MGameGL/cull.c` | a sphere's visibility: 0x10003e30, 0x10003bf0, the batch |
| `MGameGL/lighting_defer.c` | the vertex loop's lighting on the render thread (D14) |
| `MGameGL/mesh.c` | meshes: 0x1000cce0, 0x1000d440, 0x1000db40 |
| `MGameGL/widescreen.c` | sr2-patcher's projection 0x10003a80 |
| `MGameD3D/draw.c` | sr2-patcher's indexed-draw hook 0x10005170 |
| `MGInput/pad.c` | an input action's update 0x10008630 |
| `Title/bgrow.c` | sr2-patcher's `.bg` row copy 0x10131000 |

A new routine goes in its subsystem's file (a new file for a new subsystem,
included by `<stem>_hle.c`), its entry in the module's `hle_table` and in the
registry.

## The routines

| entry | what it computes | calls | check | gain |
|---|---|---|---|---|
| `exe:0x478390` (with `0x478350` inlined) | the node's first triangle under a point on the x/z plane, or 0: the point in the node's circle (`0x478350`: centre +0x40/+0x48, radius +0x4c, `r² ≥ dx² + dz²`), then for each of the node's triangles (count +0x3c, array +0x38 of 32-byte entries: a vertex base and three 16-bit indices of 32-byte vertices, x +0, z +8) three edge tests by cross products. Its frame: ebp-0x10 the triangles left, -0xc the last verdict, -8/-4 and the first argument's slot the last triangle's vertices. The x87 code goes five deep: st(3)..st(7) zeroed as the lifted pops leave them | 31 a race step; 28.75 % of a race on the console (2026-11-02, before PCR-32), ~2.8 ms a frame now 🔶 | see below | ARM, static: 1 878 instructions, 58 calls, 693 loads/stores lifted (both functions) → 256, 2 `memset`; console ❓ |

| `exe:0x452570` | (ecx the scene list, mode), once a frame: the list's entries with a model through 0x452af0 (its routine called directly, not through the dispatch), counted; none, nothing more; else the draw's float (0.8) and flags from [0x50b108], the device's +0x28 (0), `0x46d240` (thiscall [0x50b110]: the list's +8, the float, [0x505200], the flags, the count), +0x28 again. ret 4, the pushed ecx slot holding the float (2026-11-05, fast builds and check builds: when the device's +0x100 is MGameGL's lifted test and the table cannot overlap what the loop reads, every entry but the last tested gets only MGameGL's verdict, `e30_verdict`, the same float operations with comiss as C compares, and its table slot; the last runs the whole way, so registers, flags, xmm, frames and the scratch are the lifted loop's; 0x10003bf0's return slot written when an earlier test reached it; the table touched as one block, so the check compares it) | 1 a frame, its loop 1 420 calls (console run7: 0.84 ms own, 4.15 incl) | arcade 12 874 calls, SALU 8 490: 0 differ; GAMEHLE=1 arcade, SALU traces equal and shots 0 px (2026-11-04) | check with the loop in one go (2026-11-05): arcade 12 568 calls, SALU 7 501, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 |
| `exe:0x452af0` | (ecx an entry, index): the entry's sphere tested by the 3D device's method +0x100 (MGameGL `0x10003e30`, far 75.0), called as the lifted code calls it but with the indirect call's target looked up once and kept while the modules stay as they are (`sr2_modules_gen`, platform/common/modules.c); when the method is MGameGL's lifted 0x10003e30 its routine is called straight away (published by MGameGL_hle.c, gfx_native.h `SR2_HLE_DIRECT`; not in check builds), without the lifted entry and the module's dispatcher (2026-11-05: probe, menus, arcade, SALU traces and shots equal, gate 1); visible, the entry's +0x10 into the table at [0x4d6a40]+8 at the index, else 0. ret 4 | ~1 420 a race frame (console run7: 2.27 ms own) | arcade 18.8 M calls, SALU 75.9 M: 0 differ; GAMEHLE=1 probe, arcade, SALU, menus shots and traces equal | — |
| `exe:0x477700` (with `0x479bd0`, a float's `fsqrt`, inlined) | (out, triangle, point): the triangle's normal (B - A) x (A - C), two of A - C's components rounded to float in its frame, stored at out+0xc..+0x14, scaled by 1.0/sqrt(the float |n|²), turned upwards when its y is below the float at 0x4952f4, set to (0, 1, 0) above 1.0; out+8 the point's height over the plane. The x87 code goes six deep: st(2)..st(7) zeroed; flags of the final `add esp, 0x10` | 35 a step 🔶 | 0 differ: arcade more than 268 183 calls, SALU more than 57 941 | ARM, static: 1 980 instructions, 63 calls lifted → 268, 3 |
| `exe:0x4785a0` | (object, to, from): the triangle holding `to`, by a walk from the object's current triangle (+0x30, when it holds `from`): at most 16 triangles, each left by the edge (0-2, 2-1, 1-0; neighbours at +0x10, +0xc, +0x8) the segment crosses with a parameter in [0x4952f4's float, 1.0]; 0 otherwise. The segment's dx/dz rounded to float in its frame; the same three edge tests as `0x478390` (`tri_holds`) | 35 a step 🔶 | 0 differ: arcade more than 176 623 calls, SALU more than 80 827 | — |
| `exe:0x479990` | (x, y, z, &ox, &oy, &oz): the point through the matrix at [0x54de20] (3x3 then the translation at +0x24), each output a float, the x87 sums in the lift's grouping: ox = (z m2 + y m1) + (x m0 + t0), oy alike, oz = (x m6 + t2) + (z m8 + y m7). No flag written | 55 a step 🔶 | 0 differ: arcade more than 153 308 calls, SALU more than 144 798 | — |
| `exe:0x454360` (with `0x46b730`, `0x46b6f0` and `__ftol` 0x488630 inlined; the floor through its routine) | (out, q, p), stdcall ret 0xc: a point of the pass 0x454500 put on an 8-unit grid: d = q - p, v = d + (80000, 80000, 80000) (SSE, xmm0-2 the add's), per axis f = v - floor(v) (x87), i = __ftol(v + c) & 7 (c the float at 0x49acd0), out = (float)((i - c) + f). Every stack slot of the function and its callees in their order, the x87 pushes and pops, eax the last `& 7`, edx the last __ftol's high word, ecx the last floor's, the flags of the final `add esp, 0x30` | ~230 a call of 0x454500, 0.3 calls a frame: the first cause of the slow frames in console run20 | check arcade 884 954 calls, 0 declined, 0 differ (SALU's course has none); GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 (2026-11-05) | console ❓ |
| `exe:0x488a77` (the library's floor, with `_ctrlfp` 0x48bca8 and `__frnd` 0x48bb35 inlined) | (double at [esp+4]) -> st0: the control word set from [0x4d0430] (0x173f, round down) under mask 0xffff, the value through frndint, compared with the argument, the old control word put back. Everything in the lifted code's order: the three frames' stack slots, the x87 pushes and pops, eax the word the second `_ctrlfp` found (sign-extended), ecx the word it wrote, the flags of its `or`. Declined: a NaN or infinity, an inexact result with the precision exception unmasked | ~220 a race frame (console run15: 0.61 ms with its callees) | arcade 2 131 628 calls, SALU 60 516: 0 declined, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 (2026-11-05) | console ❓ |
| `exe:0x4797b0`, `0x479850`, `0x4798f0` | (angle): the matrix at [0x54de20] turned about one axis by the negated angle (its low 16 bits, an integer, times the float at 0x4cf3b4; cos and sin by libm as the lift's fsincos, stored as floats): columns +4/+8, +0/+8, +0/+4 of each row; the argument's slot keeps the negated value, flags are neg's | 14 a step each 🔶 | 0 differ: arcade more than 38 298 calls each, SALU more than 35 697 | — |
| `MGameGL:0x1000c5f0` | a vertex's packed colour: its normal (+0xc/+0x10/+0x14) dotted with the light direction at [BASE+0x1288c], plus the parameters' +0x34, absolute, minus +0xc, times +0x1c, broadcast, plus four bases, floored by four minima (parameters at [BASE+0x129ac]), three of them converted and packed with +0x30. SSE in `float`; cvtss2si without libm in MXCSR's default mode (`hle_cvt_i32`: all 2^32 floats equal to `sse_cvt_i32`, 27 s on the PC) | 1 460 a frame 🔶 | see below | ARM, static: 479 instructions, 17 calls lifted |
| `MGameGL:0x10003e30` | a sphere (x, y, z, radius) through the matrix at [BASE+0x12c68], stored with its radius at [BASE+0x1292c]; 0 when its near z is at or past the third argument or its far z at or before the near distance [BASE+0x128e0]; else `0x10003bf0` on it. ret 0xc | 1 010 a frame 🔶 | see below | — |
| `MGameGL:0x10003bf0` | ecx a view-space sphere: 0 outside one of the four side planes (two floats each at [BASE+0x1289c], [+0x128a0], [+0x12898], [+0x12894], chosen by the sign of x and y against BASE+0x12940), else 2 if it crosses the near distance, 1 if not; `comiss` flags as the lift packs them | (in `0x10003e30`) | see below | — |
| `MGameGL:0x1000c850` | `0x1000c5f0` (esi) stored at edi+0x10, 0 at edi+0x14 | 1 410 a frame 🔶 | see below | ARM, static: 239 instructions, 6 calls lifted |
| `MGameGL:0x1000c2d0` | the point lights (esi the source vertex, edi the copy): with [BASE+0x12954] the normal through the 3x3 at [BASE+0x12c68] into [BASE+0x12960]; the position through the matrix; per light (64 bytes from [BASE+0x12964], [BASE+0x1295c] of them; flags +0x1c) its weight at +0x38: 1 - k d² under the range, inside the cone (bit 8), times 1 - dot·rsqrtss(d²) when facing (bit 4); when one is lit the two colours (+0x10, +0x14) get each light's colour times its weight added, clamped, stored. Declines a light count of 0 (the lifted loop would run 2^32 times) | ~870 a race frame (console run7: 0.94 ms) | see below | — |
| `MGameGL:0x1000c870` | `0x1000c5f0`'s colour at edi+0x10, 0 at +0x14, then `0x1000c2d0` | ~530 a frame (0.40 ms) | see below | — |
| `MGameGL:0x1000cce0` | the vertex loop: each vertex's 24 bytes copied to the output array at [BASE+0x12920], then the lighting routine at [BASE+0x129e8]; run here only when that is `0x1000c850`, `0x1000c870` or `0x1000c810` (copy the two colours, then `0x1000c2d0`), called natively instead of through the indirect call's dispatch; any other declined | 21 a frame, ~1 400 lighting calls behind them (2.21 ms own) | see below | — |
| `MGameGL:0x1000db40` | (this, mesh) stdcall 8: the device [0x1001274c]'s +0x148 (device, the matrix [0x10012c68]), then the mesh by its type (+0x18): 0xa 0x1000d440 (its routine called straight away, not in check builds), 0xb 0x1000d320, 1 0x1000d1f0, else 0x1000d290. ebp at sp-4, the method's arguments at sp-0x14, the mesh 8 below the method's esp; registers as the callees leave them, eax the mesh and edx its type at the draw's call, the flags of the last `add esp, 8` | ~135 a race frame, ~210 in the slow frames (run29); own ~0.18 ms | check (2026-11-05): arcade 2.37 M, SALU 2.01 M calls; the differences printed are all ecx off by one (a per-draw count the check's double run increments twice: 0x1000d440 shows the same since its callee runs twice); GAMEHLE=1 probe, menus, arcade, SALU traces equal to the exact build's, gate 1; arcade 1280x720 full shots identical | console ❓ |
| `exe:0x46cfc0` | (ecx an object, list, count, a third argument) thiscall ret 0xc: [this+0x214] = 0, [this+0x9a80] = -1, then per 20-byte entry: an item with +0xc not -1 and bit 8 in [[this+0x18] + 4 * it] to 0x46d8f0, any other to 0x46cdd0, [this+8]'s +0x20 (it, entry+4), 0x4810b0 (thiscall arg 3) and [this]'s +0x64 (it, [item]); the count's slot decremented (dec: the callee's carry kept); then 0x46cec0. Registers at each call as the lifted code has them, read back from the callees | 1 a race frame, its loop per object; own ~0.16 ms | check: arcade 9 560, SALU 7 164 calls, 0 differ; GAMEHLE=1 traces as above | console ❓ |
| `exe:0x45e2f0` | (ecx an object) thiscall, a method (0x49db90): [this+0x5c] = [[this+0xc]+0x1c]; the device [0x50b114]'s +0x100 on the sphere this+0x50, far 10000.0 (MGameGL's sphere test, its routine straight away as from 0x452af0); visible: +0x90, +0xa0 (this+0x10), 0x46cef0 (thiscall [0x50b110], [this+0xc]), +0x98 | ~30 a race frame | check: arcade 278 960, SALU 540 138 calls, 0 differ; GAMEHLE=1 traces as above | console ❓ |
| `MGameGL:0x1000c700` | (vertex, out) cdecl: c5f0's colour at out+0x10 and a second term (normal · [BASE+0x12880] + BASE+0x113d0's float, × the parameters' +0x2c, + their +0x20's four, floored by BASE+0x129d0's four, packed) at out+0x14; xmm0-2 and xmm4-6 as left by the lifted code. With it 0x1000cce0's routine takes the kinds 0x1000c830 (c700) and 0x1000c840 (c700, then c2d0), and in fast builds defers them to the draw (core 1; the GPU's shader does not take the second term) | 887 a frame in the 10-year championship (2026-11-05, console up to 6.3 ms a frame) | check champ10_1 580 563 calls (per-routine count: see below); GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical | console ❓ |
| `exe:0x491670` | (c0, c1, t) cdecl: the RGB fields' difference × t (cvtsi2ss, cvtss2si) added to c0's; pure | ~1 000 a frame (championship) | check: champ10_1 1.63 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical | console ❓ |
| `exe:0x4810b0` | (ecx an object, item) thiscall ret 4: an object's vertex colours faded between two colour sets by [this+0xd4] (0x491670 per vertex, | 0xff000000), after its x87 tests (|d| against 0x495314/0x4952f4, the counter [this+0xd0]); writes the item's +0x70/+0x74, the vertices' colours | ~100 a frame, a fifth of them fading 71 vertices on average (champ10_1, Linux count 2026-11-06); 3.9-5.5 ms a frame on the console's course of steps 2000-3999 before the fast loop | fast loop (2026-11-06: every vertex but the last its colour only, `cblend_value`, the conversion `hle_cvtf_rne`: all 2^32 floats equal to hle_cvt_i32 and cvtss2si): check champ10_1 1 026 580 calls, 0 differ; GAMEHLE=1 champ10_1 trace equal to h4, 6/6 shots (traces/f1_champ10_1, fc1_champ10_1). Before: check champ10_1 1.03 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical | console ❓ |
| `exe:0x454cf0` | (ecx a pass, count, index) thiscall ret 8: screen-space sprites (three XYZRHW vertices each) for up to `count` items, the 3D device's projection and tests, then drawn by the 2D device; every step as the lifted code, its indirect calls' targets cached | ~0.3 a frame in the championship's longest course (1.6 ms own a frame on the console); since 2026-11-06 its helpers 0x46b730, 0x46b7c0, 0x46b7a0, 0x46b660, 0x46b580, 0x46b5a0 inline (`inl_*`, as their lifted code leaves the machine) | check champ10_1 5 853 calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical | console ❓ |
| `exe:0x4547b0` | (ecx the pass's object, scale, index, an object) thiscall ret 0xc: the second grid pass, 0x454500's sibling: the device's +0x94, the object's +0xc, the index's 64-byte block copied (+0x12c to +0x1ac) and given to +0x8c, the table entry at 0x505218, 0x453c00/0x454c20 or 0x4544c0 + the index's point by the mode, +0x98; then n = min(+0x23c × scale, 0x12b) items of 0x60 bytes: with a table entry its pairs and an x87 height, else each item on the 8-unit grid (0x454360's result, `place_fast` for all but the last, which runs whole) plus the origin. Every step as the lifted code | ~1 a frame, ~250 items: 1.2 ms of 0x454360 a frame on the console (champ10_1 run2, steps 16000-22999) | check champ10_1 5 941 calls, 0 differ (the source block named by hle_touch since the device's +0x8c rewrites it in place: the check's second run copied the rewritten one, shown by a probe, 2026-11-06); GAMEHLE=1 see « 2026-11-06 » below | console ❓ |
| `exe:0x45d4a0` | (ecx an object, a point) thiscall ret 4: nothing when [[0x50afdc]+0x4c] or the mode's table (0x4cf410 / 0x4cf4dc, then 0x4cacb8 / 0x4caca8) gives no model; else the device's +0x90, and for each of the 128 slots at +0x2068 up to the first empty one with a model and +0x28 clear, within the float at 0x4956fc of the point on x/z (0x46b7a0 inline): +0x90, +0xa8, +0xe8, +0xf8, visible: [0x50b124]'s +0x1c, then +0x98; +0x98 at the end | ~5 a frame on the championship's longest course (0.5 ms own, 0.9 incl, console run2) | check champ10_1 95 502 calls, 0 differ | console ❓ |
| `MGameGL:0x10003a80` | sr2-patcher's widescreen projection (MIT, its .sr2 section at BASE+0x98000): the original projection 0x10003a88 (left lifted: rcpss), then out moved to the wider screen with three factors; every slot and x87 step as the patch's code; declined at the first call (an import) or with its log on | ~110 a frame (championship's longest course) | check champ10_1 4.46 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical | console ❓ |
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

Check of the three lighting routines and of every routine's memory (2026-11-03): each
routine names the memory it writes outside the stack (`hle_touch`), which the check
puts back before the lifted run and compares after it (until then only the stack
window was compared, and 0x1000c2d0's colours, read then written, showed 1 392
differences that were the check's: the lifted code ran on the native result).
probe, arcade, SALU: 0 differ in every module (arcade MGameGL 23.1 M calls with
0x1000c2d0 52 884, 0x1000c870 266 042, 0x1000cce0 286 232; SALU 80.7 M with
126 976, 10 013, 279 121; the exe's 2.1 M and 0.5 M). GAMEHLE=1: probe 7/7, arcade
5/5, SALU 5/5, menus 9/9 shots and the four traces equal to traces/gc_*.

The visibility loop's verdicts in one call (2026-11-05, MGameGL's `e30_batch`,
gfx_native.h `sr2_hle_e30_batch`): exe 0x452570 hands every entry before the
last with a model to one routine that reads the matrix, the four planes and the
two floats once (the per-entry `e30_verdict` reread them through a call the
compiler could not inline: ~340 cycles a test on the console, run22), the same
float operations; refused (-1, the per-entry path) when the table could overlap
any of them. Check: arcade 13 376 calls of 0x452570, SALU 7 501, 0 differ;
GAMEHLE=1 probe 7/7, menus 9/9, arcade 5/5, SALU shots and traces equal, gate 1
24/24 (traces/b5_*). Console (run23, with the light shader): 0x452570 1.09 → 0.73 ms a frame.

The lighting's inputs also as GPU uniforms (`light_to_gpu`, the `light_shader`
option of src/dx6/README.md): kinds 0x1000c850 and 0x1000c870, at most
HAL_LIGHTS_MAX point lights on, the colour word's low bits clear, the mask the
absolute value's; anything else is lit on the CPU as before.

`MGameGL:0x1000d440` (19th, 2026-11-05): a type-0xa mesh's draw (from
0x1000db40): its pre-lit branches (render flag 0x2000, or no lighting) run
natively and name the draw's data to src/dx6 for the frozen scenery
(`d3d_static_hint`); the lit branches are declined (lifted). The check build
cannot compare it: its device call draws and counts (MGameD3D's draw counter
[0x10012d64]) once for the routine and once for the lifted code, so ecx differs
by one; proved by the traces instead: GAMEHLE=1 probe 7/7, menus 9/9, arcade
5/5, SALU 5/5 shots and traces equal to traces/gc_*, gate 1 24/24 (traces/d4_*).
Its lit branches too since 2026-11-07 (owner): the three ways the render flags
light a mesh (the lighting on; flag 0x80, [0x100129e0] = the mesh's +8; flag 1,
0x1000c180's light block first), the lighting routine at [0x10012a04] called
on the mesh (0x1000cce0 through its routine, 0x1000cd30 lifted), then the same
draw from the lit array [0x10012920]. Declined when that routine is no known
function, or when 0x1000c180's block could overlap the pointer. Check
champ10_1 (traces/lc2_champ10_1): 3 753 126 calls, ~1.88 M of them lit, every
difference ecx alone (the check's `ecx only` count, hle_common.h: the double
draw above); GAMEHLE=1 champ10_1 (with work counters), arcade, SALU, probe,
menus traces and shots identical to traces/pf_*/fd_*, gate 1 24/24
(traces/lw_champ10_1, lf_*). The work counter `mesh_lit` counted each lit mesh
twice before (declined in 0x1000db40's direct call, then at the lifted entry):
run4/run6's lit-mesh columns are double. Console: not measured yet.

`MGInput:0x10008630` (20th, 2026-11-05, owner: « the pad can be made better
than the game's »): an input action's update without a source (with one, the
device's poll: declined, lifted): the value over its range scaled to
-10000..10000, the dead zone and saturation, the press counter and the
press/repeat/release event (src/hle/MGInput/pad.c says each field). Check:
menus 262 185, arcade 1 048 617, SALU 524 329 computed calls, 0 differ;
GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 24/24
(traces/pd_*). The test scenarios drive keys, not an analog stick: the scaling
between the dead zone and full travel is checked only as far as they reach it.
`pad_curve` (hal_option, percent, 100 by default = the game's): the analog
value's response curve; another value changes the game's input
(rules.md « Enhancements »: never in a parity run).

`exe:0x454500` (21st, 2026-11-05, owner: « the grid pass of course 2 »): the
whole pass (src/hle/exe/grid.c says each step): ~220 items a frame on arcade's
second course, put on the 8-unit grid by 0x454360's routine, tested by the
device's +0x100 (MGameGL's routine), appended by +0x70 (MGameGL 0x1000e710,
lifted) into one batch; the vector helpers 0x46b6f0/0x46b730 and the length
0x46b7a0 inline. The console's run23 put the pass at 3.1 ms a frame there, of
which 0x454360 1.32 ms (~6 µs a call: libm's floor/trunc and the 64-bit
conversion are library calls on the Cortex-A9). With it, `hle_round_cw` /
`hle_st0_to_i64` give the x87 rounding and fistp's chop by the hardware's
32-bit conversion when |v| < 2^31 (the same results; -0.0, NaN and the rest
through pcrecomp's helpers). Check: arcade 2 186 calls of 0x454500, 0 differ
(and every other routine 0 differ); GAMEHLE=1 probe 7/7, menus 9/9, arcade 5/5,
SALU 5/5 shots and traces equal to gc_*, gate 1 24/24 (traces/gr_*).

`MGameD3D:0x10005170` (22nd, 2026-11-05): the indexed draw through sr2-patcher's
hook (src/hle/MGameD3D/draw.c): the 3D draws (no overlay, no debug text, no 2D
rescale) go straight to the original code's DrawIndexedPrimitive call; the rest
declined. The device's method is a host function: looked up right before each
call, never kept (win32hle's shim_entry learns which shim from the lookup; a
kept pointer called the last one looked up, SetTransform: the first try crashed
at the first 3D draw, found by its core dump). exe_hle.c's caches keep no host
function either. Check: arcade 2 097 152 calls (46 203 declined), SALU
1 048 576, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots
equal, gate 1 24/24 (traces/m6_*).

On the PS Vita, `e30_batch` puts four sphere centres at a time through the
matrix on NEON (2026-11-05, owner), only where no denormal can arise (every
factor zero or at least 2^-51, every translation zero or at least 2^-103:
NEON flushes denormals where the scalar VFP keeps them); any other lane is the
scalar code. The same multiplies and adds in the same order: the same bits.
The diagnostics app (SR2_DIAG) computes each NEON lane again in scalar and logs
« verdicts on NEON: N centres, D differ ». Linux has no NEON: there the scalar
code runs (check arcade 0 differ, traces equal, traces/nn_*).

0x454500's items but the last get only 0x454360's result (`place_fast`: the
same float and double operations, no stack slot or x87 push, which the last
item's whole run leaves as the lifted code does), 2026-11-05: the console's
run24 still put the pass at ~2.9 ms a call, most of it the faithful x87/stack
work of ~220 calls of 0x454360. Check arcade 2 186 calls of 0x454500, 0 differ;
GAMEHLE=1 traces and shots equal, gate 1 (traces/gf_*).

The round of 2026-11-06 (exe 0x4810b0's fast loop, 0x4547b0, 0x45d4a0, 0x454cf0's
helpers inline): check champ10_1 0x4547b0 5 941, 0x45d4a0 95 502, 0x4810b0 1 026 580
calls, 0 differ (0x454cf0 and 0x46cfc0 only their known check artefacts); arcade
3.1 M and SALU 2.1 M checked calls, 0 differ; GAMEHLE=1 (build/linux_fast, FAST=1):
probe, menus, arcade, SALU traces equal to gc_* and shots 7/7, 9/9, 5/5, 5/5 equal to
h4_*, gate 1 24/24; champ10_1 trace equal to h4 and 6/6 shots (traces/f5_*, fc5_*,
f4_champ10_1).

## Which core (rules.md « Game HLE off core 0 », owner 2026-11-06)

The routines run where their lifted function is called: the game's thread,
core 0 on the Vita. Work moves to the render thread (core 1, graphics) or a
thread on core 2 only when the game does not wait for it. The pass of
2026-11-06 over the 31 entries of `game_hle.h` (read from the code above and its callers):

| routine | core | why |
|---|---|---|
| exe 0x478390, 0x4785a0 | 0 | eax the triangle found, read by the caller at once |
| exe 0x477700, 0x479990, 0x454360 | 0 | their outputs (normal and height, point, grid point) read by the caller at once |
| exe 0x4797b0, 0x479850, 0x4798f0 | 0 | the matrix at [0x54de20], read by the next 0x479990 call |
| exe 0x488a77 (floor), 0x491670 | 0 | st0 / eax: the value is the result |
| MGameGL 0x10003e30, 0x10003bf0, 0x10003a80 | 0 | the verdict / the projected point, read at once |
| exe 0x452af0 | 0 | the verdict into the table at [0x4d6a40]+8, read by 0x452570's draw call on core 0 |
| MGInput 0x10008630 | 0 | the pad action, read by the game logic |
| exe 0x452570, 0x46cfc0, 0x45e2f0, 0x454500, 0x454cf0; MGameGL 0x1000db40, 0x1000d440 | 0 | they call lifted code (game methods, the devices' methods, MGameGL's lifted draws), which only the game's thread runs |
| MGameD3D 0x10005170 | 0 → 1 already | its DrawIndexedPrimitive is src/dx6's, whose job is carried out by the render thread; core 0 keeps the vertices' copy, which the frozen scenery removes for static meshes |
| MGameGL 0x1000cce0 with 0x1000c5f0, 0x1000c850, 0x1000c870, 0x1000c2d0, 0x1000c810, 0x1000c700 (kinds c830/c840) | 1 already | `defer_light` (D14 below): core 0 copies the vertices and snapshots the lights; lit where the draw runs. Called alone (not from cce0's loop) 0x1000c5f0 and 0x1000c2d0 stay on 0: the caller reads the colour |
| Title 0x10131000 | 1 already | fast builds take the native `.bg` path (D14 below): the picture composed by a render-thread job; the routine's own copy runs only in check builds |
| **exe 0x4810b0** | **0, candidate for 1** | see below |

Core 2: no routine qualifies today; every non-graphics routine's result is
read at once by the game. Core 2 has no job queue for this (it holds the
sound, the sampler, vitaGL's GC); the first routine that qualifies brings one.

**exe 0x4810b0, the vertex-colour fade.** Its caller (0x46cfc0) reloads eax,
ecx, edx from memory right after it, and nothing returns; the routine's
cheap part (the object's +0xd0/+0xe4, the item's +0x70/+0x74, the flags, the
last vertex's stack slots) stays on core 0. Its loop (one 0x491670 blend per
vertex, ~60 meshes × 16 vertices a frame in the championship; 0x491670 was up
to 4.8 ms a frame on the console before its HLE) only writes the mesh's
vertex colours (+0x10), which src/dx6 reads when the mesh is drawn. It could
be done at the draw on core 1, from a snapshot (the two colour sets, t, the
mesh), as `defer_light` does. Before doing it: (1) prove no core-0 reader of
those colours between the fade and the draw besides src/dx6 (static xrefs of
the vertex arrays, then a check run); (2) its weight on the console from the
champ10_1 bench (measured: below); (3) it meets the freeze unfrozen by these
fades (fixed 2026-11-06, d3d_fade_hint): with the colours made at the draw, the
frozen mesh can stay frozen and take t instead.

Measured 2026-11-06 (study/vita-optimisation.md « champ10_1 run2 »; now TODO.md
« NEXT SESSION » 3b): 3.9-5.5 ms
of core 0 a frame on the console in the course of steps 2000-3999, the largest
single cost left; 71 vertices a fade on average. Its colours are read on core 0
too: 0x1000cce0 copies them for the lit draws (a third of the faded meshes'
draws), 0x1000d290 (lifted) in 175 draws. So the move to core 1 covers only
the pre-lit draws, with the fade made on core 0 before the other reads; an
exact faster loop on core 0 comes first.

## Not Game HLE: the native `.bg` pictures (D14)

`gfx_native.h`, with `exe_hle.c`'s `bg_63b030` and `Title_hle.c`'s native branch
of `hle_10131000`: sr2-patcher's bgrow (both builds) skipped in the
fast-inaccuracy builds (never in `GAMEHLE=check`). The first row hands the
picture to `src/dx6` (`d3d_native_bg`), which composes it once per picture and
screen size by the patcher's own description (the picture, side areas of its
blurred and dimmed sliver in Title, of its corner pixel in the exe, bands of its
first and last rows) into a texture, drawn as one quad stretched over the
target at the lock's Unlock; the lock's memory is not written or uploaded.
Rules.md « Graphics that give up authenticity »; it does not count among the 80.

Proof (Linux, build/linux vs build/linux_hle, 2026-11-04): menus, probe, arcade
at 640x480: traces equal and every shot 0 px different from traces/gc_*; menus
at 1280x720 and 1024x768 (SR2.CFG put by a test scenario) with a title shot:
traces equal, the title RMSE 0.19 % / 0.38 % (368 / 1 388 pixels over 3 %, the
GPU's filtering against the CPU Blt's), the other shots 0 px.

## Not Game HLE: MGameGL's lighting on the render thread (D14)

`MGameGL_hle.c` with `SR2_DEFER_LIGHT` (gfx_native.h): `hle_cce0` copies the
list's 32-byte source vertices whole into the output array (unlit) and hands a
snapshot of what 0x1000c5f0 / 0x1000c2d0 read (the light direction, the
parameters at [BASE+0x129ac], MXCSR, the point lights' table, matrix, bounds)
to `d3d_defer_light`. The draw (MGameD3D's strip method, FVF 0x1e2) whose
vertices lie in that array and still equal their source (memcmp on core 0) is
lit in its own copy by `light_vertex`, where the draw runs (the render
thread: core 1 on the Vita), with the routines' single-precision operations in
their order: the same bits. Not written any more: the lights' weights (+0x38),
the turned normal at [BASE+0x12960], the vertex pointers at BASE+0x129a0.
Switch: `defer_light` (options.txt / SR2_OPT_DEFER_LIGHT=0).

Proof (Linux, build/linux_hle, 2026-11-04): arcade (with and without
SR2_GFX_THREAD=1), SALU, probe, menus: traces equal to traces/gc_* and every
shot 0 px different; the same with SR2_OPT_DEFER_LIGHT=0.
