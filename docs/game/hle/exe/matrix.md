# The matrix at [0x54de20] (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

A point through the current matrix and its rotations about one axis.

## `exe:0x479990` — `matrix_transform_point`

**Computes** ✅: (x, y, z, &ox, &oy, &oz): the point through the matrix at [0x54de20] (3x3 then the translation at +0x24), each output a float, the x87 sums in the lift's grouping: ox = (z m2 + y m1) + (x m0 + t0), oy alike, oz = (x m6 + t2) + (z m8 + y m7). No flag written

**Calls**: 55 a step 🔶

**Check** ✅: 0 differ: arcade more than 153 308 calls, SALU more than 144 798

**Gain**: —

## `exe:0x4797b0`, `0x479850`, `0x4798f0` — `matrix_rotate_x`, `matrix_rotate_y`, `matrix_rotate_z`

**Computes** ✅: (angle): the matrix at [0x54de20] turned about one axis by the negated angle (its low 16 bits, an integer, times the float at 0x4cf3b4; cos and sin by libm as the lift's fsincos, stored as floats): columns +4/+8, +0/+8, +0/+4 of each row; the argument's slot keeps the negated value, flags are neg's

**Calls**: 14 a step each 🔶

**Check** ✅: 0 differ: arcade more than 38 298 calls each, SALU more than 35 697

**Gain**: —
