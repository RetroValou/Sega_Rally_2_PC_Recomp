# Per-object scene work (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

## `exe:0x46cfc0` — `object_items_draw`

**Computes** ✅: (ecx an object, list, count, a third argument) thiscall ret 0xc: [this+0x214] = 0, [this+0x9a80] = -1, then per 20-byte entry: an item with +0xc not -1 and bit 8 in [[this+0x18] + 4 * it] to 0x46d8f0, any other to 0x46cdd0, [this+8]'s +0x20 (it, entry+4), 0x4810b0 (thiscall arg 3) and [this]'s +0x64 (it, [item]); the count's slot decremented (dec: the callee's carry kept); then 0x46cec0. Registers at each call as the lifted code has them, read back from the callees

**Calls**: 1 a race frame, its loop per object; own ~0.16 ms

**Check** ✅: check: arcade 9 560, SALU 7 164 calls, 0 differ; GAMEHLE=1 traces as above

**Gain**: console ❓

## `exe:0x45d4a0` — `near_models_draw`

**Computes** ✅: (ecx an object, a point) thiscall ret 4: nothing when [[0x50afdc]+0x4c] or the mode's table (0x4cf410 / 0x4cf4dc, then 0x4cacb8 / 0x4caca8) gives no model; else the device's +0x90, and for each of the 128 slots at +0x2068 up to the first empty one with a model and +0x28 clear, within the float at 0x4956fc of the point on x/z (0x46b7a0 inline): +0x90, +0xa8, +0xe8, +0xf8, visible: [0x50b124]'s +0x1c, then +0x98; +0x98 at the end

**Calls**: ~5 a frame on the championship's longest course (0.5 ms own, 0.9 incl, console run2)

**Check** ✅: check champ10_1 95 502 calls, 0 differ

**Gain**: console ❓
