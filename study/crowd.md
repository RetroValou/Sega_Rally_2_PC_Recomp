# The crowd: its code, its cost, the levers (2026-11-13)

Owner's request: study the code that handles the crowd (update, draw, core 0 and 1) and look
for ways to make it faster. Read on the patched exe (Ghidra and objdump, output kept in
`generated/study/crowd/`, not tracked) and measured from run41's console hot probe
(traces/vita_probe_2026-11-12/run41_hotprobe.txt, champ10_1, 9288ed6, from line 1 307 138).
Scripts: none committed (one-off reads of the probe file).

## What the crowd is ✅ (code read, patched exe)

- **A course object kind table** at 0x4ca698: 62 entries of 16 bytes (model file, texture
  file, « is a motion », a flag), loaded by exe 0x45a630 (a method of the course manager,
  vtable near 0x49dbb0) into 62 records of 0x3c bytes at [0x5053dc]. The crowd kinds:
  `hito.mot` (4, 39, 40), `hito00-06.mot` (5-11, texture `hito_move.txr`), `hito.mot` (17),
  `esc_L0-7.mot` / `esc_R0-7.mot` (22-37, texture `esc_man.txr`: the people who jump out of
  the car's way, eight directions a side), `frash.mot` (19, 38: camera flashes).
- **Kind → pool** table at 0x4caba0 (62 ints); the factory exe 0x45c5f0 takes the next free
  object of the pool (pools at the manager's +0x2344, 12 bytes each: capacity, count, array;
  allocated in 0x45b038..0x45b603) and calls its init method. Placed objects come from the
  course's object file (list at the manager's +0x60, count +0x5c).
- **The crowd's classes** (vtables, the constructor that sets them):

| pool | kinds | object size | vtable | ctor | draw (+0x38 / +0x18) | hierarchy walk (+0x48) |
|---|---|--:|---|---|---|---|
| 5 | standing crowd `hito.mot` | 0xb4 | 0x49d6ac | 0x45b7b0 | +0x18 0x456f90 (sphere 150, then MGameGL +0x70) | — |
| 7 | moving crowd `hito00-06` | 0x78 | 0x49d714 | 0x45b7d0 | 0x484290 / 0x457120 (sphere 150) | 0x457200 |
| 4 | escaping people `esc_L/R` | 0x78 | 0x49d8a0 | 0x45b9a0 | 0x458670 (sphere +0x104, r 120) | 0x458780 |
| 0, 1 | flashes `frash` | 0xa0, 0xb0 | 0x49d780, 0x49d7ec | 0x45b800, 0x45b830 | 0x43f990 | 0x483e50 |

  The moving and escaping people derive from a common motion class (methods 0x4838d0,
  0x483a80, 0x483c50, 0x483d70..0x483e30, 0x484570). A person is a **rigid hierarchy**: the
  walk pushes the device matrix (+0x90), translates (+0xa8) by the node's key for the current
  frame (+0x50), turns it (+0xdc, +0xd4, +0xcc), draws the node's mesh (+0x64 → MGameGL
  0x1000db40 mesh_draw → src/dx6 d3d_draw), recurses into the children, pops (+0x98).
  One draw per body part; all parts of a kind share one texture.
- **Update, under the step** (exe 0x47af90 over the +0x60 list, 0x47b530 over the 12
  category lists): per object +4 (« active? », 0x455840 for most classes), then the wake
  check +8 or the sleep checks +0xc / +0x10 (distance to the car through the x87: 0x458330,
  0x457c50, 0x45a240), +0x24 / +0x28 / +0x2c. The escaping people's +0xc (0x4584e0) follows
  a keyed path and advances the frame; they stop after 0x78 frames.
- **Draw, outside the step**: 0x47b030 calls +4 then +0x38 of every object of the +0x60 list.

## What it costs on the console 🔶 (run41, hot probe on: per-call overhead inflates small functions)

ms a frame, a window = 10 s; incl = with callees (the MGameGL calls and d3d_draw):

| window | where | escaping people | moving crowd | standing crowd | for comparison |
|---|---|--:|--:|--:|---|
| W5-W11 | race 1, jungle (village) | 0.28-**0.89** | ≤ 0.06 | 0.02-0.10 | race frame 6.4-11.1 |
| W17-W23 | race 2 | 0.17-0.31 | ≤ 0.08 | ≤ 0.09 | |
| W37-W51 | race 4, town | ~0 | 0.03-0.18 | 0.10-0.28 | street lamps 0x459ff0 ~0.55, billboards `plTex` 0x45a4e0 ~0.45 |

- W9 (the peak): 3.2 escaping people drawn a frame, ~7 parts each (0x458780 8 796 calls
  for 1 249 draws): **~22 mesh draws a frame**. mesh_draw costs ~22 µs a call with its
  callees in that window (1 517 samples / 84 891 calls); the six matrix calls and the walk
  cost about as much again.
- In town the crowd is ~0.4 ms of the object draw loop 0x47b030 (~1.25 ms a frame); the
  rest is the street lamps (`gaitou`, pool 9, vtable 0x49daa0) and the textured billboards
  (`plTex01-07`, `4tex_root`, pool 8, vtable 0x49dae8: 0x45a310, 0x45a4e0 are theirs, not
  the crowd's, against heavy-stages.md's lead). The step's loop 0x47af90 is ~0.8 ms a town
  frame (≈ 500 objects a step, every one through its +4).
- **Core 1**: nothing of the crowd's logic runs there. Its parts are GPU-lit draws, drawn at
  once by the render thread (batch.c: lit draws are not held), one GL draw a part. Core 1
  does not bind (run23: core 0's wait p95 0.49 ms), so nothing to gain there today.
- **Core 0** holds everything: the walk calls lifted MGameGL code, so it cannot move as is
  (rules.md « Game HLE off core 0 »).

## Levers, by expected gain 🔶

1. **d3d_draw's fast path for a frozen draw whose state did not change**: already tried and
   removed (HANDOFF.md: the state cache in d3d_draw, run43, no gain). Not redone.
2. **The town's object loops**: 0x47af90 (~0.8 ms) and 0x47b030 (~1.25 ms, two thirds lamps
   and billboards): Game HLE with the objects' trivial methods inline. Done, below.
3. **The crowd's walks** (0x458780, 0x457200, 0x458db0) as Game HLE; MGameGL's matrix methods
   natively. Walks done; the matrix methods dropped (below).
4. (Owner, 2026-11-14: the native crowd draw on core 1 is not to be done.)
5. **The street lamps' and billboards' draws** (owner's addition): 0x459ff0 and 0x45a4e0 (with
   0x45a580 inline) as Game HLE. Done, below.

## What was done and measured (2026-11-14) ✅

Eight Game HLE routines (72 of 80; src/hle/exe/objloop.c, spec docs/game/hle/exe/objects.md):
0x47af90 and 0x47b530 (the step's object loops; trace-only in the check build: their callees
change the objects' state and draw the RNG), 0x47b030 (the draw loop), 0x459ff0 (street lamp),
0x45a4e0 (billboard, 0x45a580 inline), 0x458780, 0x457200, 0x458db0 (the walks). Each is the
lifted code's sequence of calls; the objects' trivial methods (0x455840, 0x456e10, 0x455850,
the `xor eax, eax` / `ret` ones) written out, the rest called through RECOMP_ICALL's lookup.

- **Check** (GAMEHLE=check, first version): 0 differ for 0x47b030 (arcade 13 797, SALU 10 775,
  champ10_1 21 132 calls), 0x45a4e0 (champ10_1 500 908), 0x458780 (arcade 46 104, champ10_1
  49 692), 0x457200 (13 142 / 45 452). 0x459ff0 (5 737 of 490 752) and 0x458db0 (663 of 9 294,
  883 of 12 766) differ in one dead stack word only, below the return, under the translate's
  return slot (native 0x10424780, lifted 1 for 0x458db0): registers and written memory equal.
  Read as the check's double run of the nested calls (a callee's state changed by the first
  run), as 0x47b610's « dead stack only »; not proven ❓.
- **Fast build**: probe, menus, arcade, SALU, champ10_1 traces identical to gf_*, shots identical
  but probe's f2100, which differs from gf_probe with these routines skipped too (SR2_HLE_SKIP:
  ocs_probe = ocf_probe 7/7): a difference already there before this work. Gate 1 24/24.
- **PC instructions** (perf_ins.py, build/linux_perf -O2, champ10_1 with SR2_GFX_THREAD=1, game
  thread, generated/study/crowd/perf): first version **+1.23 %** (45 033 → 45 588 M): the calls
  went through icall_fn4's 16-entry cache (misses into recomp_lookup) and MGameGL's
  gl_method_at, and the native matrix methods cost more than their lifted SSE code (rotations:
  +59 M native for −16 M lifted). Second version (RECOMP_RESOLVE's inline cache, matrix methods
  lifted): total −1.55 %, but the routines' own rows sum to ≈ −55 M (−0.1 %): the rest is the
  run's noise (point lights, menus, the gate move by ±100 M between runs). **Neutral on the PC**;
  the console decides (rules.md « Game HLE »: kept unless slower).
- Why so little: these routines are mostly calls; the lifted code already does each call about
  as cheaply as a shim can (the guest registers through globals on both sides). The time is in
  the callees: the device's methods, mesh_draw and d3d_draw per drawn part.
