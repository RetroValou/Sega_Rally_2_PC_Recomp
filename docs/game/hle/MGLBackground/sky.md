# The background's vertex loops (MGLBackground)

What the routines compute ([how to read these pages](../README.md)). Read on the patched
MGLBackground.dll (capstone, 2026-11-16). The background (the sky's band) is a vertex list A =
`[this+0x10]`: `[A+8]` vertices (stride 0x20) from `[A+0xc]`, written to `[A+0x4c]`. A descriptor
V drives it: V's word (+0) the mode, +4 an angle (16 bits, the table at BASE+0xe000: two floats
an entry), +8/+0xc a centre, +0x10/+0x14 a scroll.

| Address | Computes ✅ (listing) |
|---|---|
| 0x10003360 | (this, V) ret 8: bit 17 with bit 0: 0x10002f80(A, V); bit 17 alone: each vertex's +0x18/+0x1c (texture) + (V+0x10, V+0x14), two lanes (movlps, addps); bit 16 alone: the same on +0/+4 (positions); bits 16 and 0: the positions turned: (x − V+8, y − V+0xc) broadcast (shufps 0xf0) × the table's two floats (one copy shuffled 1, the other xored with the 16 bytes at BASE+0xb180) + the centre (with bit 1, + the scroll); neither bit: nothing |
| 0x10002f80 | (A, V) cdecl: r = (A+0x48 × −1 × −320) / (V+0xc − 240) (x87, the constants at BASE+0xb15c, 0xb150, 0xb158); `[BASE+0xc520]`'s +0x7c (it, BASE+0xc540, V+8, r) writes a point; c = (point.x × A+0x34 + A+0x3c, point.z × A+0x38 + A+0x40); the texture coordinates (+0x18) turned as above about c (sign mask BASE+0xb1a0), the scroll with V's bit 1 |

The xmm registers' upper lanes: movlps and register movss keep them, so the registers the routines
leave carry their entry values there, as the shims reproduce (MGLBackground/sky.c).

A NEON candidate (the loops are four-lane float work over every vertex): after the check.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0 differ.
