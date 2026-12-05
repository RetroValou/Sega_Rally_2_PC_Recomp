# MGameGL's device: the small methods each object calls

What the routines compute ([how to read these pages](../README.md)). The 3D device's methods
the objects' draws call for each model (owner, 2026-11-16: the small lifted methods, so that the
big Game HLE routines that call them can be optimised once they are understood). Read on the
patched MGameGL.dll (capstone, 2026-11-16; earlier for those exe/sprites.md lists). The device's
vtable is the one at 0x100111f0 (its +0x108 is 0x10003f40). The matrix stack: its top at
`[0x10012c68]`, 64 bytes a matrix (four rows of four floats, row 3 the translation), growing up.

All SSE single precision: a scalar broadcast (movss, shufps 0) times a row (mulps), sums (addps)
in the order given, each operation rounded to float; xmm registers, eax, ecx and the flags left as
the lifted code leaves them (the shims, src/hle/MGameGL/device.c and device2.c).

| Method | Address | Computes ✅ (listing) |
|---|---|---|
| +0x88 | 0x1000f160 | (this, m) ret 8: m's 64 bytes into the top (movups) |
| +0x90 | 0x1000f1d0 | (this) ret 4: push: the top's 64 bytes copied 64 bytes up, the top pointer + 0x40 |
| +0x98 | 0x1000f250 | (this) ret 4: pop: the top pointer − 0x40 |
| +0xa0 | 0x1000f280 | (this, m) ret 8: top = m × top: row i = (m[i].x r0 + m[i].y r1) + m[i].z r2 (i 0-2); row 3 = (m[3].x r0 + m[3].y r1) + (m[3].z r2 + m[3].w r3); stored after all four are made |
| — | 0x1000f370 | (this, x, y, z) ret 0x10: row 3 = (x r0 + r3) + (y r1 + z r2) |
| +0xcc | 0x1000f4f0 | (this, a) ret 8: a &= 0xffff, s = [0x10015004 + 8a], c = [0x10015000 + 8a]: r1 = s r1 + c r2, r2 = s r2 − c r1 |
| +0xd4 | 0x1000f580 | (this, a) ret 8: the same table: r0 = s r0 − c r2, r2 = s r2 + c r0 |
| +0xdc | 0x1000f610 | (this, a) ret 8 (read 2026-11-19): the same table: r0 = s r0 + c r1, r1 = s r1 − c r0; ecx a & 0xffff (the flags of that `and`), eax the top; xmm0 the new r0, xmm1 c r1, xmm2 the new r1, xmm3 c r0 |
| +0xb8 | 0x1000f410 | (this, x, y, z) ret 0x10 (read 2026-11-19): r0 ×= x, r1 ×= y, r2 ×= z (a broadcast times the row); xmm0-2 the three rows, eax the top, no flag written |
| +0x3c | 0x100039c0 | (this, x) ret 8: `[0x100128b0]` = x, then 0x10002980 |
| — | 0x10002980 | (ecx this) plain ret: x87 (53 bits, each store rounded to float): A = far / (far − near) (`[0x100128e4]`, `[0x100128e0]`), K = (`[0x10014ab0]` / `[0x100128e8]`) × `[0x100128d8]`; a 4x4 on its frame: 1 at [0] and [5], A·K at [10], K at [11], x − near·A·K at [14], 0 elsewhere; then MGameD3D's device `[0x1001274c]`'s +0x140 (0x10005d90: SetTransform of the projection) with it |
| +0x50 | 0x1000d6f0 | (this, n) ret 8: the light for the current matrix T: P = `[0x1001288c]` = L (`[0x10012890]`) · T's rows 0-2 (lane-0 sums ((p0 + p1) + p2)); `[0x1001287c]` = T's column 0, `[0x10012878]` = column 1 negated, `[0x10012884]` = column 2 (rows 0-2); n ≠ 0: the four normalized by 0x100042d0; then Q = `[0x10012880]` = −rsqrtps(2·(((V·P)₀ + 1) + ((V·P)₁ + (V·P)₂))) × (V + P) lane-wise (the three sums broadcast to every lane) (V = `[0x10012884]`), P ×= −0.5 |
| — | 0x100042d0 | (v) cdecl: v (16 bytes) × rsqrtps(x² + shuffled 9 + shuffled 0x12) lane-wise, stored back |
| +0x54 | 0x1000d870 | (this, mat) ret 8: `[0x10012c0c]` = mat, F = `[0x10012910]` = `[mat]`; the draw routines by F (bit 9; none of bits 2-5; else mat+8's 16 bytes to `[0x1001290c]` and bits 2-3 / 4 / 5), the vertex format (bit 13: 0x112, else 0x1e2) with 0xc or 8 (bit 10) through MGameD3D's +0x94, the cull (bit 11: 0, else 1) through its +0x124 and into `[0x100113f4]`, the lighting kind `[0x100129e8]` and the faces' routine `[0x100129f0]` by bits 0, 8, 12, 7 and whether lights exist (`[0x1001295c]`) |
| — | 0x1000e000 | (p, out) cdecl: p through the top, four lanes ((x r0 + r3) + (y r1 + z r2)), at out (16 bytes) |
| — | 0x1000cbe0 | (esi vertex, edi copy) plain ret: a texture-coordinate kind (material bit 4): a = (x T00 + T30) + (y T10 + z T20), b = (x T01 + T31) + (y T11 + z T21); u = a·P0 + P1, v = P3 − b·P2 (P = `[0x1001290c]`) at edi+0x18, +0x1c; xmm4-6 keep their upper lanes (movss register moves) |
| — | 0x1000c180 | (m) cdecl: M = `[m+8]`, O = `[0x100128f0]`: O+0x10..0x18 = `[0x10012858]`, `[…854]`, `[…850]`; O+0x30 = `[M]` & 0xff000000; O+0x1c, +0x2c = M+8, M+0xc × 254.5; O+0xc = 1 − M+0x10 × 0.5, O+0x34 = that − 0.5; O+0..8 and O+0x20..0x28: the red, green, blue bytes of `[M]` and `[M+4]` × `[0x10012870]`, `[…86c]`, `[…868]` |
| +0x70 | 0x1000e710 | (this, m, s) ret 0xc: 0x1000e500(m, s); kept (0): `[0x10012c10]` += 0x80, `[0x10012904]` += 4, `[0x10012900]` += 6 (the batch's vertex cursor, vertex and index counts) |
| — | 0x1000e500 | (m, s) cdecl: with s, its centre as it is (m+0xc bit 8) or through the top (0x1000e000) into `[0x10012c20]`, k = s+0xc; without, the top's translation, k = 0; refused (eax 1) when the depth `[0x10012c28]` is above the far `[0x100128f4]` (x87 fcomp/sahf, jbe: unordered kept) or below the near `[0x100128f8]` (jae: unordered refused); else the quad: k ≠ 0: 0x1000e040 (m bit 0) or 0x1000e1e0 (m, k); k = 0: 0x1000e370 or 0x1000e430 (m); eax 0 |
| +0xe8 | 0x1000fa80 | (this, out, in) ret 0xc: in through the top (four lanes: (x r0 + r3) + (y r1 + z r2)) at out; in null: the top's translation, 12 bytes |
| +0xf8 | 0x10003da0 | (this, sphere) ret 8: the view-space sphere against the near and far distances, then 0x10003bf0's four planes |
| +0x108 | 0x10003f40 | (this, light, sphere) ret 0xc: [lights.md](lights.md) « 0x1000b520 »'s reach test: st0 −1.0 beyond, else the squared distance (also stored at 0x10012948). Not an entry: its one caller, 0x1000b520, has it inlined (an entry was tried, 0 calls) |

A car's draw (exe 0x44c430, [../exe/cardraw.md](../exe/cardraw.md)) calls +0x90, +0xa0 (its
matrix), +0x3c (the projection's x, up to four times a car), its own +0x68 and the parts, and +0x98
for each car (0x442b30 for the player's class, 0x413e30 for the others').

**Checks** (GAMEHLE=check, 0 differ each; fast builds' traces and shots equal to cn_*, gate 1):
lot 1 (2026-11-16, traces/m1c_*, m1f_*): 0x1000f1d0, f250, f160, fa80, 0x10003da0 (counts in
analysis/hle/registry.toml). The others: below as they are checked.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0 differ, but a few calls a run of 0x10002980 and 0x100039c0 in the flags alone (as MGameD3D 0x10005dd0), and 0x1000d870 in ecx, edx and two stack words below esp (MGameD3D's state methods +0x94 and +0x124 keep their state outside what the check puts back: the second run takes their early path, as exe 0x46cdd0). 0x1000e000 is reached only from 0x1000e500's native code, checked with it.

**NEON (2026-11-18, TODO NEXT 0 (a3))**: 0x1000fa80, f280, f370, f4f0 and f580 compute their four
lanes with NEON (one vmul or vadd for each mulps or addps, in the listing's order), the matrix
rows read in place; f1d0 and f160 copy their 64 bytes with NEON's integer lanes (bit copies).
NEON flushes denormals and gives the default NaN, as the VFP does in RunFast: the float paths are
taken only when the game thread's FPSCR is RunFast (DN, FZ, round to nearest: hle_helpers.h
hle_neon_exact, the fast builds' default), where each lane is the same bits as the scalar SSE
emulation; with `ieee_fp=1` the scalar lanes run (out of line). On the PC the intrinsics are
src/hle/neon_emu.h's IEEE lanes, so the PC's traces and the check test the NEON code's order and
writes. Check: below, with the lot's run.

- **0x1000f190** (this, out) ret 8, the device's +0x8c ✅ (2026-11-20, check 0 differ over arcade, arcade_v2, SALU, champ10_1): the stack's top [BASE+0x12c68] (64 bytes) copied to out; xmm0-3 its rows, eax the top, ecx out.
