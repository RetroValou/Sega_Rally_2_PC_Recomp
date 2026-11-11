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
