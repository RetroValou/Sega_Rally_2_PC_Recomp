# The exe's small vector helpers

What the routines compute ([how to read these pages](../README.md)). Read on the patched exe
(capstone, 2026-11-16). Called for each object by the draws (owner, 2026-11-16: the small lifted
functions); the bigger routines already run them inline (src/hle/exe/exe_shim.h `vec3_at`).

| Address | Computes ✅ (listing) |
|---|---|
| 0x46b660 | (f) cdecl, plain ret: eax = cvtss2si(f): f rounded to an integer by MXCSR's mode (nearest), 0x80000000 out of range. 4 238 calls/s in a race (console hot probe, 2026-11-15); the car's draw calls it thrice for a colour |
| 0x46b4f0 | (a) cdecl: eax = a & 0xffff; st0 = the float at 0x5ba000 + 8·eax (the angle table's first word) |
| 0x46b580 | (f) cdecl: xmm0 lane 0 = sqrtss(f) (the other lanes kept), stored at 0x5085c4, loaded (st0) |
| 0x46b670 | (a, b) cdecl: x87: ax·bx, ay·by, az·bz pushed, fxch st(2), faddp twice: st0 = (ax·bx + ay·by) + az·bz; eax a, ecx b |
| 0x46b6f0 | (out, a, b) cdecl: out = a + b, as 0x46b730 |
| 0x46b7a0 | (v) cdecl: x87: x², y², z² pushed, fxch st(2), faddp twice, fsqrt; eax v. 4 930 calls/s in Riviera |
| 0x46b820 | (out, v, a) cdecl: a &= 0xffff, c = [0x5ba000 + 8a], s = [0x5ba004 + 8a]; out = (vx, vy·s − vz·c, vy·c + vz·s), single precision; eax out, ecx/edx the two words' addresses, xmm0-4 |
| 0x46b880 | (out, v, a) cdecl: the same table: out = (vz·c + vx·s, vy, vz·s − vx·c) |
| 0x46b770 | (v) cdecl: v's four lanes × rsqrtps of their squares' sums (lanes shuffled 9 and 0x12), stored back (objview.c vnorm_at) |
| 0x46b5a0 | (f) cdecl: xmm0 lane 0 = rcpss(f), stored at 0x5085cc, loaded (st0) |
| 0x46b730 | (out, a, b) cdecl, plain ret: out = a − b, three subss made before the three stores; xmm0-2 the results (upper lanes zero), eax out, ecx a, edx b. 5 453 calls/s |

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0 differ.
