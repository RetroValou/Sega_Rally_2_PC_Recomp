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

## The course objects: classes, loops and draws (2026-11-14)

What they are (✅ code read on the patched exe, study/crowd.md): the course's placed objects
(kinds from the table at 0x4ca698, pools from 0x4caba0, made by the factory 0x45c5f0) are listed
at the course manager's +0x60 (count +0x5c) and in 12 category lists (from [+0x22d8] + 0x10).
Their classes share one method layout: +4 « active » (0x455840: `[+0x2c] & [0x4a1728]` not
zero, for most classes; 0x456e10 on `[+0x28] & [0x49d440]` for the standing crowd), +8 the
wake check, +0xc / +0x10 the sleep checks, +0x24 / +0x28 / +0x2c the follow-ups, +0x38 the draw.

### `exe:0x47af90` — the step's object loop · `exe:0x47b530` — the category lists

**Computes** ✅: (ecx the manager; a1, a2, a3) thiscall ret 0xc. 0x47af90: for each placed
object, its +4; active: +0xc, and when that returns 0 +0x10 (a1, a2, a3); either set: +0x28. Not
active: +8 (a1, a2, a3); set: +0x2c (the manager) then +0x24. The argument slots a2 and a3 hold
the list's cursor and remaining count during the loop. Then 0x47b530 (a1, a2, a3): nothing when
the race block's +0x38 is 4 with bit 0x20 of its +0x44; else the same per object over the 12
category lists (each a chain of groups by +8, each group's objects from +4 chained by +8).

**The shims** (src/hle/exe/objloop.c): the lifted sequence of calls, the objects' trivial
methods written out (0x455840, 0x456e10, 0x455850 the flag clear, the `xor eax, eax` and bare
`ret` methods), the others called. **Check**: trace-only (their callees change the objects'
state and draw the RNG: run twice, the check would play them twice); proven by the traces.

### `exe:0x47b030` — the object draw loop

**Computes** ✅: (ecx the manager) plain ret: each placed object's +4; active: its +0x38.

### `exe:0x459ff0` — a street lamp's draw (`gaitou`, vtable 0x49daa0)

**Computes** ✅: (ecx the lamp) plain ret: the device's +0x100 on its centre (+0x30), radius
150.0; visible: the state device's +0xac (the model's +0xc), +0xe8 (1), +0xf0 (1), +0xe4 (0);
[[0x50b110]+0xf688] = 0 and [[0x50b110]+8]'s +0x18 (0); the device's +0x90, +0xa8 (+0x30,
+0x34, +0x38), +0x54 (the model's +4), +0x64 (the model's first word), +0x98; then
[..+0xf688] = 1 and +0x18 (1).

### `exe:0x45a4e0` — a billboard's draw (`plTex01-07`, `4tex_root`, vtable 0x49dae8)

**Computes** ✅: (ecx the billboard) plain ret: nothing when its +0x2c has bit 0x20000 (set by
the view check 0x45a310) or it has no model (+0x28); else the device's +0x90, +0xa8 (+0x30..),
+0x100 on the model's +0x10, radius 240.0; visible: the state device's +0xec (5, 2), its +0x48
(the model), +0xec (5, 6); then +0x98. Its +0x48, **0x45a580** (inline when the table holds it):
the device's +0xe8 of the zero point (the current origin, 16 bytes); +0x68 = +0x74, +0x70 = the
model's +0xc; 0x46d560 (ecx [0x50b110]; +0x54, the object + 0x5c, the origin's lane 2), ret 4.

### `exe:0x46d560` — `item_queue` (with 0x46c140)

**Computes** ✅ (read 2026-11-20; check 0 differ over arcade, arcade_v2, SALU, champ10_1,
traces/p11c_*): (ecx the renderer; model, item, key) ret 0xc. When the item's pass (+0x14) is not
−1 and bit 3 of the renderer's table +0x18 at it is set: 0x46c140 (model, item, key): with fewer than
256 queued (+0x238), entry +0x23c + 0x54 × count gets the 3D device [renderer]'s +0x8c (MGameD3D's
current matrix, 64 bytes: MGameGL 0x1000f190), +0x40 the model, +0x44 the item, +0x48 key &
0x7fff80, +0x4c the key as a float (fld / fstp), count + 1. Else drawn at once: [renderer]'s +0x3c
(a depth bias from [0x4cdcc8] − [0x49e014] when the item's +0x10 has bit 0x1000, else
0xbc241d16), the texture state through [renderer+4]'s +0xf0, +0xe8, +0xac when the pass changed
(+0x214), +0x74 (model, item), +0x3c (0). The native routine takes the queued path, declines the
other and a full list.

### The crowd's walks: `exe:0x458780`, `0x457200`, `0x458db0`

**Computes** ✅: (ecx the person; the first node, a second argument) a node chain (+0x14 the
next, +0x10 the children, +0 the part's model): per node the device's +0x90 (push); +0xa8
(translate) by the node's +4 array for the frame (12 bytes an entry) or its model's +0x20;
the turns +0xdc, +0xd4, +0xcc from its +8 array or the model's +0x30; +0x64 the model's first
word; the children through the object's +0x48 (children, 0); +0x98 (pop).
- 0x458780 (people jumping aside, `esc_L/R`): frame +0x50; each turn made when not zero.
- 0x457200 (moving crowd, `hito00-06`): translate by the model's +0x20; one turn, +0xdc, from
  the +8 array's word +8 at frame +0x50 >> 1.
- 0x458db0 (the starter, ret 4): per node first the state device's +0xac (the model's +0xc)
  and +0xe8 (that texture != [0x4ca530]); a model whose +0x68 is 3: +0x94, +0x64, +0x98 and the
  walk stops; else as 0x458780 (frame +0x50 >> 1, the three turns made), then the model's
  +0x70 through the device's +0x128 (+0x70, +0x74) when set, children through +0x68.

MGameGL's matrix methods (+0xa8 0x1000f370, +0xcc 0x1000f4f0, +0xd4 0x1000f580, +0xdc
0x1000f610) were tried natively (2026-11-14) and dropped: on the PC they cost more instructions
than their lifted SSE code (study/crowd.md); the walks call them lifted.
