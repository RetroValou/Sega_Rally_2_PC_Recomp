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

0. **NEXT SESSION, first: the Vita package of the culling, then its console runs** (owner, 2026-11-30
   evening; state at commit time below, performance-facts §4z17, study/log/2026-11-30.md).
   - **To do first**: `extern/venv/bin/python scripts/build_vita.py --diagnostics --fast-inaccuracy --enhanced
     --bench --no-setup -j 6` (under `systemd-run --user --scope -p MemoryMax=9G`), check sr2.elf carries the
     commit, copy build/vita_pkg/sr2_diag_enh.vpk to ux0:sr2_diag_enh.vpk (the owner installs it in
     VitaShell: a copied vpk not installed ran the old build once, run131), options.txt's lines for the run
     (the card has run B2's lines: replace them). Order (owner): A3 all off (`vis_box=0 vis_occ=0
     draw_limit=0 wx_c2=0`), E3 the defaults written out (`vis_box=1 vis_occ=1 draw_limit=1 draw_max=250
     wx_c2=1`), then B3 `vis_box=1` alone; then each other switch. After each run: sr2.log's « linked …
     commit » line, save to traces/vita_card_2026-11-30/runNNN_<name>, `study/tools/vita_bench.py diff`
     against A3 (whole run, and --from 300 --to 11500 where wx_c2 parts the RNG at 11 552), the columns
     cl_out, cl_occ, cl_drop, cl_draws, r_busy_ns, and the [cull] lines of sr2.log (core 2's job ms, verdicts
     looked up with none of the frame before).
   - **What the console said so far** (runs 133-140): the box tested exactly on core 0 (c83f214) and the
     verdicts read on core 0 (002c786) both cost core 0 ~+0.3 ms a frame (~1.6 us a frozen draw: memory
     misses 🔶) for core 1 -0.5 to -1.05 ms: slower overall (core 0 bounds the frame). vis_occ as in 002c786
     took core 2 9.1 ms a frame (run139): its verdicts came too late, nothing culled. wx_c2 neutral.
   - **Done since, PC only, not yet on the console** (this commit): core 0's per-draw state in two compact
     lines (cl.idn per mesh, oc.sl per instance), prefetched (after fz_decide; a draw ahead in the course job
     and the scenery cache); the occluders sorted by screen area, 1 500 triangles at most (vis_occ_tris),
     occluders under 64 texels left out, no memcpy / clock read in core 2's loops: core 2's job 0.21 ms on
     the PC (0.51 before; the console ran ~18 times the PC's). PC checks (build/linux_cull, the study
     scenario champ_occ_shots, 211 shots, traces/oq7_*): vis_box alone at 100 % traces and every shot equal
     to all off (oq5_ref100), 4.4 % of frozen draws out; Enhanced 150 % all on traces equal to oq2_off,
     131 487 hidden draws not sent, 4 shots of 211 differ by 7-141 px; with draw_limit 250 one more by 14 px.
   - **Owner, 2026-11-30 after run141 (E3 11.93 ms, slower)**: the verdicts go in place of the game's
     sphere tests, core 2's verdict trusted without a per-object check (only a camera cut falls back):
     study/wip.md « The culling at the game's sphere tests ». B3 dropped; A3 still run as the reference.
   - **Decide from the console**: if core 0 is still slower than A3 with vis_box / vis_occ, they go off by
     default and the verdict is applied earlier, in the game's chain (the course node's take, exe 0x47c050,
     and the scene items: ~50 us of core 0 an object, performance-facts §4n), where it can pay; draw_max's
     default (250) and vis_occ's margins from the runs.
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
