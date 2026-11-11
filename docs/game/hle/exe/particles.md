# A strip along a list of nodes (exe)

What the routines compute ([how to read these pages](../README.md)).

## `exe:0x425170` — `strip_build`

**Computes** ✅ (read on the patched exe, 2026-11-10; check below): (ecx this, the first node)
thiscall ret 4. [[this + 0x24]] = the first node's +0x48. For at most 40 nodes from the argument (by
`next` +8) while their `state` (+0x50) is 1: the node's position (+0xc) through the 3D device's
+0xe8 (the current matrix) into a sphere (radius: the transform's w, which overwrites the 0.5
set before) tested by +0xf8; not visible ends the list unless [0x4d6498] is set. A drawn node:
- **its height** (+0x10) over `ground` (+0x2c) above `clamp_height` (+0x44): set to ground +
  clamp_height, `f_20` (+0x20) = 0; else, below the float at 0x49533c (or unordered), f_20 times
  the float at 0x4953b0. The top vertex at the node, at ground + clamp_height (clamped) or the
  node's height plus the float at 0x4b1e70;
- **its slice**: a half-width min(height over the ground, `half_width` +0x40), turned about the
  vertical axis by `angle` (+0x34) through exe 0x46b880 (out.x = z t0 + x t1, out.z = z t1 - x
  t0, the float pair of the table at 0x5ba000 + 8 angle, SSE single precision); with five
  vertices a node ([0x4b1dd0] = 5) two inner edges at the half-width times the float at 0x49acec,
  at the node's height's fraction (float at 0x49b4f8) over the ground; two outer edges at the
  half-width, at ground plus the float at 0x4b1e70. The vertices (x, y, z only) at [this + 0x20].

Then, more vertices than two nodes' made, one more slice at the last node's (the one that ended
the list) x and ground, its z extrapolated from the last two slices' first vertices (as
2 z1 - z0, or z1 - z0 + z0 when [0x4d6498] is set); [[this + 0x2c] + 0xc] = the vertices,
+0x10 = the indices (4 n - 12 with three a node, 24 ((n - 5) / 5) with five).

**Kernel**: src/game/strip.c (strip_turn, strip_node_build). The shim leaves every stack slot,
register, xmm, flag and x87 slot as the lifted code: the device's methods natively (dev_call),
0x46b880 inline, the nodes' x87 values from the kernel with the last drawn node's pushes and pops
replayed (each node reaches the same three slots below the top).

**The bridge to the logic** (study/graphics-vs-logic.md, 2): the height clamp and f_20 written
only for drawn nodes are read by the step's 0x424e90 (which draws the RNG): the reason the
drawn frames change the game's state (docs/game/runtime.md « Frame pacing changes the state »).

**Check** ✅ (2026-11-10): GAMEHLE=check arcade 23 763, SALU 5 026, champ10_1 47 651 calls, 0 differ,
champ10_1's check trace identical to rg_champ10_1; GAMEHLE=1 FAST=1 probe, menus, arcade, SALU,
champ10_1 traces and shots identical to their fast baselines, gate 1 24/24 (traces/kjc_*, kjf_*).
**Weight**: 0.11 ms a frame incl on the console (run13, race windows); gain to measure.


**`f8_force`** (hal_option, a diagnostic of the fast builds, never in check builds; 2026-11-11):
every node's +0xf8 test answers « visible »: the game diverges (arcade's random generator from
step 2157, champ10_1's from 2564): the height clamp of the drawn nodes is game state
(analysis/exe/visibility_logic.md).
