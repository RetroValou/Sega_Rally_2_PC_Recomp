# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items; the whole list as it stood before the cleanup of
2026-11-29 is there too). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change. Every speed figure below is 🔶 until a console bench says it.

## NEXT — the PS Vita's speed (fast builds; owner's order)

Where it stands: HANDOFF.md « State » (champ10_1, run144: 11.04 ms a frame, 2.1 % over 16.67 ms).
The rules of the work: the owner's goal is no frame over 16.67 ms; the console's benches run champ10_1
only (memory); batch several changes before a console run; nothing that adds a frame of latency; the
fog stays the game's; the podium is left aside unless asked.

0. *(closed 2026-11-30 night; its text: study/findings.md « Finished TODO item 0 »)* The game's sphere
   tests with core 2's verdicts: the scene list's per-entry compare replaced (`vis_direct`, console −0.43 ms,
   over 16.67 ms 3.8 → 2.1 %, run143-144); the hidden test at the course's sections (0.02-0.13 a frame) and
   the 1-pixel test on objects (their radii do not bound them) measured and dropped; vis_box, vis_occ and
   the draw limit removed (slower). performance-facts §4z17-§4z18.

1. **Race 4's slow frames** (performance-facts §4z19, run144: ~90 % of the frames over 16.67 ms): its game
   step ~6 ms in 18 000-18 600, 19 500, 20 500-21 000 (then two steps a frame), its draws ~400 at 22 000.
   Hot probe done (run145) and the PC's per-flow count (traces/oq8_champ150): race 4's heavy frames are
   278 « other » draws of 364 (outside the scene's pass), a quarter wholly outside the view, and its cars
   (0x44aec0 8.5 %) and objects (0x47b030 5.3 %).
   **Conclusion (2026-11-30 night, run145 over all of race 4, own time):** the lifted code left is almost
   free (the heaviest, 0x427940, 0.7 %; MGInput 0.6 %; 0x4036e0 0.5 %): no Game HLE routine left worth
   writing there. What costs is native: d3d_draw (MGameD3D 0x10005170) 8.6 % (~1.1 ms a frame), then
   routines of ~1 % each (0x46cfc0 1.9, 0x45d4a0 1.5, 0x10003e30 1.3, 0x1000db40 1.3, 0x479040 1.3,
   0x454cf0 1.2, 0x45a310 1.2, 0x4547b0 1.1, 0x10003da0 1.0): one object at a time with branches, and the
   lifted floats to match (no exact NEON square root on the Vita), so NEON gains ≤ 0.1 ms each 🔶.
   In order (owner, the same night):
   a. *(measured 2026-12-03, performance-facts §4z19 « Correction »)* The « other » draws named by call
      chain: the 278 a heavy frame were the podium's (Champagn); in Riviera itself ~49 a frame, ~8 outside
      the view (lamps 0x459ff0, fogless objects 0x4580a0 68 % outside, car parts 0x46cf70): ~0.12 ms, not
      the lever. The grid's placement (0x4547b0's items but the last) done in wx_c2's job on core 2
      (`grid_c2`, 2026-12-03; traces equal; console gain 🔶, to bench). Race 4's « heavy step »
      stretches are draw-bound views of ~300 draws (core 0's draw 12-13 ms, core 1 14-18 ms) that start
      the 30 Hz catch-up (performance-facts §4z19 « What makes race 4's... »): their lever is item b
      (d3d_draw's per-draw cost) and core 1's, and the sprites' per-item cull (0x454cf0, ~1.4 %) off core 0.
   b. **Core 1's per-draw cost** (owner, 2026-12-03; performance-facts §4z20): on race 4's heavy views a
      draw costs ~64 µs on core 1 (draw_run 10.3 ms for 162 draws, cold paced) against ~16 on core 0
      (src/dx6 3.9 ms a frame: ~1 ms to gain there at best). Next: a third draw bench run splitting
      draw_exec (our code: freeze, conversion, shader choice / vitaGL's state calls / its draw call):
      the split written 2026-12-04 (`c1split=2`), package sr2_drawbench c16f3f3c and plan
      traces/dcap_r4/card_drawbench3.txt to run on the console; then fewer state changes, more merged
      draws or a cheaper call, by what it shows.
   c. The ~1 % native routines in NEON or simplified, only where a batch of four exists.
   d. **Owner's choices of 2026-12-04** (after the analysis of the four levers: core 2, folding, NEON,
      approximation): the visual effects go to core 2 (item 2's 5: their own RNG, then their work off
      core 0); the sprites' cull stays on core 0 for now; the folding of small functions into their
      callers (the HLE routines' calls into lifted code and the HLE → HLE calls through the lifted
      entry, performance-facts §4k) is next; the level of detail stays the game's.
   e. **Measured on the console (2026-12-04, performance-facts §4z21)**: the folds −0.20 ms (run A,
      2.1 % → 1.7 % over 16.67 ms, trace equal to run144); `strip_c2` +0.32 ms (run B), now off by
      default: the job must be posted well before the pass for it to overlap anything. Run C2: wx_c2
      and grid_c2 −0.06 ms (1.4 % over 16.67), kept. strip_c2 rewritten (posted from race_frame_draw,
      traces equal, traces/vh_*): E1 (run150-151) 10.82-10.86 ms against C2's 10.78, 0 waits, race 4 −0.06;
      E0 (run152, strip_c2=0) 10.88: strip_c2 −0.20 ms in race 4's particle stretch, on by default.
1b. *(regenerated 2026-12-04 from the PC's profile, then reverted; E0 = D0 = 10.88 ms showed it was
   neutral. order.ld stays b2398b4's. A next one: from the console's own hotprobe (run145).)*
   **The code layout regenerated** (platform/vita/layout, memory « Vita code layout »): the frames
   without a fade were +0.1 to +0.5 ms in run129-130 where nothing changed on core 0 (placement 🔶).
2. **The plan of 2026-11-28 evening, what is left** (RNG changes accepted in fast builds; items 3, 6
   and 7 skipped by the owner; done: 0, 1, 2, 4a-4c, and the fades F1-F2):
   - 4d. The lit course nodes in the native path (their lighting snapshot per node or per section;
     today a node with lamps in reach or a lit record goes the game's way).
   - 5. The visual effects' own RNG (particles, wheels, trails), then their work on core 2
     (gain 🔶 0.3-0.6 ms). 2026-12-04: the particles' own RNG (`fx_rng`) and their strips on core 2
     (`strip_c2`) done. The wheels' effects (0x449db0) call the cars' lifted methods and cannot move. Snow and rain done (2026-11-30: exe 0x453d20's kernels on core 2, their own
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
6. **d3d_draw's per-draw cost on core 0** (after 1b: ~1 ms at best on race 4, §4z20; the draw bench, study/vita_drawbench/README.md, performance-facts
   §4z6-§4z9: ~6 µs warm, ~15 in the game, ~75 % data misses): name the unnamed misses (`warm=` groups),
   then a frozen draw's short path as a `DB_VAR` variant, checked by `hash=1` and timed warm and cold;
   nothing into the game without the owner's yes. About 60 % of the draws still take the whole path
   (the scene's other objects, cars, effects, HUD, the podium).
7. **The podium's remaining routines as Game HLE** (paused, study/wip.md « Podium's remaining
   routines »): Champagn 0x10009760, 0x1000fb10, 0x10003c30, 0x10003010 (170 of 500 slots used).
8. **The race's other candidates**: (course 2's « +1.3 ms of step » is gone: run148's gate by race 2.81,
   2.71, 2.36, 3.39 ms); the RNG users
   as Game HLE (0x404120, 0x4247a0, 0x417bd0's own part); MGameGL +0x70 (0x1000e710) for its other
   callers (0x456f90, 0x46c210); 0x1000cf30's four-vertex faces never frozen before race 1's start;
   the freeze's store recycled (copies not drawn for N frames given back); pcrecomp step 3's rest (the registers a direct call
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
- **The loads**: study/wip.md « Loading on the Vita » point 3 (the prefetch on core 2); ReadFile's
  bytes and LoadLibraryA left.
- **Enhanced: Riviera's lit meshes' freeze** (why each is not frozen: the SCENETAG study build).
- **The championship's left/right sign** that keeps appearing: the owner's description awaited.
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
- [ ] **The Nintendo Switch** (owner, 2026-12-06; design D16, platform/switch, branch `switch-port`), in order:
  1. [ ] The fast build (the target, owner: `FAST=1`, the start screen as the Vita's release) to the title screen
         on the console (owner: copy the game to `sdmc:/switch/sr2/`, start `sr2.nro` as a title, or
         `nxlink -s`); read sr2.log: the GL context (compatibility or ES), the cores, the audio.
  2. [ ] A race: its speed (frames over 16.67 ms), the picture against the PC's fast build; then
         the distances (draw_far etc.) raised from the Vita's 140/150 % if there is room.
  3. [x] The picture at the console's size (owner), followed live: 1920x1080 docked, 1280x720 handheld,
         the game at 1280x720 (platform/gl gl_host_render_size, hal_switch.c window_follow). To see on the
         console: docking during a race and in the menus (a frame lost at the change).
  3b. [ ] resolution.c, bench.c, screens/graphics.c and ui.cpp are copies of the Vita's: shared files in platform/common.
  4. [x] The start screen (owner: « fais comme sur vita »): Enhanced, Classic, Enhanced options (screens/ui.cpp,
         graphics.c), A confirms, B back, X the defaults; every drawing program made at each start with its bar
         (Mesa keeps no shader cache here); the antialiasing by EGL, the window made again when it changes.
         The bench (`BENCH=1`) built. To see on the console: the menu, the shaders' time, msaa 4 at 1080p.
  4c. [x] The system's keyboard for a replay's name (screens/swkbd.c, the Vita's ime.c): to see on the console.
  4d. [x] Two players, one Joy-Con sideways detected and mapped (hal_switch.c; owner: the buttons work), the
         start screen reading both players the same way: to see the game's split screen.
  4e. [ ] Once the console tests are done (owner): `sr2.nro` without sr2.log by default (log=0, as the Vita's
         release), the measuring apps with.
  4b. [ ] Screenshots; a « Resolution » row on the start screen (Auto, 720p, 1080p).
  5. [ ] A build script for the Switch (as build_vita.py). HOW_TO_PLAY.md's Switch part written (owner,
         2026-12-06); to check against the console once the split screen and the dock are seen.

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
