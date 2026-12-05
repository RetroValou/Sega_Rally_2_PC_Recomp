# The ground under a point (exe)

What the routines compute ([how to read these pages](../README.md)).

The collision ground: which triangle of the course holds a point, the walk from triangle to triangle, the normal and height.

## `exe:0x478390` (with `0x478350` inlined) — `ground_find_triangle`

**Computes** ✅: the node's first triangle under a point on the x/z plane, or 0: the point in the node's circle (`0x478350`: centre +0x40/+0x48, radius +0x4c, `r² ≥ dx² + dz²`), then for each of the node's triangles (count +0x3c, array +0x38 of 32-byte entries: a vertex base and three 16-bit indices of 32-byte vertices, x +0, z +8) three edge tests by cross products. Its frame: ebp-0x10 the triangles left, -0xc the last verdict, -8/-4 and the first argument's slot the last triangle's vertices. The x87 code goes five deep: st(3)..st(7) zeroed as the lifted pops leave them

**Calls**: 31 a race step; 28.75 % of a race on the console (2026-11-02, before PCR-32), ~2.8 ms a frame now 🔶

**Check** ✅: « Notes and earlier checks » below; see [« Checks over several routines »](../README.md#checks-over-several-routines)

**Gain**: ARM, static: 1 878 instructions, 58 calls, 693 loads/stores lifted (both functions) → 256, 2 `memset`; console ❓

## `exe:0x4785a0` — `ground_walk_triangle`

**Computes** ✅: (object, to, from): the triangle holding `to`, by a walk from the object's current triangle (+0x30, when it holds `from`): at most 16 triangles, each left by the edge (0-2, 2-1, 1-0; neighbours at +0x10, +0xc, +0x8) the segment crosses with a parameter in [0x4952f4's float, 1.0]; 0 otherwise. The segment's dx/dz rounded to float in its frame; the same three edge tests as `0x478390` (`tri_holds`)

**Calls**: 35 a step 🔶

**Check** ✅: 0 differ: arcade more than 176 623 calls, SALU more than 80 827

## `exe:0x477700` (with `0x479bd0`, a float's `fsqrt`, inlined) — `ground_triangle_normal`

**Computes** ✅: (out, triangle, point): the triangle's normal (B - A) x (A - C), two of A - C's components rounded to float in its frame, stored at out+0xc..+0x14, scaled by 1.0/sqrt(the float |n|²), turned upwards when its y is below the float at 0x4952f4, set to (0, 1, 0) above 1.0; out+8 the point's height over the plane. The x87 code goes six deep: st(2)..st(7) zeroed; flags of the final `add esp, 0x10`

**Calls**: 35 a step 🔶

**Check** ✅: 0 differ: arcade more than 268 183 calls, SALU more than 57 941

**Gain**: ARM, static: 1 980 instructions, 63 calls lifted → 268, 3

Kernel (2026-11-09): `ground_triangle_normal` in `src/game/terrain.c`, over
`triangle_corners` and `point3` (analysis/exe/structs.toml). It returns the
normal, the height, and the two rounded edge components and |n|² the target
keeps in its frame (the shim writes them). The shim declines when a corner or
the point overlaps the frame or the output: the target reads them after
writing those. Check arcade, SALU, probe 0 declined, 0 differ (traces/knc_*); fast
build probe, menus, arcade, SALU traces and shots identical to traces/lf_*, gate 1
24/24 (traces/knf_*).

Kernels (2026-11-09): `ground_find_triangle` (0x478390: the circle test, then the
node's triangles until one holds the point on x/z; it returns the last triangle's
corners and how many were tested, which the shim leaves in the frame) and
`ground_walk_triangle` (0x4785a0: from the start triangle when it holds `from`, at
most 16 triangles toward `to`, each left by the edge the segment crosses). When the
walk finds nothing, the shim replays the last triangle with the lifted steps, which
leave its registers and slots. Check arcade, SALU, probe 0 differ (traces/kwc_*);
fast traces and shots identical, gate 1 (traces/kwf_*).

## `exe:0x479040` — `ground_contact`, and its helpers `0x4784b0`, `0x477830`

**Computes** (the checks below): what lies under `to` coming from `from`, into out
(0x34 bytes: +0 flags, +4 the node, +8 the height, +0x1c, +0x30 the triangle). out+0,
+8, +0x1c zeroed; 0x479170 (out, to, from), the course's own objects; the triangle by
the walk 0x4785a0 from out+0x30, else by 0x4784b0 (`ground_locate_triangle`: the node
in out+4, its neighbours (count +0xc, list +0x10), then the ground's nodes in groups,
each group ended by a node with bit 0 of +0x14 holding the group's circle at
+0x18/+0x20/+0x24); with a triangle, 0x477830 (`ground_contact_from_triangle`: out+0x30,
the normal and height by 0x477700, out+0 keeps bits 0xff808000 and takes the
triangle's +0x18, then 0x4778e0 when [this+0x22ec] is zero, [0x4cf30c] set and the
node's +0x50 set), or 0x478de0 for a triangle with bit 31 of +0x18 (out restored when
its +0x1c did not go down); none: 0x478b60 and out+0 = 0x8000. Returns 1 when out+8 is
above the float at 0x4952f4. The three are native and call each other and the
terrain's shims straight away; 0x479170, 0x4778e0, 0x478de0, 0x478b60 stay lifted.

**Check**: 0x4784b0 and 0x477830 0 differ. 0x479040: 2-9 % of calls differ in ecx,
xmm1 and sometimes eax under `GAMEHLE=check`, the same with the lifted code run as the
native side (traces/kxc_*): its tree keeps state outside the frames and `out` that the
check runs twice, so the check cannot compare it; proved by the fast build instead:
probe, menus, arcade, SALU traces and shots identical to traces/lf_*, gate 1 24/24
(traces/kcf_*).

**Weight**: champ10_1 hot probe run3 (2026-11-06): 3.15 % of core 0 with its callees
(0x479170 1.10 %, 0x4784b0 1.00 %, 0x477830 0.72 %), 657 calls/s.

## Notes and earlier checks

Check of `0x478390` (2026-11-03, `GAMEHLE=check` with the Vita's lift options):
probe 8 192 calls, arcade more than 262 144, SALU more than 131 072: 0 declined,
0 differ. With `GAMEHLE=1`: the traces of arcade, SALU and menus equal to the exact
build's (`traces/gc_*`).
