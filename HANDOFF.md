# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md` (the sessions' narrative to
2026-11-12 there too); session detail: `study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml`, no diagnostic) for **the same
behaviour** as that game under Wine; portable output; Linux first, then the
PS Vita. The lifted C is not readable; the readable layer (D15) is
hand-written beside it. Decisions (docs/design.md): D1, D8, D9 (pcrecomp,
with our patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` +
libm), D12 (relocated addresses as `BASE_<module> + offset`), D13 (Game
HLE), D14 (graphics that give up authenticity), D15 (the readable layer).
The network waits for M7 (owner, 2026-10-25; rules.md #14).

The README states it the same way since 2026-11-13 (owner): the final aim is
portability, any platform with standard OpenGL (the GL 2.1 / ES 2.0 subset,
D11). Only the README changed; `docs/design.md` M6 still says « not designed
yet », and no platform beyond the Vita is a declared target.

## State (2026-11-15)

**Today in short** (study/log/2026-11-15.md): the console's flashes (shader NaN guards) and the
crowd's broken polygons (the standing crowd's batch as native Game HLE, 88/100) are solved, the owner
confirmed on the console; `--corrected` build flag (the original's bug fixes, on by default: the
smooth catch-up); PC/Vita extremes removed (PCR-45, NaN draws); the Vita's FPU: RunFast in fast
builds (−1.5 %, run60), IEEE in exact ones; champ10_1 run60 12.18 ms a frame (run58 12.01).
Next: TODO.md « NEXT — from 2026-11-15 » 2 (the lighting as Game HLE, then the frozen skip).


| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's; question #21's small picture differences left for the final polish |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

- **The oracle**: requalified 2026-11-01 on the current target and 2026-11-02
  with the fixed lockstep clock; every baseline rewritten then.
- **Natively on Linux**: the exact build equals every baseline (25 scenarios,
  2026-11-01/02). Every change since is checked on probe, menus, arcade and SALU
  (traces, shots, gate 1), and champ10_1 for the championship's routines; the
  fast build (`FAST=1 GAMEHLE=1`) against its own fast baselines (the newest:
  `traces/lt_*`, `cl_*`, `r3_*`).
- **arcade_v2** (2026-11-14, recorded by the owner): the whole arcade, the four races to the town's
  finish (v1 `arcade` stops before it), 23 917 steps. Its town cars hold heap pointers the noise
  map lacked: `tests/oracle/noise/car_town.txt` (28 offsets, oracle vs native dumps, included by
  arcade_v2 only). Baseline from traces/arcade_v2/m1 (m2 identical, 1 470 s each); the exact
  native build equals it over every step (traces/ex2_arcade_v2); the fast build's trace equals
  the exact one (traces/gf_arcade_v2: its shots are the fast shot reference); GAMEHLE=check
  (traces/occ_arcade_v2): the known kinds only (0x459ff0's dead stack word, as champ10_1).
- **The town on the console** (study/arcade-v2-town.md): av2_run1 (9288ed6) and av2_run2 (today's
  sr2_diag.vpk bce51edc, traces equal): town median 14.24 → 13.84 ms, over 16.67 ms 15 → 11 %;
  still ~+3.5 ms of drawing over the other courses: the cars 0x44aec0 +1.7 (mesh_draw's lit path,
  52 lit meshes a frame), the scene's items +1.1, the course objects ~+1.4, 0x46c210 +0.5. Next:
  the cars' lit meshes (piste 1 of the note). Lead 1 done: the town has up to 72 point lights on,
  the deferred lighting's snapshot took 64 (the rest lit on core 0): now `sr2_light_snap_max` = 256
  (PC: town game thread −4.5 % instructions; traces/ls_* = gf_*, gate 1; console to bench).
  Lead 2: the deferred list's depth sort 0x46c510 as Game HLE (73/100, check 0 differ, PC 37 k → 16.6 k
  instructions a town frame). Lead 3: the town's extra unfrozen draws are dynamic by nature (note).
  The capacities written in the code are globals (sr2_fz_tab, sr2_fz_ids, sr2_gfx_static_max…, each
  « limit reached » logged): the freeze's meshes' table was full (SALU 73 817 draws not frozen): now 65 536
  (SALU copies 54 → 38 KB a frame). HAL_LIGHTS_MAX (8, the shader) still reached in the town: owner's call.
  HAL_LIGHTS_MAX 8 → 16 (shader loop stops at the lights on), Direct3D's tables 512/32 (space only);
  the Makefiles' HLE objects now depend on src/hal/*.h (a stale MGameGL garbled the lighting).
  The light shader's arrays and loop take HAL_LIGHTS_MAX's value (one number to change); a 32-light
  package to bench against 16 (owner: kept if it compiles and costs nothing).
  run3 (16 lights, 63ecd3de) read: over 16.67 ms 4.3 → 3.3 %, p99 26.5 → 17.7 ms, the town's median
  as run2 (the gain is in the slow frames). run4 (32 lights): no gain in the town, the arcade's end
  60 → 87 % over 16.67 ms: HAL_LIGHTS_MAX stays 16. Reinstall sr2_diag.vpk 63ecd3de (16) on the console.
  The podium read (note « The arcade's podium »): Champagn.dll draws ~200 people a frame (0x10006e10).
  champ10_1 run51 read (note « champ10_1 on the console, run51 »): Riviera core 0-bound (23 % over
  16.67 ms; the town's object loops and the cars, not the AI), the jungle's core 1 busy 13-16 ms in the
  village (vitaGL submission 5-6.5, the frozen copies' check 2.7-3.7, conversion 2.1-2.6).
  Riviera's heavy frames: twice the draws (the town's dense views), ~55 µs of core 0 a draw;
  near_models_draw's far slots no longer write their frame (check 0 differ). Next: a champ10_1 bench with
  options.txt work_laps=1 (d3d_draw's phases on the console), then the per-draw path.
  run52 (work_laps=1) read: d3d_draw ~19 µs a draw, the freeze decision 45 %, the copies 31 %.
  study/vita_microbench: a Vita app of its own (SRCH90009, microbench.vpk on the card) measuring the
  copies, compares, hashes, clocks, calls, arithmetic, the shared cache and the cores' hand-over.
  Its run 1 read (note « vita_microbench, run 1 »): memcpy stays (sceClibMemcpy beats NEON over 1 KB),
  NEON compares and hash 1.6-2× faster, **a 32-bit division 367 ns**, core 1 streaming slows core 0 by 46 %.
  **platform/vita/performance-facts.md**: the console's measured facts for the optimisations (owner:
  very important): read before choosing one, add to it after each measurement.
  Microbench run 2: the VFP division exact (4 M pairs) and 2-3× faster. Applied at link time to the
  whole Vita build (fastdiv.c), with small memcpy/memmove in place and memcmp through sceClibMemcmp
  (fastmem.c); options fastdiv=0, fastmem=0; bench columns divs, mem_small, mem_big, memcmps; test
  option fz_check=0. On the card: sr2_diag.vpk 9fdc496d (diagnostics bench), sr2.vpk 6e7fe48e (release,
  fast). run53-55 read (performance-facts.md §4b): the replacements exact on the console but no gain
  (29 divisions a frame); fz_check=0 frees core 0 0.2-0.45 ms and core 1 1-2 ms: next, check less often
  what never changes (with the glitch fix), then the per-draw path for Riviera.
  d3d_draw: the freeze lookup by the draw's place, since withdrawn (no console gain). Next: the
  game's calls into the host (the call path), then the checksum check (performance-facts.md §4c).
  TODO « Ideas »: a frozen course item's chain short-circuited (core 0's largest lever, after the call path).
  PCR-43 (imports resolved first) withdrawn (owner): run57 on the console no gain (+1.0 %, noise 0.5 %). Next: the
  freeze check's plan (performance-facts.md §4e): the model vertices' writers, a Vita audit build for
  the owner to play every course (study/wip.md: the approach is the writers, the same code on every course).
  First writers found (study/wip.md): most « changes » are freed memory reused (DLL unloads, heap frees:
  the freeze must forget those meshes), the real writers so far exe 0x482080 (UVs), exe 0x414840 (a
  3-vertex mesh every step), MGameGL 0x100189F0 (copies at loads), the fades. Vita packages on the card:
  sr2_diag.vpk 82faa981, sr2.vpk 2aeb7561 (PCR-43, since withdrawn, the lookup by place).
  PCR-44 (hle_memory_freed) + the freeze's page generations: freed memory reused is a new mesh (needed
  before the per-frame check can go). Next: the real writers (exe 0x482080, 0x414840...) told to the freeze.
  run56 = run53 repeated (the old package): run-to-run noise ~0.5 %.
  The writers exe 0x482080 (gates' UVs) and 0x414840 (a 3-vertex mesh every step) tell the freeze
  (src/hle/exe/writers.c, 75/100): changes found late arcade_v2 14 → 10, champ10_1 29 → 21, SALU 2 → 0.
  Two more (exe 0x484a50 morphs, 0x459610 UVs; 77/100): arcade_v2 → 8, arcade → 4. PCR-43 withdrawn
  (exact baselines and fast traces re-checked without it). The Vita audit build: build_vita.py
  --release --fast-inaccuracy --freeze-audit ([audit] lines in sr2.log) for the owner's years 2 and 3.
  The lookup by place withdrawn (owner: the course's scenery frozen as a whole is the stronger lever).
  Owner's Vita audit of years 2-3: no new writer (study/wip.md); the podium's Champagn 0x10004720 and
  0x10006f20 now notices (79/100, a new HLE module Champagn). Then 0 changes left on the PC audit
  (arcade_v2, arcade, champ10_1): the starter's MGameGL 0x10003fb0 (80/100; mobile marks are page
  ranges), decommits told by PCR-44, and a freeze defect fixed (a lit draw whose output array was
  refilled kept another mesh's bytes under its source's key: a one-frame wrong mesh, a likely cause
  of the console's deformed polygons). Then the per-frame check dropped (owner, 2026-11-15: no net;
  fz_check=1 brings it back, the audit build keeps it): the sky's colours (exe 0x480460, 0x480790,
  0x480c60, 83/100) found by the shots with the check off. Next: the owner's bench and audit on the
  console, then a frozen course item's chain short-circuited (core 0, Riviera).
  TODO idea: the frozen copies' raw bytes freed once converted (~3-5 MB RAM a course; not needed now).
  Next (owner): the scenery's chain short-circuited (study/wip.md: plan, expected ~1 ms of Riviera's dense frames).
  run58 (bench, check off): −2.7 % a frame, core 1 −1 to −2 ms. Lit draws ~70 % frozen already (§4f): next
  mesh_draw's copy for frozen lit draws, then the chain short-circuit (scenery and lit objects).
  The podium's champagne drops (Champagn 0x10004cb0) a fade notice (84/100): PC audit 0 changes, colours included.
  Owner's Vita audit years 2-4: 2 unknown colour writers left (course 3 year 3, course 11 year 4): replays asked.
  Console one-frame nonsense polygons gone with static_vbo=0 + merge_draws=0 + vis_defer=0 (bisect next);
  the crowd's flicker stays (maybe the game's own). TODO: the Vita's keyboard for text entry.
  static_vbo (plan 2b) removed: the polygons' cause. Recording runs (run.py --record) now use hardware GL
  (the software one crawled); record_base_vita.txt puts the owner's console save (study/test-saves.md).
  Still too slow under Wine: run.py --record NAME --target recomp records with the native build (harness.c,
  SR2H_RECORD: the keys sampled once per step, the hook's format, 60 steps a second).
  Still too slow on the owner's PC: the Vita's audit build records too (platform/vita/record.c, record_keys=0
  turns it off): the pad as the keyboard's default bindings, port/record/runN/ (keys written at each change
  of screen and at EXIT, the starting save), no sound; study/tools/vita_record.py makes the PC scenario.
  The recording's pause fixed (no steps in a pause: the keys go straight to the game then; START unmapped).
  Course 11's colour writer exe 0x4579d0 (an object's colour cap) a fade notice (85/100), found by replaying
  the owner's recording (#!put lines are read in the top scenario only: a truncated one repeats it).
  Screen-wide stretched polygons for a frame on the console when it lags (catch-up frames, with the
  opponents): not the freeze (the audit sees no shape change); draw_guard=1 (fast builds) checks every
  draw's vertices; none on the PC (lockstep, nor catch-up with SR2_PACE_SIM): on by default in the Vita's
  audit build to find where on the console. The vitaGL pool reuse theory checked and dropped (the display
  queue holds the CPU; 32 MB pools). Year 5 audit: no unknown writer (fades seen a frame late: now
  counted as known). TODO: the fog's reach.
  2026-11-15 afternoon (study/log/2026-11-15.md): the console's flashes read as a lighting jump
  (owner: Riviera's barriers at night, textures suddenly dark). Not the vertices (run5: one
  `[guard]`, a 2D NaN at a change of screen); the town's >16-light loops switch GPU/CPU lighting,
  equal on the PC. The shader's `inversesqrt(d2)` and the fog's zero range guarded (release
  6d28e5e5). Then the extremes that differ x86/ARM removed (owner): PCR-45 (`fistp` of
  NaN/inf/out of range as the integer indefinite; portable rcpss/rsqrtss with the instructions'
  denormal edges), the Vita's FPSCR FZ/DN cleared on every thread, a fast draw with a NaN/inf
  position not drawn. Left: an invalid operation's default NaN is negative on x86, positive on
  ARM (only code testing a NaN's sign sees it). Year 4's Riviera change (run3 step 16925) is
  « known » in run5.
  On the card: sr2.vpk 6d28e5e5 (the shader fix alone), sr2_v2.vpk a3b7cc59 (d80f007, everything;
  the same app: install one, test, then the other).
  The short-circuit (TODO 2): the town's call-graph profile puts 0x46cfc0 at ~7.5 % of core 0's
  instructions there (study/wip.md); next, the skipped calls' write sets.
  `--corrected` (owner, 2026-11-15): the original's bug fixes behind one build flag, on by default
  (Linux CORRECTED=1, build_vita.py --corrected / --no-corrected; rules.md « Enhancements »,
  docs/issues.md « Corrections »); today the smooth catch-up (catchup=2 its default; CORRECTED=0: 1).
  The crowd's deformation (owner: only the crowd, Riviera too): oracle vs exact vs fast town shots
  under way (traces/or_town, ex_town, ls_town1fix) to tell whether the original has it.
  Town window 18000-18400: no crowd deformation on the PC (fast vs exact: edge pixels only).
  The console's game thread ran in RunFast (FPSCR 0x03000000) before d80f007; `ieee_fp=0` keeps it.
  A self-running year-4 diagnostic (owner): run3 as scenario study/vita_run3 in the bench folder
  on the card (bench pack fixed: a #!put file listed once), the diagnostics bench package building.
  PC replay of run3 with Riviera shots every 3 steps: traces/rf_run3 (fast), rx_run3 (exact).
  The standing crowd (owner: the glitch is the crowd's) is 2D billboard quads in MGameGL's batch,
  which lives in the array [MGameGL+0x12920] that the deferred lighting and the freeze also watch.
  Now Game HLE (88/100): exe 0x4562a0 / 0x456f90 / 0x456710 (exe/crowd.c, grid.md « The standing
  crowd's batch »): the quads made on the render thread from a snapshot (sizeless builder
  0x1000e430), nothing written in that array; crowd_verify 0 differ over 519 k quads, traces and
  shots = nf_*, gate 1. Console: does the glitch go (sr2.log « object batches' crowd quads »).
  Title cut at 720x540 (SELECT YEAR): scissor cut to the picture (vitaGL's two conversions of a
  region past the framebuffer disagree); to see on the console. Card copies: traces/vita_card_2026-11-15.
  **Crowd glitch solved** (owner, release 5228bef: no crowd flicker, no broken polygon). The title cut
  at 720x540 is not the scissor (the clamp never ran there): still open, postponed by the owner (TODO.md).
  Owner's console checks (2026-11-15): car colours, the autosave and the smooth catch-up valid; the
  fog better since d80f007 but its reach still too short.
  Short-circuit: the item chain's write set measured (WSET=1 study build, platform/linux/wset.c):
  ~42 words of « last item » state and counters (study/wip.md); 0x1000b520 = the lights chosen per
  mesh (rewrites every light flag: dead if every reader is preceded by its own call, to prove);
  next the replay record and its verify.
  Stopped there (owner, credits). On the card: sr2_bench_champ.vpk ae2615d0 (champ10_1 baseline bench,
  e131d0b; bench.txt = champ10_1; options.txt's ieee_fp line removed). Next: TODO.md NEXT 2 (1)-(4).
  run59 (that bench): 12.36 ms a frame, +2.9 % on run58; traces part at step 2546 (IEEE FPSCR); next a
  run with ieee_fp=0 to separate the FPU mode's cost (TODO.md NEXT 2).
  run60 (ieee_fp=0): 12.18 ms, −1.5 % on run59, trace = run58's: RunFast now the fast builds' default
  (cores.c; exact builds IEEE). sr2.vpk of this commit on the card; options.txt's ieee_fp line removed.
  Owner: the short-circuit will take the lit items too (skip all but the light); first the lighting and
  light functions as Game HLE to understand them (TODO.md NEXT 2).
  Then (owner) TODO.md NEXT 3: d3d_draw's per-draw cost (a cache by site), course 2's step (MGInput was
  already Game HLE: 0x100056c0, 0x100078b0, 0x10008630).
  On the card (5228bef): sr2_crowd.vpk 214df151 (release), sr2_bench_crowd.vpk f6f0dfd9 (bench app,
  replays run3 = year 4; options.txt carries ieee_fp=0 for it, to remove after).
  On the card at the session's end: sr2_audit.vpk a1f5b794 (6ffc3ee: audit + keys recorded + draw_guard),
  sr2.vpk 86366dfb (release), sr2_bench.vpk abd13d9c. The order to follow: TODO.md « NEXT — from 2026-11-15 » (the short-circuit before the fog).
  Order after (owner): the audit clean, then the per-frame check dropped (round-robin net), then
  a frozen course item's chain short-circuited (only the drawing part; no game state, proven).
  TODO « Ideas »: the clocks per load (a governor), classic/enhanced chosen in the game's own OPTIONS screen (owner).
  On the card: sr2_diag.vpk 63ecd3de (3cdd4ac, hot probe bench): next, the owner's run3 of arcade_v2
  against av2_run2 (same bench pack). A lockstep artefact (catch-up steps and ~160 ms clock
  spins in 6 spans) is question #32. Tools: hotprobe.txt's P lines (`hot_report.py --steps`,
  `steps`), `vita_bench.py stages`.
- **pcrecomp**: 42 local patches (patches/modification_pc_recomp.md); PCR-42
  (lighter calls) the last, in every build.
- **Game HLE**: 72 of 100 routines (cap raised from 80, owner, 2026-11-14), fast builds only;
  `analysis/hle/registry.toml`, src/hle/README.md. Readable kernels in
  src/game/: the matrix, the terrain, the colour fade, the strip, the sprites.
- **The PS Vita** (study/vita-optimisation.md): two apps (`build_vita.py`:
  release SRCH00002, diagnostics SRCH90002). Last bench, run23 (champ10_1, 0f117b7):
  15.04 ms a frame; core 1 (the render thread) no longer limits (core 0's wait for it
  p95 0.49 ms): core 0 binds again. Core 2: the sound, `vis_defer`, sr2.log's writer.
  How the game runs there: platform/vita/docs/pipeline.html (French).
- **Known problems**: the Vita's `scratch=1` crashes the GPU in release builds
  (off by default; TODO.md); question #30 (a rare divergence of champ10_1 with
  the render thread on, Linux); a check build's shots always differ (both runs
  submit draws) and MGameGL 0x1000d440/0x1000db40 differ in `ecx` only.

## What 2026-11-07 to 2026-11-12 did, in short

Detail, with every measurement and trace name: study/findings.md « Session
findings moved from HANDOFF.md (2026-11-07 to 2026-11-12) ».
- The readable layer started (D15): registry, names and structs in `analysis/`,
  generated `types.h`/`globals.h`, the kernels above, `src/hle/` split by module.
- The Vita's speed, champ10_1 18.35 (run6) → 15.04 ms a frame (run23): PCR-42
  (−18 % alone in run18), the scene list's verdicts a frame early on core 2
  (`vis_defer`), native draws on the render thread for the sprite pass, the grid
  pass and the scene list's quads (D14), the fades on core 1, the matrices on the
  render thread, every MGameGL light kind on the GPU (`light_shader` 1), the
  draws merged on core 1 (`merge_draws`), sr2.log written from core 2.
- Reverted: the draws' preparation on core 2 (synchronisation problems in play).
- Fixed: the lit models' colours with `scratch=0` (48-byte interleaved lit
  vertices; Linux only so far); the championship progress lost when the app is
  closed from the LiveArea (`platform/common/autosave.c`: the game's own writer
  run after each change of screen).
- Measured: the game logic does not read MGameGL 0x10003e30's visibility verdicts
  (analysis/exe/visibility_logic.md); the cars' level of detail and the view
  threshold are read by the logic (the enhancements `lod_far`, `lod_bias`,
  `view_far`, `draw_far` touch the picture only).

## 2026-11-12: cleanup pass (owner: « clean the code and the docs »)

- Code: `quads_depth` removed (exe 0x46d240's depth tests on the render thread:
  exact but measured slower on core 0, off by default; ~150 lines);
  `particles.c`'s replay state zero-initialised (gcc's only warning, a false
  positive); dsound's buffer creation checks its `malloc`. gcc `-fanalyzer` over
  the hand-written C found nothing else real. Fast build: arcade, SALU and
  champ10_1 traces and shots identical to `lt_*` (traces/cl_*), gate 1.
- Docs: this file cut from 786 lines (its narrative to study/findings.md),
  TODO.md's four overlapping « NEXT » lists merged into one (the old ones in
  study/findings.md « Finished and superseded TODO items »), answered questions
  moved to study/questions.md's closed table, study/wip.md brought up to date.

## 2026-11-12 evening: `--enhanced`, the GPU crash's cause

- `build_vita.py --enhanced` (owner; implies `--fast-inaccuracy`, folder `<kind>_enh`,
  the release app): the picture's enhancements on by default through `SR2_ENH(normal,
  enhanced)` (src/hal/hal.h): `mipmaps` 2, `msaa` 4, `aniso` 1 (new), `draw_far` 150,
  `lod_far` 200, `view_far` 150; options.txt still wins. Linux: `ENHANCED=1` with `FAST=1`.
  `aniso`: Linux GL_EXT_texture_filter_anisotropic (16x); the Vita sets the sceGxm
  descriptor's minification filter to its anisotropic form (vitaGL refuses anisotropy
  through GL) 🔶 the value not checked on the console. Linux fast build, arcade: defaults
  identical to lt_arcade (traces/en0_arcade, trace and 5/5 shots); the four options on
  (SR2_OPT_*), trace identical, shots RMSE 0.010-0.018 (traces/en_arcade). Not built for the
  Vita as a package (its objects compile, both ways).
- The Vita's GPU crash with `scratch=1` read with psp2_gpucrash_parse (new in extern/,
  setup.py `gpucrash`, THIRD_PARTY.md): the index fetch faulted on sr2.elf's data; gfx_gl.c
  handed ordinary-memory indices through an element buffer, which vitaGL gives the GPU as
  is. Fixed (client-array indices). The same path's lit normals (after the vertices, read as
  one packed stream: wrong normals, reads past the draw) fixed too: GPU-lit draws leave it for
  the interleaved client path. Vita objects compile; the path cannot run on Linux; scratch
  stays 0 until the console says (TODO.md).
- Console, the same evening (87011b1, `scratch=1`): unlit polygons garbled, then a GPU **TA
  lockup** near a race's start (psp2core-1794508249; no BIF fault: the index fix holds). Linux
  with SR2_GL_SCRATCH=1 is pixel-identical (traces/sc1_arcade): a Vita-side cause; lead, the
  circular pool's slices with `buffers=2` (TODO.md). Next console test: `scratch=1 buffers=3`.
- Owner, in play: **in the release, core 1 binds in some phases of the courses** (the
  diagnostics bench showed core 0 binding). Core 1's levers (`scratch=1`, TODO.md item 6)
  count as much as core 0's; a release bench of champ10_1 says which phases.
- **`scratch=1` abandoned, its code removed** (owner: `buffers=3` crashed too, the polygons
  stayed garbled): gfx_gl.c's mapped path and arena, batch.c's mapped draws, `gl_host_scratch`
  on both hosts, the options.txt line; −276 lines. The open crashes and what was ruled out:
  TODO.md « Crashes still open ». Linux fast: arcade, SALU, champ10_1 traces and 16/16 shots
  identical to lt_*, arcade with the render thread too, gate 1 (traces/ns_*, nt_arcade).
- **GPU-lit draws written as 48-byte vertices by d3d.c** (owner: lighten scratch=0): copy_all
  writes each vertex with its normal after it (`hal_lit_vertex`), so draw_now no longer copies
  them into an interleaved buffer on core 1 (one copy of every lit vertex less: cars, crowd);
  the render thread's queue and prof's `area` know the stride. Linux fast: arcade, SALU,
  champ10_1 traces and shots identical to lt_* (traces/lv_*), gate 1; champ10_1 with the
  render thread = ar_/ht_champ10_1's trace, its shots = lt_'s (lvt_champ10_1). Console gain:
  to bench (champ10_1, core 1's draw time).
- **Core 1's unnamed 6-9 ms get laps** (owner's plan for the heavy phases, point 1; diagnostics
  builds only, PROF=1): `gen`, `fade`, `fz`, `prod` per draw, sampled one draw in four and
  scaled (the console's clock is a system call), `flush` (the held run drawn from a non-draw
  call) and `texgl` (a texture's upload on the render thread), in sr2.log's « [prof] core 1 »
  line. Behaviour unchanged (arcade traces and shots identical to lt_, traces/pl_arcade). The
  plan after the bench: 2a frozen meshes kept converted, 3 lit draws grouped with their
  uniforms set only on change, then 2b frozen meshes in GPU buffers, 4 NEON, 5 the sprites'
  divisions, 6 fewer draws (TODO.md).
- **run24** (the owner's champ10_1 bench of d4723f0, no hot probe; study/vita-optimisation.md
  « run24 »): traces equal to run23; core 0's wait for core 1 p95 2.05 ms (core 1 limits in
  places, as in the release). Core 1, 15 busiest windows: **fz 6.77 ms** (fz_raw's compare of
  every frozen draw with the game's bytes, each frame), draw 6.28, xform 3.75. Next: that
  compare in NEON (exact), then the plan's 2a. The crash dump of `buffers=3` (psp2core-1794508861)
  copied to dumps/vita, not read (scratch abandoned).
- **fz_raw's compare in NEON** (run24's lead): fz_equal and same_nocol compare 64 bytes a loop
  (XOR/OR of 16-byte lanes) instead of newlib's memcmp (two calls a vertex in same_nocol). Exact:
  595 264 cases against the memcmp logic, 0 differ (every byte flipped, sizes 0-4 160); Linux
  fast arcade, SALU, champ10_1 traces and shots identical to lt_* (traces/fq_*), gate 1, the
  same 83 « [freeze] found changed / vertices changed » lines as lt_champ10_1. Console: to bench.
- **Plan 2a, frozen meshes kept converted** (d3d.c draw_run, freeze.c fz_conv_*): a frozen draw
  whose copy is unchanged (fz_mode 2), not lit on the CPU, is drawn from its vertices converted
  once (and uv_inside's verdict), dropped when its copy is replaced or recoloured, at a stage
  load, within twice `freeze_kb`. Linux fast: arcade, SALU, champ10_1 identical to lt_* (traces
  and shots), champ10_1 with the render thread = ht_'s trace, lt_'s shots (traces/cv_*, cvt_),
  gate 1; champ10_1 1 048 576+ draws from kept conversions, 340 KB kept. Console: to bench.
- **run25** (the owner's bench of 9f09793): traces equal to run24; core 1's fz 5.80 → 3.69 ms in
  the busiest windows (busy 20.49 → 17.85), total 14.41 → 14.29 ms, over 16.67 ms 16.9 → 15.5 %.
- **Plan 3, GPU-lit draws held** (batch.c `lit_hold`, 1 by default; their hal_light copied into
  held_light, their 48-byte vertices kept in held_v; never merged) and the point lights' uniform
  arrays sent only when changed (gfx_gl.c, as set_u). `lit_flush` removed (`lit_hold=0` draws them
  at once, as before). Linux fast: traces identical to lt_* (arcade, SALU, champ10_1, and with the
  render thread), gate 1; shots: 9 of 16 differ by 1-63 pixels of 307 200, RMSE ≤ 0.0012 (opaque
  draws of equal depth reordered, as the sort; traces/lh_*, lht_champ10_1). Console: to bench.
- **The slow race frames read** (owner; study/vita-optimisation.md « The slow race frames, both
  cores »): core 0's drawing pass +6.95 ms in slow frames (272 draws against 123), of which src/dx6's
  d3d_draw +2.2 (fz_decide 2.28 ms a slow frame), the rest the game's flat per-object code; core 1
  fz 3.69, draw 5.48. Next, ranked: fz_decide by draw place (core 0), fz's compare on core 2, plan
  2b, d3d_draw's smaller laps. build/vita_pkg/sr2_hot.vpk (hot probe + bench of
  1b7806c's code, not on the card: it was not mounted) for a function-level run later.
- **run26** (the owner's bench of 1b7806c, plans 2a and 3): traces equal; core 1 xform 2.21 →
  1.56 but draw 4.06 → 5.07 (2a's kept vertices copied into held_v instead of converted: the same
  data moved), busy 12.01 → 12.37; no net gain. The bench's d_*/fz_* laps are mostly the clock's
  own cost (study/vita-optimisation.md « run26 »): fz_decide's real cost is a few tenths of a ms.
  %zu (not in the Vita's newlib printf) replaced in three log lines.
- **Plan 3's holding of lit draws removed** (owner, after run26: no gain, a few pixels moved):
  GPU-lit draws drawn at once again (`lit_hold` gone); the point lights' uniform arrays still sent
  only on change (exact). Plan 2a kept: it is plan 2b's base (the converted vertices to upload).
  Linux fast: arcade, SALU, champ10_1 traces and shots identical to lt_* again (traces/r3_*), gate 1.
- **gl_method_at lighter** (perf of champ10_1, 2026-11-12: 1.6 % of the game thread's instructions,
  most of it dev_fa80's lanes written one by one into a struct then read back whole): dev_fa80's
  four lanes in locals, the same float operations in the same order, written once. Linux fast:
  arcade, SALU, champ10_1 identical to lt_* (traces/fa_*), gate 1. The check build: with MGInput's.
- **MGInput 0x100078b0 `input_action_read` as Game HLE** (47 of 80; owner: « les touches »; perf:
  1.91 % of the game thread): an action's state from the device's bindings. Check: arcade 513 694,
  SALU 124 026, champ10_1 700 694 calls, 0 differ (traces/mic_*; the other modules' differences as
  in cdc_*); fast traces and shots identical to lt_*, gate 1 (traces/mif_*). Not done:
  0x10007106 (a loop of device method calls: little to gain) and 0x100056c0 (sr2-patcher's XInput
  hook, get-EIP code). Console gain: to bench.
- **MGInput 0x100056c0, sr2-patcher's XInput query, as Game HLE** (48 of 80; owner: the patch's
  heavy code): answers a pressed pad button or a stick value below 10 000 from the pad's cached
  state, declines (before writing) every case the patch hands to the game's own query. Check with
  `SR2_XINPUT_FUZZ=1` (src/dx6/xinput.c: pad 0 random at each call, a test only): 1 283 300 calls,
  ~90 000 answered, 0 differ; without a pad arcade, SALU, champ10_1 0 differ (traces/xz_arcade,
  xc_*); fast traces identical to lt_*, gate 1. 0x10007106 left lifted (its cost is its calls).
- **Plan 2b, frozen meshes in GPU buffers** (gfx_gl.c `hal_gfx_draw_static`, option `static_vbo`,
  1): a frozen mesh's kept conversion (plan 2a) and its indices uploaded once a version into GPU
  buffers; its draws held and sorted as before, never merged, drawn from the buffers (no copy by
  us or vitaGL). Replaced buffers deleted after the next flush (deleting at once flushed the run
  and moved 430 pixels of arcade's s11000); a lit draw that is not sortable flushes the run as
  before (a slip that moved the same pixels). Linux fast: arcade, SALU, champ10_1 traces and shots
  identical to lt_*, champ10_1 with the render thread as ht_, gate 1 (traces/sv1_arcade, sv0_
  (static_vbo=0), sw_*, swt_). Console: to bench (core 1's `draw`).
- **vec3_at** (the sprite and grid passes' vector helper, perf 1.4 %): the three lanes computed in
  locals, the xmm registers written once; exact (same traces and shots).
- **Measurement** (owner: core 0's time judged better): the clock's own cost measured at start and
  taken off each lap (work.h, prof.c; logged « a clock read costs N ns »); and the game thread's
  phase (`PHASE`, a store) sampled ~4 000 times a second from core 2 into bench.csv's new
  `ph_*` columns (game, d3d_draw's seven steps, harness, waiting): where core 0's time goes, frame by
  frame, with no clock on it. Diagnostics/bench builds only; not run yet (the next console bench).
- Both dumps show the VitaGrafix and FuckPSSE plugins loaded into the game (the owner's
  console): to keep in mind for any odd behaviour on the console.

## 2026-11-13 afternoon: the frame gate in C, the smooth catch-up

- **Why `catchup=1` gave 30 fps** (owner): the game's gate 0x4287f0, once a frame is late and a
  catch-up step has run, waits for the end of the *next* 1/60 s: a 17 ms frame is shown 33 ms.
  docs/game/hle/exe/gate.md.
- **The gate in C** (owner: rewritten first, then improved, own build flag on by default):
  src/hle/exe/gate.c, `SR2_GATE` (`GATE=1` in both Makefiles, every build; rules.md « Frame gate
  in C »; not one of the 80). The game's pacing exact: exact build traces and shots identical to
  rg_* on probe, menus, arcade, replay_salu, champ10_1 (traces/gx_*), gate 1; fast build traces
  identical to lt_* (traces/gf_*), gate 1. Lockstep always keeps the game's pacing.
- **The smooth pacing**, `catchup=2`, the default where the gate is in C (Linux and the Vita):
  ends on the 60 Hz line, lateness under a step carried and repaid, a catch-up step only for a
  whole step lost. Linux with a slower machine simulated (`SR2_PACE_SIM`, study scenario
  arcade_pace.txt): +21 to +26 % frames drawn for the same steps (study/vita-optimisation.md
  « Core 0 and the catch-up steps »). 🔶 on the console until played.
- **Core 0 now** (run41 crossed with the step tags): drawing ~6 ms, one step ~3.4 ms (what each
  catch-up step costs), flat under it (the terrain, HLE, 0.22 ms; then ~40 functions of 15-85 µs).
  No single step routine is worth a slot for the catch-up; the gate was the cause.
- **Fast shot baselines**: gf_arcade, gf_replay_salu, gf_champ10_1 replace lt_*'s shots (87e1840's
  GL_CLAMP_TO_EDGE, RMSE 0.0004-0.003 at textured edges); lt_*'s traces still hold.

## 2026-11-13 evening: the RNG users as Game HLE (owner)

- The generator's users (study/log/2026-11-13.md): all under the step; heaviest 0x453d20, then
  0x424e90, 0x404120, 0x4247a0. **Game HLE 64 of 80**: exe 0x424e90 `particles_update` and
  0x453d20 (falling particles, docs/game/hle/exe/weather.md), both checked 0 differ, fast traces
  and shots identical to gf_*, gate 1; PC perf ~2x and ~4x less. Console gain: tens of µs a step.
- `SR2_HLE_SKIP=<va>` measures one routine on and off in one build. The check build's hang at a
  race's load (0x47b8b0 run twice) fixed: trace-only (question #31).
- `catchup` default: 2 in the release, 0 in the diagnostics, bench and hot-probe apps (owner).
- The console's screen reports 59.9401 Hz; the owner takes it as 60 Hz (no clock scaling).
- Packages of 98619ff (normal, not enhanced; on the card root since 2026-11-13 evening, sr2.vpk and sr2_diag.vpk): release
  build/vita_fast_release/sr2.vpk 57c8f0c5… (catchup=2 by default), diagnostics bench
  build/vita_fast_diag_bench/sr2.vpk d80af545… (catchup=0). platform/vita/docs/pipeline.html
  brought up to date (it described 2026-11-04: scratch, 17 HLE routines, no vsync), with core 0's
  time per function and the lifted / native split (run41).

## 2026-11-13 night: readable kernels, run48

- **Readable layer**: kernels for 0x424e90 (`src/game/particles.c`, `random.c`) and 0x453d20's two
  loops (`src/game/weather.c`); `strip_node` completed in analysis/exe/structs.toml (velocity —
  was `f_20` —, life, size, shrink, fall; size 0x54), `drift_particle`, `falling_particle` new.
  Check 0 differ (arcade 13 812, SALU 10 776, champ10_1 21 238 calls each), fast traces and shots
  = gf_*, gate 1. A first try differed in xmm1 only (the lane after the move, not after the shake).
  Not kernel-able as they stand: the heavy routines that are mostly calls to lifted code
  (0x479040, 0x452570, mesh_draw, 0x10005170 whose content is d3d_draw): a kernel calls no lifted code.
- **run48** (sr2_diag 98619ff, champ10_1): traces equal to run39; total 12.54 → 12.45 ms, step
  3.92 → 3.87, over 16.67 ms 6.9 → 6.7 % (study/vita-optimisation.md « run48 »).

## 2026-11-13 night: the heavy courses and the light change (owner's lead)

Detail: study/heavy-stages.md. champ10_1's races in run48 (ms a frame): the jungle (race 1) 13.70
in its village, the town (race 4) 14.18 with a step +1 ms all along, snow and tunnel ~10, the
podium 17.36 (70 % of its frames over 16.67 ms).
- **The light change is a timed fade** ✅: exe 0x4810b0 blends each mesh's two colour sets by the
  course object's t; in the jungle t goes 0 → 1 linearly over ~1 750 frames (gdb, exact build,
  traces/fg_champ10_1). During it every faded mesh is recoloured every frame; outside it none.
  0x480460 / 0x480c60 (lifted) do the same blend for another class, without the « t moved » test.
- **The freeze holds on these courses** ✅ (32 « found changed » over run48): a light change costs
  nothing in our pipeline (frozen copies keyed on vertex bytes, the light a snapshot per draw).
  The heavy parts are heavy for their draws, their fades and (town) the crowd's objects per step.
- **near_models_draw (0x45d4a0)**: its x/z distance test in native double, the x87 window written
  as the sequence leaves it; exact by construction. Check 0 differ (arcade 69 783, SALU 10 775,
  champ10_1 95 502 calls, traces/nmc_*); fast traces and shots = kg_*, gate 1 (traces/nmf_*). The
  proof builds held the other session's uncommitted d3d.c / freeze.c / work.h changes. Gain small:
  the routine is ~65 µs a town frame on the PC (perf); ~0.1-0.15 ms on the console 🔶, to bench.
- TODO.md « The PS Vita's speed » 9: the fade by steps (fast-inaccuracy), an idea to evaluate.

## 2026-11-13 night: core 1 when models appear or change (owner)

Detail: study/vita-optimisation.md « Core 1 when 3D models appear or change ».
- run48 read ✅: core 1's big waits are the courses' loads (textures and their mipmaps, 120-145
  ms); the start's animation is the lit meshes' 30-draw probation (frames 1432-1459: 44-77 lit
  draws not frozen, then 11); a newly frozen mesh was converted twice and allocated twice; a
  fade freed the conversion and its GPU copy.
- Done, same picture by construction, core 1 only: a newly frozen draw keeps its conversion
  (one conversion, not two); a fade makes the conversion stale and its allocation is reused.
  Linux fast: arcade, SALU, champ10_1 = gf_* (traces/c1_*), gate 1; with the render thread
  = HEAD's (c0t_*, c1t_*).
- bench.csv's new `r_*` columns: core 1's work per frame (busy, fz, copies, conversions,
  uploads). Linux's Makefile now builds platform/gl with WORK's define. Gains: to measure on
  the console (the next diagnostics bench), with the fz proposals listed in the same section.
- On the card: sr2_diag.vpk c8ece9e5… (bench, 988d144: these changes and 064a9d7's
  near_models_draw): run49 read (traces equal to run48, total −1.5 %). **Core 1: fz is 20 % of
  its busy time** (2 ms a frame, p99 7 ms, ~100 MB/s); a new mesh's copy, conversion and GPU
  upload together 0.1 % (upload 130 µs each, ≤ 1.3 ms a frame), study/vita-optimisation.md
  « run49 ».
- fz's NEON loop: 256 bytes a test, one lane move, both streams prefetched (`fz_pf`, 256). Same
  answers (400 000 random cases against memcmp), Linux fast traces and shots = gf_* / c1t_*
  (traces/fz_*, fzt_*), gate 1. **Not built for the console yet** (owner: the other session is
  changing core 0); then a diagnostics bench of champ10_1 against run49's r_fz_ns.
- The console's checks of 988d144 and c94ebde, step by step: TODO.md « NEXT — on the console » 6
  (another session takes them over).

## 2026-11-14: the crowd, the town's objects as Game HLE (owner)

Detail: study/crowd.md. The owner asked for the crowd's code (display, cores 0 and 1) and ways
to speed it up, then for levers 1-3 without the native crowd draw on core 1 (« retire la piste
4 »), plus the street lamps' and billboards' draws as Game HLE.
- **What the crowd is** ✅: course objects of the kind table 0x4ca698 (pools 0x4caba0, factory
  0x45c5f0): standing crowd `hito.mot`, moving crowd `hito00-06`, people jumping aside
  `esc_L/R0-7`, flashes `frash`. A person is a rigid node hierarchy: one mesh_draw per body part
  (push, translate, turns, draw, pop). All on core 0; core 1 draws a part per GL draw. Its cost
  (run41): up to 0.84 ms a frame in the jungle's village, ~0.4 ms in town. The town's heavy
  objects are the street lamps (0x459ff0) and the billboards (`plTex`, 0x45a4e0), not the crowd
  (heavy-stages.md's lead corrected).
- **Game HLE 72 of 80** (src/hle/exe/objloop.c, docs/game/hle/exe/objects.md): 0x47af90, 0x47b530
  (the step's object loops, trace-only in the check build), 0x47b030 (the draw loop), 0x459ff0,
  0x45a4e0 (0x45a580 inline), 0x458780, 0x457200, 0x458db0 (the walks). Check 0 differ but one
  dead stack word for 0x459ff0 and 0x458db0 (below the return; registers and memory equal; read
  as the check's double run of nested calls ❓). Fast: probe, menus, arcade, SALU, champ10_1
  traces = gf_*, shots = gf_* but probe f2100 (already different without these routines:
  ocs_probe), gate 1 (traces/occ_*, ocf_*).
- **Measured on the PC** (perf_ins, -O2, champ10_1): first version +1.23 % instructions (calls
  through icall_fn4 and gl_method_at; native matrix methods dearer than their lifted SSE code:
  dropped); final version: its own rows ≈ −55 M of 45 033 M, within the noise. **Neutral on the
  PC**: these routines are mostly calls, the lifted code already makes them cheaply. Console: to
  bench (kept unless slower, rules.md « Game HLE »).
- d3d_draw's state-cache lever not redone (run43, « What not to re-propose »).
- The other session's core 1 work (988d144, c94ebde) taken over (owner); its console checks:
  TODO.md « NEXT — on the console » 6, with the packages below.

## 2026-11-14: run50 read

champ_run50 (sr2_diag 168748b9, 1a96a56) against run49: traces equal over every step; total
12.47 → 12.37 ms; core 1's fz 1.96 → 1.28 ms a frame (c94ebde's NEON loop), its busy time
9.80 → 9.17 ms; core 0: the town's step 6.18 → 5.63 ms (the step's object loops, Game HLE of
2026-11-14), the draw side within the spread. Next on the console: the same bench with
`fz_pf=0` (TODO.md « NEXT — on the console » 6c), then a race of the release (6d).

## On the card

2026-11-15 (the latest): sr2.vpk b1e4ec95 (release, fast, cf11ffc: RunFast, the native crowd,
the guards); sr2_bench_champ.vpk ae2615d0 (diagnostics bench, e131d0b; port/bench set to champ10_1;
runs run59 IEEE and run60 RunFast read, copies in traces/vita_card_2026-11-15b). Older packages
there (sr2_v2, sr2_crowd, sr2_bench_crowd, sr2_bench_year4, sr2_audit…) are superseded.
options.txt: no ieee_fp line (RunFast is the fast default).

Earlier, 2026-11-14: sr2.vpk b1c398e2… (release, fast) and sr2_diag.vpk 168748b9… (diagnostics
bench, fast): both with 988d144, c94ebde (fz NEON) and the eight routines of 2026-11-14.

sr2.vpk 8411d6d2… (release, 7d244f4) and sr2_diag.vpk 13b02b00… (bench, 03837fc) installed.
run27 (champ10_1) read (study/vita-optimisation.md « run27 »): traces equal to run26, total
14.44 → 14.17 ms. Plan 2b cut core 1's draw by 1.6 ms; its swap grew 3.2 ms, first read as a
slower GPU, withdrawn: under vsync the swap waits for the display (run26's light windows spend
9 ms there), so core 1's slack shows there. To know the GPU's share: `vsync=0` with
static_vbo=1 then 0 (the owner sets options.txt). Each core's split and the candidates: study/vita-optimisation.md « run27: where each core's time goes ». The bench's probes cost ~8 µs a draw on core 0 (~3.5 ms of a slow frame): laps now off unless work_laps=1, sr2_diag.vpk f4a36b00… (not on the card yet). run28/run29 (vsync=0, static_vbo 1/0): 2b adds ~3.6 ms of swap wait on core 1 for 1.1 ms of draw saved, frame time unchanged: static_vbo now off by default (the « slower GPU » withdrawal was itself wrong). run30 (2137c06c, static_mem=1): RAM buffers keep the swap wait (not the memory); and without the per-draw laps the bench reads 12.35 ms a frame (run29 14.06), over 20 ms 1.0 % (4.7): the probes made the slow frames. static_min: run31 (128) and run32 (256) read; default now static_vbo=1 static_min=256 (core 1 −0.23 to −0.26 ms a frame, no swap wait). vitaGL pin bumped dca4b9d → e1473ff: run33 vs run32 core 1 −0.10 to −0.19 ms, over 16.67 ms 6.6 → 6.1 % (its first start rebuilds the shader cache: 42 programs at ~0.7 s). Game HLE 53 of 80: exe 0x47b610 (checked: flags/edx/dead stack only, traces and shots equal), and for reading the race frame's relays 0x418b00, 0x41b290, 0x45f1a0, 0x47c280 (exe/raceframe.c, docs/game/hle/exe/raceframe.md; trace only in the check build; traces and shots equal). Draw attribution (hotprobe draw note): the scene pass 0x47bed0 emits 49 % of champ10_1's draws (79 % frozen). On the card: sr2_diag.vpk ceb85399… (vitaGL with HAVE_CUSTOM_HEAP; option vscratch, off by default): bench champ10_1 with the run32 options (custom heap against run33), then the same with vscratch=1. run35 (vscratch=1): no crash, trace equal, but core 1 draw +2 to +2.7 ms (vitaGL's pool is uncached memory); vscratch stays off. run36 (custom heap alone): core 1 −0.3 to −0.6 ms (swap 0.6 → 0.14), kept. vscratch removed, replaced by option ring (TODO.md vitaGL item 5): sr2_diag.vpk 445b7cfe… on the card, to bench with run36's options plus ring=1 (then ring=2 if the picture breaks). run37 (ring=1): core 1 draw −0.01 to −0.14 ms only, core 0 ~4 % slower (shared L2 polluted by the ring's cached writes): the ring removed (owner). The course is already at its highest detail ([[0x50afdc]+0x4c] = 2 keeps every node level 0-2). The course as Game HLE (exe/course.c, docs/game/hle/exe/course.md; 59 of 80): 0x47b170, 0x46d050, 0x46cec0, 0x46cdd0, 0x46cef0 checked, 0x47b470 and 0x47bdb0 trace only (traces equal), 0x46d8f0 never reached; 0x47b8b0 written (the course's level of detail; option course_lod, percent of the game's switch distance, 200 in the enhanced build; never dispatched in the check build: question #31); vsync off by default in the diagnostics apps; a third app, diagnostics enhanced (SRCH90003), packages of 9288ed6: sr2_diag.vpk 578ee478… and sr2_diag_enh.vpk c6bc228d… on the card (bench champ10_1 in both, options.txt without vsync, ring or enhancement lines); sr2.vpk (release, normal) a0c12be9… and sr2_hot.vpk (hot probe, the diagnostics app: install after both benches) 7b49697f… on the card too; run39 (diag normal) read: +0.1 ms on core 0 with the course in HLE, kept; run41 (hot probe): d3d_draw is 26 % of the race frame, the course's own logic ~12 %: the state cache in d3d_draw tried and removed (run43: no gain, what it skipped cost 0.5 ms a frame); the gpu-profile diagnostics sr2_diag.vpk fbe3f6e6… on the card (vitaGL's time per draw on core 1); run42 (diag enhanced): the GPU keeps up, core 0 +0.6 ms; the lines on the 2D in enhanced were the anisotropy (kept on a texture once set, and on the native .bg picture): now per texture, only on mipmapped 3D draws (Linux boot shots equal to normal); run44 (vitaGL profile): its draw processing 1.75 ms a frame, GPU wait 0, vertex layout cache 73 % misses (lead); GL_CLAMP_TO_EDGE never applied (int16 cache) fixed: **Linux shot baselines (sv0_*, lt_*) to retake**, traces unchanged; then the optimisation (short-circuit a frozen item's whole chain when nothing changed). Owner's order: optimise first, no move to another core yet, no CIRCULAR_POOL_SPEEDHACK, no low-precision shaders before the GPU's load is measured (TODO.md). sr2.vpk (enhanced, 49ffb6e3…) on the card. The enhanced build's mip_bias default -1.0 → -1.5 (owner: the far road blurred); vitaGL takes GL_TEXTURE_MAX_ANISOTROPY_EXT without effect, our sceGxm filter value stays the only anisotropy. HAVE_ACCURATE_MSAA not taken (the race is drawn on the display; owner). sr2.vpk (release --enhanced, 7580b1a, 8c55ec2c…) on the card. The 39 s first start of run33 was the shader warm-up rebuilding vitaGL's cache once; the race's 1.7 s frames are course loads, in run32 too. vitaGL leads (other vitaGL ports read for ideas only, never named nor copied, owner): TODO.md « vitaGL: how we use it » — a mapped vertex ring with legacy draws, make flags (not SINGLE_THREADED_GC: core 2 is idle), low-precision shaders for the enhanced build, the scratch path retried with vertices only and glDrawArrays. Core 0's slowest frames (> 20 ms): d3d_draw 4.9 ms (fz_decide 1.3, copy 1.2),
the game's code 16.4. The first diagnostics package of 7d244f4 (36159375…) froze at start: a
`__thread` in prof.c (emulated TLS takes a mutex that prof_wrap.c wraps), fixed in 03837fc.

**Next:** TODO.md, in order.

## What not to re-propose

- Frozen meshes in GPU buffers of their own (plan 2b, `static_vbo`): one-frame nonsense polygons on
  the console (a buffer replaced while the GPU still drew from it; gone with static_vbo=0, owner
  2026-11-15), for −0.25 ms of core 1 (run32) now that core 1 has 1-2 ms more room: removed.
- Keying the frozen lit sources by address and size (the « two sizes » ban relaxed): the sources
  are buffers the game refills, they change in probation; +2 frozen draws a frame, removed
  (2026-11-15, performance-facts.md §4f).
- A slow round-robin re-check of the frozen copies once the per-frame check is gone: the owner
  wants none (2026-11-15); a missed writer is looked into with fz_check=1 or the audit build.
- The freeze lookup by the draw's place (the entry found at the same place a frame before tried
  first): 70-82 % of lookups on the PC, no gain on the console (run57); withdrawn by the owner
  (2026-11-14) for the course's scenery frozen as a whole (performance-facts.md §4c).
- PCR-43, host calls resolved first (the lifted indirect calls' shim range sent to the import lookup):
  PC −1.6 % instructions, no gain on the console (run57 +1.0 % against run53, noise 0.5 %); withdrawn
  by the owner (2026-11-14) as complex for a small gain (performance-facts.md §4d).
- Skipping 0x47bed0's material sort (« the depth buffer orders the picture »): the trackside banners are
  layers in one plane (background, then text), the material order draws them right; unsorted, arcade's
  s11000 differs in 16 633 pixels (the banners, a magenta patch), for ~0.17 ms (2026-11-13, traces/nos_*).
- vitaGL's per-draw copy as the target: removing it (vscratch: vertices unfolded into its uncached
  data pool, slower; ring: our own cached ring, no core-1 gain and core 0 4 % slower through the
  shared L2) bought nothing (2026-11-13, runs 35, 37). Large cached writes on core 1 cost core 0.
- static_mem (the frozen meshes' buffers in RAM): the swap wait stayed (run30); the cause was the
  unmerged draws (static_min).
- Reading `[prof] cpu waits on the gpu` / « GPU-bound likely » as the GPU's time under vsync: the
  swap holds the display's wait too (2026-11-13, run27).
- A `__thread` read or written from a profiler path (prof.c, prof_wrap.c) on the PS Vita: emulated
  TLS takes a mutex the probe itself wraps; deadlock at start (2026-11-13).
- **0x46d240's depth tests on the render thread too** (`quads_depth`, 2026-11-11, removed
  2026-11-12): exact, but core 0 slower (every entry's vertices copied for the render thread,
  the refused ones too: a copy costs more than the test). docs/game/hle/exe/visibility.md.

- **The draws' preparation on core 2 with the render thread issuing them** (c94c211, reverted
  2026-11-11): on the console core 1 waited 10-11 ms a frame for core 2 (run21) and the owner saw
  big synchronisation problems in play. Before another split of the render's work across cores,
  a design that keeps each thread's state its own and a plan to test it in play, not only in the
  bench.

- **Removing the game's draw sorts in fast builds** (2026-11-10): there are two, exe 0x418b00
  (the ≤ 8 cars back to front: blended parts need it, the depth buffer does not replace it) and
  0x47b610/0x47b810 (a pass's groups by state key: fewer state changes); together < 0.02 ms a frame
  on the console. Nothing sorts meshes by depth (study/graphics-vs-logic.md, last section).

- **The patcher's return addresses from the patched bytes alone** (2026-11-02):
  its code also returns by `lea r, [ebx + rva]; jmp r` from code reached through
  pointers, with no patched byte near the target (Options → Device Settings crashed).
  patch_sites.py's base_relative() sweeps for those; a screen no scenario visits can
  still hide one of another form: read the fallback-miss lines of a log first.
- **One scenario per ADV demo for gate 3** (2026-11-02): `attract` covers all 12 files,
  in the order the game plays them, against one baseline (docs/game/replays.md).

- **vitaGL's `INDICES_DRAW_SPEEDHACK`, `DRAW_SPEEDHACK`, `READBACKS_SPEEDHACK`** (2026-11-03):
  the first two hand the GPU our command list's malloc'd vertices and indices, reused
  next frame; the third reads a Lock before the scene is drawn.
- **`pthread_cond` between the game and the render thread on the Vita** (2026-11-02):
  wake-ups get lost (VitaSDK's pthread-embedded, cause unknown).
- **Gate 1 as the proof of a drop test** (2026-11-02). It stays met when the
  particle update is dropped and the RNG diverges at step 2053: compare the trace.
- **Guest memory addressed directly on the Vita** (owner's question, 2026-11-02): the
  kernel places an app's memory, so the guest cannot have its own addresses; and the
  ARM code reads `g_mem_base` once per function and folds it into `[base, index]`
  addressing (`arm_static.py`, `0x478390`): at most a register to win.
- **Comparing Vita builds by frame rate in a hand-played race** (2026-11-02): other
  steps every time, and the catch-up bends the figure; the bench (`--bench`) instead.
- **Ranking the Vita's work from the PC's profile** (2026-11-02): `0x478390` is 0.3 %
  on the PC, 28.75 % on the console. Under llvmpipe the present is 64 % of the samples.
- **A drop test on SALU alone** (2026-11-02): one car. `0x47bed0` passes there and
  diverges on `arcade` at step 1483.
- **Moving `0x478390` to another core**: every caller reads its answer. Rewrite it.

- **Running the oracle with the host's pads visible** (2026-11-01). Wine's winebus
  reads hidraw/evdev/SDL pads on any display; the target's xinput patch then sees
  the owner's pad and a press pauses every running scenario. setup.py keeps them
  off in the prefix.
- **Seeding the patcher's `call $+5` targets, or the address after a
  `jmp` in .sr2** (2026-11-01). The first breaks get-EIP (the lift knows
  the idiom only while the target is no function); the second splits a
  function at its own next block (the exe crashed). study/tools/patch_sites.py
  seeds after `ret` only.

- **Reading made_with.hook_md5 as a behaviour change.** The hook DLL is
  not byte-reproducible (the same source gave c975… then c48d…, 2026-10-31);
  qualify.py is the test (passed then with the current hook).

- **Copying wined3d's draw set-up to close question #21** (2026-10-31).
  Both its paths were reproduced to the expression (matrices, shader,
  ddraw's clip-space fold of Viewport2's clip volume, viewport): with clip
  control 6/27 shots within tolerance (against 13 now), RECORDS and the
  gallery no longer exact, races doubled; without it the races at 37 193
  px. The oracle fits 63/128 px in 2D and 1/2 in 3D, which d3d_math.h
  already does. Numbers: study/questions.md #21.

- **Vita: blaming thread stack sizes for MGAudio's corruption.** It was
  the shared emulated TLS (`pthread_cancel` not linked); check `nm` for
  `w pthread_cancel` first when threads misbehave on the Vita.

- **Colour key: discarding every texel with alpha < 0.5** (the owner's
  "black edges" lead, 2026-10-31). Measured worse: probe f2100 514 →
  1 523 px, SALU end 1 691 → 3 656, attract snwss3 4 650 → 10 486, nothing
  better. The oracle draws the dim, half-transparent edge texels too
  (the key is tested on the filtered colour); the shader keeps
  `a < 0.5 && rgb ≈ 0`. The gaps left are one-pixel shifts (darker and
  brighter pixels in equal numbers on every shot): question #21.

- Recompiling the unpatched `.bak` originals (D1).
- Reimplementing the Musashi COM servers natively (D2).
- A readable decompilation **of the whole game, or replacing the lifted code**
  (not the goal). Reversed in part on 2026-11-07 (owner): a readable layer of
  kernels beside the lifted code, for the hot and the multi-core routines
  (D15, docs/readable-layer.md). What stays out: readable code for cold code,
  and any kernel not checked against its lifted function.
- A second patched copy of the game (rule 31); a run slot links to the
  files, it copies none but the mutable ones.
- One run at a time: slots exist (run.py --slots).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
- Diagnostic patches in the target (rules.md #18).
- The HUD lap timer `0x5b227c` as a lap time.
- 24-bit (`float`-only) arithmetic in the recompiled game (D10).
- Holding the portable mode to bit-exactness, or a tolerance in the
  parity mode (D10, 2026-10-26: parity bit-exact on the reference
  machine, portable "close", measured).
- Writing our own lifter (D9: pcrecomp kept, owner 2026-10-25).
- Setting XMM registers from the hook's exception handler under Wine.
- Exact `1/x`, `1/sqrtf` for the SSE estimates in a parity build (D10).
- Comparing x87 registers below the live stack (an fp probe's `st1` on a
  depth-0 stack is garbage).
- Inheriting the shell's environment in an oracle run.
- Execution (`ran`) as proof that an address is a function entry: a jump
  target inside a function runs too.
- Substituting the hook's own instruments (int3 sites, the frame gate).
- Exact SSE estimates in a parity run (`subst.py --estimate exact`): the
  probe diverges at step 1854; parity is `host` (the default).
- One set of TLS slots per substitution DLL (25 DLLs × 3 > the TEB's 64),
  or an allocation by the bridge once the game runs.
- Running an indirect jump to real code as a call (the bridge's return
  address lands one slot below the real return slot): PCR-14.
- Checking pcrecomp patches one by one in reverse (a later patch on the
  same lines makes it fail): setup.py compares the whole series.
- Trusting an old lift after a lifter patch: relift every module
  (`tools/lifter/lift.py`, `--module`) when patches/pcrecomp changes.
- Testing an instruction form through its first instance only: the first
  `add r32, i32` of the exe is `add esp, 4`, so the whole form was skipped
  as an esp writer and never tested (fixed 2026-10-25: a non-esp instance
  is chosen).
- Hand-written lists of pointer fields to leave out of traces: the noise
  map finds them (`tests/oracle/noise.py`); rerun it for a new region.
- `wineserver -k` (or any Wine command) in a slot's prefix by hand: a
  run may hold that slot and its game dies (2026-10-26).
- Capturing in level 2 without a lock (concurrent captures from other
  threads mix their maps), or arming a DLL site twice for one load.
- Finding SSE estimate sites from the catalog (3 of MGameGL's 14): the
  lift names every one; or temporary files shared between level-2 checks.
- Calling anything that takes the loader lock inside a capture
  (CreateToolhelp32Snapshot): a capture on another thread waited for it
  while the loader's thread waited for the capture lock (champ10_1 hung
  at step 1615); the module list comes from the load notifications.
- A "known" category broader than the documented difference: the
  deliberate fault must fail every pure function.
- A map larger than `SR2T_MAX_MASKS`: the hook keeps the game running
  without a trace (only `out/hook_error.txt` says so); noise.py checks.
- Long oracle runs with the laptop free to sleep: a suspend kills every
  running game as stalled; inhibit idle sleep and keep the lid open.

- **Vita speed, measured and dropped** (study/vita-optimisation.md « Where it stands »):
  an exact vertex cache for the draw's copy (no exact cache saves core 0 that copy; the
  inexact one too risky, owner); `buffers` 2 (nothing in lockstep); the link order of the
  hot functions and not drawing objects wholly in the fog (taken out, owner, 2026-11-05);
  vitaGL's core-1-only flags while the render wait is near 0; a folder thread or a
  made-ahead list for vitaGL's shader cache (slowed the start; vitaGL is not patched,
  owner).
- **`freeze_lit` without the ban of refilled sources** (2026-11-05): models and the
  crowd flickered on the console.
- **« The sampler charges the last lifted function entered »** (written 2026-11-07,
  wrong): calls put g_cur_func back at return (pcrecomp's RECOMP_CALL and RECOMP_ICALL,
  and every HLE routine's call). Why MGameD3D 0x10005dd0 shows 1.64 ms a frame in run6's
  sampler and 0.20 ms own in run3's hot probe is open ❓ (TODO.md « NEXT SESSION » 2).
- **bench.csv's `mesh_lit` before 2c365ce**: each lit mesh counted twice.
- **A routine removed for lack of a measured gain** (owner, 2026-11-06): only when it
  makes the game slower (rules.md « Game HLE »).
- **The render thread or TerminateThread as the release's crash cause** (2026-11-04):
  it was the guest window running out (thread stacks, a whole music track in one buffer).
