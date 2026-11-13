# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change. Every speed figure below is 🔶 until a console bench says it.

## NEXT — on the console (the owner)

The packages of bce674b are on the card (HANDOFF.md « On the card »):
1. The cars' colours in championship race 2 (snow): wrong since d2da93e, fixed on Linux only.
2. A championship quit from the LiveArea, then restarted: the progress kept (sr2.log's
   « [autosave] » lines give the writer's time there).
3. A champ10_1 bench against run23 (15.04 ms a frame; study/vita-optimisation.md « run23 »).
4. A release bench of champ10_1: only the diagnostics app has been measured.

## The PS Vita's speed: core 0 binds in the bench, core 1 in parts of the release

run23 (champ10_1, the diagnostics app in lockstep): 15.04 ms a frame, core 0's wait for core 1
p95 0.49 ms. **But in the release, core 1 binds in some phases of the courses** (owner,
2026-11-12, in play): the bench does not show what the release does (vsync, no lockstep,
LTO, the release's options). So core 1's levers (item 6) count as much as core 0's; first, which phases: a release bench of champ10_1 (« NEXT — on the console » 4).
Ranked; none started.
1. **Core 0, the race's big frames** (more draws): fz_decide by the draw's place in the frame
   (no hash probe); the scene list's snapshot comparison in NEON (exe 0x452570, integer
   compares); MGInput's actions natively (0x100078b0, 0x10007106, 0x100056c0: ~165 queries a
   frame, ~1.5 % of core 0 in run16); 0x45d4a0 (race 2) for the readable layer. NEON on the
   game's own x87 math is fast-inaccuracy only (no f64 lanes on the Cortex-A9).
2. **vis_defer's own share**: a champ10_1 run with `vis_defer=0`, the rest as run18 (the hot
   probe gave ~0.2 ms race 1, ~0.7 ms race 2). Kept idea: the comparison with the snapshot on
   core 2 as well (`vis_defer_c2`: core 2 makes the whole verdict table, core 0 copies ~6 KB;
   an entry changed after core 2's read keeps a verdict a frame old, picture only).
3. **pcrecomp, step 3's rest**: the registers a direct call writes and reads limited to the
   callee's (a lifter analysis, leaves first; PCR-42 did the first part).
4. **The freeze's store recycled**: frozen copies not drawn for N frames given back, a mesh
   refused for room tried again later; the lit sources' ban by mesh rather than by address.
   Before race 1's start: why 0x1000cf30's four-vertex faces are never frozen (243 draws,
   240 KB copied a frame); its colours on core 1 (they depend on the face).
5. **Graphics functions moved off core 0** (owner): from study/graphics-vs-logic.md's frame-side
   list, those proven graphics only, as Game HLE on core 1 or 2. The native draws done: the
   sprite pass, the grid pass, the scene list's quads; left the strip 0x425170 (~0.05 ms).
6. **Core 1** (the limit in parts of the release). The owner's plan (2026-11-12), in order:
   (1) ~~name core 1's 6-9 ms~~ (laps `gen`, `fade`, `fz`, `prod`, `flush`, `texgl`: a bench
   of the diagnostics package reads them); (2a) frozen meshes kept as converted hal_vertex,
   not converted again each frame; (3) GPU-lit draws held and grouped, their uniforms set only
   when the light changes; (2b) frozen meshes in GPU buffers (glBufferData once: vitaGL's copy
   gone); (4) copy_all and the fades in NEON; (5) the sprites' per-pass divisions hoisted;
   (6) fewer draws (merging lit draws of one light). Done: (1), (2a), (3), the compare in NEON.
   Kept for later (owner, 2026-11-12: other optimisations first): **fz's compare on core 2**
   (run25: still 3.69 ms of core 1 in the busiest windows). Core 1 draws its copy whatever the
   compare says; only core 0 reads the result (fz_dirty, the next frame), so core 2 can make it.
   Cost: a changed frozen mesh drawn one frame longer with its old copy (2-3 frames instead of
   1-2; ~32 changes a championship on the console, picture only). Risks are the hand-over: core 2
   only reads and raises a flag; each copy versioned, freed by core 1 only after the compare in
   flight, a stale result ignored; `fz_c2=0` to undo; a Linux check counting the changes caught
   later than today; played on the console before any bench (the core-2 preparation of 11-11 was
   reverted for synchronisation problems in play). Earlier notes: GPU-lit draws held and sorted like the others, their
   light uniforms set only when the light changes; frozen draws in GPU memory once (70-80 % of
   a race's draws); copy_all in NEON; laps naming core 1's unexplained 6-9 ms (run22).
7. Smaller: MGameGL +0x70 (0x1000e710 and its builders) for its other callers (exe 0x456f90,
   0x46c210); `gl_method_at`'s cost per call; course 2's step, +1.3 ms a frame ❓ (which
   function). Lever 4 stage B (the sprite pass's items) put off: only if the console shows it.
8. Later (owner): the frame pacing (catch-up) rewrite; fewer far objects drawn (a picture
   change, the owner's call).

## vitaGL: how we use it (owner, 2026-11-13: « garde ces idées »)

Read in vitaGL e1473ff's source and in other vitaGL ports (read for ideas only, nothing copied).
In order:
1. **Bench vitaGL e1473ff** against run32 (sr2_diag.vpk 32af1d7b…, options vsync=0 static_vbo=1
   static_min=256): its uniform and glUseProgram fast paths aim at core 1's « other » (17-22 %).
2. **A vertex ring and legacy draws** (option `ring=1`, off by default): vitaGL maps the whole
   newlib heap into sceGxm at start (mem_utils.c), so a large malloc'd ring is GPU-readable;
   core 1 writes vertices and indices into it, reused only after 8 frames; draws through
   `vglVertexAttribPointerMapped`, `vglIndexPointerMapped`, `vglDrawObjects`
   (ENABLE_LEGACY_PIPELINE=1: program, textures, uniforms, sceGxmDraw; no layout lookup, no
   index scan, no copy). To check first: how the vertex program gets our layout in that mode.
   Against the scratch crashes (above): no reuse before 8 frames, indices in the same mapped
   memory. If it works, 2b (static_vbo) is no longer needed.
3. **vitaGL make flags**, each A/B: HAVE_CUSTOM_HEAP=1 (kept: run36, core 1 −0.3 to −0.6 ms, the swap's GC wait
   0.6 → 0.14 ms); CIRCULAR_POOL_SPEEDHACK=1 (carefully: one ring wrapping with no GPU sync).
   Not SINGLE_THREADED_GC: core 2 is nearly idle, the GC belongs there.
4. **Enhanced build**: HAVE_ACCURATE_MSAA (per-FBO MSAA, new in e1473ff): not taken (owner,
   2026-11-13: only if the gain is real): race frames are drawn straight on the display, only the
   menus' framebuffer object would lose its multisampling;
   shaders compiled at low precision (`vglUseLowPrecision`, vitaShaRK's unsafe optimisation in
   `vglSetupRuntimeShaderCompiler`), checked on the picture (far geometry may shimmer).
5. **The scratch path retried, vertices only**: the abandoned scratch path (below) used
   `vglAllocFromScratch` + `vglBufferData` for the vertices **and the indices**, and held draws
   kept pointers into that memory; the crashes were in the index fetch. The same API used for
   vertices alone, triangles unfolded as they are written and drawn with `glDrawArrays` (no
   index on the GPU side), is the form to try, behind an option, after item 2 or instead of it.
   **Written 2026-11-13**: option `vscratch` (gfx_gl.c vscratch_draw), Linux arcade and
   champ10_1 traces and shots identical with it on. **Console run35: no crash, but slower**
   (core 1 draw +2 to +2.7 ms): vitaGL's pool is uncached memory, small stores to it are slow.
   Item 2 must write cached memory and clean its range from the data cache before the draw.
   **Replaced 2026-11-13 by option `ring`** (gfx_gl.c ring_draw, hal_vita.c): a draw's vertices
   and indices copied as they are into a ring of 8 frame slices, bound by vglBufferData, drawn
   by glDrawElements from both buffers (vitaGL copies nothing, scans no index). ring=1 the
   newlib heap (cached; user mode has no dcache clean, vitaGL itself relies on its GPU memory
   in that heap being seen), ring=2 an uncached block. Linux ring=1: traces and shots identical
   (traces/ring_*). To bench: ring=1, then ring=2 if the picture breaks.

## Crashes still open on the console: the scratch path, abandoned (owner, 2026-11-12)

`scratch=1` (vertices written straight into vitaGL's scratch pool, drawn through a buffer
object, no copy by vitaGL) is **given up and its code removed** (gfx_gl.c, batch.c,
`gl_host_scratch`; the commit after 0bc6d6a: `git show` it to bring the path back). The Vita
draws every vertex as client arrays (vitaGL copies them). What was still wrong when it was
dropped, causes not found, for whoever reopens it:
1. **GPU TA lockup** near a race's start (GPU stuck in vertex processing, no BIF fault, no
   partial render): dumps/vita/psp2core-1794508249-GPUCRASH (87011b1, `buffers=2`); the owner
   saw it with `buffers=3` too (its dump not read: the card was away).
2. **Unlit polygons garbled** with `scratch=1`, `buffers=2` or 3. Fine with `scratch=1` before
   2026-11-12 (owner); the commits since that touch the path: 83e981f, e276436, bde45e9,
   0f117b7, 8f4db21, 87011b1. Linux with the scratch path emulated (SR2_GL_SCRATCH=1, a host
   ring) was pixel-identical (traces/sc1_arcade): a Vita-side cause.
3. Fixed before it was dropped: the index fetch's BIF fault (ordinary-memory indices handed
   through an element buffer, 8f4db21) and the lit normals packed after the vertices (87011b1).
Ruled out: the merged draws' bounds, the race's texture uploads, vitaGL's vertex layout cache
(invalidated on a pointer or buffer change), vglBufferData (only sets the pointer), the slices'
life alone (`buffers=3` neither cured the polygons nor the crash).
Tool: extern/psp2-gpucrash-parse (platform/vita/README.md « A crash on the console »).

## The readable layer (D15, docs/readable-layer.md §5)

Kernels so far (src/game/): the matrix, the terrain (0x477700, 0x478390, 0x4785a0, their caller
0x479040 native), the colour fade (0x491670, 0x4810b0's loop), the strip (0x425170), the sprites.
1. Next kernels when a hot routine needs them, leaves first (rules.md « Readable layer » 6); for
   speed: callers calling kernels without their shims; unread frame slots not written (fast
   builds, once proved unread); batches / NEON for loops over one kernel.
2. The trace-relation tool of readable-layer.md §4a, when the first field needs it.
3. The car and the scene list's structs, when a kernel needs them.

## Enhancements (fast builds, off by default, picture only)

`draw_far` (the scenery's far distances), `lod_far`, `lod_bias`, `view_far` (the cars, exe 0x44c430).
Left: the fog's end and the far plane for draw_far; a shot that shows the cars' options. Idea: a
more detailed car model farther (`lod_force`, the table 0x4bc398 read by 0x44bba0, 🔶 from the
patcher's notes: traces and gate 1 first, the car code being near the physics). On the Vita they
cost draws.

## M6 — other platforms

- [ ] **Test on other platforms and compare.** Everything so far is
      measured on one PC, Intel Core i7-1355U (13th gen). The SSE estimates (`rcpss`/`rsqrtps`)
      make the game's state depend on the CPU, so: rerun the oracle and
      the recompiled build on an AMD CPU, on ARM, on another Intel
      generation; compare traces and the SALU gate with this PC's
      baselines (docs/issues.md § State depends on the CPU).
- [ ] The portable mode (D10, 2026-10-26): our own reproducible
      `rcpss`/`rsqrtss` estimates and transcendentals; its gap to the
      oracle measured (`replay_metrics.py`), not closed. Lead for the
      estimates: R. O'Callahan, "Emulating AMD approximate arithmetic
      instructions on Intel" (2021).
- [ ] **The PS Vita, besides its speed** (platform/vita, study/wip.md « PS Vita »):
  - [ ] The owner's eye: no flickering with `freeze_lit=1`, the mipmaps' blur with `mip_bias`
        -1.0 (tune if asked), the textures' edges (`uv_clamp`, `ckey_fix`).
  - [ ] The menu logo's lines: not explained; a START+SELECT screenshot
        (ux0:data/sr2/port/screenshots/) is needed.
  - [ ] SELECT GAME / SELECT CAR titles cut at the top at 720x540 (owner); not
        reproduced on Linux; a screenshot and sr2.log would tell.
  - [ ] Options → Device Settings with the console's pad (fixed on Linux, 2026-11-02);
        not run on the console.
  - [ ] Each options.txt switch's gain on the console (`defer_light`,
        `shader_variants`, `sema`, one at a time): a switch that gains nothing is a
        candidate for removal.
  - [ ] ❓ The card's SR2.CFG ends with two more [Display] sections (`Resolution=1280x800`,
        `Resolution=640x480`, lower-case x: not the game's writing); who wrote them.

## M7 — network (after M6; owner, 2026-10-25)

- [ ] GDI text (moved from M3, 2026-10-31): only the exe's lobby draws
      text through GDI (`TextOutA` and `CreateFontIndirectA` callers all in
      `0x435000`–`0x440400`, the lobby; no DLL imports a text function; no
      census run called one). win32hle draws it with SDL2_ttf, left out of
      the SDL3 build (PCR-18): SDL3_ttf then.
- [ ] LAN and online play: `MUSASHI/MGNetWk.dll`, the exe's Winsock imports
      (`WSOCK32.dll`), the network and lobby screens. Not worked on before
      M6 is done (rules.md #14); until then "no network" natively.

## Final polish (owner, 2026-11-01: the last phase)

- [ ] Question #21's residue: 2D sprites one row higher natively (logo,
      CAR PROFILES: 15 000-34 000 px), race shots at RMSE 0.013-0.032 for
      a 0.01 tolerance (arcade 3/5, champ10_1 3/6).
- [ ] Question #26: the attract ranking screen's mirrored logo (the same
      at 640x480: compare with the oracle).
- [ ] Widescreen details: the race HUD's 16:9 frame, menus at every size.

## Open questions

[study/questions.md](study/questions.md) (#30: one champ10_1 run in nine with the render thread
on diverged at step 21018, not explained).
