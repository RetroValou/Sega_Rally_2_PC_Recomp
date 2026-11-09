# Screen-space sprites (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

## `exe:0x454cf0` — `sprites_draw`

**Computes** ✅: (ecx a pass, count, index) thiscall ret 8: screen-space sprites (three XYZRHW vertices each) for up to `count` items, the 3D device's projection and tests, then drawn by the 2D device; every step as the lifted code, its indirect calls' targets cached

**Calls**: ~0.3 a frame in the championship's longest course (1.6 ms own a frame on the console); since 2026-11-06 its helpers 0x46b730, 0x46b7c0, 0x46b7a0, 0x46b660, 0x46b580, 0x46b5a0 inline (`inl_*`, as their lifted code leaves the machine)

**Check** ✅: check champ10_1 5 853 calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

**Gain**: console ❓
