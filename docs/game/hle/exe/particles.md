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

## The strips on core 2 (`strip_c2`, fast builds; 2026-12-04)

The particles' draw pass, exe 0x424fd0, is lifted. It reads ✅ (on the patched exe, 2026-12-04) the
20 block pointers at this + 0x440. In each block it scans the 40 nodes (0x54 bytes each). A node
is a candidate when its state +0x50 is 1 and its +0 is 0. [0x4d6498] is set to 1 for the first
two blocks and 0 for the others. The pass calls this routine through the object's vtable slot
+0x2c on each candidate in turn, until one gives a non-zero eax. That strip is then drawn by the
3D device's +0x54 and +0x64, and the pass goes on to the next block. Between calls the pass reads
only the nodes' +0x50 and +0, and eax.

How it runs in fast builds (`strip_c2`, 0 by default since run B (2026-12-04, performance-facts §4z21: 0.32 ms slower on the console); never in check builds):
- The routine's first call in a pass posts the whole sequence to the auxiliary worker: the same
  candidates in the same order, the same kernel, and the device's +0xe8 and +0xf8 computed from a
  snapshot. +0xe8 is the current matrix's transform, `sp_transform`. +0xf8 is the near, far and
  side planes, `sp_visible`; src/game/sprites.c holds both, sprites.md has their table. The job
  writes the clamp and the damping to the nodes, as the routine does.
- Core 0 takes each call's result in order: the vertices into [this + 0x20], [[this + 0x24]],
  the counts at [this + 0x2c], eax, ecx/edx, and the flags of the final `add`.
- What core 0 no longer leaves is the frame's slots below esp, the x87 slots below the top,
  xmm0-2, and the scratch values of ebx-edi inside. 0x424fd0 does not read any of them.
- At each call, core 0 compares the call's head, [0x4d6498], the matrix and the planes with the
  job's. Any difference stops the option, and a line says so on stderr. When more calls come than
  the job prepared (96), the rest run on core 0 after the job ends.
- The job is joined at the next call of 0x424e90.

The arithmetic is the same as the routine's, so the bits are the same. **Check** ✅: with
`fx_rng=0`, arcade, SALU and champ10_1 traces and shots are identical to the fast baselines gc0_*
(traces/vb_*). No call was left to core 0, and the option never stopped.

## Their own generator (`fx_rng`, fast builds; 2026-12-04)

With `fx_rng` (1 by default; never in check builds), 0x424e90 draws its shake from the particles'
own generator (the same LCG, its own state) instead of the game's at 0x4cdc20. The logic's later
draws then differ from the target's, which the owner accepts in fast builds (rules.md
« --fast-inaccuracy »); `fx_rng=0` gives the target's sequence back. ✅ traces/vc_*: the RNG parts at step 1605 (arcade),
1624 (champ10_1) and 2053 (SALU); gate 1 24/24; the same last frames. The drawn frames' clamp
(graphics-vs-logic.md, 2) then no longer reaches the logic: with `fx_rng`, `f8_force=1` leaves the trace
unchanged ✅ (arcade, traces/vd_arcade against vc_arcade; only the particles' shots differ).

## `exe:0x424e90` — `particles_update`

**Computes** ✅ (read on the patched exe, 2026-11-13; check: analysis/hle/registry.toml
exe_424e90): (ecx this) plain `ret`, a vtable slot (0x49b4e0) called under the simulation step
only (traces/tg_*). `sub esp, 8`, `push ebx, ebp, esi, edi`; [esp + 0x14] counts the 20 slots.
this + 0x440 holds 20 block pointers; a block holds 40 nodes of 0x54 bytes from its +0x1c (the
nodes of the strip above: `state` +0x50, height +0x10, ground +0x2c). For each node whose +0x50
is 1 (a live one):
1. **moved**: its position +0xc (3 floats) plus its velocity +0x1c, by exe 0x46b6f0 (SSE single
   precision; arguments position, position, velocity);
2. **its height shaken**: exe 0x46b610, the game's generator (state 0x4cdc20 = state × 0x41c64e6d
   + 0x3039; the float of bits `0x3f800000 | (state >> 8 arithmetic) & 0x7f0000`, through
   0x5085dc, less 1), less the float at 0x4953b0, times the float at 0x495684, added to +0x10;
3. **its velocity**: when [[0x50b108] + 0x44] & 0x80, y (+0x20) less the fall (+0x4c), x and z
   (+0x1c, +0x24) times the float at 0x4953b0; else x times the float at 0x49b4b4, y less the
   fall, z times the float at 0x495680. Then the fall times the float at 0x4b1e5c;
4. **its size** +0x38 less +0x3c, stored, then kept at the float at 0x49b4b0 when not above it
   (less, equal or unordered: `fcomp`, `test ah, 0x41`); also left at [esp + 0x10];
5. **its colour** +0x48 from exe 0x424b80 (size, colour): the size times the double at 0x49b4a8
   through __ftol (0x488630, chop) shifted to the top byte, the colour's low 24 bits kept;
6. **its life** +0x30 less one; below 0 (`js`), or its height under its ground (`fcomp`, C0:
   less or unordered), +0x50 = 0.
A block in which no node was live has its pointer set to 0. x87 arithmetic in `double`, each
`fstp` to float (rules.md « Floating point »); the deepest point is 0x46b610's two pushes.

Left by the lifted code, as the routine leaves it: eax 0 (the slots' count), ebx/ebp/esi/edi
restored, ecx (the colour's low 24 bits), edx (__ftol's high word) and xmm0-2 (0x46b6f0's lanes)
of the last live node, entry values when none; the last live node's stack words below esp
(0x46b6f0's three arguments, the return slots, 0x424b80's two, __ftol's frame with ebp = the
nodes left); st6 and st7 zero when a node was live; the flags of the final `add esp, 8`.

The kernel (2026-11-13, readable layer): `src/game/particles.c` `particles_update` on `strip_node` (its fields velocity, life, size, shrink, fall named from this routine, analysis/exe/structs.toml; `f_20` was velocity y) and `src/game/random.c` (0x46b610); the shim keeps the machine's side: the last live node's frames, xmm0-2 (its position after the move, before the shake), ecx, edx, [0x5085dc].
