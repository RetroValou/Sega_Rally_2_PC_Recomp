# Screen-space sprites (exe)

What the routines compute ([how to read these pages](../README.md)).

## `exe:0x454cf0` — `sprites_draw`

**Computes** ✅: (ecx a pass, count, index) thiscall ret 8: screen-space sprites (three XYZRHW vertices each) for up to `count` items, the 3D device's projection and tests, then drawn by the 2D device; every step as the lifted code, its indirect calls' targets cached

**Calls**: ~0.3 a frame in the championship's longest course (1.6 ms own a frame on the console); since 2026-11-06 its helpers 0x46b730, 0x46b7c0, 0x46b7a0, 0x46b660, 0x46b580, 0x46b5a0 inline (`inl_*`, as their lifted code leaves the machine)

**Check** ✅: check champ10_1 5 853 calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

**Gain**: console ❓

## The 3D device's methods it calls (2026-11-09) ✅

Read on the patched MGameGL (vtable at MGameGL + 0x111f0; the current matrix pointer [0x10012c68],
a stack of 64-byte matrices):

| slot | function | computes | state it writes |
|---|---|---|---|
| +0xe8 | 0x1000fa80 (this, out, in) ret 0xc | in through the current matrix, SSE four lanes: (x row0 + row3) + (y row1 + z row2); in null: the translation (12 bytes) | out (16 bytes) |
| +0xf8 | 0x10003da0 (this, sphere) ret 8 | the view-space sphere against near [0x100128e0] and far [0x100128e4], then 0x10003bf0 (Game HLE) | none |
| +0x78 | 0x10003a80 | sr2-patcher's widescreen projection (Game HLE) | its own |
| +0x44 | 0x10003970 (this, d) ret 8 | st0 = [0x10014d64] / (([0x10014d5c] / [0x100128e8]) [0x100128d8] d), x87 | none |
| +0x40 | 0x10003990 (this, z) ret 8 | st0 = (far / (far - near)) ([0x10014d68] - near / z), x87 | none |
| +0x90 / +0x88 / +0x98 | 0x1000f1d0 / 0x1000f160 / 0x1000f250 | the matrix stack: push (the top copied 64 bytes up), load a matrix into the top, pop | [0x10012c68] and the 128 bytes above the top |

Once a call, after the items (kept lifted): exe 0x46bd40 (a texture cache), MGameD3D's four
render-state caches (+0xe8, +0xf0, +0xe4, +0x124: a count of changes [0x10012d68]), the vertex
format (+0x94) and the draw (+0xb8, through sr2-patcher's 2D path; the draw counter
[0x10012d64], the « ecx only » of the check). No RNG in these methods.

**Natively (2026-11-09, lever 4 stage A):** src/hle/MGameGL/device.c runs these methods as
their lifted code leaves the machine (registers, flags, xmm, x87, the memory, the stack), published
to the exe as sr2_hle_gl_method_at; the routine's 12 calls per item go through it (dev_call),
the lifted function when the method is another. Proof: check arcade, SALU 0 differ, champ10_1
0x454cf0 5 853 calls, every difference ecx only (the draw counter, as before), trace identical
to rg_champ10_1 (traces/kec_*); fast probe, menus, arcade, SALU, champ10_1 traces and shots
identical, gate 1 (traces/kef_*, ke2f_champ10_1: the native path taken). Next (stage B): the items
but the last on locals, without the machine's emulation; then the batch (items independent: one
matrix a call, the camera and the projection's globals constant during it).

## The native draw (fast builds, docs/design.md D14, 2026-11-10) ✅

The owner's TODO 5: the sprites' vertices made on the render thread (core 1). In
`hle_454cf0` (option `native_sprites`, on by default in fast builds), on the game's thread:
the items culled with the kernel src/game/sprites.c (`sprite_cull`: the vector's length against
0x49b6bc, A through the current matrix, its depth against 0x4953b0, the sphere test when asked),
a snapshot taken (`sprite_snap`: both matrices, the 3D device's projection globals, sr2-patcher's
projection factors, the game's constants, the 16 colours by distance, MXCSR's rounding); the
state calls (0x46bd40, the 2D device's four render states and its vertex format) kept lifted; then
in place of the 2D device's draw (+0xb8: MGameD3D 0x10004fe0 → sr2-patcher's 2D path 0x100170a7 →
0x10004fea → DrawPrimitive) `d3d_draw_gen`: on the render thread `sprite_vertices` makes each drawn
item's three vertices (x, y, the depth, the size as rhw, the colour; the other 12 bytes of each
vertex copied from the pass's buffer at the call) and `sprite_place` sr2-patcher's 2D placement.

sr2-patcher's 2D path for this call, read on the patched MGameD3D (its section at MGameD3D +
0x17040 = XB): skipped (the vertices as they are) when [XB+0x1f9c] is set, the vertex format is not
0x1c4, more than 0x800 vertices, or the screen ([+0x123fc], [+0x12400]) is 640x480; else the batch
copied to XB+0x2590, sc = h / [XB+0x1f0c], off = (w − sc [XB+0x1f08]) [XB+0x1f10] (kept as floats at
XB+0x1f4c, XB+0x1f50); with vertices both left of [XB+0x1f10] and at or past [XB+0x1f14]: x ×= w /
[XB+0x1f08], y ×= sc; else x = x sc + off, y ×= sc, the flags at XB+0x1f54, then 0x1001727a (edge
snapping when [XB+0x1f38]) and 0x10018700 (4 vertices or fewer). [XB+0x1f54] is read only after
being written in the same call (0x1001727a, 0x10018700, 0x10018953). Then 0x10004fea: the vertex
total [+0x12764] += n, DrawPrimitive(4, fvf, the vertices, n, [+0x11220]), the result at [+0x11fc4],
the draw counter [+0x12d64] + 1. Declined to the lifted draw (the vertices then made into the
buffer by the kernel on the game's thread): another patch at +0x4fe0, its one-time work or its
log pending, its edge snapping on, 4 vertices or fewer while placing.

Not written by the native draw, unlike the lifted code: the pass's vertex buffer, 0x5085c4/0x5085cc
(the helpers' scratch), the 3D device's matrix stack slot above the top, sr2-patcher's projection
state (+0x718, +0x7cc), its batch copy and +0x1f54: read by nothing else (traces equal below).

**Proof** (Linux, fast build, 2026-11-10): `sprites_verify` (the lifted path, each call's vertices
against the kernel's): champ10_1 5 120 calls, 1 033 309 items drawn, **0 calls differ** (traces/
kqv_champ10_1); the native draw taken (5 853 calls): probe, menus, arcade, SALU, champ10_1 traces and
shots identical to lf_* / lw_champ10_1, gate 1 24/24 (traces/kqf_*); champ10_1 at 1280x720 (the
placement on, 5 121 native draws) against the lifted draw (option native_sprites 0): trace identical,
the six full-size 1280x720 pictures identical (traces/kq8n_champ10_1, kq8o_champ10_1; s19000 has 270
sprites).
