# What is drawn: sphere tests and the scene list (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

The scene list's entries and objects tested against the view by the 3D device, the visible ones drawn. The batch of the loop's tests is in [MGameGL/cull.md](../MGameGL/cull.md).

## `exe:0x452570` — `scene_list_draw`

**Computes** ✅: (ecx the scene list, mode), once a frame: the list's entries with a model through 0x452af0 (its routine called directly, not through the dispatch), counted; none, nothing more; else the draw's float (0.8) and flags from [0x50b108], the device's +0x28 (0), `0x46d240` (thiscall [0x50b110]: the list's +8, the float, [0x505200], the flags, the count), +0x28 again. ret 4, the pushed ecx slot holding the float (2026-11-05, fast builds and check builds: when the device's +0x100 is MGameGL's lifted test and the table cannot overlap what the loop reads, every entry but the last tested gets only MGameGL's verdict, `e30_verdict`, the same float operations with comiss as C compares, and its table slot; the last runs the whole way, so registers, flags, xmm, frames and the scratch are the lifted loop's; 0x10003bf0's return slot written when an earlier test reached it; the table touched as one block, so the check compares it)

**Calls**: 1 a frame, its loop 1 420 calls (console run7: 0.84 ms own, 4.15 incl)

**Check** ✅: arcade 12 874 calls, SALU 8 490: 0 differ; GAMEHLE=1 arcade, SALU traces equal and shots 0 px (2026-11-04)

**Gain**: check with the loop in one go (2026-11-05): arcade 12 568 calls, SALU 7 501, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1

## `exe:0x452af0` — `scene_entry_cull`

**Computes** ✅: (ecx an entry, index): the entry's sphere tested by the 3D device's method +0x100 (MGameGL `0x10003e30`, far 75.0), called as the lifted code calls it but with the indirect call's target looked up once and kept while the modules stay as they are (`sr2_modules_gen`, platform/common/modules.c); when the method is MGameGL's lifted 0x10003e30 its routine is called straight away (published by MGameGL_hle.c, gfx_native.h `SR2_HLE_DIRECT`; not in check builds), without the lifted entry and the module's dispatcher (2026-11-05: probe, menus, arcade, SALU traces and shots equal, gate 1); visible, the entry's +0x10 into the table at [0x4d6a40]+8 at the index, else 0. ret 4

**Calls**: ~1 420 a race frame (console run7: 2.27 ms own)

**Check** ✅: arcade 18.8 M calls, SALU 75.9 M: 0 differ; GAMEHLE=1 probe, arcade, SALU, menus shots and traces equal

**Gain**: —

## `exe:0x45e2f0` — `object_cull_draw`

**Computes** ✅: (ecx an object) thiscall, a method (0x49db90): [this+0x5c] = [[this+0xc]+0x1c]; the device [0x50b114]'s +0x100 on the sphere this+0x50, far 10000.0 (MGameGL's sphere test, its routine straight away as from 0x452af0); visible: +0x90, +0xa0 (this+0x10), 0x46cef0 (thiscall [0x50b110], [this+0xc]), +0x98

**Calls**: ~30 a race frame

**Check** ✅: check: arcade 278 960, SALU 540 138 calls, 0 differ; GAMEHLE=1 traces as above

**Gain**: console ❓
