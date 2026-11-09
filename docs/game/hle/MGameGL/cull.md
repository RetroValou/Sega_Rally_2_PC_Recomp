# A sphere's visibility (MGameGL)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

The 3D device's method +0x100 (`0x10003e30`) and its plane test.

## `MGameGL:0x10003e30` — `sphere_cull`

**Computes** ✅: a sphere (x, y, z, radius) through the matrix at [BASE+0x12c68], stored with its radius at [BASE+0x1292c]; 0 when its near z is at or past the third argument or its far z at or before the near distance [BASE+0x128e0]; else `0x10003bf0` on it. ret 0xc

**Calls**: 1 010 a frame 🔶

**Check** ✅: see [« Checks over several routines »](../README.md#checks-over-several-routines)

**Gain**: —

## `MGameGL:0x10003bf0` — `sphere_planes_test`

**Computes** ✅: ecx a view-space sphere: 0 outside one of the four side planes (two floats each at [BASE+0x1289c], [+0x128a0], [+0x12898], [+0x12894], chosen by the sign of x and y against BASE+0x12940), else 2 if it crosses the near distance, 1 if not; `comiss` flags as the lift packs them

**Calls**: (in `0x10003e30`)

**Check** ✅: see [« Checks over several routines »](../README.md#checks-over-several-routines)

**Gain**: —

## Notes and earlier checks

The visibility loop's verdicts in one call (2026-11-05, MGameGL's `e30_batch`,
gfx_native.h `sr2_hle_e30_batch`): exe 0x452570 hands every entry before the
last with a model to one routine that reads the matrix, the four planes and the
two floats once (the per-entry `e30_verdict` reread them through a call the
compiler could not inline: ~340 cycles a test on the console, run22), the same
float operations; refused (-1, the per-entry path) when the table could overlap
any of them. Check: arcade 13 376 calls of 0x452570, SALU 7 501, 0 differ;
GAMEHLE=1 probe 7/7, menus 9/9, arcade 5/5, SALU shots and traces equal, gate 1
24/24 (traces/b5_*). Console (run23, with the light shader): 0x452570 1.09 → 0.73 ms a frame.

On the PS Vita, `e30_batch` puts four sphere centres at a time through the
matrix on NEON (2026-11-05, owner), only where no denormal can arise (every
factor zero or at least 2^-51, every translation zero or at least 2^-103:
NEON flushes denormals where the scalar VFP keeps them); any other lane is the
scalar code. The same multiplies and adds in the same order: the same bits.
The diagnostics app (SR2_DIAG) computes each NEON lane again in scalar and logs
« verdicts on NEON: N centres, D differ ». Linux has no NEON: there the scalar
code runs (check arcade 0 differ, traces equal, traces/nn_*).
