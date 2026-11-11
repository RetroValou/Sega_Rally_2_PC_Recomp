# What is drawn: sphere tests and the scene list (exe)

What the routines compute ([how to read these pages](../README.md)).

The scene list's entries and objects tested against the view by the 3D device, the visible ones drawn. The batch of the loop's tests is in [MGameGL/cull.md](../MGameGL/cull.md).

## `exe:0x452570` — `scene_list_draw`

**Computes** ✅: (ecx the scene list, mode), once a frame: the list's entries with a model through 0x452af0 (its routine called directly, not through the dispatch), counted; none, nothing more; else the draw's float (0.8) and flags from [0x50b108], the device's +0x28 (0), `0x46d240` (thiscall [0x50b110]: the list's +8, the float, [0x505200], the flags, the count), +0x28 again. ret 4, the pushed ecx slot holding the float (2026-11-05, fast builds and check builds: when the device's +0x100 is MGameGL's lifted test and the table cannot overlap what the loop reads, every entry but the last tested gets only MGameGL's verdict, `e30_verdict`, the same float operations with comiss as C compares, and its table slot; the last runs the whole way, so registers, flags, xmm, frames and the scratch are the lifted loop's; 0x10003bf0's return slot written when an earlier test reached it; the table touched as one block, so the check compares it)

**Calls**: 1 a frame, its loop 1 420 calls (console run7: 0.84 ms own, 4.15 incl)

**Check** ✅: arcade 12 874 calls, SALU 8 490: 0 differ; GAMEHLE=1 arcade, SALU traces equal and shots 0 px (2026-11-04)

**Gain**: check with the loop in one go (2026-11-05): arcade 12 568 calls, SALU 7 501, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1

## `exe:0x46d240` — the scene list's quads

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx this = [0x50b110]; list, f, a, flags, count)`, thiscall, `ret 0x14`,
once a frame from 0x452570 (its arguments `f`, `a` and `flags` are not read). The frame:
`sub esp, 0x30` and four pushes.
- Before: the state calls, each a method called through its vtable with its arguments
  pushed: `[this+4]`'s +0xe8 (1), +0xe4 (0), `[this+8]`'s +0x18 (0), `[this+4]`'s +0xac
  (−1); `[this+0x9a80]` = 0x1b00 and `[this]`'s +0x54 with a pointer to a local holding
  0x1b00; `[0x50b114]`'s +0x94, `[0x50b118]`'s +0x13c (1, 0x508608), `[0x50b114]`'s
  +0x8c (0x508648), `[0x50b118]`'s +0x148 (0x508648), `[0x50b114]`'s +0x98,
  `[this+4]`'s +0x94 (0x1e2, 8).
- The batch: its vertices at `[this+0x5670]`, its indices 0x1f400 bytes on. Each of the
  `count` entries of `list` (a pointer each, null skipped) is four 32-byte vertices; each
  goes through `[this]`'s method +0xe8 (MGameGL 0x1000fa80: the point through the
  current matrix, 16 bytes) into the batch, and is kept while its depth (+8, an x87
  compare) is below the float at 0x49e010 and not below the float at 0x49533c
  (unordered refuses). All four kept: their colours (+0x10) copied into the batch, 4
  vertices and 6 indices more; at 4 000 vertices the batch is drawn by `[this+4]`'s
  +0xc4 (batch, count, indices, index count) and starts again. One refused: the write
  position goes back to the quad's first vertex. The count of vertices, of indices,
  the entries left and the list pointer live in the frame and the argument slots.
- After: the rest of the batch drawn the same way, then `[0x50b118]`'s +0x148
  (0x508608), `[this+4]`'s +0xe4 (1) and +0xe8 (0), `[this+8]`'s +0x18 (1).

**The shim** (src/hle/exe/visibility.c `hle_46d240`): the state calls and the batch's
draws through their methods as the lifted code makes them (`method_at`); the
vertices' 0x1000fa80 by MGameGL's own routine (`sr2_hle_gl_method_at`, gfx_native.h)
when the method is that one, else through its method; the depth tests and the colour
copies natively. Registers, flags, frames, the x87 window (each `fld`/`fcomp` pair
zeroes st(7)) as the lifted code leaves them.

**Calls**: 1 a frame. **Check** ✅: arcade 6 798, SALU 8 522, champ10_1 18 547 calls, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*). The first check (traces/w2c_*) differed in 40 % of the calls: the count's argument slot, reused as the quads' counter, lies outside the window the check puts back, so its second run read a rewritten count; named by hle_touch since.

## `exe:0x47bed0` — the scene drawn

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx the scene; three arguments)`, thiscall, `ret 0xc`, a method (vtables
0x49dba8, 0x49dcd0, 0x4a13f0), once a frame. The frame: `sub esp, 0x18`, `push esi`; the
scene kept in a local.
- `[0x50b118]`'s +0x108 (1); 0x470ff0, 0x47b170 (thiscall, the scene); `[0x5530f8]` = 0;
  0x47b470; then 0x47bdb0 (arguments 1 and 3) when the scene's +0x22e4 is not zero and
  bit 4 of `[[0x50b108]+0x44]` is clear, else 0x47b8b0 (the same arguments). These fill
  the list of `[0x5530f8]` entries of 0x14 bytes at 0x54e2c0, each starting with an
  object pointer.
- The sort: each entry against every later one, the two swapped (through a 20-byte
  local) when the first's object's +0xc is above the second's (unsigned): an exchange
  sort, so the order of equal keys is the one this procedure gives.
- `[0x50b118]`'s +0xfc (1); when `[0x553504]` is not zero, `[0x50b118]`'s +0xe4 (1)
  around the next call and +0xe4 (0) after; 0x46cfc0 (thiscall `[0x50b110]`; 0x54e2c0,
  the count, `[0x50afd8]`); 0x47b610 (thiscall the scene; argument 2).

**The shim** (src/hle/exe/visibility.c `hle_47bed0`): the calls as the lifted code makes
them; the sort natively on a copy of the keys and entries (`bed0_sort`, the same
exchange, so the same order), written back with the frame's swap slot as its last swap
left it; the loop's registers as it ends.

**Calls**: 1 a frame; ~100 entries (🔶, from the PC's instruction count).
**Check** ✅: arcade 8 867, SALU 9 261, champ10_1 20 994 calls, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*).

## `exe:0x47c050` — the scene's nodes collected

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx kept; node)`, thiscall, `ret 4`, from the scene's passes and
recursively. For the node and its siblings (+0x64), while not null: when its level (+0x6c)
is not above `[[0x50afdc]+0x4c]` (unsigned), the next entry of the list at 0x54e2c0
(`[0x5530f8]` entries of 0x14 bytes) gets its centre (+0x10) through the device
`[0x50b114]`'s +0xe8 (MGameGL 0x1000fa80, 16 bytes at the entry's +4) and its radius
(+0x1c) at the entry's +0x10; the device's +0xf8 (0x10003da0, the view-space sphere
test) on it; passed, the entry's +0 = the node, the count + 1. Then the node's
children (+0x60) the same way. Flags of `test edi, edi` (zero) at the end.

**The shim** (src/hle/exe/visibility.c `hle_47c050`): the recursion natively (each
level's frame written as the lifted code's), the two methods by MGameGL's routines
(`sr2_hle_gl_method_at`) when they are those, else through their calls.

**Calls**: ~20 a frame (the top-level and recursive entries), each walking its siblings.
**Check** ✅: arcade 94 669, SALU 153 304, champ10_1 235 920 calls, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*).

## `exe:0x452af0` — `scene_entry_cull`

**Computes** ✅: (ecx an entry, index): the entry's sphere tested by the 3D device's method +0x100 (MGameGL `0x10003e30`, far 75.0), called as the lifted code calls it but with the indirect call's target looked up once and kept while the modules stay as they are (`sr2_modules_gen`, platform/common/modules.c); when the method is MGameGL's lifted 0x10003e30 its routine is called straight away (published by MGameGL_hle.c, gfx_native.h `SR2_HLE_DIRECT`; not in check builds), without the lifted entry and the module's dispatcher (2026-11-05: probe, menus, arcade, SALU traces and shots equal, gate 1); visible, the entry's +0x10 into the table at [0x4d6a40]+8 at the index, else 0. ret 4

**Calls**: ~1 420 a race frame (console run7: 2.27 ms own)

**Check** ✅: arcade 18.8 M calls, SALU 75.9 M: 0 differ; GAMEHLE=1 probe, arcade, SALU, menus shots and traces equal

## `exe:0x45e2f0` — `object_cull_draw`

**Computes** ✅: (ecx an object) thiscall, a method (0x49db90): [this+0x5c] = [[this+0xc]+0x1c]; the device [0x50b114]'s +0x100 on the sphere this+0x50, far 10000.0 (MGameGL's sphere test, its routine straight away as from 0x452af0); visible: +0x90, +0xa0 (this+0x10), 0x46cef0 (thiscall [0x50b110], [this+0xc]), +0x98

**Calls**: ~30 a race frame

**Check** ✅: check: arcade 278 960, SALU 540 138 calls, 0 differ; GAMEHLE=1 traces as above

**Gain**: console ❓
