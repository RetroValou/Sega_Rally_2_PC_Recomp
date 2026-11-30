# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items; the whole list as it stood before the cleanup of
2026-11-29 is there too). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change. Every speed figure below is 🔶 until a console bench says it.

## NEXT — the PS Vita's speed (fast builds; owner's order)

Where it stands: HANDOFF.md « State » (champ10_1, run130: 11.69 ms a frame, 4.47 % over 16.67 ms).
The rules of the work: the owner's goal is no frame over 16.67 ms; the console's benches run champ10_1
only (memory); batch several changes before a console run; nothing that adds a frame of latency; the
fog stays the game's; the podium is left aside unless asked.

0. **NEXT SESSION: the game's sphere tests replaced by a better test, core 2's verdicts trusted** (owner,
   2026-11-30 evening; study/wip.md « The culling at the game's sphere tests », memory « trust core 2's
   verdicts »). Owner's words: « en gros le but est de remplacer le test de sphère par un test plus
   efficace »; « faire confiance au verdict du core 2 sans faire de vérif hormis en changement brutal de
   caméra (pas du mouvement de la cam, vraiment changement de position violent) ».
   - **A3 done** (run142, traces/vita_card_2026-11-30/run142_A3_off): all off 11.49 ms, 3.9 % (A2 11.51:
     the builds agree). E3 / A3: +0.44 ms whole run; steps 300-11 500 (traces equal) +0.65 ms, **gate +0.33
     ms** although the game's step is the same code and state, draw +0.30. Core 2's aux time 1.15 -> 4.71 ms
     a frame: **core 2's job slows core 0 through the shared L2 / memory 🔶** (as core 1's check, run55).
     So the new test's core-2 job must be light in memory traffic too (measure its aux ms and A/B the gate).
     vis_defer (both runs): verdicts taken 16 205 of 16 384 frames; 2 031 frames with another list (12 %),
     19 143 entries changed (~1.2 a frame): the list does change mid-course, so the « no per-entry check »
     needs the list's change caught once a frame (its address and count, or a generation) 🔶, not per entry.
   - **Why (runs 133-141)**: at d3d_draw the culling is slower whatever its form. run141 E3 (all on,
     9e04c39) 11.93 ms, 4.7 % over 16.67 against A2 (run138, all off) 11.51 ms, 3.9 %. Core 2's job is now
     3.8 ms (9.1 in run139; the PC's 0.21 x ~18), but 67 % of the frozen draws looked up found no verdict of
     the frame before; only 6.7 draws a frame left out (4.6 outside, 1.6 hidden, 0.5 past the limit). Core 0
     pays ~1.5 us a frozen draw (cl_skip: oc_slot's line, oc_verdict's line and place check, oc_note's
     world compare and record: memory misses 🔶) = +0.3 ms a frame in B2 and E3 alike; what it saves is
     core 1's (9.65 -> 9.43 ms), and core 1 is not the bound (core 0 waits 0.13 ms a frame on it). At the
     draw the game has already done the object's work; at its sphere test that work is skipped.
   - **The test to write**: in place of the game's sphere test, a verdict made on core 2 one frame early
     that culls more (outside the view with a tighter shape where the sphere is loose, hidden behind the
     opaque scenery: the sphere's screen rectangle and its nearest depth against occ.c's depth of the frame
     before, past the draw limit's cut) and costs core 0 only its read. **No per-object check on core 0**:
     no per-entry compare of sphere or model, no per-frame motion bound, no instance place check. Core 2's
     margin covers the camera's normal motion. One test a frame for a camera cut (the view's translation
     or rotation jumping past a threshold, the list replaced, a replay restart), and only then the game's
     exact test. Fast-inaccuracy builds only, picture only (rules « Graphics that give up authenticity »).
   - **The three sites, in this order** (run138, draws a frame, mean / slow frames over 16.67 ms):
     1. **The scene list** (exe 0x452570 -> MGameGL e30_defer, far 75): 44 / 44. **1a done (2026-11-30,
        `vis_direct`; console run144 against run143: 11.48 → 11.04 ms, over 16.67 ms 3.8 → 2.1 %)**: the list is the cars' wheel marks, rewritten in place by exe 0x4527c0 alone;
        core 2 reads it and hands back the table, core 0 copies it and tests only the entries appended or
        rewritten (0x4527c0's notice); 0 missed, traces and shots equal (MGameGL/cull.md,
        performance-facts §4z18). **1b next**: hidden and the limit in core 2's verdict (the depth of
        occ.c's job; mind core 2's memory traffic). Below, the plan as written before 1a:
        Its sphere verdicts are already core 2's (vis_defer, taken in ~99 % of frames). Add hidden and the
        limit to vd_run's verdict; remove e30_defer's per-entry `same` compare and the vd_moved bound (the
        walk that compares ~2 000 entries, ~90 KB a frame, was 0.54-0.96 ms with the tail walk:
        performance-facts §4o). **To measure first** (PC, champ10_1): how often vd_changed and vd_list
        count, i.e. whether the list is rebuilt or reordered mid-course; an index that no longer names the
        same entry would hide the wrong object. If only at section or course changes, that is the « cut ».
     2. **Measured 2026-11-30 night: whole sections are hidden 0.02-0.13 a frame** (PC, traces/so_*,
        performance-facts §4z18): a hidden test at the sections gains nothing; what is left is their cost on
        core 0, not to be guessed (a console hot probe first). The plan as it was:
        **The course's sections and nodes** (+0xf8 0x10003da0 in the section walks 0x47b8b0 / 0x47bb00,
        then 0x47c050's nodes; docs/game/hle/exe/course.md): 114 / 129. A hidden section skips all its
        nodes. Course draws are most of the frozen draws and most of what vis_box / vis_occ found.
     3. **The single 0x10003e30 tests** (~200 a frame: crowd 0x456f90, billboards 0x45a4e0, stands,
        lamps...; far table in docs/game/hle/MGameGL/cull.md « Far distances »): 88 / 181: the slow
        frames have twice as many of these. Their callers that pass far in a register (0x414840,
        0x458cd0, 0x459720) are not studied ❓: check first that the state does not read their verdict.
   - **Occluders**: core 2 still needs the opaque scenery's triangles: note at the draw only the meshes core
     2 kept as occluders (a bit a freeze id), not every frozen draw. vis_box / vis_occ at d3d_draw go off by
     default once the sphere-level test is in (keep the code until the console says).
   - **Expected gain (🔶, estimated 2026-11-30 from run138)**: a draw's core-0 cost by kind, regression of
     the frame's pre+gate+draw+wait on the three counts over 23 051 race frames: **course ~16 us, scene
     list ~24 us, other objects ~11 us** (the game's object work + mesh_draw + d3d_draw; run77 measured
     51 us an extra draw on an older build). If the new test leaves out ~10-20 % of the course's draws
     (vis_box found 20 frozen draws a frame outside in B2; at Enhanced 150 % 27 % of a heavy frame's draws
     hidden, PC oc150, fewer at object level), ~5-10 scene entries and ~10-30 other objects: ~0.3-0.5 +
     0.1-0.25 + 0.1-0.3 ms, plus the e30_defer compare walk removed ~0.2-0.4 ms: **~0.6-1.2 ms a mean
     frame, more on heavy frames**. Frames over 16.67 ms in run138 (race, without diag frames) with a
     uniform gain g: 3.99 % at 0, 2.75 % at 0.5 ms, 1.77 % at 1 ms, 1.28 % at 1.5 ms, 1.08 % at 2 ms
     (median overshoot of a slow frame 0.79 ms). None of this measured: the console decides.
   - **Proofs, each site**: before writing, the static look (rules « Look before you measure »,
     docs/testing/before-you-start.md); traces equal to the all-off build (champ10_1, arcade, SALU; with
     wx_c2=0); shots of tests/oracle/scenarios/study/champ_occ_shots.txt (211) against all off at 100 % and
     at Enhanced 150 %, each difference looked at (an object missing for a frame is the failure to hunt);
     one package for the console with all three sites switchable (batch the changes: one console run each
     for all off, all on, each site alone), against A3. performance-facts.md gets the result (§4z18).
   - **What not to redo**: the box tested on core 0 at the draw (c83f214, run135: +0.31 ms core 0), the
     verdicts read at the draw (002c786 / 9e04c39, runs 140-141: +0.3 ms core 0), vis_occ with memcpy and
     clock reads in core 2's loops (run139: 9.1 ms job, verdicts too late).
1. **The code layout regenerated** (platform/vita/layout, memory « Vita code layout »): the frames
   without a fade were +0.1 to +0.5 ms in run129-130 where nothing changed on core 0 (placement 🔶).
2. **The plan of 2026-11-28 evening, what is left** (RNG changes accepted in fast builds; items 3, 6
   and 7 skipped by the owner; done: 0, 1, 2, 4a-4c, and the fades F1-F2):
   - 4d. The lit course nodes in the native path (their lighting snapshot per node or per section;
     today a node with lamps in reach or a lit record goes the game's way).
   - 5. The visual effects' own RNG (particles, wheels, trails), then their work on core 2
     (gain 🔶 0.3-0.6 ms). Snow and rain done (2026-11-30: exe 0x453d20's kernels on core 2, their own
     RNG, `wx_c2`; docs/game/hle/exe/weather.md).
   - 8. The trails 0x425170: the nodes' test in NEON (0.1-0.2 ms).
3. **The code simplified** (owner, 2026-11-28: fewer lines at equal performance), after the plan: the
   study switches and their dead paths first (scene_skip's replay, course_bake's name, run_vbo, the
   verify modes), each removal checked as the code it replaces.
4. **Riviera's fading frames** (17.4 % over 16.67 ms in run130): what is left there (lit nodes: 4d).
5. **Smaller levers, measured first**: the lights re-added every frame (0x1000b330, ~75 in Riviera:
   kept between frames), the lights once a frame on the GPU (a mask a draw): each ≤ 0.1 ms
   (performance-facts §4z14); the freeze's prefetch (`fz_pf=0` against the default); a release bench
   of champ10_1 (only the diagnostics app is measured).
6. **d3d_draw's per-draw cost** (the draw bench, study/vita_drawbench/README.md, performance-facts
   §4z6-§4z9: ~6 µs warm, ~15 in the game, ~75 % data misses): name the unnamed misses (`warm=` groups),
   then a frozen draw's short path as a `DB_VAR` variant, checked by `hash=1` and timed warm and cold;
   nothing into the game without the owner's yes. About 60 % of the draws still take the whole path
   (the scene's other objects, cars, effects, HUD, the podium).
7. **The podium's remaining routines as Game HLE** (paused, study/wip.md « Podium's remaining
   routines »): Champagn 0x10009760, 0x1000fb10, 0x10003c30, 0x10003010 (167 of 500 slots used).
8. **The race's other candidates**: course 2's step +1.3 ms a frame (which function ❓); the RNG users
   as Game HLE (0x404120, 0x4247a0, 0x417bd0's own part); MGameGL +0x70 (0x1000e710) for its other
   callers (0x456f90, 0x46c210); 0x1000cf30's four-vertex faces never frozen before race 1's start;
   the freeze's store recycled (copies not drawn for N frames given back); `vis_defer`'s own share and
   its comparison on core 2 (`vis_defer_c2`); pcrecomp step 3's rest (the registers a direct call
   writes and reads limited to the callee's).
9. **Core 1, kept for later**: fz's compare on core 2 (`fz_c2`, a changed frozen mesh drawn a frame
   longer; played on the console before any bench), the fz check's other ways (indices left out when
   proven never written, a mesh drawn twice checked once).

## Owner requests still open

- **The lamps' off bits left by the last scenery item, as a correction** (2026-11-16; `--corrected`,
  picture only; docs/game/hle/MGameGL/lights.md): draws outside the scenery pass lit after
  0x1000b6b0(1) read the off bits the last item's 0x1000b520 left (champ10_1 30 883 of 158 877 lit mesh
  draws). Fix: 0x1000b6b0(1) / 0x1000b690 clear every light's bit 31. Before: which models read them,
  a CORRECTED=1 build's shots against CORRECTED=0, the console's cost; then docs/issues.md.
- **How many pops the sky hides** (2026-11-27, noted, not to do yet): a study build logging each
  object or section drawn for the first time against the sky's distance and angle (`sky_far=2`).
- **draw_far's smallest whole-course value**: champ10_1's later courses (the RNG parts there).
- **Popping left at 500 %** (course.md « What was left on the first course »): course_lod's swaps at
  400-600 units; trees at ~37 s on the first course; next a recorded run replayed.
- **The loads**: study/wip.md « Loading on the Vita » point 3 (the prefetch on core 2); ReadFile's
  bytes and LoadLibraryA left.
- **Enhanced: Riviera's lit meshes' freeze** (why each is not frozen: the SCENETAG study build).
- **The championship's left/right sign** that keeps appearing: the owner's description awaited.
- **The release crash** (2026-11-20 evening): the window-mode PC search to finish
  (study/findings.md « HANDOFF.md as it stood on 2026-11-29 »).
- **Question #30 on the console**: the fast builds' dependence on the render thread's timing
  (study/questions.md #30).
- **Night courses with Enhanced**: the hidden cars' lamps left out on course 16 only
  (`hidden_lamps_off`); the other night courses not checked.

## vitaGL: how we use it (owner, 2026-11-13)

Kept: vitaGL e1473ff, HAVE_CUSTOM_HEAP, static_vbo (static.c, static_min 64), the course's arena
(glMapBufferRange into unwritten room: vitaGL maps in place). Tried and removed (study/vita-
optimisation.md runs 30, 35, 37; HANDOFF « What not to re-propose »): static_mem, vscratch, a ring of
our own, `scratch=1` (vertices straight into vitaGL's pool: a GPU TA lockup and garbled unlit polygons,
causes not found; its notes in study/findings.md, the code at the commit after 0bc6d6a). Not taken:
SINGLE_THREADED_GC, HAVE_ACCURATE_MSAA, CIRCULAR_POOL_SPEEDHACK; low-precision shaders only after the
GPU's load is measured.

## The readable layer (D15, docs/readable-layer.md §5)

Kernels so far (src/game/): the matrix, the terrain, the colour fade, the strip, the sprites.
1. Next kernels when a hot routine needs them, leaves first (rules.md « Readable layer » 6).
2. The trace-relation tool of readable-layer.md §4a, when the first field needs it.
3. The car and the scene list's structs, when a kernel needs them.

## Enhancements (fast builds, picture only)

`draw_far`, `lod_far`, `lod_bias`, `view_far`, `course_lod`, `obj_view`, `sky_far`; the fog's end stays
the game's (owner: not to re-propose). Left: a shot that shows the cars' options; `obj_view` measured
on the Vita (run105) and looked at on a night stage; `view_far` draws a far car's lamps but never its
body (docs/game/hle/exe/cardraw.md): make it draw the body or rename it. Idea: a more detailed car model
farther (`lod_force`, the table 0x4bc398 read by 0x44bba0, 🔶 from the patcher's notes).

## Ideas (not started)

- **The Vita's clocks per load** (CPU 444 MHz, GPU 222 today): each race started at 333 and raised
  when the frames come near 16.67 ms; first a package with `arm_mhz` / `gpu_mhz`. Heat and battery.
- **The frozen copies' raw bytes freed once converted** (memory only, ~3-5 MB a course): when RAM
  runs short.

## M6 — other platforms

- [ ] **Test on other platforms and compare** (AMD, ARM, another Intel generation): traces and the
      SALU gate against this PC's baselines (docs/issues.md § State depends on the CPU).
- [ ] The portable mode (D10): our own reproducible `rcpss`/`rsqrtss` estimates and
      transcendentals, its gap measured (`replay_metrics.py`).
- [ ] **The PS Vita, besides its speed**:
  - [ ] The owner's eye: `freeze_lit=1` flicker, `mip_bias` -1.0, the textures' edges.
  - [ ] The menu logo's lines (a START+SELECT screenshot needed).
  - [ ] SELECT GAME / CAR / YEAR titles cut at the top at 720x540 (owner's screenshot of 2026-11-15;
        not reproduced on Linux): dump the title draw's state on the console.
  - [ ] Each options.txt switch's gain on the console; a switch that gains nothing is a candidate
        for removal (with item 3 above).
  - [ ] ❓ The card's SR2.CFG ends with two more [Display] sections: who wrote them.

## M7 — network (after M6; owner, 2026-10-25)

- [ ] GDI text: only the exe's lobby draws text through GDI (0x435000–0x440400); SDL3_ttf then.
- [ ] LAN and online play: `MUSASHI/MGNetWk.dll`, the exe's Winsock imports, the network and lobby
      screens. Not before M6 (rules.md #14); until then "no network" natively.

## Final polish (owner, 2026-11-01: the last phase)

- [ ] Question #21's residue: 2D sprites one row higher natively; race shots at RMSE 0.013-0.032.
- [ ] Question #26: the attract ranking screen's mirrored logo.
- [ ] Widescreen details: the race HUD's 16:9 frame, menus at every size.
- [ ] **Dithered fade-in at the draw distance** (owner, 2026-11-22; studied, not started:
      study/log/2026-11-22.md).

## Open questions

[study/questions.md](study/questions.md).
