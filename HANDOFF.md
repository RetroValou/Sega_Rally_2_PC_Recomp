# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md` (the narrative of
2026-11-01 to 11-07 there too); session detail: `study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml` since 2026-11-01, no diagnostic) for **the same behaviour**
as that game under Wine; portable output (the lifted C is not readable;
the readable layer, D15, is hand-written beside it); Linux first. design D1, D7, D8. Decisions: D1, D8, D9 (pcrecomp, with our
patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` + libm),
D12 (relocated addresses as `BASE_<module> + offset`), D13 (Game HLE),
D14 (graphics that give up authenticity). The network waits for M7
(owner, 2026-10-25; rules.md #14).

## State (2026-11-07)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's; question #21's small picture differences left for the final polish |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

**The oracle**: requalified 2026-11-01 on the current target and 2026-11-02
with the fixed lockstep clock; every baseline rewritten then.

**Natively on Linux**: the exact build equals every baseline (25 scenarios,
2026-11-01/02). Every change since is checked on probe, menus, arcade and SALU
(traces, shots, gate 1), and champ10_1 for the championship's routines; the
fast build (`FAST=1 GAMEHLE=1`) against its own fast baselines (`traces/pf_*`,
`fd_*`, the newest `lf_*`, `lw_champ10_1`).

**pcrecomp**: 40 local patches (patches/modification_pc_recomp.md).

**The PS Vita** (study/vita-optimisation.md « Where it stands »): two apps
(`build_vita.py`: release SRCH00002, diagnostics SRCH90002). Race on the console:
arcade 14.3 ms a frame, 5 % of frames over 16.67 ms; champ10_1 18.35 ms, 43 % (two
dense courses at 20-23.6 ms). Core 0 binds; core 1 has 12-18 ms free. 33 of 80 Game
HLE routines (fast builds; src/hle/README.md, their proofs and cores).
How the game runs there: platform/vita/docs/pipeline.html (French).

## Where the last session ended (2026-11-09): the readable layer started

Owner's decisions: Game HLE cap **80**, sr2-patcher's code counted (`patcher_*` names);
one translation unit per module; names in full words. Detail: study/log/2026-11-09.md.

Done, each proved without a behaviour change (HLE objects identical function by
function over 9 Linux/Vita configurations, or a check run):
- `src/hle/` split by module and subsystem (README « Files »); `hle_common.h` into
  `hle_helpers.h` + `hle_dispatch.h`; the check's counters sized to 80.
- `analysis/hle/registry.toml`: the 33 routines (30 game, 3 patcher), named in
  `analysis/<module>/symbols.toml`. `tools/hle/gen_registry.py` generates game_hle.h's
  lists and the README's tables (`--check` in CI). Specs: `docs/game/hle/`.
- First structs (`analysis/exe/structs.toml`) and `src/game/types.h`
  (`tools/structs/gen_types.py`, unit test `types`); naming data from proof:
  docs/readable-layer.md §4a.
- sr2-patcher is MIT: rewriting it is allowed; its and pcrecomp's notices now ship in
  the vpk. Not shipped yet: math-neon, vitaGL/vitaShaRK (LGPL), SceShaccCgExt (GPL)
  notices — the owner's call before any public vpk.
- References to the owner's other recompilation project removed.
- Long files split where they hold separate subsystems, in place (the file includes its
  parts, one translation unit, the same objects: 18 compared over 6 Linux/Vita builds):
  `src/dx6/d3d.c` 1 919 → 745 lines (`d3d/`: lighting, surfaces, native_bg, defer_light,
  freeze, vstat), `src/dx6/dx6.c` 1 172 → 237 (`com/`: surface, direct3d, ddraw),
  `platform/gl/gfx_gl.c` 1 372 → 896 (`gfx_gl/`: programs, batch). Not split: the test
  hook (requalification), sr2trace.c (shared with the hook), the files under ~700 lines.
- Seven globals the shims read named in analysis/exe/symbols.toml: `race_block`,
  `mgamegl_device`, `mgamed3d_device`, `scene_list_on`, `scene_list_count`,
  `scene_visibility_table`, `colour_fade_on`; proofs by computation (checked shims) and
  by dumps in a race (traces/hg9_arcade, study scenario hle_globals). Not named, not
  proved: 0x50b110's object (0x4d6e18), 0x50afdc, 0x505200, 0x5b9584, 0x4e67e4.
- `src/game/globals.h` generated from symbols.toml (`G_<NAME>`, addresses, not
  variables); the exe shims use them instead of the numbers (45 objects identical).
- analysis/exe/symbols.toml had 0x4fda28 twice (`sector_times_ms`, `result_sectors`):
  merged into `result_sectors` with both proofs.
- Cleanup pass (owner): docs condensed; measurements, run numbers and owner/date
  attributions out of code comments (comments only, objects identical). The shims' ABI
  comments, rules.md, design.md's decision records and study/ kept.
- Check build (traces/hc9_*): probe, menus, arcade, SALU 0 differ but the known
  « ecx only » of MGameGL 0x1000d440/db40.

- The first kernels: `src/game/matrix.c` (0x479990 and the three rotations), called by
  their shims in `src/hle/exe/matrix.c`. Check arcade/SALU/probe 0 differ (traces/kc9_*);
  fast build probe, menus, arcade, SALU traces and shots identical to traces/lf_*, gate 1
  24/24 (traces/kf9_*). Console not measured.
- Kernel `ground_triangle_normal` (exe 0x477700, `src/game/terrain.c`; structs point3,
  triangle_corners): check 0 differ, 0 declined (traces/knc_*); fast traces and shots
  identical, gate 1 (traces/knf_*). Console not measured. The kernels so far compute
  what the shims did, so no speed is expected from them alone: the gain comes when a
  rewritten caller calls them without the shim (TODO.md « NOW »).
- Kernels `ground_find_triangle` (0x478390) and `ground_walk_triangle` (0x4785a0) in
  `src/game/terrain.c` (kernels follow guest pointers with `GUEST()`): check 0 differ,
  fast traces and shots identical, gate 1 (traces/kwc_*, kwf_*).
- Vita defaults (owner, 2026-11-09, while the console's speed is short): `msaa` 0 (was
  4) and `mipmaps` 0 (was 2; the PC keeps 2, its fast baselines' shots are taken so).
  options.txt `msaa=4` / `mipmaps=2` put them back.
- The terrain's caller native: exe 0x479040 `ground_contact`, 0x4784b0
  `ground_locate_triangle`, 0x477830 `ground_contact_from_triangle` (36 of 80), calling
  the terrain's shims straight away. Fast build traces and shots identical, gate 1
  (traces/kcf_*). The check shows 2-9 % of 0x479040's calls different, a check artefact:
  the same with the lifted code run twice (traces/kxc_*). Console not measured: the
  family is ~3 % of core 0 (champ10_1 run3), so expect 0.1-0.3 ms a frame at most.

- The owner's champ10_1 run8 of 2c365ce read (traces/vita_probe_2026-11-09): traces equal
  to run6, 18.35 → 18.28 ms a frame (neutral), the freeze's store no longer full (0
  refused); study/vita-optimisation.md « champ10_1 run8 ».

On the card: ux0:/sr2_diag.vpk e32a63cb… (fast, prof probe, bench + work counters),
built from 12cfdc8 (the terrain's kernels and caller; the tree also held another
session's uncommitted hot-probe edits, all under SR2_HOTPROBE, so not in this build);
ux0:/sr2.vpk ab5c9fe5… (release, fast, from 2c365ce). Bench `champ10_1`: the next run
measures the terrain's caller against run8 (expect 0.1-0.3 ms a frame at most).

- champ10_1's first race analysed (owner: the peaks, the hot functions for the readable
  layer; study/vita-optimisation.md « champ10_1's first race »). New: the hot probe counts
  every function's calls in each frame (`SR2HP_CALLS=from-to`, build_hotprobe.py `--fast`),
  read against a console bench by study/tools/call_spikes.py (traces/cs9_champ10_1, trace
  equal to lw_champ10_1). Found: the plateau (steps 2000-3749, +5.8 ms) is led by exe
  0x4810b0 (+1.28 ms) then src/dx6's draw path (+0.9, host); 29 isolated peaks (+12 ms) are
  deterministic but call the same functions as their neighbours: host work, not for HLE.
  Readable-layer candidates: 0x491670 then 0x4810b0 (kernels; the gain comes from the core-1
  move, NEXT SESSION 3b).

- run9 (diag of 12cfdc8, the owner's reference) = run8 (steps 1500-9000 16.22 against 16.14 ms).
  The first race's isolated peaks: at their steps src/dx6 does the same work as around them
  (new bench columns dx6_*_ns, list_bytes, fz_new, cmp_bytes; Linux traces/cw9_champ10_1), so
  the cost is the console's platform ❓. On the card: ux0:/sr2_diag.vpk 6b59c615… (hot probe
  with SR2HP_SPIKE_REL=6000, bench + these columns), to run on bench champ10_1.

- Kernels `color_lerp_*` and `mesh_color_fade` (exe 0x491670, 0x4810b0's loop; src/game/color.c,
  structs mesh_vertex, mesh): unit test tests/unit/test_color.c (3.9 M cases, 0 differ), check 0 differ
  (champ10_1 to frame 5958, arcade, SALU), fast probe/menus/arcade/SALU/champ10_1 traces and shots
  identical, gate 1 (traces/kff_*, kfc_*). The check build stalls on champ10_1 at frame 5958 with or
  without them (TODO). build/linux_hlecheck now holds HEAD~'s fade.c: rebuild it before a check.
- Of the kernels only mesh_color_fade may leave core 0 (docs/game/hle/exe/fade.md); the matrix and
  terrain answers are read at once.
- docs/game/hle/README.md « Role in the game »: each routine's role with ✅/🔶/❓ (owner); the open
  ones are study/questions.md #28. src/hle/README.md links it.

- run11 (the console, the probes above): the first race's isolated peaks are sr2.log's lines written
  to the memory card by core 0 (the diag self-check, the freeze's « found changed », in the release
  too). platform/vita/log.c writes the log from a core-2 thread (`log_sync=1` to undo). On the card:
  ux0:/sr2_diag.vpk 5bbb73cb… (hot probe + bench, with it): to run on bench champ10_1.

- Graphics against logic (owner): study/graphics-vs-logic.md. The hot probe tags each function's
  calls under the step or not (SR2HP_TAG; frame_split.py); 1 444 functions under the step only
  (2.45 ms on the console), 353 outside only (~7 ms without the harness), 214 both. Outside the step
  is not graphics only (0x47bed0's writes are read by the step). Pass 2 (effects + drop runs) to do.

- run12 (console, sr2.log from core 2): race 1's isolated peaks 23 → 6 (the six at the race's start
  and finish), p99 47.0 → 32.1 ms. study/vita-optimisation.md « run12 ».
- traces/ compressed (owner: clean the disk): the run logs over 100 MB gzipped (50 files), 58 → 13 GB,
  nothing deleted; read them with zgrep.

- The check build's stall on champ10_1 found: the check ran exe 0x479040, 0x4784b0, 0x477830 twice
  (native, then lifted); their native code calls lifted code whose writes hle_touch cannot undo, so
  the game itself changed (trace from step 2233, a different race, the stall at 5958). They are now
  HLE_TRACE_ONLY (src/hle/hle_dispatch.h): run natively only in the check. traces/ktc_champ10_1:
  trace identical to rg_champ10_1 over the whole run; 0x4810b0 1 026 580, 0x491670 1 626 611 calls,
  0 differ. A check build's shots always differ (hc7 too: draws submitted by both runs).
- Mixed functions (owner: frame-side code whose writes the step reads, « both graphics and logic »):
  the effects probe now records each escape's 16-byte block (A lines); build/linux_fx being built.

- Heavy maps, lever 1 done on Linux: exe 0x4810b0's fades made on the render thread
  (d3d_fade_defer/flush, fz_mode 5, fd_apply for MGameGL's lit path; 93 % of champ10_1's fades,
  15 688 of 228 612 left on core 0), traces and shots identical, gate 1, check clean
  (docs/game/hle/exe/fade.md « On core 1 »). Console: to measure. Lever 4 stage B put off (TODO).
- Mixed functions, pass 2 (study/graphics-vs-logic.md): the frame side's roots are mostly mixed;
  the bridges named (0x418f30 → 0x457c50 via 0x4d6dd0, 0x47b470 → the step, 0x425170 → the
  particles, 0x4036e0's terrain queries, 0x44c430 → 0x449db0). study/tools/mixed.py.
- Lever 4 studied (scratch study, to fold into docs/game/hle/exe/sprites.md when written): every
  per-item device method of 0x454cf0 can run natively, exactly; the state caches and the draw stay.
- traces/kdc_arcade and kdc_replay_salu held another session's check logs (wine.log.gz, kept);
  this session's validation overwrote their trace.txt, run.json, events.txt and shots, and its own
  files are now in traces/kd2c_*.

- Heavy maps, lever 4 stage A: the sprite pass's 3D device methods run natively
  (src/hle/MGameGL/device.c, sr2_hle_gl_method_at; docs/game/hle/exe/sprites.md): check clean,
  fast traces and shots identical, gate 1. Stage B (items on locals, then the batch) next.
- Mixed functions read (study/graphics-vs-logic.md « The bridges read »): a view-distance threshold
  set by the draw (0x418f30 → +0x88 of [0x50afdc]) and used by the step (0x457c50); the particles'
  ground clamp made only when drawn (0x425170: the pacing dependency's cause); a class's detail
  level and visibility chosen in its draw method (0x44c430 → 0x449db0).

- A proposal for moving the drawing to core 1 (study/graphics-vs-logic.md « Toward the drawing
  on core 1 », c395c62): for the owner's decision. (c395c62 was committed without HANDOFF by a
  bypass in a script: this commit carries it.)

- Vita packages of ec75299 (the fades on core 1, the lit path's fades, the sprite pass's device
  methods, sr2.log from core 2), not on the card (not mounted): build/vita_pkg/sr2_diag.vpk
  933fbbb4… (hot probe + bench, as run12) and sr2.vpk 4a205ad6… (release, fast). To copy to ux0:/ and
  run the bench champ10_1 against run12; then a release run (TODO « NEXT SESSION » 5).

- Correction: five roots of the mixed-function pass run under the step (pass 1's first tagging
  was wrong when they were picked): 0x4036e0 (the car's dynamics: its caller 0x4142b0 copies its
  result to the car's position), 0x449db0, 0x453d20, 0x47af90, 0x4547b0. The four bridges stand.

- run13 (console, ec75299): slower (19.94 → 21.82 ms), course 1's d3d_draw 3.5 → 13.5 ms: the fades'
  list scanned at each draw grew without end. Fixed (sorted list, binary search): Linux traces and
  shots identical, 0 scans. study/vita-optimisation.md « run13 ». Not yet on the console.

- Mixed functions, complete pass (study/graphics-vs-logic.md « Pass 2 complete »): of 281 frame-side
  race functions, 69 hybrid, 96 likely graphics, 51 graphics, 65 no escape (traces/fxall).
- exe 0x425170 `strip_build` as Game HLE with its kernel src/game/strip.c (37 of 80): check 0 differ
  over arcade, SALU, champ10_1; fast traces and shots identical, gate 1.

- Which core for every HLE routine and kernel (owner): none more can leave core 0 as it is without a
  frame of latency (answers awaited, lifted code called, writes read on core 0); the lever left is a
  native draw (D14) of the sprites, strip and grid passes (TODO 5). Registry core_why updated.

- Vita packages of bcccec0 (the fades' list sorted after run13, exe 0x425170 as HLE, all above), not
  on the card (not mounted): build/vita_pkg/sr2_diag.vpk e08cbff0… (hot probe + bench, as run12/13) and
  sr2.vpk f9a15056… (release, fast). To copy to ux0:/ and run the bench champ10_1 against run12 (the
  reference: run13's regression should be gone).

- The 51 pure graphics functions' calls a frame (study/graphics-vs-logic.md, last section): the
  drawing is four native functions at one call a mesh (100-150 a frame); 35 of the 51 run once a
  frame or less.
  Their time on core 0 (run13, estimates): the meshes' drawing ~4 ms a frame on average, ~12 ms in the
  busiest section (~30 µs a mesh, src/dx6 included); the scene walk's object draws ~1 ms (2-4 at
  worst); the result screen's 0x1000d290/0x1000cf30 up to ~6 ms in their window; the rest < 0.5 ms.

- run14 (console) ran run13's build (ec75299, sr2.log's build line): bcccec0's vpk was copied to the
  card but not installed. Same figures as run13; the sorted fades' list still to measure.

- run15 (console, bcccec0 installed): whole run 19.17 ms a frame (run12 19.65, run13 21.48), the best
  so far; race 1 18.55 → 18.24, races 2-3 25.56 → 24.52; d3d_draw back to 3.5 ms in race 1 (0 scans).

- TODO 5, the sprite pass (exe 0x454cf0) drawn natively in fast builds: culled on core 0
  (src/game/sprites.c on a snapshot), its vertices and sr2-patcher's 2D placement made on the
  render thread (src/dx6 d3d_draw_gen, new). Kernel proof: sprites_verify champ10_1 1 033 309 items,
  0 differ; native: fast probe, menus, arcade, SALU, champ10_1 traces and shots identical, gate 1;
  champ10_1 1280x720 (placement on) trace and full shots identical to the lifted draw (traces/kq*).
- MGameGL 0x1000cf30 (faces_light, routine 38 of 80): the models of four-vertex faces before each
  race's start (console run13: 12.3 ms a frame there), with 0x1000de00 and 0x1000c960 natively.
  Check champ10_1 13 750 calls 0 differ (arcade, SALU: not called); 0x1000d290 left lifted (14 ms
  own in a 10 s window: a wrapper).
- Mistake: the validation tag « kf » overwrote 2026-11-09's kfc_*/kff_* (cited above for exe
  0x4810b0, and by TODO and fade.md): kff_* are gone, kfc_* keep only their wine.log.gz. Their
  results stay in the notes (study/log/2026-11-10.md). Scratch scripts now refuse a used tag.

- Vita build of e70903b stopped by the owner: build/vita_pkg/sr2_diag.vpk of e70903b (7c1108ba…) was
  done, not copied (card unplugged); sr2.vpk still 747b8a7's (the release build interrupted).
- Vita packages of 747b8a7 on the card (sha256 checked): ux0:/sr2_diag.vpk d7a488a3… (hot probe +
  bench; sr2.log's build line « linked 2026-11-10 19:43:29, commit 747b8a7 ») and ux0:/sr2.vpk
  a59fec3c… (release, fast). To install from VitaShell, then the champ10_1 bench against run15.

- run16 (console, 747b8a7): whole run 18.80 ms a frame (run15 19.17); before a start 26.05 → 22.60
  (0x1000cf30), race 2 in the rain 25.60 → 23.26 (the sprites on core 1); the untouched sections
  1-2 % slower, logic included: variation to watch (study/vita-optimisation.md « run16 »).

- 0x1000cf30 extended (run16 showed it declining two thirds of its calls): 0x1000de30 with
  0x1000c680, and faces lit by 0x1000c5f0; champ10_1 none declined, check 13 750 calls 0 differ, fast
  traces and shots identical, gate 1 (traces/mqc_*, mqf_*). Console gain to measure.
- The owner's red turn arrow on the podium after race 2 (Vita screenshot, traces/vita_probe_2026-11-10/
  shots): on Linux too, in the fast build with or without the native sprites and in the exact build
  (traces/krn_podium, kro_podium, kre_podium) **and in the oracle** (kro2_oracle_podium, the patched
  game under Wine): the target's own behaviour, reproduced (docs/issues.md « Bugs of the original »).

**Next:** TODO.md « NEXT, in order » (review of 2026-11-09 evening): the console bench of the
async log, the check stall, the fades on core 1, the frame pacing (owner), graphics pass 2.

- Copies and NEON on the Vita, a pass over the code (study/vita-optimisation.md, last section): core 0
  copies a lit mesh three times (hle_cce0's memmove 170 KB, the job 103 KB, light_still's memcmp
  57 KB a frame in course 1); memcmp is newlib's slow C; the lifted small `rep movsd` are calls to
  memmove; exe 0x452570's batch walks its 48 KB list twice. Four levers ranked there: 2, 1 and 4 done below, 3 not needed.

- Lever 2 of the copies/NEON pass done: exe 0x452570's list read once (its last entry with a model
  found from the end) and MGameGL's e30_batch giving whole verdicts four at a time (NEON on the Vita,
  src/hle/neon_emu.h lane by lane on the PC so its traces test the same code). Check champ10_1 0 differ,
  fast traces and shots identical, gate 1 (traces/nvc_*, nvf_*; docs/game/hle/MGameGL/cull.md). Console
  not measured (owner: no Vita test now); the diagnostics app's self-check counts NEON against scalar.

- Lever 1 done (`lit_direct`, fast builds, on by default): the deferred vertex loop no longer copies
  its vertices to the output array; a stamp in the array's first word tells the draw to read the
  source; faces.c and lifted writes remove the stamp. Proof runs with the array poisoned (0xFF):
  traces and shots identical over arcade, SALU, champ10_1 (traces/ldf_*, ldp_*), gate 1. Lever 3
  (NEON memcmp for light_still) is therefore not needed for these draws. Console not measured.

- Lever 4 done (pcrecomp PCR-41, every build): a lifted `rep movs` of a constant size up to 64 bytes
  is copied inline element by element instead of calling memmove (the Vita: sceClibMemmove).
  Exact by construction; fresh Linux builds: exact runs match the oracle's baselines on all five
  scenarios, fast traces and shots identical, gate 1 (traces/rqe_*, rqf_*). The four levers of the
  copies/NEON pass are done or not needed (lever 3); none measured on the console yet.

## 2026-11-11: steps 1 and 2 of the slow-frames plan (no console)

The plan read from run16 (champ10_1; study/vita-optimisation.md « Steps 1 and 2 of the
slow-frames plan »). Owner: « do steps 1 and 2 », no Vita bench. Measured on the PC by the game
thread's instruction count (study/tools/perf_ins.py, the fast build at -O2 under perf): oi0 → oi3
−3.2 %. Each change: GAMEHLE=check 0 differ over arcade, SALU, champ10_1 for its routines; fast
probe, menus, arcade, SALU, champ10_1 traces and shots identical to lf_*/lw_champ10_1, gate 1
(traces/w1*, w3*, w4*). 44 of 80 Game HLE routines.
- src/dx6: dxrec's arguments evaluated only while it records; the freeze tables' probes
  prefetched from the frame before's draw order; `mul` in NEON (fast builds, a guard for the
  same bits; slower on the PC through neon_emu.h).
- MGameD3D 0x10005170 calls `d3d_draw` directly; new 0x10005dd0 (the world matrix → `d3d_transform`).
- exe: 0x477600 with 0x4770b0 (the walls' edges, x87), 0x47bed0 (the scene walk, its exchange
  sort native), 0x46d240 (the scene list's quads), 0x47c050 (the scene's nodes), 0x45a310 (race 2's
  view check); MGameGL's 0x1000fa80/0x10003da0 natively for the last three (`gl_method_at`).
- Every module's HLE dispatcher: a hash made at load instead of a scan (traces/w4f_*).
- Not done: 1b (the fades left on core 0 are 6.9 %, ~0.05 ms), 2b (the grid passes' MGameGL +0x70
  family, four builders: the next candidate). Console gain: to measure (the next bench against run16).
- Check artefact found: an argument slot reused as scratch beyond the check's window must be
  named by hle_touch (0x46d240's count: traces/w2c_* differed, w3c_* do not).
- Vita packages of 2f34a39 built, not on the card (the owner had no console): build/vita_pkg/
  sr2_diag.vpk 0b8f8bce… (hot probe + bench, as run16) and sr2.vpk 67eece63… (release, fast). The
  NEON `mul` checked in the object (q-register vmul/vadd, no fused multiply-add). To copy to ux0:/,
  install, and bench champ10_1 against run16.

- Step 2b (owner: « do 2b »), the grid pass's native draw (exe 0x454500, fast builds, option
  `native_grid`): each item's depth test and the batch's counters on core 0, its quad made on the
  render thread (`d3d_draw_gen_indexed`). grid_verify 0 differ over 1.2 M quads; traces and
  shots identical, gate 1 (traces/g1*, g3*); arcade's game thread −1.9 % of its instructions.
  0x4547b0 draws nothing (its items are the native sprites'); the strip 0x425170 not done (0.11 ms,
  mostly the visibility and the clamp that stay on core 0). Fixed: the render thread could read
  guest memory freed at a stage change (crash under perf, arcade frame 1411): the freeze's reset
  waits for the render thread's queue (`hal_gfx_sync`).
- Vita packages of c5cb76d built, not on the card: build/vita_pkg/sr2_diag.vpk 4f1fd262… (hot probe +
  bench) and sr2.vpk c9be9884… (release, fast). The bench to run: champ10_1 and arcade against run16.

- **run17 on the console** (the owner, sr2_diag of 2f34a39 = steps 1-2): traces equal to run16 over
  every step; 19.05 → 17.96 ms a frame, over 16.67 ms 59 → 47 %; race 1 dense 20.9 → 19.1, race 1's
  start 17.2 → 15.5, flat 15.9 → 15.1, race 2 23.1 → 21.9 (study/vita-optimisation.md « run17 »).
  c5cb76d's packages (2b's grid, the freeze's sync) copied to the card for the next bench.

- TODO.md « NEXT — the slow frames' plan » rewritten (owner): step 3 (pcrecomp's lighter calls) now,
  the other ideas kept there, and a study of why the logic reads the visibility verdicts
  (study/questions.md #29).

- **Step 3, PCR-42** (pcrecomp: registers and flags in one structure `g_cpu`, `g_mem_base` a local of
  each lifted function, the rewritten-return path out of line): exact by construction; Linux exact
  builds (default and Vita flags) match the oracle's baselines, fast builds identical, gate 1
  (traces/p1f_*, p2f_*, p3e_*, q4e_*); game thread −6.0 % instructions (Vita flags, champ10_1). Both
  Makefiles take it (`PCR42=0` turns it off for a comparison). **Not built for the Vita** (owner: no
  packages now): the next Vita build is its first test there (a missed object without the flag does
  not link: it would say so).

- **The sphere test and the logic** (owner's question; analysis/exe/visibility_logic.md): MGameGL
  0x10003e30 serves the drawing only. All its callers run outside the step; forcing every verdict
  to « visible » (`e30_force`) leaves arcade, SALU, champ10_1 identical (traces/vf_*); the « 45 118
  step-side reads » of 2026-11-10 were the effects probe's blind spot (host writes unseen: a `.bg`
  picture, textures, a loaded stage in memory a verdict table had used). The visibility the logic
  does see is the strip's +0xf8 (0x10003da0): `f8_force` diverges (traces/vg_*). So 0x10003e30 may
  move off core 0 or be approximated in fast builds (picture only); TODO.md item 4.

- **The scene list's verdicts on core 2, a frame early** (owner, TODO.md « NOW — the scene list off
  core 0 » 1-2; fast builds, D14, option `vis_defer`): a worker for core 2 (`hal_aux_post`,
  platform/common/aux_worker.c; a kernel semaphore on the Vita, sem_t on Linux); at frame N core 0
  snapshots the spheres and the view and posts the job, core 2 tests each sphere grown by a + b|v|;
  at N+1 core 0 takes them when the camera's motion is within a, b (A = R⁻¹R', c), the planes the
  same, entries changed tested exactly; else e30_batch. Not simplified (owner agreed: a looser test
  costs core 0 quads). `vis_defer_verify`: **0 missed** over arcade, champ10_1, SALU (traces/vd3_*);
  deferred in ~99 % of a race's frames (SALU 42 %: its replay cameras change the planes). Real mode
  (traces/vd4_*): probe, menus, arcade, champ10_1, SALU traces and shots identical to vdf_*, gate 1.
  Check build (e30_batch's guard factored into e30_setup): arcade exe check 0 differ (traces/vdc_arcade;
  MGameGL's 0x1000d440/0x1000db40 differ counts as in w3c_arcade, before). PC instructions of the
  game thread, champ10_1: −4.9 % (generated/study/opt2/vd0 → vd1). docs/game/hle/MGameGL/cull.md
  « The deferred verdicts ». Not built for the Vita (its objects compile): the bench says the gain.
  Next: 0x46d240's quads drawn natively (step 3).

- **0x46d240's quads drawn on core 1** (TODO.md « NOW — the scene list off core 0 » 3; fast builds,
  D14, option `native_quads`): the depth tests (0x1000fa80's lane 2) and the draw hook's
  bookkeeping on core 0, the vertices made by `sq_gen` on the render thread via
  `d3d_draw_gen_indexed`. `quads_verify` 0 differ (arcade, champ10_1: 558 527 quads, traces/sqv_*);
  native: five scenarios' traces and shots identical to vdf_*, gate 1 (traces/sqf_*). PC
  instructions: hle_46d240 + gl_method_at −1 262 M, ~−2.5 % of the game thread (champ10_1, sq1).
  docs/game/hle/exe/visibility.md « The native draw ». Not built for the Vita. Next: a console
  bench of 52e00fc + this against run17 (champ10_1, arcade); the strip (0x425170) is all that is
  left of the native draws, ~0.05 ms.

- **Who reads the draw counters** (owner): MGameD3D's vertex total and draw count (+0x12764,
  +0x12d64, with +0x12d58-0x12d7c) are read only by its stats method 0x10007880, called only by the
  exe's debug overlay 0x428140, which needs DebugDLL.DLL (absent): debug only (lift read; the
  native draw without them, `quads_nocount`: traces and shots identical, gate 1, traces/sqn_*).
  docs/game/hle/exe/visibility.md « Who reads the draw counters ». A sweep for the same kind
  (`study/tools/dead_readers.py`, globals written by code that runs and read only by code that
  never runs): no other graphics data; the debug pause [0x5a2660] and NagaSp too
  (study/graphics-vs-logic.md « Read only by code that never runs »; runtime.md's 🔶 now ✅).
- `quads_depth` (0x46d240's depth tests on core 1 as well, counters unwritten): quads_verify 0
  differ (traces/sdw_*; a first count of 4 and 11 was the verify cutting lists past 1 000),
  traces and shots identical (traces/sdf_*); **but core 0 slower** (+55 M instructions,
  champ10_1: the refused entries' copies cost more than their tests): kept **off by default**.
- `draw_far` (MGameGL cull.c `e30_far`, an enhancement, 100 % by default): every sphere test's
  far distance scaled in one place (75 the scene list, 120-240 several object kinds, 10 000 the
  grid and others; docs/game/hle/MGameGL/cull.md « Far distances »); 300 %: arcade traces
  identical, 3 of 5 shots differ (traces/dfar_arcade). The fog and the far plane: not done.
- Correction: [0x50afdc]+0x88 (0x418f30's store) is not a draw distance but the camera's zoom
  ([0x50b110]+0x564c, 1.0 by default, from the camera's +0x34 at 0x479fb0) times a constant.
- Default path (quads_depth off, draw_far 100): five scenarios identical to vdf_*, gate 1
  (traces/dff_*). Vita build of 306ea46 stopped (it was compiling the work in progress): to
  rebuild from a commit.

- **Two Game HLE routines for later enhancements** (owner; 46 of 80): exe 0x44c430 `car_draw_lod`
  (the vehicles' draw: hidden past the zoom-scaled threshold, the frustum, the level 0-3 by two
  distances and the mode, the model of that level) and 0x418f30 `view_setup` (the viewport, the
  camera, the threshold [[0x50afdc]+0x88] = zoom × a constant). Check: 0x418f30 0 differ (arcade,
  SALU, champ10_1); 0x44c430 0 differ but edx in 0.3-1.3 % of calls, all drawing the car's effects
  (0x485e30 run twice by the check). Fast: five scenarios identical, gate 1 (traces/cdc_*, cdf_*).
  Specs docs/game/hle/exe/cardraw.md, view.md.
- **Measured: the cars' level +0x220 and the threshold +0x88 are read by the logic** (bridges 1 and
  3 of study/graphics-vs-logic.md now ✅): scaled, arcade's cars diverge (step 2921 / 1419). So the
  enhancements are picture only: `lod_far`, `lod_bias` pick the model drawn, `view_far` draws the
  cars the game hides past the threshold (as its « already hidden » path), the game's values left
  as computed. Each on: arcade traces identical (traces/lod2_*, vfar2_*, lodb_*, enh_*); 8 192+ and
  16 384+ draws changed, none in arcade's five shots ❓. `draw_far` (86ccf8c) is the scenery's.

- **Vita packages of b935330 built** (the first Vita build of PCR-42, vis_defer, native_quads and
  the two routines above), not on the card: build/vita_pkg/sr2_diag.vpk fb3897d2… (hot probe +
  bench, as run17) and sr2.vpk 84e7745f… (release, fast; the two hashes were swapped here first). Both a third smaller than c5cb76d's
  (21.7 / 18.5 MB against 31.5 / 28.4: PCR-42's lighter calls). To bench champ10_1 and arcade
  against run17, with core 2's load.

- **run18 on the console** (the owner, sr2_diag of b935330): traces equal to run17 over every step;
  **17.96 → 14.73 ms a frame (−18 %)**, over 16.67 ms 46.7 → 17.3 %; race 1 dense 19.1 → 16.4,
  race 2 21.9 → 18.1, flat 15.2 → 12.3 (study/vita-optimisation.md « run18 »). Mostly PCR-42 🔶 (the
  same gain in every section); the scene list's share smaller than estimated (its comparison with
  the snapshot costs on the console about what the NEON batch did); vis_defer never late on core 2.
  Left: race 1 dense (38 % over 16.67) and race 2 (34 %), the ceremony (49 %).

- **What stays heavy in run18** (study/vita-optimisation.md « What stays heavy in run18 »): the
  draws' submission (src/dx6 d3d_draw under MGameD3D 0x10005170) 28 % of race 1's game work
  (4.6 ms), 15 % of race 2's; the big frames are more meshes drawn (+26 % race 1, +49 % race 2).
  Race 2's measured mean includes the bench's clock spin (15.8 ms without). TODO: a `vis_defer=0`
  run to see its share (it stays on); the comparison on core 2 kept as an idea (3b, 3c).

- **d3d_draw's split for the next bench** (owner: « add the counters, we test, then we think »):
  bench.csv columns d_litof_ns, d_rec_ns, d_state_ns, d_fz_ns, d_fade_ns, d_copy_ns, d_lstill_ns
  (one draw in four timed, scaled: the PS Vita's clock is a system call) and state_calls,
  tex_changes, wvp_muls (src/hal/work.h, src/dx6/d3d.c). Linux (render thread on, champ10_1, race
  1 dense): the laps cover 93 % of dx6_draw_ns; the record (viewport, matrices, lights) 98 of 252
  µs, the matrices multiplied again in 160 of 171 draws; traces and shots identical (traces/
  dw_champ10_1). Note: without SR2_GFX_THREAD=1, Linux's dx6_draw_ns holds the render work too.
  Vita diagnostics package of 894298a (hot probe + bench, as run18): sr2_diag.vpk 6cfa4eed…, copied
  to the card's root (ux0:/sr2_diag.vpk): to install and bench champ10_1 (run19).

- **run19 (d3d_draw's split on the console)**: race 1 dense 3.83 ms a frame, 205 draws, 18.7 µs a
  draw: the header and vertex copies 24 %, the record (matrices: 194 of 205 draws multiply again,
  lights, viewport) 23 %, the freeze's decision 21 %, the fades 14 %, the draw state 9 %, the lit
  check 7 %. Race 2 and the end alike. Levers listed in study/vita-optimisation.md « run19 ».

- **d3d_draw lighter, step 1** (owner's plan after run19: 1 the matrices on core 1, 2 a core-2 load
  counter, 3 the freeze's decision by place, 4 the draws merged on core 1): the view and projection
  sent to the render thread when set, each draw carries its world, the render thread makes the two
  products (same mul, same bits). Fast and exact: five scenarios identical (traces/m1f_*, m1e_*),
  gate 1. Note for step 4: batch.c already sorts the opaque draws by texture, but each stays one
  vitaGL call with its own matrix in the shader: merging needs their vertices transformed first.
  Then the header: only the draw state's recorded part (up to its transform's fields, which the
  render thread fills): ~100 bytes a draw less; fast and exact identical again (traces/m2f_*, m2e_*).
  Step 2: [prof] « core 2 ms/frame: aux, mix » (the worker's jobs, the sound's mixing; vitaGL's GC
  and the sampler not counted), diagnostics builds only.
  Step 3 started: fz_decide's split (bench.csv fz_pre_ns, fz_lit_ns, fz_probe_ns, fz_fadegen_ns,
  fz_rest_ns; sampled with their draw). Fixed on the way: neither Makefile rebuilt harness.c, src/dx6
  or the HLE objects when src/hal/work.h changed (a stale harness kept the old counters' array:
  its columns missing, d3d.c writing past it); both now depend on work.h.
- Vita diagnostics package of efdf27a (steps 1, 1b, 2 and every counter; hot probe + bench, as
  run18): sr2_diag.vpk f82d71ae…, copied to the card's root: to install and bench champ10_1 (run20).
- **Step 4a, the draws merged on the render thread** (platform/gl/gfx_gl/batch.c, fast builds,
  option `merge_draws`, on): after batch.c's sort by texture, consecutive triangle lists whose state
  is the same in every field (texture, render states, the shader's transform rows, no GPU lighting)
  go as one vitaGL draw (vertices end to end in the scratch memory, indices moved). Exact: the same
  triangles, order and state. Linux (SR2_GL_SCRATCH=1 for the Vita's path): five scenarios' traces
  and shots identical, merge_draws=0 control identical, gate 1 (traces/mgf_*, mg0_arcade);
  champ10_1 939 216 draws joined into 225 280 (~714 000 calls less, ~4.2 a join). Not yet on the
  console. Step 4b (draws of different matrices joined, their vertices transformed on the CPU,
  core 2) waits for the console's core 1 numbers.
- Vita packages of 299fb0e (steps 1, 1b, 2, 4a and every counter), not on the card (not mounted):
  build/vita_pkg/sr2_diag.vpk 1ec561fb… (hot probe + bench) and sr2.vpk 9d83757c… (release, fast).
- **run20** (efdf27a: steps 1, 1b, 2 on the console): traces equal; 15.19 → 14.96 ms (with the
  counters' cost); race 1 dense 16.96 → 16.63 (over 16.67: 49 → 42 %); the matrices' step 0.99 →
  0.55 ms. A clock read costs ~1.2 µs on the console: each lap over all draws holds ~0.25 ms of
  it (study/vita-optimisation.md « run20 »). Core 2: vis_defer 1.15 ms a frame, room left.
  Packages of 299fb0e (+ the draw merge) copied to the card's root for run21.
- **The draws prepared on core 2, issued by core 1, as they come** (owner: the release's first
  championship race is bound by core 1; « au fil de l'eau »): platform/gl/gfx_thread.c's
  preparing thread (core 2) walks the list the render thread is given; a draw is a two-halves job
  (hal_gfx_job2_space: d3d.c draw_prep, all the computation: the lighting, the vertices, the
  frozen copies, the fades, its vertices and indices written into one GPU scratch block the render
  thread takes per list; draw_issue, the GL calls); the matrices, the lights and the freeze's reset
  are pure-computation jobs run there in order (hal_gfx_job_cpu). The render thread issues each
  draw as soon as it is prepared (a kernel semaphore when it waits, [prof] « prepwait »), and waits
  for the preparing thread to finish the list before giving it back. Option `prep` (1). Linux:
  without the render thread, with it, with it and SR2_GL_SCRATCH=1: five scenarios' traces and
  shots identical (traces/pp0_*, pp1_*, pp2_*), the exact build too (ppe_*), gate 1 in each.
- Vita packages of c94c211 (+ the core-2 preparation), copied to the card's root: sr2.vpk
  ac853092… (release, fast), sr2_diag.vpk 5b6f3cf8… (hot probe + bench): run21 to come.
- **Every MGameGL light kind on the GPU** (owner): c830/c840 (c700's two colours) and c810 (the
  source's colours) join c850/c870 in the shader (hal_light kind, dir2/base2/minv2); the point
  lights add to the second colour from its own start. Fast only (light_shader). Traces identical;
  shots against the CPU's lighting RMSE ≤ 0.0006 per vertex (one 0.0052), up to 0.012 per pixel
  (an exhaust flame lighting the road). docs/game/hle/MGameGL/lighting.md. The CPU lighting
  (4-5 ms a frame on the render thread in run20) should be gone: to see on the console.
- **run21** (c94c211, the core-2 preparation): traces equal; core 1 now waits 10-11 ms a frame
  for core 2 (lighting 4-5 + vertices 3-4 there): core 2 limits the render; core 1's draws rose
  to ~5.2 ms (🔶 the draw merge's copies). study/vita-optimisation.md « run21 ». Packages of
  76d1ded (+ every light kind on the GPU) on the card: sr2.vpk c96c2bc3…, sr2_diag.vpk 2d257399….
- **The core-2 preparation reverted** (owner, 2026-11-11 evening: « gros problèmes de synchro »
  on the console): c94c211 undone, every draw prepared and issued on the render thread (core 1)
  again. Kept: the sound and vis_defer on core 2, the GPU lighting of every kind (76d1ded), the
  draw merge (299fb0e), the matrices on the render thread (9cc898d). See « What not to re-propose ».
- Vita packages of 2a5a639 (the revert: the render on core 1, GPU lighting, draw merge), not on the
  card (not mounted): build/vita_pkg/sr2.vpk 59d2fd7f… (release, fast), sr2_diag.vpk 09b7d4b6…
  (hot probe + bench). To try in play with light_shader=2 and 1 (GPU load: [prof] « cpu waits on
  the gpu »).
- **light_shader 1 by default** (owner, in play on the console: 2, the point lights per pixel on every
  kind, bound the GPU): the lighting by the GPU per vertex, as the game; 2 stays an option. Linux:
  arcade and champ10_1 identical to the light_shader=1 runs (traces/ls1_*).
- Vita packages of 0a01175 (light_shader 1 by default) copied to the card's root: sr2.vpk 5e5481be…
  (release, fast), sr2_diag.vpk eaa3114b… (hot probe + bench).
- **Open (study/questions.md #30)**: one of nine Linux runs of champ10_1 with the render thread on
  diverged at step 21018 (RNG, then car0; traces/dw2a_champ10_1); eight identical. Not explained.

- **run22 read** (the owner's bench of 0a01175: render on core 1, GPU lighting, draw merge;
  study/vita-optimisation.md « run22 »): traces equal to run20; 14.96 → 15.41 ms, core 0's wait for
  core 1 0.12 → 0.50 ms (flat sections' big frames 3 → 8 %, median wait 3.7 ms). Core 1's draw
  (batch.c + vitaGL) 1.4-3.4 → 7-11.5 ms a frame where there was no lighting to move: 🔶 the merge's
  `draw_joined` reads vertices and indices back from vitaGL's scratch pool, which is uncached memory.
  Core 1 also holds 6-9 ms a frame no counter names. Divisions are not a cost (few in hot code, none
  in a per-vertex loop on core 0). Proposals ranked in TODO.md « NEXT — after run22 »; first a
  `merge_draws=0` run.

- **The merge without a vertex copy** (owner: `merge_draws=0` removed the wait; « do point 2 »):
  the draws' vertices side by side in one scratch block a frame (the arena, gfx_gl.c), a merged run
  drawn from the block's start with its indices moved; the indices kept in ordinary memory; the
  scratch pool never read back. Linux on the Vita's path: five scenarios' traces identical, gate 1,
  shots identical to `merge_draws=0` on the same binary (traces/ar_*, ar0_*). Packages on the card's
  root: sr2.vpk 22b6b6f5… (release, fast), sr2_diag.vpk 6c68f134… (hot probe + bench): to bench
  champ10_1 against run22 (merge on) and run20.

- **GPU crash in the release** (owner, championship race 1, e5f382c; dumps/vita/psp2core-1794428914-
  GPUCRASH.psp2dmp, its sr2.log beside it: the crash at the race's first frame). Cause not found: the
  GPU registers in the dump are not readable without documentation; a bounds check over champ10_1
  (each merged index inside its draw and its block) found none out. Changed (owner: « be wide »): each
  draw on a 16-byte boundary again (a multiple of four vertices, as each draw had its own allocation
  before), blocks of 61 440 vertices plus 4 096 never given out at each block's end (65 536, the u16
  indices' limit; room for a longer draw distance), `arena=0` in options.txt to give each draw its own
  allocation again (no merge of those). Linux, Vita path: probe, SALU, arcade, champ10_1 traces and
  shots identical (traces/ag_*, ah_*; arena=0 ag0_arcade), gate 1; ah_champ10_1 diverged at step 21018
  once more (question #30, two reruns identical). Packages on the card: sr2.vpk c5affd3f… (release),
  sr2_diag.vpk 2592cc51…. If it crashes again: `arena=0` tells whether the arena is the cause.

- **The GPU crash, a lead that was not the cause** (owner's bisect in play, championship race 1: `merge_draws=0` and `arena=0`
  crash, `scratch=0` does not): the GPU lighting's normals (76d1ded, on by default since 0a01175) were
  placed after the vertices in the same buffer object; vitaGL takes attributes sharing one buffer
  whose first two lie within a stride as one interleaved stream and puts each offset in
  SceGxmVertexAttribute's 16-bit field (custom_shaders.c is_packed, handle_packed_vbo_attrib): the
  normals were read at a truncated offset through the 36-byte stream, up to twice the draw's data
  away; past mapped memory, a GPU crash. Client arrays were packed the same way (wrong normals, no
  crash seen). Fixed in platform/gl/gfx_gl.c `bind_normals`: the normals on a buffer object of their
  own (the client path copies them into GPU memory first, hal_vita.c gl_host_gpu_temp), so vitaGL
  gives every attribute its own stream. The merge and the arena were not the cause. Linux untouched
  (its GL takes each pointer as given). Packages on the card: sr2.vpk 01691cb8… (release),
  sr2_diag.vpk 955ca084…: to play championship race 1 with options.txt's test lines removed; the lit
  models (cars, crowd) may look different on the console now: their normals were wrong before.

- **15d5dd2 did not stop the crash** (owner, same place). `scratch` now 0 by default on the Vita
  (hal_vita.c; options.txt's template says so), the client path as the owner ran it without a crash
  (15d5dd2 reverted whole: with `scratch=0` its client-path half broke the 3D polygons on the console,
  owner; gfx_gl.c is 92b7f86's again). The merge does not run without scratch. TODO.md « the Vita's
  scratch path crashes the GPU ». Packages built (build/vita_pkg, of d2da93e's code): sr2.vpk
  1e1912a7… (release), sr2_diag.vpk 3e82e8c7…; to copy to the card (it was not mounted).

## 2026-11-12: the lit models' colours with scratch=0

- **Wrong colours on the cars** (owner, console, championship race 2 in the snow, since d2da93e):
  with `scratch=0` every draw is client arrays, and vitaGL takes client arrays whose first two
  attributes lie within one stride as one packed stream (custom_shaders.c is_packed /
  handle_packed_attrib): it copies nv x 36 bytes from a_pos's pointer and reads every attribute at
  its distance from it, cut to 16 bits. The GPU lighting's normals (a separate array) were read from
  the wrong place: wrong lighting on every lit model (cars, crowd). Fixed in gfx_gl.c draw_now: a
  lit client-array draw copies each vertex and its normal into one 48-byte vertex (a buffer of the
  render thread's, vitaGL copies it inside the call), all six attributes on that stream. Vita only
  (`-DGFX_LIT_INTERLEAVE` compiles it on Linux for a test). Linux with it: arcade and champ10_1
  traces and shots identical to ls1_* (traces/li_*). Not seen on the console yet. The scratch
  (mapped) path still places the normals after the vertices: wrong too, off by default.
  Packages (not on the card, not mounted): build/vita_pkg/sr2.vpk fded1ac2… (release).
- **The draw merge without scratch memory** (core 1): draw_joined joins into buffers of its own
  (ordinary memory, drawn as client arrays, vitaGL copies them inside the call) when the scratch
  pool gives nothing: the merge runs again on the Vita's default (scratch=0) and on Linux.
  Linux fast: arcade, champ10_1 traces and shots identical to ls1_*, SALU to ar_/ah_ (traces/mc_*);
  champ10_1 ~3.6 draws a merged draw. Nothing written into vitaGL's memory. Console not measured.
- **The championship's progress lost on the console** (owner): the game writes SR2_SAVE.DAT only
  from its shutdown (exe 0x428270 calls the writer 0x44f7c0 first; strace of a Linux champ10_1 run:
  the file opened for writing 18 ms before the process ends, never before); an app closed from the
  LiveArea is killed first. `platform/common/autosave.c` (option `autosave`, on on the Vita, Linux
  SR2_OPT_AUTOSAVE=1): at src/dx6 d3d_present's new hook, every 180 frames, when what the writer
  reads changed (or every 20th look), the game's writer runs with its CreateFileA/WriteFile/
  CloseHandle IAT slots on do-nothing shims; the image (0x4fdd68, 0x7310 bytes) is written when it
  changed, as SR2_SAVE.TMP then renamed; 0x4fdd60..0x505078 and the registers put back. Linux:
  champ10_1 trace and shots identical to mc_ (traces/as2_, as3_), 16 runs of the writer (~0.4 ms
  each on the PC), 2 writes; the last autosave image equals the game's own exit save byte for byte
  (as3_, option autosave_copy). Exact build (hook null): probe identical to ppe_/rqe_/m2e_ (ase_).
  Console not tried: the writer's time there unknown (a few ms every few looks).
  **Changed the same day (owner: no periodic check, and a championship quit right after its end
  must be saved):** the writer runs at the frame after each change of screen (modules.c's new
  sr2_screen_hook, after a MUSASHI DLL's DllMain attach or detach), no longer every 180 frames;
  the file is still written only when the image changed (the card's wear). champ10_1: 31 runs of
  the writer, 3 writes (settings in MSelect, the name in Record), trace and shots identical to lt_,
  the last image equal to the exit's save (traces/as5_champ10_1).
- **The held draws' vertices not copied again** (core 1, fast builds, no scratch): gfxgl_vertex_space
  gives out the end of batch.c's held_v when the platform has no memory (held_space), so d3d.c
  writes a draw's vertices where the batch keeps them (one copy of every held vertex less), and a
  merged run whose draws follow each other in held_v is drawn from there (only its indices
  written). Linux fast: arcade, champ10_1, SALU traces and shots identical to mc_* (traces/hs_*);
  with SR2_GFX_THREAD=1 arcade identical to mc_, champ10_1 to ar_champ10_1 (traces/ht_*);
  165 482 of 167 936 merged draws drawn in place. Console not measured.
- Vita packages of bde45e9 (lit colours, merge on client arrays, autosave, held vertices in place),
  not on the card (not mounted): build/vita_pkg/sr2.vpk 7f85ed52… (release), sr2_diag.vpk 366cdd60…
  (hot probe + bench).
- **Lit draws no longer cut the held run** (fast builds, option `lit_flush`, 0 by default): an opaque
  draw lit by the GPU is drawn at once without drawing the held run first (a reordering of opaque
  draws, as the sort). champ10_1 merge 608 300 → 661 788 draws joined (3.62 → 3.76 a merged draw).
  Linux fast: traces identical to hs_*; shots: 7 of 16 differ by 1 to 18 pixels of 307 200, RMSE
  at most 0.0012 (arcade s11000), equal depths between opaque draws (traces/lt_*). Console not
  measured.
- **run23** (console, champ10_1 bench of 0f117b7's diagnostics; study/vita-optimisation.md « run23 »):
  traces equal to run22; 15.42 → 15.04 ms a frame; core 0's wait for core 1 0.85 → 0.36 ms (p95
  3.74 → 0.49): core 1 no longer limits; core 1's draw 5.51 → 4.46 ms in the race windows; the merge
  runs on the console with scratch=0 (~4.2 a merge, all in place); no crash. Core 0 binds again.
  The game's save writer: 7.9 ms a run there (probe build), 37-42 ms with the write.
- Vita packages of bce674b (everything above, autosave at screen changes) on the card's root
  (sha256 checked): sr2.vpk a8c6706f… (release), sr2_diag.vpk e0a86d57… (hot probe + bench). To try: the cars' colours in
  championship race 2 (snow), a championship quit from the LiveArea then restarted (sr2.log's
  « [autosave] » lines give the writer's time on the console), a champ10_1 bench against run22.

## What not to re-propose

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
