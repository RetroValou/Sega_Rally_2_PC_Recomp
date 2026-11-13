# Per-object scene work (exe)

What the routines compute ([how to read these pages](../README.md)).

## `exe:0x46cfc0` — `object_items_draw`

**Computes** ✅: (ecx an object, list, count, a third argument) thiscall ret 0xc: [this+0x214] = 0, [this+0x9a80] = -1, then per 20-byte entry: an item with +0xc not -1 and bit 8 in [[this+0x18] + 4 * it] to 0x46d8f0, any other to 0x46cdd0, [this+8]'s +0x20 (it, entry+4), 0x4810b0 (thiscall arg 3) and [this]'s +0x64 (it, [item]); the count's slot decremented (dec: the callee's carry kept); then 0x46cec0. Registers at each call as the lifted code has them, read back from the callees

**Calls**: 1 a race frame, its loop per object; own ~0.16 ms

**Check** ✅: check: arcade 9 560, SALU 7 164 calls, 0 differ; GAMEHLE=1 traces as above

## `exe:0x45d4a0` — `near_models_draw`

**Computes** ✅: (ecx an object, a point) thiscall ret 4: nothing when [[0x50afdc]+0x4c] or the mode's table (0x4cf410 / 0x4cf4dc, then 0x4cacb8 / 0x4caca8) gives no model; else the device's +0x90, and for each of the 128 slots at +0x2068 up to the first empty one with a model and +0x28 clear, within the float at 0x4956fc of the point on x/z (0x46b7a0 inline): +0x90, +0xa8, +0xe8, +0xf8, visible: [0x50b124]'s +0x1c, then +0x98; +0x98 at the end

**Calls**: ~5 a frame on the championship's longest course (0.5 ms own, 0.9 incl, console run2)

**Check** ✅: check arcade 69 783, SALU 10 775, champ10_1 95 502 calls, 0 differ (2026-11-13: the x/z distance test computed in native double, the same operations as the x87 sequence, the x87 window written as that sequence leaves it; the sequence itself kept where a push or pop would move the window); fast arcade, SALU, champ10_1 traces and shots identical to traces/kg_*, gate 1 (traces/nmf_*)

**Gain**: console ❓

## `exe:0x45a310` — an object's view check

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx the object; p, q, a third argument)`, thiscall, `ret 0xc`, a method
(slot 5 of the vtable at 0x49dae8), under the step: ~72 calls a frame in champ10_1's
second race only (the hot probe's tags, traces/tg_champ2). The frame: `sub esp, 0x40`,
three pushes.
- `d = p − the object's +0x30` (0x46b730: three SSE subtractions; p's fourth word kept
  as the fourth lane), its three floats copied through the x87 and normalized by
  0x46b770 (four lanes: each scaled by the SSE estimate `rsqrtps` of its lane of
  `((x²+y²)+z², (y²+z²)+x², (z²+x²)+y², (w²+x²)+x²)`; the fourth lane is a stack word
  never written here).
- `dot(n, q)` (0x46b670, x87: `(n.z q.z) + ((n.y q.y) + (n.x q.x))`) times the float
  at 0x49db34, stored to float (into p's argument slot) and converted by 0x46b660
  (`cvtss2si`, rounded to nearest as the lift has it): the object's +0x74.
- Unless the race block's +0x38 is 5 or 6: `|p − the object's +0x30|` (0x46b730, then
  0x46b7a0: `√((z²) + ((y²) + (x²)))`, x87) against `[[0x50afdc]+0x88]`; above it
  (ordered): the object's +0x2c = (its old value with `[0x4a1728]`'s bits cleared) |
  0x20000, eax 1. Otherwise eax 0.

**The shim** (src/hle/exe/objview.c): the five callees inlined, each leaving the
registers, xmm and frames as its lifted code (exe_shim.h `vec3_at` for 0x46b730); the
x87: 0x46b670 and 0x46b7a0 each go three deep and come back balanced, so st(5)..st(7)
end zero.

**Calls**: 72 a frame in the second race. **Check** ✅: champ10_1 497 155 calls, 0 differ (arcade and SALU have none); GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*).
