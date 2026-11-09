# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change.

## NEXT, in order (review of 2026-11-09 evening; HANDOFF.md)

1. The owner's console bench of sr2_diag 5bbb73cb (sr2.log from core 2): are race 1's isolated peaks
   gone? Then a release package with it (the release prints the freeze's lines too).
2. The check build's stall on champ10_1 at frame 5958 (below): bisect; championship code cannot be
   validated by a check until it is fixed.
3. exe 0x4810b0's pre-lit fades on core 1 (mesh_color_fade at the draw; TODO « NEXT SESSION » 3b),
   ~1 ms in race 1's dense section.
4. **The frame pacing (owner, 2026-11-09: « rewrite the catch-up, the base game's is badly made »).**
   The gate exe 0x4287f0 (docs/game/runtime.md « Frame loop »): busy spin on the clock (0x4287a0,
   15 M calls in three race runs), no debt kept (`last = now`), 1-2-1-2 steps when frames take
   17-20 ms, up to 4 undrawn steps in a row. Design first (docs/design.md, a new decision: pacing is
   state, so a new policy is an enhancement, off by default, never in lockstep runs): a steady
   cadence (60, else 30 with vblank on the Vita) from a cost average and a capped debt, sleeping, not
   spinning. Lead: the policy in the harness's clock (game_clock already decides the gate's steps)
   with the gate's own code lifted; an HLE of the gate only if it shows a cost of its own.
5. Graphics against logic, pass 2 (study/graphics-vs-logic.md): effects and drop runs on the
   frame-side roots, 0x47bed0's subtree split.
6. Course 2's sprite pass (NEXT SESSION 3a). pcrecomp's lighter calls (B3) put off by the owner.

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
  levers »), the lit kinds c830/c840 on the GPU (the shader's second term, D14).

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
