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
