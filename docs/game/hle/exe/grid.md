# The 8-unit grid passes (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

Items of the course put on an 8-unit grid around the camera, tested and batched.

## `exe:0x454360` (with `0x46b730`, `0x46b6f0` and `__ftol` 0x488630 inlined; the floor through its routine) — `grid_snap_point`

**Computes** ✅: (out, q, p), stdcall ret 0xc: a point of the pass 0x454500 put on an 8-unit grid: d = q - p, v = d + (80000, 80000, 80000) (SSE, xmm0-2 the add's), per axis f = v - floor(v) (x87), i = __ftol(v + c) & 7 (c the float at 0x49acd0), out = (float)((i - c) + f). Every stack slot of the function and its callees in their order, the x87 pushes and pops, eax the last `& 7`, edx the last __ftol's high word, ecx the last floor's, the flags of the final `add esp, 0x30`

**Calls**: ~230 a call of 0x454500, 0.3 calls a frame: the first cause of the slow frames in console run20

**Check** ✅: check arcade 884 954 calls, 0 declined, 0 differ (SALU's course has none); GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 (2026-11-05)

**Gain**: console ❓

## `exe:0x4547b0` — `grid_pass2`

**Computes** ✅: (ecx the pass's object, scale, index, an object) thiscall ret 0xc: the second grid pass, 0x454500's sibling: the device's +0x94, the object's +0xc, the index's 64-byte block copied (+0x12c to +0x1ac) and given to +0x8c, the table entry at 0x505218, 0x453c00/0x454c20 or 0x4544c0 + the index's point by the mode, +0x98; then n = min(+0x23c × scale, 0x12b) items of 0x60 bytes: with a table entry its pairs and an x87 height, else each item on the 8-unit grid (0x454360's result, `place_fast` for all but the last, which runs whole) plus the origin. Every step as the lifted code

**Calls**: ~1 a frame, ~250 items: 1.2 ms of 0x454360 a frame on the console (champ10_1 run2, steps 16000-22999)

**Check** ✅: check champ10_1 5 941 calls, 0 differ (the source block named by hle_touch since the device's +0x8c rewrites it in place: the check's second run copied the rewritten one, shown by a probe, 2026-11-06); GAMEHLE=1: [« Checks over several routines »](../README.md#checks-over-several-routines), the round of 2026-11-06

**Gain**: console ❓

## `exe:0x454500` — `grid_pass`

**Computes** ✅ (the checks below) — `exe:0x454500` (21st, 2026-11-05, owner: « the grid pass of course 2 »): the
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
