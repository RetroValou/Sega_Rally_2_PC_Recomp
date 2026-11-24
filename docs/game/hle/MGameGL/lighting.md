# Vertex lighting (MGameGL)

What the routines compute ([how to read these pages](../README.md)).

The lighting kinds the vertex loop (`0x1000cce0`, [mesh.md](mesh.md)) calls through [BASE+0x129e8], and the point lights.

## `MGameGL:0x1000c5f0` — `light_directional`

**Computes** ✅: a vertex's packed colour: its normal (+0xc/+0x10/+0x14) dotted with the light direction at [BASE+0x1288c], plus the parameters' +0x34, absolute, minus +0xc, times +0x1c, broadcast, plus four bases, floored by four minima (parameters at [BASE+0x129ac]), three of them converted and packed with +0x30. SSE in `float`; cvtss2si without libm in MXCSR's default mode (`hle_cvt_i32`: all 2^32 floats equal to `sse_cvt_i32`, 27 s on the PC)

**Calls**: 1 460 a frame 🔶

**Check** ✅: « Notes and earlier checks » below; see [« Checks over several routines »](../README.md#checks-over-several-routines)

**Gain**: ARM, static: 479 instructions, 17 calls lifted

## `MGameGL:0x1000c850` — `light_kind_directional`

**Computes** ✅: `0x1000c5f0` (esi) stored at edi+0x10, 0 at edi+0x14

**Calls**: 1 410 a frame 🔶

**Check** ✅: « Notes and earlier checks » below; see [« Checks over several routines »](../README.md#checks-over-several-routines)

**Gain**: ARM, static: 239 instructions, 6 calls lifted

## `MGameGL:0x1000c870` — `light_kind_directional_points`

**Computes** ✅: `0x1000c5f0`'s colour at edi+0x10, 0 at +0x14, then `0x1000c2d0`

**Calls**: ~530 a frame (0.40 ms)

**Check** ✅: « Notes and earlier checks » below; see [« Checks over several routines »](../README.md#checks-over-several-routines)

## `MGameGL:0x1000c2d0` — `light_points`

**Computes** ✅: the point lights (esi the source vertex, edi the copy): with [BASE+0x12954] the normal through the 3x3 at [BASE+0x12c68] into [BASE+0x12960]; the position through the matrix; per light (64 bytes from [BASE+0x12964], [BASE+0x1295c] of them; flags +0x1c) its weight at +0x38: 1 - k d² under the range, inside the cone (bit 8), times 1 - dot·rsqrtss(d²) when facing (bit 4); when one is lit the two colours (+0x10, +0x14) get each light's colour times its weight added, clamped, stored. Declines a light count of 0 (the lifted loop would run 2^32 times)

**Calls**: ~870 a race frame (console run7: 0.94 ms)

**Check** ✅: « Notes and earlier checks » below; see [« Checks over several routines »](../README.md#checks-over-several-routines)

## `MGameGL:0x1000c700` — `light_kind_directional2`

**Computes** ✅: (vertex, out) cdecl: c5f0's colour at out+0x10 and a second term (normal · [BASE+0x12880] + BASE+0x113d0's float, × the parameters' +0x2c, + their +0x20's four, floored by BASE+0x129d0's four, packed) at out+0x14; xmm0-2 and xmm4-6 as left by the lifted code. With it 0x1000cce0's routine takes the kinds 0x1000c830 (c700) and 0x1000c840 (c700, then c2d0), and in fast builds defers them to the draw (core 1; the GPU's shader does not take the second term)

**Calls**: 887 a frame in the 10-year championship (2026-11-05, console up to 6.3 ms a frame)

**Check** ✅: check champ10_1 580 563 calls (per-routine count: the check log); GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

## `MGameGL:0x1000c890` / `0x1000c8b0` — `light_kind_specular`, `light_kind_specular_points`

**Computes** ✅ (read on the patched module's lift, 2026-11-24): (esi the source vertex, edi the
copy), reached only from the vertex loops' call (not in the table). `0x1000c680` (cdecl, the source
vertex: the normal · the second light [BASE+0x12880], + the float at BASE+0x113b0, × the
parameters' +0x2c, + their four +0x20.., floored by BASE+0x129b0's four, three converted and packed)
at edi+0x10; `[[BASE+0x129ac]+0x30] | 0xffffff` at edi+0x14 (ecx). c8b0 then `0x1000c2d0` on the
same pair. c890: `push esi`, the call, `add esp, 4`, the flags of `or ecx`; c8b0: `push edi`, `push
esi`, the call, the stores, 0x1000c2d0, the flags of `add esp, 8`. The kind the device's 0x1000d870
picks for render flags bits 0 and 0x1000 (c8b0 with lights, c890 without).

**Why** (2026-11-24, owner: « rend HLE l'éclairage encore lifté »): run107's Riviera (steps
18000-21000) still ran 0x1000cce0 lifted once a frame with c8b0 (incl 0.14 ms a frame with the lifted
c2d0, c8b0, c680). Now 0x1000cce0 and 0x1000cd30 take kinds 6 (c890) and 7 (c8b0) natively
(lighting.c `light_kind_at`), and in fast builds the deferred lighting lights them on the render
thread's CPU (`c680_pure`; the GPU's shader does not take them: light_to_gpu answers 0).

**Check** ✅ (2026-11-24): GAMEHLE=check (traces/lkc_*) 0x1000cce0 arcade 542 890, arcade_v2 1 072 395,
SALU 546 688, champ10_1 2 247 975 calls and 0x1000cd30 62 180 / 132 444 / 40 694 / 78 644: 0 differ;
MGameGL's declined calls 0 (39 796 in arcade_v2, 43 006 in champ10_1 before: these kinds); traces equal
to traces/a2c_*. Fast build (traces/lkf_*): probe, menus, arcade, arcade_v2, SALU, champ10_1 = cn_*.

## Notes and earlier checks

Check of the three lighting routines and of every routine's memory (2026-11-03): each
routine names the memory it writes outside the stack (`hle_touch`), which the check
puts back before the lifted run and compares after it (until then only the stack
window was compared, and 0x1000c2d0's colours, read then written, showed 1 392
differences that were the check's: the lifted code ran on the native result).
probe, arcade, SALU: 0 differ in every module (arcade MGameGL 23.1 M calls with
0x1000c2d0 52 884, 0x1000c870 266 042, 0x1000cce0 286 232; SALU 80.7 M with
126 976, 10 013, 279 121; the exe's 2.1 M and 0.5 M). GAMEHLE=1: probe 7/7, arcade
5/5, SALU 5/5, menus 9/9 shots and the four traces equal to traces/gc_*.

The lighting's inputs also as GPU uniforms (`light_to_gpu`, the `light_shader`
option of src/dx6/README.md): every kind since 2026-11-11 (owner: the release's first
championship race bound by the render thread, the CPU lighting 4-5 ms a frame there):
0x1000c850 / c870 (c5f0's colour, hal_light kind 0), 0x1000c830 / c840 (c700's two colours:
the second, (dot(n, l2) + k2) × [q+0x2c], max'd with q+0x20.. and the floor, kind 1), 0x1000c810
(the source's colours, kind 2), then the point lights for c870, c810 and c840 added to both
colours (the second from its own start, no longer from zero); at most HAL_LIGHTS_MAX point
lights on, the colour word's low bits clear, the mask (c700's own for c830 / c840) the absolute
value's; anything else lit on the CPU as before. Measured (Linux, fast): traces identical;
with `light_shader=1` (per vertex) the shots against the CPU's lighting: RMSE ≤ 0.0006 but one
(arcade s11000, an exhaust flame's light: 0.0052), the colours kept in float instead of bytes;
with 2 (point lights per pixel; the default until the owner found it bound the Vita's GPU in
play, 1 since 2026-11-11) up to 0.012 (that flame now lights the road under
the car, which per-vertex lighting of large triangles missed) (traces/lg_*, lg1_*).
