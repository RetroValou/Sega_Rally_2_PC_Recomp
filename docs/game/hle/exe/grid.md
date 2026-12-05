# The 8-unit grid passes (exe)

What the routines compute ([how to read these pages](../README.md)).

Items of the course put on an 8-unit grid around the camera, tested and batched.

## `exe:0x454360` (with `0x46b730`, `0x46b6f0` and `__ftol` 0x488630 inlined; the floor through its routine) — `grid_snap_point`

**Computes** ✅: (out, q, p), stdcall ret 0xc: a point of the pass 0x454500 put on an 8-unit grid: d = q - p, v = d + (80000, 80000, 80000) (SSE, xmm0-2 the add's), per axis f = v - floor(v) (x87), i = __ftol(v + c) & 7 (c the float at 0x49acd0), out = (float)((i - c) + f). Every stack slot of the function and its callees in their order, the x87 pushes and pops, eax the last `& 7`, edx the last __ftol's high word, ecx the last floor's, the flags of the final `add esp, 0x30`

**Calls**: ~230 a call of 0x454500, 0.3 calls a frame: the first cause of the slow frames in console run20

**Check** ✅: check arcade 884 954 calls, 0 declined, 0 differ (SALU's course has none); GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 (2026-11-05)

## `exe:0x4547b0` — `grid_pass2`

**Computes** ✅: (ecx the pass's object, scale, index, an object) thiscall ret 0xc: the second grid pass, 0x454500's sibling: the device's +0x94, the object's +0xc, the index's 64-byte block copied (+0x12c to +0x1ac) and given to +0x8c, the table entry at 0x505218, 0x453c00/0x454c20 or 0x4544c0 + the index's point by the mode, +0x98; then n = min(+0x23c × scale, 0x12b) items of 0x60 bytes: with a table entry its pairs and an x87 height, else each item on the 8-unit grid (0x454360's result, `place_fast` for all but the last, which runs whole) plus the origin. Every step as the lifted code

**Calls**: ~1 a frame, ~250 items: 1.2 ms of 0x454360 a frame on the console (champ10_1 run2, steps 16000-22999)

**Check** ✅: check champ10_1 5 941 calls, 0 differ (the source block named by hle_touch since the device's +0x8c rewrites it in place: the check's second run copied the rewritten one, shown by a probe, 2026-11-06); GAMEHLE=1: [« Checks over several routines »](../README.md#checks-over-several-routines), the round of 2026-11-06

### The fold (2026-11-25, owner: « oui »)

Every item but the last now writes only what stays: its former point kept 0x20 further (or
100000.0 three times and the stack word esp+0x3c when the table entry changed), and its new point
= 0x454360's result (`place_r`, place_fast's floats without the out slot) plus the origin at
esp+0x10 (0x46b6f0's three float sums) with the origin's fourth word. The guest frames (0x454360's
arguments and out slot, 0x46b6f0's arguments and esp+0x20), the registers and xmm0-2 that each
item wrote are all written again by the next, so only the last item's whole run leaves them; an
item place_r declines runs whole as before. Check ✅ (2026-11-25): champ10_1 5 944 calls, 0 differ
(traces/c16_champ10_1); fast traces and shots = cn_* (traces/f16_*). 🔶 The console's gain: run111
(Riviera, ~212 items a frame).

### On core 2 (2026-12-03, owner: « commence par la grille météo »)

Who calls it ✅ (read on the patched exe, 2026-12-03): one call, at 0x4542f6 in exe **0x4540c0**, the
weather's per-view part that exe 0x453d20 (weather.md) calls in its section 1, under the step; so the
items are the weather's second set ([this + 0x24], 0x60 bytes each), whose readers weather.md « The
update on core 2 » lists: the next update, the draw 0x454310 (with 0x454cf0, the sprites) and the
destructor 0x453c20, where `wx_c2` already waits for its job. Its loop writes only those items (+0x20
/ +0x30 the placed point, +0x40 / +0x50 the former one by the view) and reads their +0 (the position
the fall moves later in the same update).

In fast builds with `wx_c2` (option `grid_c2`, 1 by default; never in check builds), when the
pass takes the grid's way (no table entry), place_r's control-word conditions hold and hle_453d20's
section 1 is running: the items but the last are handed to the weather's job (exe/weather.c
`wx_place_defer`: the items, the slots, the count, `changed`, the frame's word esp+0x3c and the
origin's 16 bytes, all read on core 0 at the call), which places them first, then runs the two sets'
kernels: the target's order (the placement reads +0 before the fall moves it). The last item runs
here whole, as before, so the registers, flags, x87 window, xmm and stack slots are left as the lifted
code leaves them. On the worker no lifted code can run: `place_any` makes place_r's floats and, for
the cases place_r leaves to the lifted routine (a value out of int range, a zero), what that routine
makes (libm's floor, exact; __ftol's 64-bit chop, its indefinite value past 2^63 or for a NaN).
The table's way (modes 8 and 9) stays on core 0.

**Proof** ✅ (Linux, build/linux_gc FAST=1 GAMEHLE=1, wx_c2=1, 2026-12-03): the same binary with
`grid_c2` 0 and 1, probe, menus, arcade, arcade_v2, SALU, champ10_1: traces and every shot identical
(traces/gc0_*, gc1_*), each run ends at the same frame; gate 1 24/24 (gc1_replay_salu); champ10_1
878 797 items placed by the job by its 8 192nd update (traces/gc2_champ10_1, trace = gc1's). The
console's gain: 🔶 (run145's probe: 0x4547b0 1.1-1.3 % own of a 13.2 ms frame, the most it can give).

## `exe:0x454500` — `grid_pass`

**Computes** ✅ (the checks below) — `exe:0x454500`: the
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

0x454500's items but the last get only 0x454360's result (`place_fast`: the
same float and double operations, no stack slot or x87 push, which the last
item's whole run leaves as the lifted code does), 2026-11-05: the console's
run24 still put the pass at ~2.9 ms a call, most of it the faithful x87/stack
work of ~220 calls of 0x454360. Check arcade 2 186 calls of 0x454500, 0 differ;
GAMEHLE=1 traces and shots equal, gate 1 (traces/gf_*).

## The grid pass's native draw (fast builds, D14; 2026-11-11)

Option `native_grid` (on by default; `native_grid_draw` 0 makes the quads on core 0 for the
lifted draw instead). 0x454500's batch is MGameGL's: +0x68 (0x1000e640) opens it,
+0x70 (0x1000e710) adds an item, +0x6c (0x1000e6c0) draws it through the device
`[MGameGL+0x1274c]`'s +0xc4, MGameD3D 0x10005170 (sr2-patcher's indexed draw).

What +0x70 computes (read on the patched module's lifted code, 🔶 for the parts the
verify below does not see): 0x1000e500 (model, sphere): the sphere's centre through the
current matrix `[BASE+0x12c68]` (0x1000e000, SSE four lanes: `(x r0 + r3) + (y r1 + z r2)`)
into `[BASE+0x12c20]`, or copied as it is when the model's +0xc has bit 0x100; refused when its
depth (+8 of that) is above `[BASE+0x128f4]` or below `[BASE+0x128f8]` (unordered: refused,
x87 `fcomp` and `sahf`). Kept: by the sphere's size (+0xc) and the model's flag 1, one of four
builders writes the quad's four 32-byte vertices (FVF 0x1e2: x, y, z, a reserved word, diffuse,
specular, u, v) at `[BASE+0x12c10]`: with a size, 0x1000e040 (flag 1: an 8-float template of two
corners and their uv) or 0x1000e1e0 (four corners of 4 floats); each corner `(cx, cy)` scaled by
`[BASE+0x128fc]`'s two floats (a, b), turned by the table's pair `(s5, s6)` at `BASE+0x15000 + 8
(size bits & 0xffff)`: `x = a s6 + b s5`, `y = b s6 − a s5`, plus the position `[[BASE+0x11460]]`
(z: 0 + its z; the reserved word: a stale register lane plus its w); the model's +4 and +8 the
colours. Without a size, 0x1000e370 / e430 (not taken natively: the pass's spheres all have the
size 0.03). Then `[BASE+0x12c10]` += 0x80, the vertex count `[BASE+0x12904]` += 4, the index
count `[BASE+0x12900]` += 6. +0x6c, with vertices: `(device, [BASE+0x12920], count,
[BASE+0x12908], index count)` to the device's +0xc4.

**Natively**: on the game's thread each item's decision and position, written as +0x70 writes
them, and the counters; at the draw, MGameD3D's draw path's memory as its routine leaves it
(the index total, the result, the draw counter) and `d3d_draw_gen_indexed` with a snapshot (the
template, colours, scale, turn, the positions, the indices); the quads made on the render thread
(grid.c `gq_quad`). A model or size changing within the batch, a zero size, more than 2 048
quads, or MGameD3D's hook not in the state its routine draws in: the quads made into the
batch on the game's thread, the lifted draw. Not written: the batch's vertices in guest memory,
the builders' xmm registers and frames, the draw path's stack slots.

**Proof**: `grid_verify` 1 (the lifted path, the generator's quads compared with the batch's,
all but the reserved word): arcade 3 840 batches, 557 833 quads, champ10_1 4 608 batches, 642 369
quads, 0 differ (traces/g1v_*); native: probe, menus, arcade, SALU, champ10_1 traces and shots
identical to lf_*/lw_champ10_1, gate 1 (traces/g1f_*).

## The standing crowd's batch (2026-11-15): `exe:0x4562a0`, `exe:0x456f90`, `exe:0x456710`

What they compute (✅ read on the patched exe, 2026-11-15; the category loop in exe 0x47b610):
the race frame's object categories are drawn by 0x47b610 (« the 12 category lists »): per
category, its first object's +0x14, +0x20 (an argument), then every active object's +0x18, then
the first object's +0x1c. The standing crowd (`hito.mot`, pool 5, vtable 0x49d6ac) and five
other classes (vtables 0x49d5b0, 0x49d61c, 0x49d780, 0x49d7ec, 0x49d9f8: their slots +0x14 and
+0x1c) share +0x14 and +0x1c:
- **`exe:0x4562a0`** (ecx an object) plain `ret`: the 3D device ([0x50b114]) +0x68 — MGameGL's
  batch opened (0x1000e640: counters 0, the cursor [BASE+0x12c10] to the array [BASE+0x12920],
  the device's +0x124, +0x94 (FVF 0x1e2, 8), +0x148).
- **`exe:0x456f90`** (ecx a standing person) plain `ret`, the standing crowd's +0x18: the
  device's +0x100 on the sphere at +0xa0 with far 150.0; visible: 0x4812c0 (ecx [0x50afd8]); when
  that answers, +0x94 = [[0x50b108]+0x10] | 0xff000000 (the night colour of the race block); then
  the device's +0x70 (model = the object's +0x90, sphere = its +0xc): one billboard quad into the
  batch (0x1000e710 → 0x1000e500's decision and builder, then the counters: cursor +0x80,
  vertices +4, indices +6). esi pushed and popped.
- **`exe:0x456710`** (ecx an object) plain `ret`: the device's +0x6c — the batch drawn
  (0x1000e6c0: with vertices, the device's +0xc4 = MGameD3D 0x10005170 with [BASE+0x12920], the
  vertex count, [BASE+0x12908], the index count).

The standing crowd's spheres have no size (the word +0xc of the sphere is 0) and the model's flag
0x2 (bit 1 clear): 0x1000e500 takes **0x1000e430** (✅ read 2026-11-15): each corner c of the
model's 16-float template T gives the position `(T[4c] sx + p0, T[4c+1] sy + p1, p2, p3)` (SSE
single products and sums; (sx, sy) the scale at [BASE+0x128fc], p the position at
[[BASE+0x11460]]), the colours +4 and +8, the uv `(T[4c+2], T[4c+3])`; no turn. (0x1000e370, the
sizeless builder with flag 1, is not taken natively.)

So each standing person is one 2D quad of a batch that lives in MGameGL's vertex array
[BASE+0x12920], the same array MGameGL's lighting writes its output to.

**Natively** (fast builds, D14, option `native_crowd`, on by default): the same calls on the
game's thread (open, the sphere test, 0x4812c0, the colour), but each quad's decision (0x1000e500's
depth test, as the grid pass: `gq_place`) and its counters made there and a snapshot kept (the
position, the model's template, colours and kind, the scale and the size's turn pair); the batch
drawn by `d3d_draw_gen_indexed` with MGameD3D's draw path left as its routine leaves memory (as
the grid pass), the quads made on the render thread: nothing written in the shared array. A case
it leaves (a zero size, the limit, an item added by the lifted +0x70 in the same batch, the draw
path not in its state) writes the kept quads into their slots and lets the lifted draw run.
Option `crowd_verify` (1): the lifted path runs, each lifted quad compared with the generator's.

**Proof** (2026-11-15): crowd_verify 0 differ over 305 152 quads (arcade_v2 to step 21200) and
214 016 (champ10_1) (traces/cv_*); native: probe, menus, arcade_v2, arcade, SALU, champ10_1
traces and shots identical to the fast baselines nf_*, gate 1 24/24 (traces/cn_*); every crowd
batch drawn natively there. GAMEHLE=check: 0x4562a0 0 differ; 0x456f90 and 0x456710 trace-only
(their callees' counters run twice by the check, as the object loops').
