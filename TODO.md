# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change.

## NOW — the readable layer (owner, 2026-11-09; D15, docs/readable-layer.md §5)

1. ~~src/hle split by subsystem; registry filled; `tools/hle/gen_registry.py`
   (game_hle.h's lists, README tables, CI); specs in docs/game/hle/~~ (2026-11-09).
2. Names of the 33 routines in `analysis/<module>/symbols.toml` (✅: the check is
   the proof of what each computes), then the registry's `name`.
3. Naming variables and fields from proof (owner, 2026-11-09: « the variable a is
   the speed », when it can be shown): the method, docs/readable-layer.md §4.
4. `hle_common.h` split (machine helpers / dispatch and check): optional, no
   change to the objects.
5. Structs (§5 step 2): `analysis/<module>/structs.toml`, `tools/structs/gen_types.py`
   → `src/game/types.h`: the node, triangle, vertex, the matrix at 0x54de20.
6. Kernels, leaves first (§5 step 3).

## NEXT SESSION — the PS Vita's speed (2026-11-07)

State: HANDOFF.md « Where the last session ended ». On the card (sha256 checked): ux0:/sr2.vpk
(ab5c9fe5…, release, fast) and ux0:/sr2_diag.vpk (3785a10d…, fast, light prof probe,
bench + work counters), both of 2c365ce; the bench is `champ10_1`. 33 of 80 Game HLE
routines. Last bench: champ10_1 run6 18.35 ms a frame, 42.9 % over 16.67 ms
(traces/vita_probe_2026-11-07); course 1 (steps 2000-3999) ~20 ms, course 2
(16000-22999) 21-23.6 ms.

- [ ] 1. **Read the owner's champ10_1 run7** (sr2_diag 3785a10d): copy
      `ux0:data/sr2/port/bench/out_champ10_1/runN` and `sr2.log` to
      traces/vita_probe_2026-11-07/; `vita_bench.py diff champ_run6 runN --from 1500 --to 24300`
      (traces equal), `vita_bench.py work runN`. What to read: `freeze_kb` 8 MB (the
      [freeze] lines' « without room », 146 in run6, and KB copied from step ~10 800 on);
      0x1000d440's lit branches (lit meshes: run6's `mesh_lit` was counted twice).
- [ ] 2. **A hot-probe bench of the current build** (`build_vita.py --hotprobe
      --fast-inaccuracy --bench`): per-function own time and calls in the slow frames
      (`hot_spikes.py`). It also settles MGameD3D 0x10005dd0: 1.64 ms a frame in run6's
      sampler, 0.20 ms own in run3's hot probe ❓ (study/vita-optimisation.md « champ10_1 run6 »).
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

## Not decided yet

- (decided 2026-10-25) D9: pcrecomp stays the lifter, with our patches.
- (decided 2026-10-25) The SSE estimates' half of D10: the recording
  CPU's estimates bit for bit (docs/game/x87.md), now the parity mode.
- (decided 2026-10-26) D10's two modes, parity and portable; the libm
  risk; D12's limit on constrained 32-bit address spaces.
