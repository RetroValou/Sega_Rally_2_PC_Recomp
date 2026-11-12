# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change.

## NEXT, in order (owner, 2026-11-09 night)

1. ~~The console bench of the async log~~ (run12: peaks 23 → 6, the race's edges). A release
   package with it (the release prints the freeze's lines too).
2. ~~The check build's stall on champ10_1~~: the terrain natives' double run changed the game
   (trace from step 2233); they are HLE_TRACE_ONLY in the check (src/hle/hle_dispatch.h).
3. **Heavy maps, lever 1: exe 0x4810b0's fades on core 1** (colours made at the draw from the fade's
   parameters, the frozen meshes' colour copies gone; core-0 readers flush first): ~2.5-3 ms on
   champ10_1's race 1 (study/vita-optimisation.md « Why champ10_1's first race is heavier »).
4. **Heavy maps, lever 4: course 2's sprite pass**: ~~stage A~~ (the 3D device's methods native,
   2026-11-09: PC incl a call 0.211 → 0.143 ms). Stage B put off: 79 % of the items are drawn
   (champ10_1: 1.38 M items, 16 % out at the distance test, 5 % at depth or visibility), so a fast
   path must make whole drawn items, and the check compares the 8 x87 slots, the 8 xmm and the
   frame window [sp-0x30, sp+0x10): the items but the last would have to leave every slot as its
   last writer did. Worth it only if the console shows the pass still heavy after stage A.
5. **A native draw (D14) for the sprite pass, the strip and the grid passes**: their vertices made
   on core 1 from a snapshot of their items, core 0 keeping the bridges and the state calls
   (study/graphics-vs-logic.md « Every Game HLE routine and kernel: which core »): the one way left
   to move more drawing off core 0 without a frame of latency. **The sprite pass done (2026-11-10,
   docs/game/hle/exe/sprites.md « The native draw »; its gain on the console to measure: run13 had
   it at 2.5 ms a call, 3.1 ms a frame in its busiest window).** Left: the strip (0x425170: the
   height clamp stays on core 0) and the grid passes (0x454500, 0x4547b0), through d3d_draw_gen.
   Also: 0x1000cf30's colours on core 1 (they depend on the face: a hand-over of their own).
6. **Then: the graphics functions as HLE, to move them off core 0** (owner): from
   study/graphics-vs-logic.md's frame-side list, those proven graphics only (effects probe + drop
   runs, pass 2), rewritten and moved to core 1 or 2.
7. Later (owner): heavy maps' lever 2 (cheaper draws in src/dx6: state and matrices reused, draws of
   one state merged) and lever 3 (more frozen: lit meshes refused on probation, the store recycled);
   the frame pacing (catch-up) rewrite; pcrecomp's lighter calls (B3).

## NOW — the scene list off core 0 (owner, 2026-11-11), fast builds only (D14)

Estimates from run17's hot probe (champ10_1, core 0 a frame) 🔶: 0x452570 4.8 % race 1 dense
(~0.9 ms), 7.9 % race 2 (~1.7 ms); 0x46d240 + 0x1000fa80 ~0.7 % / ~2 %. Expected: ~0.9 ms race 1,
~1.9 ms race 2. The picture stays one frame late (gfx_thread.c), no more: nothing here adds a frame.
1. ~~**A worker on core 2** (hal_aux_post: the Vita's pthreads are on core 2, a kernel semaphore;
   Linux a thread and sem_t)~~ (52e00fc). Its load on the console: to measure (core 2 holds the sound, the sampler, vitaGL's GC).
2. ~~**The scene list's verdicts a frame early on core 2** (`vis_defer`)~~ (52e00fc: 0 missed, ~99 % of a race's frames): frame N's matrix, planes and
   spheres snapshotted, each sphere tested with its radius grown by a + b|v| (v its view-space centre);
   at frame N+1 core 0 takes them when the camera moved less than a and b allow (A = R⁻¹R', c: |A−I|
   ≤ b, |c| ≤ a), the planes and distances unchanged, else the exact batch; an entry changed since
   the snapshot is tested exactly. Not simplified: on core 2 the test's cost no longer counts, while
   each quad kept too many costs core 0. Checked by `vis_defer_verify` (exact computed too: misses
   must be 0), traces identical, gate 1, shots.
3. ~~**0x46d240's quads drawn natively on core 1**~~ (D14, `native_quads`, 2026-11-11): the depth tests
   (lane 2 only) stay on core 0, the vertices are made on core 1; quads_verify 0 differ.
   Console run18 (b935330 with PCR-42): 17.96 → 14.73 ms a frame; to separate vis_defer: a run with
   `vis_defer=0`; arcade not run yet.
3b. **To see (owner, 2026-11-11): vis_defer's own share on the console** (it stays on): a run of
   champ10_1 with `vis_defer=0`, the rest as run18. run18's hot probe gives ~0.2 ms (race 1) and
   ~0.7 ms (race 2) for the scene list 🔶; below ~0.2 ms everywhere it would not be worth its
   picture risk.
3c. **Idea kept, for later (owner): the comparison with the snapshot on core 2 too**
   (`vis_defer_c2`): core 2 reads the live list (relaxed atomic reads, nothing written in guest
   memory) and makes the whole verdict table in a host buffer; core 0 copies ~6 KB instead of
   reading the 1 420 entries and the snapshot (~70 KB). The price: an entry changed after core
   2's read keeps a verdict one frame old (picture only; a torn or reordered read the same).
   vis_defer_verify counts the misses; on only if they are none or rare. Est. ~0.4-0.6 ms 🔶.
4. The grid passes are already native (0x454500, step 2b, `native_grid`; 0x4547b0 draws nothing).
   Left: the strip's vertices (0x425170, ~0.05 ms at most: its clamp and visibility stay on core 0).
Enhancement hooks (owner, 2026-11-11; fast builds, off by default, picture only): `draw_far` (the
scenery's far distances, 86ccf8c), `lod_far`, `lod_bias`, `view_far` (the cars, exe 0x44c430). Left:
the fog's end and the far plane for draw_far; a shot that shows the cars' options.
Ideas noted (owner, 2026-11-11), first notes: objects drawn farther (the far distance argument of
0x10003e30's callers; the fog end and the far plane decide what shows: to measure) and a more
detailed model farther (cars' s_/m_/l_/r_ .mdl, the table 0x4bc398 read by 0x44bba0, 🔶 from the
patcher's notes: an `lod_force` run first, traces and gate 1, the car code being near the
physics). Both enhancements: off by default, never in exact builds; on the Vita they cost draws.

## TODO — the Vita's scratch path crashes the GPU (2026-11-11 night; scratch off by default)

`scratch=1` (vertices and indices written straight into vitaGL's scratch pool, drawn through
vglBufferData) crashes the GPU in release builds at championship race 1's first frames, every time
(dumps/vita/*GPUCRASH*, their sr2.log). Off by default now (owner): draws go as client arrays,
vitaGL copies them (~0.5-1.5 ms a frame on core 1, estimated, not measured), and the draw merge does
not run (it needs that memory). Known: crashes with `merge_draws=0`, with `arena=0`, and with the
lit normals on their own buffer object (15d5dd2, reverted: its client-path half broke the 3D
polygons with `scratch=0`, owner); does not crash with `scratch=0`. The diagnostics
benches of the same code did not crash (lockstep, champ10_1). Ruled out: the merged draws' size and
index bounds, the race's 87 texture uploads, the vertex layout cache. Leads: the scratch memory's
life against the GPU's lag (2 display buffers: a pool slice reused two frames later; acgc-vita-eplus
keeps 3 slots for the same pattern), vitaGL's packed-stream rule for every mapped draw, release-only
(LTO, timing) behaviour; a diagnostics build played (not benched) to the race, then `buffers=3`.
The mapped path still puts the lit normals after the vertices in one packed stream (wrong normals,
reads past the draw): before turning scratch back on, interleave them as the client path does since
2026-11-12 (gfx_gl.c draw_now, 48-byte lit vertices).

## NEXT — after run22: core 1 binds again (2026-11-11; study/vita-optimisation.md « run22 »)

Proposals, ranked; none started; each 🔶 until a bench. Exact = the same picture by construction.
1. ~~Confirm the merge's uncached reads~~: `merge_draws=0` removes the wait (owner, in play).
2. ~~The merge without reading the scratch pool~~ (done: the arena, indices only; console bench to
   run, champ10_1 against run20/run22).
3. **Name core 1's 6-9 ms**: laps for fz_raw, fd_apply, d3d_draw_gen, the texture jobs and the
   flushes outside a draw (diagnostics only).
4. **GPU-lit draws held and sorted like the others** (their `hal_light` copied into the held entry),
   their light uniforms set only when the light changes (exact).
5. **Frozen draws in GPU memory once** (exact): a frozen mesh's `hal_vertex` array kept in a static
   vitaGL buffer, not copied again each frame (draw_frozen is 70-80 % of a race's draws); merged runs
   then rewrite indices only (u32 into one arena).
6. **copy_all in NEON** (exact, moves only): the 32-byte guest vertex to the 36-byte `hal_vertex`, four
   vertices a loop, 16-byte stores into the uncached pool (core 1's xform 2.5-4.7 ms a frame).
7. Core 0, the race's big frames (more draws): fz_decide by the draw's place in the frame (no hash
   probe), the scene list's snapshot comparison in NEON (exe 0x452570, integer compares), MGInput's
   actions natively, 0x45d4a0 (race 2) for the readable layer. NEON on the game's own x87 math is
   fast-inaccuracy only (no f64 lanes on the Cortex-A9).
8. Before race 1's start: why the four-vertex faces' models (0x1000cf30) are never frozen (243 draws,
   240 KB copied a frame).

## NEXT — the slow frames' plan (2026-11-11; run17: 19.05 -> 17.96 ms, steps 1-2)

study/vita-optimisation.md « Steps 1 and 2 », « Step 2b », « run17 ». In order:
1. **Step 3 (now): pcrecomp's lighter calls (B3)**, study/vita-optimisation-early.md « B. »: a lifted
   call writes the eight registers and the flags out and reads them back; the bulk of core 0 is
   still lifted code (~45 % of its instructions, PC count of oi4). A patch in patches/pcrecomp/.
2. A console bench of c5cb76d (on the card: 2b's grid pass, the freeze's sync), champ10_1 and arcade.
3. Ideas kept, not started (each exact unless said):
   - MGInput's actions natively (0x100078b0, 0x10007106, 0x100056c0): ~165 action queries a frame,
     ~1.5 % of core 0 on the console (run16), 5.5 % of the PC's instructions; plain integer code.
   - src/dx6: draws of one state merged, states and matrices not sent again (~200 draws a frame,
     ~17 µs each with the diagnostics' probes; picture unchanged). The ending's ceremony (410 draws,
     dx6 4.6 ms) gains most.
   - MGameGL +0x70 (0x1000e710 and its builders) as a Game HLE routine for its other callers
     (exe 0x456f90, 0x46c210: ~44 a frame in champ10_1's second race).
   - `gl_method_at`'s cost per call (MGameGL/device.c), now on the scene walk's path.
   - Fewer far objects drawn (level of detail, wholly fogged objects): a picture change, the
     owner's call (taken out once, « The plan from here »).
   - The strip 0x425170's vertices on core 1: ~0.05 ms at most (the clamp and the visibility stay).
4. ~~Study: why the game logic reads the visibility verdicts~~ (2026-11-11): **it does not**
   (analysis/exe/visibility_logic.md: forced « visible », the traces stay identical; the strip's
   +0xf8 test is the visibility the logic sees). Follow-ups, picture only, fast builds: the scene
   list's verdicts a frame early on another core from a snapshot (radius inflated by a frame of
   camera motion), or a cheaper test that never culls what the exact one keeps; weigh against
   the draws a looser test adds (src/dx6's ~17 µs a draw with the probes).
5. Step 3's rest: the registers a direct call writes and reads limited to the callee's (a lifter
   analysis, leaves first).

## NOW — the readable layer (owner, 2026-11-09; D15, docs/readable-layer.md §5)

1. Kernels, leaves first: the matrix and `0x477700` done (2026-11-09); next `0x478390`
   and `0x4785a0`. Each: spec, structs and names, kernel, shim calling it, check,
   registry, HANDOFF (rules.md « Readable layer » 6).
   Then, for speed (a kernel alone computes what its shim did, so gains nothing):
   a. their caller rewritten to call the kernels directly, without the shims' stack,
      x87 and flag emulation (exact);
   b. in the fast builds, the frame slots no caller reads no longer written
      (behind --fast-inaccuracy, once proved unread);
   c. batches / NEON where a loop calls the same kernel many times;
   d. another core last (rules.md « Readable layer » 7; the terrain's answers are read
      at once, so it is not a candidate).
   After a: a Vita bench package for the owner (champ10_1); the console decides.
2. The trace-relation tool of readable-layer.md §4a, when the first field needs it.
3. The car and the scene list's structs, when a kernel needs them.

- [ ] **The check build stalls on champ10_1 at frame 5958** (race 1's end, the next stage's
      load; run.py's 300 s without a step), with HEAD's fade.c as with the kernels (traces/kbc_,
      kfc_champ10_1, 2026-11-09); hc7_champ10_1 (2026-11-06) ran to the end. The fast build runs
      it whole. Bisect the commits since (the terrain's natives first, whose check is known to
      differ).

## NEXT SESSION — the PS Vita's speed (2026-11-07)

State and what is on the card: HANDOFF.md. Last bench: champ10_1 run6 18.35 ms a
frame, 42.9 % over 16.67 ms; course 1 (steps 2000-3999) ~20 ms, course 2
(16000-22999) 21-23.6 ms.

- [ ] 2. **A hot-probe bench of the current build** (`build_vita.py --hotprobe
      --fast-inaccuracy --bench`): per-function own time and calls in the slow frames
      (`hot_spikes.py`). It also settles MGameD3D 0x10005dd0: 1.64 ms a frame in run6's
      sampler, 0.20 ms own in run3's hot probe ❓ (study/vita-optimisation.md « champ10_1 run6 »).
      Run it with `SR2HP_SPIKE_US=25000` too: the first race's 29 isolated peaks (+12 ms, the
      same steps every run) call the same functions as their neighbours, so they are host work
      on core 0; the `h` lines say which (study/vita-optimisation.md « champ10_1's first race »).
- [ ] 3. **The heavy frames left** (study/vita-optimisation.md « champ10_1 run6 »), in order:
  - [ ] a. Course 2's sprite pass, exact on core 0: exe 0x454cf0's items but the last
        without the x87/stack emulation; MGameGL 0x10003a80/0x10003a88's projection batched
        (NEON where the operations are SSE float, `rcpss`'s table reproduced). Then its
        vertex fill on core 1 only if no core-0 reader, the draw counter as the lifted
        code leaves it, and no RNG drawn in the pass.
  - [ ] b. exe 0x4810b0's fade loop to core 1 (rules.md « Game HLE off core 0 »;
        src/hle/README.md « Which core »): the pre-lit two thirds at the draw from a
        snapshot, as `defer_light`; the lit third stays (0x1000cce0 copies the colours).
        First prove no core-0 reader before the draw. Risks, picture-only: a reader not
        counted, the colour sets read a frame late, the freeze and defer_light together
        (flicker). Or the loop in NEON integers (d × t's mantissa exact in 64 bits, the
        rounding to even), exact by construction.
  - [ ] c. The freeze's store recycled: frozen copies not drawn for N frames given back,
        a mesh refused for room tried again later instead of copied for good; the lit
        sources' ban by mesh rather than by address.
  - [ ] d. Course 2's step, +1.3 ms a frame ❓: which function (item 2).
- [ ] 4. **pcrecomp: lighter calls** (B3, study/vita-optimisation-early.md « B. »; the owner's
      « last »): a lifted call stores and reloads the 8 registers and the flags every time; a
      patch in patches/pcrecomp/ (policy: patches/modification_pc_recomp.md), relift, difftest,
      probe/menus/arcade/SALU traces and gate 1, then the console's bench.
- [ ] 5. **A release bench of champ10_1**: the diagnostics app is all that was measured;
      does only the loading lag in the release?
- Ideas kept, not to do unless asked: the inexact vertex cache (too risky, owner),
  supersampling, Cg shaders compiled on core 2 (study/vita-optimisation.md « vitaGL's
  levers »), ~~the lit kinds c830/c840 on the GPU~~ (done 2026-11-11, with c810).

## M6 — other platforms

- [ ] **Test on other platforms and compare.** Everything so far is
      measured on one PC, Intel Core i7-1355U (13th gen, GenuineIntel, family 6 model 186 stepping 3). The SSE estimates (`rcpss`/`rsqrtps`)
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
  - [ ] The owner's eye: no flickering with `freeze_lit=1` (on, with the ban of shared
        sources), the mipmaps' blur with `mip_bias` -1.0 (tune if asked), the textures'
        edges (`uv_clamp`, `ckey_fix`).
  - [ ] The menu logo's lines: not explained; a START+SELECT screenshot
        (ux0:data/sr2/port/screenshots/) is needed.
  - [ ] SELECT GAME / SELECT CAR titles cut at the top at 720x540 (owner); not
        reproduced on Linux; a screenshot and sr2.log would tell (vitaGL's vertex pool,
        the scissor, the render target's width ❓).
  - [ ] Options → Device Settings with the console's pad (fixed on Linux, 2026-11-02:
        the patch's base-relative jump seeded); not run on the console.
  - [ ] Each options.txt switch's gain on the console (`defer_light`, `scratch`,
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

[study/questions.md](study/questions.md).
