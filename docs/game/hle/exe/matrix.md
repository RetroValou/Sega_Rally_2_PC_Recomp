# The matrix at [0x54de20] (exe)

What the routines compute ([how to read these pages](../README.md)).

A point through the current matrix and its rotations about one axis.

Kernels (readable layer, 2026-11-09): `src/game/matrix.c` over `affine_matrix`
(`analysis/exe/structs.toml`), the matrix reached through `current_matrix`
(exe data symbol 0x54de20). A rotation's angle is the negated argument's low 16
bits, a signed integer, times the float at 0x4cf3b4 (read from the game, not
copied), its cosine and sine rounded to float before use
(`angle_cos_sin`). Rotation about x turns the columns y, z of each row
(i' = i c - j s, j' = j c + i s); about z, the columns x, y alike; about y the
columns x, z the other way (x' = x c + z s, z' = z c - x s).

Kernel check (2026-11-09): `GAMEHLE=check` arcade, SALU, probe 0 differ for the
four (traces/kc9_*); `GAMEHLE=1 FAST=1` probe, menus, arcade, SALU traces and
shots identical to traces/lf_*, gate 1 24/24 (traces/kf9_*).

## `exe:0x479990` — `matrix_transform_point`

**Computes** ✅: (x, y, z, &ox, &oy, &oz): the point through the matrix at [0x54de20] (3x3 then the translation at +0x24), each output a float, the x87 sums in the lift's grouping: ox = (z m2 + y m1) + (x m0 + t0), oy alike, oz = (x m6 + t2) + (z m8 + y m7). No flag written

**Calls**: 55 a step 🔶

**Check** ✅: 0 differ: arcade more than 153 308 calls, SALU more than 144 798

## `exe:0x4797b0`, `0x479850`, `0x4798f0` — `matrix_rotate_x`, `matrix_rotate_y`, `matrix_rotate_z`

**Computes** ✅: (angle): the matrix at [0x54de20] turned about one axis by the negated angle (its low 16 bits, an integer, times the float at 0x4cf3b4; cos and sin by libm as the lift's fsincos, stored as floats): columns +4/+8, +0/+8, +0/+4 of each row; the argument's slot keeps the negated value, flags are neg's

**Calls**: 14 a step each 🔶

**Check** ✅: 0 differ: arcade more than 38 298 calls each, SALU more than 35 697

**Gain**: —
