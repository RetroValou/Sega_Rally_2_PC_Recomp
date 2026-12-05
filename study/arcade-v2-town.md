# arcade_v2's last race, the town, on the console (2026-11-14)

Owner: « the last course is overloaded at times ». arcade_v2 (recorded 2026-11-14) runs the whole
arcade; its fourth race is the town course, the same as champ10_1's race 4 (study/heavy-stages.md).
Read from the owner's bench **av2_run1** (traces/vita_probe_2026-11-14: bench.csv, the run's part of
hotprobe.txt, sr2.log): the card's installed diagnostics app was the hot probe bench of **9288ed6**
(2026-11-13), not the package of this morning, so the course objects' Game HLE of 1a96a56
(0x47af90, 0x47b030, 0x459ff0, 0x45a4e0, the crowd walks) and the later fz/NEON work are **not** in
it. Its hotprobe.txt has no P lines (they came later): its 50 windows were placed on the steps by
summing bench.csv's frame times (≈ 496 s, 50 windows of 10 s). PC side: traces/wk_arcade_v2
(build/linux_fast_work, the work counters), traces/hc_arcade_v2 (build/linux_fast_hot,
SR2HP_CALLS=13000-18400: the calls of every function in each frame; the counts are the console's
too, lockstep). Scripts: `vita_bench.py stages` (new), `call_spikes.py --heavy/--flat`, a one-off
read of hotprobe.txt per window set (not committed).

## The races (steps, from the trace: car0 traced) ✅

desert 2136-6821, mountain 6830-12013, snow 12022-16608, **town 16617-22889** (its finish, then
the arcade's end and CHAMPAGN.DLL at 22168).

## Where the town is heavier ✅

Medians a frame per 500 steps (console, ms): gate (the step) 3.3-3.5 against 2.8-3.1 elsewhere,
**draw 10-11.2 against 6-7.5**; total 14-15.5, up to 18-26 % of the frames over 16.67 ms in some
500-step slices (17250, 19750, 20250), none on the other courses. So ~+0.4 ms the step and
**~+3.5 ms the drawing**, steadily over the race (the course's content, not a moment).

Work a frame (vita_bench.py stages, the same on the PC):

| | desert | mountain | snow | **town** |
|---|--:|--:|--:|--:|
| draws | 133 | 145 | 93 | **169** |
| not frozen | 17 | 23 | 19 | **53** |
| lit draws | 10 | 10 | 11 | **21** |
| lit meshes | 20 | 22 | 33 | **52** |
| bytes copied for core 1 | 54 K | 62 K | 62 K | **83 K** |
| freeze compare bytes | 5.8 K | 6.3 K | 7.2 K | **12.6 K** |
| state calls | 272 | 287 | 238 | **461** |
| texture changes | 29 | 34 | 29 | **44** |

The hot probe, inclusive ms a frame, race windows only (desert 5-11, mountain 14-16 19-23, snow
26-28 30-32, town 34-37 40-43; the clock-spin windows and the end left out), town minus the most
of the three others:

| routine | town | others | extra |
|---|--:|--:|--:|
| 0x418b00 race_frame_draw | 9.51 | 5.17-5.45 | **+4.06** |
| 0x44aec0 the cars (each car's +0x80) | 3.06 | 1.11-1.19 | **+1.86** |
| 0x47c280 the scene | 4.24 | 2.00-2.87 | +1.37 |
| 0x45d4a0 near_models_draw (HLE) | 1.04 | 0 | +1.04 |
| MGameGL 0x1000db40 mesh_draw (HLE) | 2.89 | 1.47-2.02 | +0.87 |
| 0x47b030 / 0x47af90 / 0x47e220 objects (HLE since 1a96a56) | 1.21 / 0.85 / 0.86 | ≤ 0.39 | +0.6-0.8 |
| 0x46c210 the deferred lists' flush | 0.58 | ≤ 0.03 | +0.54 |
| 0x45a4e0 billboards, 0x459ff0 lamps (HLE since 1a96a56) | 0.49, 0.38 | 0 | +0.9 |
| 0x470fd0 the step | 3.33 | 2.71-3.00 | +0.33 |

Calls a frame, town (16900-18400) against snow (13000-14500), PC hot probe: ~+200 each of
MGameGL's sphere test 0x10003e30, the matrix methods 0x1000f370, 0x1000f1d0 (push), 0x1000f250
(pop), 0x10003f40, 0x10003da0, 0x1000fa80 (a point through the matrix): one set per course object
visited (lamps 0x459ff0 +72, billboards 0x45a4e0 +76, 0x45a310 +76, 0x45a240 +68, 0x477600 +57);
d3d_draw +49, mesh_draw +45, MGameGL 0x1000e000/e500/e710 +45, 0x1000c2d0/c680/c8b0 +33 (town
only), 0x46c140/0x46d560 +32.

**0x46c210** (read in Ghidra, local only): the flush of the scene's deferred draw lists: two lists
sorted by a key merged (+0x25a0 count +0x159f, +0x3ca2 count +0x26a1), drawn back to front with a
state switched (device +0xfc) between the two kinds, items through 0x46d650 / 0x46dab0; then a
third list (+0x8f, count +0x8e) sorted by 0x46c510 (a quicksort, 0.12 ms own in the town, 0
elsewhere) and drawn with texture and states set per change. Called by race_frame_draw step 8
(docs/game/hle/exe/raceframe.md), its argument depending on bit 2 of [race + 0x44] 🔶 (night?).

## A bench artefact: the lockstep catch-up ✅

In 6 spans of arcade_v2 (8892, 9291, 14523, 14791, 18422-18760, 20628-…) the frames make two steps
and each spins the gate's clock 0x4287a0 ~140 000 times (window 45: 8.9 million reads for 64
frames; console frames of ~160 ms; Linux and the Vita drift at the same steps). n [0x4b2354]
stays 1, no pause, no network (traces/av2_pace, study/arcade_v2_pace.txt): these are catch-up
steps. The harness's virtual clock (harness.c on_frame, sr2hook.c the same) gives each frame one
budget less a tick, and every QueryPerformanceCounter or timeGetTime read adds a tick: a frame in
which the game reads the clock once more than usual is seen one tick over budget, gets a catch-up
step, then waits two budgets, a tick a read. The oracle does the same (traces equal), so it is
the lockstep's pacing, not the game's on a real clock. For the bench: read medians or leave those
spans out; the town's 18250 and 20750 slices (49 % and 18 % over 16.67 ms, means of 65 ms) are
mostly this. Changing it changes the oracle's pacing (re-qualification): question #32.

## Leads, by expected gain on the town 🔶

1. **Bench again with today's package** (sr2_diag.vpk bce51edc… on the card root, the P lines,
   the course objects in HLE): 9288ed6 lacked ~2 ms of the town's draw routines now native
   (objects, lamps, billboards: run50 measured the town's step 6.18 → 5.63 ms in champ10_1). The
   leads below are to rank on that run.
2. **The cars at night, +1.9 ms**: lit draws and lit meshes ×2, the opponents near the player.
   Next: which part of 0x44aec0's subtree (the car's +0x80 and +0x94, mesh_draw's lighting, the
   point lights set and cleared per car) grows; a PC count of its callees in a town frame against
   a snow frame (SR2HP_CALLS, already in traces/hc_arcade_v2).
3. **0x46c210's flush, +0.54 ms**: the merge and the quicksort 0x46c510 as Game HLE (the draws
   stay calls to the device, core 0). ~0.1-0.2 ms.
4. **Unfrozen draws ×2.5 and bytes copied +35 %**: which draws are not frozen in the town (the
   cars move; the deferred transparents?): the hot probe's draw note on a town window.
5. **The course objects' leaf methods** (~200 more calls a frame of each): MGameGL's matrix methods
   were tried natively 2026-11-14 and dropped on the PC's instruction count (study/crowd.md);
   never measured on the console. Only with the owner's agreement.
6. **The arcade's end (22250-22750)**: 97 % of the frames over 16.67 ms, draw p50 14 ms; the
   same as champ10_1's podium (study/heavy-stages.md lead 3).

## run2: today's package (2026-11-14) ✅

av2_run2 (sr2_diag.vpk bce51edc, 7acb061 + the P lines: the course objects in Game HLE, fz NEON),
traces equal to run1 over every step. Whole run 12.04 → 11.70 ms a frame, over 16.67 ms 5.5 → 4.3 %.
Medians (ms): town total 14.24 → 13.84, draw 10.23 → 9.93, over 16.67 ms 15 → 11 %; the arcade's
end 17.14 → 16.77 (97 → 72 %); desert, mountain unchanged, snow's step 2.71 → 2.22.

The hot probe by steps (P lines; windows wholly inside a race, the spin spans left out; desert 7
windows, mountain 6, snow 4, town 6), inclusive ms a frame, town minus the most of the others:
race_frame_draw +3.50, **the cars 0x44aec0 +1.67** (the largest), the scene 0x47c280 +1.12
(0x46d050 +0.35, 0x46cfc0 +0.30, 0x47bed0 +0.29), near_models_draw +0.80 (was +1.04), the
objects 0x47b030 +0.60 (was +0.82), 0x46c210 +0.53, billboards +0.48, lamps +0.35. Own time:
**mesh_draw 0.92 against 0.28-0.33** (+0.58: ~7.7 µs a call in the town against ~3.8, the lit
meshes 52 against 20-33), near_models_draw 0.49, 0x45a310 0.23, the quicksort 0x46c510 0.15.

So after today's HLE the town's extra is: the cars (~1.7 ms, mesh_draw's lit path the visible
part), the scene's items (~1.1), the course objects (~1.4 together), the deferred lists (~0.5).

## Lead 1 done: the town's point lights deferred too (2026-11-14) ✅

PC perf (build/linux_perf2: -O2, registers as locals, fast + Game HLE, render thread on; the
instructions of the game thread by function, the town as run-to-21200 minus run-to-16800, snow as
16450 minus 12200, scenarios study/av2_q*.txt; generated/study/town): a town frame 2.38 M
instructions against 1.56 M in the snow (harness and the lockstep spin left out). The largest
town-only item, c2d0_at (the point lights, 0x1000c2d0) +59 k a frame, came from hle_cce0 lighting
on the game's core (a call-graph perf: 453 of 475 samples c870_at <- hle_cce0). A counter in
hle_cce0 (temporary) showed why: the town has **up to 72 point lights on at once** (the street
lamps); light_snapshot took at most 64, so a loop over more was lit on core 0, every vertex
through ~70 lights (840 such loops by step 21200, rare but each heavy). The snapshot's limit is
now the global `sr2_light_snap_max` (256, owner: one variable to set it; the buffer sized to it at
the first snapshot, c2d0_pure's weights sized to the count). Those loops are deferred as the others
(lit on the render thread; more than 8 lights on is never sent to the GPU, light_vertex lights them
on core 1 as before).

Checks (build/linux_fast): arcade_v2's trace equal to the exact build's (ex2), its 7 shots equal to
gf_arcade_v2; arcade, replay_salu, champ10_1 traces and shots (5, 5, 6) equal to gf_*; gate 1 24/24
(traces/ls_*). The first try overflowed c2d0_pure's `float w[64]` (stack smashing in the town and
champ10_1's race 4): sized to the count since. PC: the town's game thread −4.5 % instructions
(2 378 → 2 272 k a frame), c2d0_at 60 → 2 k. Console: to bench.

## Lead 3: which draws are not frozen in the town (2026-11-14) ✅

The hot probe's draw note (build/linux_fast_hot, every lifted function on the stack at each
d3d_draw), the town as run-to-21200 minus run-to-16800 and the snow as 16450 minus 12200 (traces/
hdq_*): draws a frame 127 town against 87 snow, **not frozen 29.6 against 18.0** (+11.6):

| from | town | snow |
|---|--:|--:|
| the sky / background, 0x463500 → MGLBackground 0x10003de0 | 4.9 | 0 |
| the cars 0x44aec0 | 8.4 | 4.3 |
| MGameGL's sprite quads 0x1000e6c0 (camera-facing, rebuilt each frame; docs/game/hle/exe/grid.md) | 5.7 | 2.0 |
| the deferred transparents 0x46c210 | 4.7 | 1.3 |
| the scene 0x47bed0 | 5.9 | 3.4 |

Each is redrawn from new vertices every frame (cars moving, a background layer following the
camera, billboards facing it, the transparents sorted by depth): the freeze (vertex bytes equal
from frame to frame) cannot take them by construction. Their extra cost is the copy and the
conversion of ~12 more draws a frame (core 0's copy, core 1's conversion); no lever found here
short of changing what the freeze keys on. The console's bench counts more (53 against 19) as
it also counts the HUD and 2D. Not pursued further.

## Lead 2: the deferred list's depth sort as Game HLE (2026-11-14) ✅

0x46c510 (docs/game/hle/exe/depthsort.md, src/hle/exe/depthsort.c; 73 of 100): a quicksort of the
third deferred list by depth, x87 compares and 84-byte exchanges through the frame. Check: 33 003
calls over arcade_v2, champ10_1, arcade, SALU, 0 differ (traces/dsc_*); fast traces and shots
unchanged, gate 1 (traces/ds_*). PC: 37 k → 16.6 k instructions a town frame. The flush 0x46c210
itself is not worth it: its own time is ~0.06 ms, the rest is the device's methods (lifted calls).

## The limits written in the code, now globals (owner, 2026-11-14) ✅

Every capacity a fast path gives up at is now a global with its default, read once (the tables
allocated to it), and each one reached is counted in the log (« limit reached »):

| global | default | where | reached (fast build: probe, menus, arcade_v2, arcade, SALU, champ10_1) |
|---|--:|---|---|
| sr2_light_snap_max | 256 (was 64) | deferred lighting's snapshot | the town's 72 lights: lead 1 |
| sr2_fz_tab | **65 536 (was 16 384)** | the freeze's meshes' table | **SALU 73 817, champ10_1 58 339, arcade_v2 11 061 draws not frozen at 16 384; 0 at 65 536** |
| sr2_fz_probe | 16 | slots a draw looks at in it | (with 65 536: never full) |
| sr2_fz_ids | 8 192 | ids a stage may freeze (≤ 65 535) | never (most 1 937 a stage) |
| sr2_fz_fade, sr2_fz_src, sr2_fd_max, sr2_fz_seq | 4 096, 8 192, 4 096, 4 096 | fades', lit sources', stale fades', prefetch | never |
| sr2_fz_lit_probation, sr2_fz_evict | 30, 120 | tuning, not capacities | evict 30: no change |
| sr2_gfx_static_max | 8 192 | frozen meshes with their own GPU buffers | never (ids stay under it) |
| sr2_grid_quads_max | 2 048 | the grid pass's batch | never |
| sr2_scene_sort_max | 1 024 | 0x47bed0's sort on a copy | never |
| sr2_module_cache_slots | 2 048 | each module's lookup cache | (a cache: not counted) |

The meshes' table at 65 536 (~2.6 MB instead of 0.65): the bytes copied for the render thread
54 → 38 KB a frame in SALU, 78 → 74 in champ10_1, 61 → 61 in arcade_v2; traces and shots unchanged
(traces/fx_t64k_*, lf_*), gate 1.

Left as they are:
- **HAL_LIGHTS_MAX (8)**, the point lights the GPU's shader takes: reached in the town and
  champ10_1 (over 8 192 lit loops in each run), those loops lit by light_vertex on core 1's CPU. Its
  value sizes the shader's uniform arrays (platform/gl), so raising it changes the GPU's work for
  every lit draw: a picture/GPU change to measure on the console, with the owner's agreement.
- SQ_MAX (1 000, visibility.c): the lifted batch's own flush (4 000 vertices), part of what the
  routine leaves, not a capacity.
- Direct3D's lighting tables (src/dx6/d3d/lighting.c, 256 materials, 16 lights, 64 a draw): used by
  the few vertices Direct3D lights itself (the start-line marshal); their « more than » messages
  never appear: no performance at stake.
- The 65 536-vertex draw limit (16-bit indices) and protocol constants.

## The GPU's point lights to 16, Direct3D's tables to 32 and 512 (owner, 2026-11-14) ✅

- **HAL_LIGHTS_MAX 8 → 16** (owner: the GPU has room). Not space only: the shader looped 8 times
  per lit vertex whatever the lights on; its loop now runs to 16 and stops at the lights on (`break`),
  so a draw with 2 lights costs what it did. The lit draws with point lights on, by count (fast
  build, traces/hist_*, a temporary histogram): over 8: 14 560 (arcade_v2) and 15 796 (champ10_1),
  over 16: 9 216 and 9 940, over 32: 3 788 and 5 048, over 64: 248 and 8 — those over the limit are
  lit on core 1's CPU (light_vertex). 32 would take most of the rest but needs 160 vec4 uniforms a
  stage (5 arrays): to try on the console only if 16 shows no GPU cost.
- **Direct3D's materials 256 → 512, lights 16 → 32** (sr2_d3d_materials_max, sr2_d3d_lights_max):
  space only (~27 KB); the searches stop at the first match or free slot, and those tables serve the
  few vertices Direct3D lights itself; never reached at the old values.
- The freeze's meshes' table stays at 65 536: never full there; more would be space (≈2.6 MB each
  doubling) and a longer clear at each stage load, for nothing.
- A Makefile fault found on the way: the Game HLE objects (exe_hle.o, each module's hle.o) did not
  depend on src/hal/*.h. With hal.h's light count changed, MGameGL's routines kept a hal_light of 8
  lights while platform/gl read 16: the lighting garbled (shots RMSE up to 0.36). Both Makefiles
  (Linux, Vita) now list src/hal/*.h for them. After a clean build: probe, menus, arcade_v2, arcade,
  SALU, champ10_1 traces and shots identical to the build before (traces/l16_* against lf_*; probe's
  f2100 identical too), gate 1.

## run3: the leads and the limits on the console (2026-11-14) ✅

av2_run3 (sr2_diag.vpk 63ecd3de, 3cdd4ac: the light snapshot 256, the depth sort native, the
freeze's table 65 536, 16 GPU lights), traces equal to run2 over every step. Whole run: mean
11.70 ms as run2, **over 16.67 ms 4.3 → 3.3 %, over 20 ms 1.67 → 0.80 %, p99 26.5 → 17.7 ms**.
Medians a frame (ms), run1 / run2 / run3: town 14.24 / 13.84 / 13.88, its p90 17.37 / 17.00 /
16.47, over 16.67 ms 15 / 11 / 8 %; the arcade's end over 16.67 ms 97 / 72 / 60 %; desert, mountain,
snow within 0.1. Core 1 busy +0.1-0.3 ms a frame (what moved to it), its wait 0.12 → 0.09.
Hot probe, town windows, own ms a frame: mesh_draw 0.92 → 0.56 (the town's heavy lit loops no
longer on core 0: lead 1), nothing of the game's code up; the depth sort 0x46c510 0.15 → 0.15 (no
gain visible on the console, though 37 k → 16.6 k instructions on the PC: its time is in the
84-byte exchanges' memory, 🔶). So the gain is in the slow frames, where the heavy loops fell,
not in the median. vitaGL's free VRAM 73 → 60 MB (lowest 57): more frozen meshes with GPU buffers
of their own (the larger table). Next: run4, the same with 32 GPU lights (sr2_diag_l32.vpk).

## run4: 32 GPU lights, not kept (2026-11-14) ✅

av2_run4 (sr2_diag_l32.vpk 065ea7b5: ae29a5c with HAL_LIGHTS_MAX 32), traces equal to run3. The
shaders compiled (42 programs, made again at the first start since they changed: 35 s). Medians
(ms) run3 → run4: the town 13.88 → 13.89 (over 16.67 ms 8 → 8 %), desert, mountain, snow +0.01 to
+0.05, core 1 busy +0.1-0.24; **the arcade's end 16.71 → 16.83, over 16.67 ms 60 → 87 %** (it sits on
the line: a little more GPU-side work tips it). Whole run over 16.67 ms 3.3 → 3.9 %. No gain where it
was meant to help, a small cost elsewhere: HAL_LIGHTS_MAX stays 16 (owner's rule: 32 kept only if
it costs nothing). The lit loops over 32 lights are rare (the console's counter reached 4 096 over the
run against more than 8 192 over 16).

## The arcade's podium (steps 22 432-22 833, run3's window 49) ✅ / 🔶

Hot probe, inclusive ms a frame, the podium against the three courses (392 frames, one window):
race_frame_draw 0x418b00 **11.97 against 5.1-5.4**; of it Champagn.dll's Draw (0x10002a80, through exe
0x412cc0) **6.39**: 0x10006d40 / 0x10006e10 2.76 (own 0.46), its model draw 0x10009760 2.44 (own 0.38),
0x10003f60 / 0x10003010 1.16, 0x10003c30 0.98 (own 0.28), 0x100027e0 0.85; d3d_draw own 2.93 against
1.3-1.8; mesh_draw incl 4.28 against 1.5-1.9. The course's own routines are still drawn behind.

What those routines do (Ghidra on the patched Champagn.dll, local only; 🔶 until a measure):
- **0x10006e10** (called three times by 0x10006d40, items 0-0x42, 0x42-0x84, 0x84-200): up to 200
  people around the podium, each: the device's +0x90 (push), +0xa8 (translate), +0xd4 (turn), +0xe8
  (a point through the matrix), +0xf8 (the sphere's test), when visible +0x50 and the model drawn by
  0x10009760 (the device's +100 on it), +0x98 (pop); the model set again (0x10006f20) only when it
  changes. The same shape as the exe's crowd walks (0x457200, made Game HLE: neutral on the PC,
  within the noise on the console).
- **0x10003010**: a model's node tree drawn (push, the node's turn 0x10002f60, draw, its children,
  pop), for the two podium models (0x10003f60).
- **0x10003c30**: the champagne's spray (64-byte particles): a list bubble-sorted by the float at
  +0x38, then each drawn by the device's +0x74.
- **0x100027e0**: the cameras' set-up (two views), no draws of its own.
So the podium is heavy for drawing ~390 draws a frame (champ10_1's podium: ~200 not frozen,
study/heavy-stages.md), most of them the 200 people's models; the CPU time is the device's calls per
person and d3d_draw per draw.

Leads 🔶: (1) the 200 people's loop 0x10006e10 as Game HLE with the device's methods called natively
(the visibility test first, so hidden people cost one test): its own 0.46 ms and part of the calls;
(2) why the people's draws are not frozen (lit and animated? their lit source banned?): the draw
note on a podium window; (3) the spray's bubble sort 0x10003c30 (own 0.28 ms).

## champ10_1 on the console, run51: the jungle and Riviera (2026-11-14) ✅

Hot probe bench of champ10_1 (sr2_diag.vpk 63929b94, bedf0b7: today's changes, 16 lights;
traces/vita_probe_2026-11-14/champ_run51*). Per race (ms a frame): core 0 (pre + step + draw) and
core 1 busy (bench r_busy_ns):

| race | core 0 p50 / p90 / > 16.67 | core 1 p50 / p90 / > 16.67 |
|---|---|---|
| 1 jungle (1 629-5 789) | 13.18 / 16.34 / 8 % | **11.30** / 15.86 / 6 % |
| 2 tunnel | 10.47 / 13.40 / 0 % | 8.22 / 13.14 / 2 % |
| 3 snow | 10.92 / 12.32 / 0 % | 6.90 / 8.84 / 1 % |
| 4 Riviera (16 495-21 750; the town course) | **14.86 / 18.09 / 23 %** | 10.37 / 15.39 / 8 % |
| podium | 19.55 / 20.78 / 92 % | 18.12 / 20.62 / 65 % |

**Core 1 in the jungle's village** ([prof] core 1 lines, steps ~2 400-3 000), against snow: busy 13-16
against 6 ms; vitaGL's draw submission 5.0-6.5 (3.0), **the frozen copies' check `fz` 2.7-3.7 (0.65)**
(273 KB compared a frame over the race, r_fz_cmp_bytes, against 160 KB in snow), the vertex
conversion `xform` 2.1-2.6 (0.8). The check compares each frozen copy with guest memory a frame
late; its result is only read at the next frame (fz_dirty), so it waits on nothing of the frame's
draw: it could run beside it (core 2 is idle) 🔶.

**Core 0 in Riviera** against tunnel and snow, inclusive: race_frame_draw +2.84 ms; the step
0x470fd0 **+1.0 ms, of which the town's object loops 0x47b030 / 0x47af90 under it ~0.9** (Game HLE;
their cost is their callees: the people's, lamps' and billboards' methods), so **the opponents' AI is
not where the time goes** (the race update 0x417bd0 otherwise as on the other courses); the cars
0x44aec0 +0.7; near_models_draw 0x45d4a0 0.73; own: the grid 0x4547b0 0.46, the sprites 0x454cf0
0.33 (the town's people and billboards). 0x4287a0's 1.7 ms is the lockstep's spin (question #32).

**Core 0 in the jungle**: the scene 0x47c280 +1.64 (its opaque items 0x46cfc0 +0.87), mesh_draw
+0.96, d3d_draw own +0.70 (186 draws a frame against 99-129), the fades (0x4810b0, 0x4811e0,
0x462f50) +0.25.

## Riviera, core 0: what grows in the heavy frames (run51) ✅, near_models_draw lighter ✅

Riviera's single-step frames over 16.67 ms (1 092) against those under 13 (930), bench.csv: the
drawing phase 13.2 against 7.7 ms, the step 4.3 against 3.6; draws 183 against 88, lit meshes 108
against 41, state calls 538 against 296, bytes copied 150 against 82 KB, core 1 busy 14.1 against
6.7 ms; the grid and sprite items the same. ~55 µs of core 0 a draw more: the view over the town's
dense parts (the heavy frames gather in steps ~17 250, 18 000-18 500, 19 250-19 750, 21 000), not one
routine. The hot probe's « slow frames » (27, 0.5 %) are the lockstep's catch-up spins (#32).

near_models_draw 0x45d4a0: a slot out of range calls nothing, so what its distance test leaves (the
frame's three floats, the slots below, edx, eax's status, the x87 window) is kept and written once,
before the next slot in range or at the loop's end. Check arcade_v2 100 758, champ10_1 95 502 calls,
0 differ (traces/nmc2_*); fast traces and shots identical, gate 1 (traces/nmf2_*). PC town 52.9 → 45.0
k instructions a frame (the whole thread within the noise).

## run52: d3d_draw's phases on the console (work_laps=1) ✅; the probation hash in NEON

Same package as run51 (bedf0b7), options.txt work_laps=1 (the laps cost: Riviera's median 14.86 →
15.44 ms). d3d_draw ~19 µs a draw on every course (Riviera 2.57 ms a frame, 135 draws): the freeze
decision fz_decide 1.14 (45 %), the copies 0.80 (31 %), the light and matrices 0.16, the states 0.17,
the fades 0.14, lit-of 0.13. fz_decide's own laps account for 0.33 ms only (probe 0.12, prefetch 0.08,
lit sources 0.055, fade generations 0.047, rest 0.033): the rest ends in paths without a lap (a lit
mesh's probation hash, a mobile or banned draw, a new id). PC perf of d3d_draw by line (town): the
copies ~20 %, the prefetch and probe ~25 %, the probation hash ~9 %.
Changed: (1) a lap for those ends, `fz_hash_ns` (bench.csv; fz_decide's clock kept across its
paths); (2) the probation hash (fz_hash, fz_hash_nocol) in four NEON 32-bit lanes instead of 64-bit
multiplies (several instructions each on the Vita's 32-bit core); src/hle/neon_emu.h gains vmulq_u32
and vshrq_n_u32, so the PC runs the same lanes. Fast arcade_v2, arcade, SALU, champ10_1 traces and
shots identical to nmf2_*, the same « found changed » counts (14, 8, 2, 29), gate 1 (traces/hz_*).

## vita_microbench, run 1 (2026-11-14) ✅

study/vita_microbench on the console (traces/vita_probe_2026-11-14/microbench_1.txt; it stopped at
the pthread condition test: pthread calls from a kernel-made thread; fixed). At 444 MHz:
- **copies**: the system's memcpy (newlib's is a jump to sceClibMemcpy) beats a NEON copy from 1 KB
  up (64 KB: 66 against 122 µs warm, 199 against 340 cold); NEON wins under ~256 B (32 B: 126
  against 238 ns warm: the call). sceDmacMemcpy slower at these sizes. So no NEON copy, but maybe
  for the tiny headers.
- **compares**: NEON twice newlib's memcmp and sceClibMemcmp cold (64 KB 446 against 889 / 805 µs);
  prefetch 64-2048 B ahead all alike, none +50 %.
- **the probation hash**: NEON lanes 2× the 64-bit one warm, 1.6× cold (the change above confirmed).
- **a clock read**: sceKernelGetProcessTimeWide 689 ns, ProcessTimeLow 388, SystemTimeWide 1 930.
- **a call**: direct 23 ns, lookup + pointer 39, a shim through memory registers 40, an import 44.
- **arithmetic**: **a 32-bit division 367 ns** (__aeabi_uidiv: the Cortex-A9 has no divider), a
  multiply 11, a 64-bit multiply 23, double multiply-add 4.6, double division 4.5, double sqrt 87,
  an unaligned load 29 against 17.
- **the shared L2**: core 0's 384 KB pointer walk **+46 % while core 1 streams 8 MB**, +2.7 % while it
  stays in 256 KB: core 1's large transfers slow core 0.
- **a core 0 → core 1 → core 0 round trip by semaphores: 34 µs**.
Next in it (run 2): the pthread test fixed, and an exact 32-bit division through the VFP's double
(the truncated quotient corrected once by a multiply), timed and checked over 4 M hard pairs.
