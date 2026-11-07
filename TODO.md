# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items of earlier milestones:
study/findings.md § Finished TODO items). Each phase ends on the replay
gates; the hook and run.py are frozen during a phase and re-qualified
(`tests/oracle/qualify.py`) after a change.

## NEXT SESSION — do these first, in order (owner, 2026-11-06, end of the session)

State: HANDOFF.md « Where the session of 2026-11-05 ended » (commits up to c950259).
On the card (sha256 checked): ux0:/sr2_diag.vpk (95b3f08f…, fast hot probe + bench) and
ux0:/sr2.vpk (9ac74289…, release); the bench is `champ10_1` (port/bench/bench.txt). 30 of 50
Game HLE routines. Last benches: arcade run29 14.44 ms a frame (traces/vita_probe_2026-11-05/run29),
champ10_1 champ_run1 25.2 ms (before the five newest routines).

- [x] 1. (2026-11-06: run2 read, 25.73 → 21.72 ms, traces equal; study/vita-optimisation.md « champ10_1 run2 ».
      Per-routine removal: none, each new routine below its run1 cost.) **Read the owner's champ10_1 bench** of sr2_diag 95b3f08f (copy
      `ux0:data/sr2/port/bench/out_champ10_1/runN`, `sr2.log`, `hotprobe.txt` to
      traces/vita_probe_2026-11-06/): `vita_bench.py diff champ_run1 runN --from 1500 --to 24300`
      (traces must be equal), the per-window profile (load windows out: those with
      ReadFile/CreateFileA; the scratchpad aggregation of 2026-11-05 is easy to redo), and each
      new routine's own time against champ_run1: MGameGL 0x1000c700 (+ cce0's c830/c840),
      exe 0x491670, 0x4810b0, 0x454cf0, MGameGL 0x10003a80. A routine is removed only when it
      makes the game slower (rules.md « Game HLE », owner 2026-11-06). Write it in study/vita-optimisation.md and HANDOFF.
- [ ] 2. **The owner's eye**: no flickering with `freeze_lit=1` (on again, with the ban of
      shared sources), the mipmaps' blur with `mip_bias` -1.0 (tune if asked), the textures'
      edges (`uv_clamp`, `ckey_fix`). The menu logo's lines are not explained yet: a
      START+SELECT screenshot of them (ux0:data/sr2/port/screenshots/) is needed.
- [x] 3. (done 2026-11-06 on Linux: d3d_fade_hint, fz_mode 4; champ10_1 « found changed » 1 668 → 30, course 1's
      frozen draws 50 → 117-123 and bytes copied 258 → 127-141 KB a frame (the PC's counts); traces and shots
      equal; the console's measure waits. Left: steps 9000-10999 copy ~170-200 KB with ~52 frozen, not the fades.)
      (2026-11-06, run4: the first lever of the slow courses: the fades take the frozen draws from 170 to
      45-65 a frame and the bytes copied from ~60-100 KB to 200-300 KB, ~3-4 ms; a changed mesh is never
      frozen again, so it lasts after the fades: study/vita-optimisation.md « champ10_1 run4 ».)
      **The scenery freeze in champ10_1**: 1 791 colour-only changes (exe 0x4810b0's fades
      rewrite pre-lit vertex colours), each such mesh drawn one frame with its former colours.
      Lead: 0x4810b0's routine knows the mesh it fades ([[item]]): tell src/dx6 to unfreeze
      that mesh (or never freeze it), as d3d_static_hint does for 0x1000d440. Check with
      champ10_1 on Linux: « found changed » back near 0, shots and trace equal.
- [ ] 4. **Next HLE candidates** from the champ10_1 profile (20 slots left), by measured weight;
      the lit kinds c830/c840 on the GPU (the shader's second term, D14) if core 1 shows.
- [ ] 4a. (2026-11-06: the four done and tested on Linux; on the card (sha256 checked): ux0:/sr2_diag.vpk
      9fd17ba4… (fast hot probe + bench champ10_1) and ux0:/sr2.vpk f8dfbdb9… (release); next: the owner's
      bench run3, `vita_bench.py diff champ_run2 run3`.) **The two lagging courses of champ10_1** (2026-11-06, study/vita-optimisation.md
      « champ10_1 run2 »), in order: exe 0x4810b0 an exact faster loop (3.9-5.5 ms of the steps
      2000-3999); exe 0x4547b0 new HLE with `place_fast` (~1.2 ms); exe 0x454cf0's items but the
      last without the x87/stack emulation, its helpers inline (~1.5-2 ms); exe 0x45d4a0 new HLE
      (0.5-0.9 ms). Then a release bench of champ10_1 (does only the loading lag?).
- [ ] 4c. (2026-11-06: built, src/hal/work.h; `vita_bench.py work RUN`; Linux champ10_1 traces/wk_champ10_1:
      trace and 6/6 shots equal; on the card: ux0:/sr2_diag.vpk 3840a265…; the console's run4 waits) **A work probe for the lagging courses** (2026-11-06, owner: find why course 1, steps
      2000-3999, is slow). Known from run3 (hot windows 7-12 against 20-30): +8.6 ms of guest a frame,
      of which 0x4810b0 +3.4, ~60 % more meshes drawn (200 against 127 draws: the draw chain and
      DrawIndexedPrimitive's front end +1.1, Blt +0.5), the rest a tail. Unknown: how much work a
      frame does (vertices faded, copied, lit) and whether it is memory-bound. The probe:
      (a) per-frame work counters as columns of bench.csv (diagnostics app, no hot probe, so at
      release speed): 0x4810b0 fades and vertices; mesh draws by path (pre-lit, lit, frozen hits,
      « found changed »); DrawIndexedPrimitive calls, vertices, indices, bytes copied (vcopy);
      lit vertices (cce0 by kind); texture uploads and bytes; Blt pixels; 0x452570 entries,
      0x454cf0 / 0x4547b0 items. vita_bench.py fits frame time against them: µs per unit on the
      console, and which counter the slow frames follow.
      (b) cold/hot timing of 0x4810b0, sampled (1 fade in 64): the loop timed as it runs, then the
      same blends again into a scratch buffer (no guest write) and timed: the ratio says how much of
      it is cache misses (prefetch and core 1 help only then).
      Then the choice between 0x4810b0's prefetch, its core-1 move (4b) and cutting the draw chain.
- [ ] 4d. (2026-11-07, run6: study/vita-optimisation.md « champ10_1 run6 ») **The heavy frames left**,
      in order: a hot-probe bench of 347f14a (the sampler's attribution is skewed); course 2's sprite
      pass exact (0x454cf0's items, the projection batched), then its vertex fill on core 1 if no
      core-0 reader and no RNG; `freeze_kb=8192` on the console (146 meshes « without room »);
      4b below; 0x1000d440's lit branch as HLE; course 2's +1.3 ms of step ❓.
- [ ] 4b. **exe 0x4810b0's fade loop to core 1** (rules.md « Game HLE off core 0 »; the pass
      of 2026-11-06, src/hle/README.md « Which core »): the vertex colours made at the draw
      from a snapshot, as `defer_light`; first prove no core-0 reader of them before the draw,
      and weigh it from item 1. Do it with item 3. Every new HLE routine gets the same review.
      Weighed 2026-11-06 (owner: keep the idea): ~2.5-3 ms of core 0 in course 1 (the lit third
      still faded on core 0 before cce0's copy); core 1 has 11-17 ms free. Risks, all picture-only
      (traces stay equal): a core-0 reader not seen by the count (only 0x1000db40's draws were
      counted) sees old colours; the colour sets read a frame late by core 1 (prove them constant,
      or snapshot them: the same memory traffic); the freeze and defer_light interplay (flicker);
      D14 applies (fast builds, shots). Exact prefetch first.
- [ ] 5. **pcrecomp: lighter calls** (B3, study/vita-optimisation.md « B. »; the owner's
      « last »): a lifted call stores and reloads the 8 registers and the flags every time; a
      patch in patches/pcrecomp/ (policy: patches/modification_pc_recomp.md), relift, difftest,
      probe/menus/arcade/SALU traces and gate 1, then the console's bench.
- Done in the session of 2026-11-05/06 (details: study/vita-optimisation.md, HANDOFF): options.txt
  read whole; the slow-frame tail probe (`diag` column, `c` lines, `tail:`); MSAA run28, buffers
  run29; texture edges (`uv_clamp`, `ckey_fix`) and mipmaps (first upload only, `mip_bias`);
  START+SELECT screenshots in the diagnostics app; Game HLE 0x1000db40, 0x46cfc0, 0x45e2f0;
  `freeze_lit` (off, then on with the source ban); the limit at 50 and the five championship
  routines; the check build's per-routine counts.
- Ideas kept, not to do unless asked: the inexact vertex cache (too risky, owner), supersampling,
  Cg shaders compiled on core 2 (study/vita-optimisation.md « vitaGL's levers »).

## M5 — Linux playable

- [x] Sound: DirectSound natively (`src/dx6/dsound.c` on `hal_audio_open`,
      SDL3), effects and the music patch's tracks; only when played, a test
      run has none as the oracle. Validated by ear by the owner 2026-11-01.
- [x] Gamepad: XInput (the target's xinput patch, `src/dx6/xinput.c`),
      the owner's Xbox pad works (2026-11-01).
- [x] Widescreen and resolutions (the target's patches): the render target
      at the game's size, the stretched Blt, the window centred
      (2026-11-01, 1280x720 and 1920x1080 checked by eye).
- [x] Every screen visited natively in play mode: the owner played them on
      2026-11-02, "ça marche bien"; only the multiplayer fails, left to M7.
- [x] The player's keys as window messages in play mode: the owner typed a name in a
      records screen, 2026-11-02.
- [x] The native speed on an idle PC (2026-11-02, load 0.4, i7-1355U, lockstep, GL
      in software): probe 160 steps/s, SALU 119, arcade 137: 2 to 2.7× real time.
      A real GPU and the normal clock not measured.
- [x] MStream (question #19) runs natively with sound on (2026-11-02, `traces/fx_arc`,
      dummy driver): created by MGSound, 57 functions, 231 files read over a race,
      no fault. Which files: not looked at. By ear: not checked.

## Later: M2's leftovers

Deferred by the owner's re-plan (2026-10-26, design.md §7): M2b is closed
and the native host came first. Nothing here is dropped; each item keeps
its context.

- [x] **Indirect-target census** and **import census**: done 2026-10-31
      (study/log/2026-10-31.md). Run time, every module substituted, 25
      runs (the six scenarios, the 19 CAR demos): `study/tools/census.py`
      → `analysis/<module>/icall_targets.txt` (proof icall),
      `imports_used.txt` (the exe: 35 of 156). Static:
      `study/tools/taken.py` → `study/candidates/taken.txt`, 20 gaps left
      (🔶, none reached), and every module's CreateThread starts →
      `thread_starts.txt` (proof thread-start). Not seen: the start-up
      code (item below).
- [x] **Code integrity**: `tests/oracle/integrity.py` on `menus`, `arcade`, `attract`,
      `champ10_1`, the exe and 19 DLLs (2026-11-02): 0 bytes changed in known code; docs/game/runtime.md
      § Code integrity. The first run's alarms were the tool's (pefile skips relocations).
- [x] **Lifted-C hygiene**: gcc and clang warnings, `-O0`, UBSan. Probe and SALU earlier
      (2026-10-26; PCR-11, PCR-12). Attract natively, 2026-11-02: at `-O0` equal (31 701
      steps, 417 s); under UBSan at `-O0` it trapped on `neg` (PCR-31), then equal, 1 001 s
      under load, no trap. Alignment and null checks stay off in the lift (the guest's own).
      UBSan builds run under a memory cap: at `-O1` one `cc1` took 10.6 GB. Attract at `-O2`
      not run (the Vita's default; probe, SALU and menus were).
- [x] The candidates the coverage runs did not reach: read 2026-11-02
      (`study/tools/candidates_read.py` → `study/candidates/reading.txt`, 🔶, 2 547
      starts). Called 92, taken 847, jump-only 235, all lifted. Not lifted, 43, none
      with a direct call, a jump or an aligned word pointing at it: 39 no reference, 2
      inside a function, 2 get-eip. Not seen by this reading: unaligned or computed
      addresses; a native fallback miss would log those.
- [x] **Start-up code**: compared by what it leaves, without changing the oracle
      (`tests/oracle/startstate.py`, docs/game/runtime.md § What start-up leaves,
      2026-11-02): at step 1, of the exe's 411 648 writable words, none differs
      unexplained. Heap and DLL data not compared. The earlier idea (a launcher
      loading the hook before WinMain, a requalification) was not needed for this.
- [x] **Test runs: the clock fixed, the oracle requalified** (2026-11-01/02).
      The virtual clock's frames drifted two ticks each (the gate's spin
      grew quadratically) and loadhold slept 3 000 times a loading screen;
      both fixed in harness.c and sr2hook.c. Requalified: probe and SALU 3
      runs identical (gate 1), every other scenario 2 runs identical, traces
      equal to the old baselines but arcade and champ10_1: there the old
      clock let a catch-up step through now and then (the RNG diverges
      first, at step 14 073 in champ10_1: one drawn frame fewer, one particle
      draw fewer), the new one never does (one step per drawn frame, as
      lockstep means); their baselines rewritten, natively equal. Attract
      3 669-5 933 s under load (was > 7 200).
- [x] Pointers into DLLs in the traces: measured, not changed (2026-11-02,
      `traces/integrity/ptr_probe`, probe at step 1800, one run): of the masked words,
      4 of 2 148 in the exe's data and 0 of 125 in car 0 point into a game DLL. Too few
      to justify a hook change and a requalification; the owner may ask otherwise.
- [x] Modules no scenario executes: `miscdll`'s `CheckKatmai` runs lifted at every
      native start and answers 1 (runtime.md § What start-up leaves); `CheckCab` and
      `CheckUK` have no caller in the exe; `spcArcdll`, `SR2.dll` and `MEvent` are
      never loaded, so nothing runs to compare; MStream ran natively (M5). Level 2 on
      `CheckKatmai` not done: it reads `cpuid`, and Unicorn would answer for its own CPU.
- [x] The 19 `BINDATA/CAR` demos (replay gate 3, CAR half): played by
      CAR PROFILES; the 19 cars are mapped with the full-unlock save
      (docs/game/replays.md § CAR PROFILES, `traces/carpos_all`) and one
      scenario per car is written (`tests/oracle/scenarios/car/`, the save
      put by `#!put`). Done 2026-10-28: two oracle runs per car identical
      → 19 baselines, and **natively all 19 match** (`traces/car_native`,
      ~4 s each). Under Wine with every module substituted (subst.py,
      11 672 functions, `traces/m2_car`): all 19 EQUAL, 2026-10-28.

## M6 — other platforms, and whenever useful

- [ ] **M6: test on other platforms and compare.** Everything so far is
      measured on one PC, Intel Core i7-1355U (13th gen, GenuineIntel, family 6 model 186 stepping 3). The SSE estimates (`rcpss`/`rsqrtps`)
      make the game's state depend on the CPU, so: rerun the oracle and
      the recompiled build on an AMD CPU, on ARM, on another Intel
      generation; compare traces and the SALU gate with this PC's
      baselines (docs/issues.md § State depends on the CPU).
- [ ] (M6) The portable mode (D10, 2026-10-26): our own reproducible
      `rcpss`/`rsqrtss` estimates and transcendentals; its gap to the
      oracle measured (`replay_metrics.py`), not closed. Lead for the
      estimates: R. O'Callahan, "Emulating AMD approximate arithmetic
      instructions on Intel" (2021).

- [ ] (M6) The PS Vita (platform/vita, study/wip.md « PS Vita »; the ideas,
      ranked: study/vita-optimisation.md): a race
      step costs 18.7 ms for a 16.7 ms budget (2026-11-01). Next: a
      per-function profile of the guest on the console, then the hot
      functions (HLE in the portable mode: a design change first); a
      render thread on core 1; the sound (`hal_audio_open` on SceAudio);
      a rebuild since the widescreen change (gfx_gl.c, not built for the
      Vita since).
- [ ] **(M6) Console tests waiting** (owner without time for the Vita, 2026-11-03;
      copy the packages to the card first, `ux0:data/sr2/port/sr2.log` back after each run,
      before the next start overwrites it):
  0. **2026-11-05, the packages with `light_shader` 2 by default on the card** (ux0:/sr2.vpk
     release, ux0:/sr2_diag.vpk hot probe + bench; sha256 checked): (a) sr2_diag as is →
     run23: against run22 (`vita_bench.py diff`): 0x452570's batch and the GPU lighting
     together; sr2.log's `[hal] vsync on, the screen refreshes at … Hz`, and vitaGL's programs
     for the lit draws (`[gfx] program for case 0x2…`, no `did not build`); (b)
     `light_shader=0` in ux0:data/sr2/port/options.txt, sr2_diag again → run24: the GPU
     lighting's cost apart; (c) the release, by eye: the cars' lighting.
  1. ✅ done 2026-11-03 (run7: study/vita-optimisation.md « The console's hot profile »).
     `build/vita_hot_bench/sr2.vpk` (SRCH40002, hot probe + bench, normal accuracy,
     with the stretch fix): arcade alone → `bench/out_arcade/runN` and
     `ux0:data/sr2/port/hotprobe.txt`: the per-function profile after PCR-32/33 (the table
     of 2026-11-03 in study/vita-optimisation.md is an estimate from the old one).
  2. The fast + diagnostics + bench package (`build/vita_fast_diag_bench/sr2.vpk`,
     SRCH20002) rebuilt with the game HLE (src/hle/README.md: 11 routines) and the
     back buffer and texture conversions on the render thread; the play package `build/vita_fast/sr2.vpk`
     alike: arcade → diff with
     `traces/vita_bench_fast/run5` (title 411-576, race 2500-15000): the HLE's gain
     (rules.md « Game HLE »: kept only with one) and the title's frame.
  3. The fast package, played by hand: the title menu's fps (owner: 7 fps), a race;
     sr2.log's `[prof]` lines need the diag package: a hand-played race with it says
     whether the GPU bounds the frame outside lockstep (owner: CPU not always 100 %).
  4. ✅ done 2026-11-03 (run8: the GPU waits 0.45 ms a race frame; study/vita-optimisation.md).
     `build/vita_fast_diag_bench_gpu/sr2.vpk` (SRCH20003, on the card as `ux0:/sr2_gpu_bench.vpk`;
     the same as 2 with vitaGL's profile): arcade alone → the `[vgl]` lines of sr2.log
     every 30 frames, « ms spent waiting for GPU »: whether the GPU bounds the frame.
     Its bench `runN` follows 2's in out_arcade: note which run is which.
  5a. ✅ done 2026-11-03 (run9: title 140 → 36 ms, race 24.6 → 23.0 ms; study/vita-optimisation.md).
      ux0:/sr2_diag.vpk (SRCH90002, 8814c6c: 16 HLE routines, GPU profile) on arcade:
      run9, against run8 (traces/vita_gpu_2026-11-03): the HLE's gain on the race and
      the title (rules.md « Game HLE »: since 2026-11-06 removed only when slower).
  5b. ✅ measured 2026-11-04 (run11: race 22.98 → 22.10 ms, render wait 2.80 → 2.01;
      title 36.2 → 37.3; picture by eye still to report). ux0:/sr2_diag.vpk of 1614a71 (the vertex transform in the shader) on arcade: run10
      against run9 (traces/vita_hle_2026-11-03): render wait and the race frame; the
      picture checked by eye (fast build: shots RMSE ≤ 0.08 % on Linux).
  5c. The packages of 2026-11-04 (owner away; nothing of them run on the console;
      build/vita_pkg/sr2.vpk release, sr2_diag.vpk fast diag bench). Copy both, then:
      - diag on arcade (bench): diff with traces/vita_xform_2026-11-04/run11. The bench
        now runs at the Vita's size (960x544): the title and race are not like for like
        with run11 (640x480); the trace must still be equal. New `[prof]` lines per
        core (core 0 guest/wait, core 1 busy/idle/light).
      - The same with `defer_light=0` in ux0:data/sr2/port/options.txt: the deferred
        lighting's gain on core 0 (and its cost on core 1); then `scratch=0`,
        `shader_variants=0`, `sema=0` one at a time if time allows (each switch's
        gain; a switch that gains nothing is a candidate for removal).
      - release by hand: the title at 724x544 and 960x544 (was 4 fps: the .bg
        composite, now one quad), a race, the sound (new: `sound=0` cuts it), the
        picture by eye (shader per case, sorted draws, lighting on core 1).
      - If a package crashes or shows garbage: set the switches to 0 one by one
        (sound, scratch, native_bg, defer_light, shader_variants, sema) to find which.
  5. build/vita_pkg/sr2.vpk (release) by hand: the title screen after the Title HLE
     and the cleared-Lock fill (2026-11-03; was 159 ms a frame, 145 of them guest).
  6. Still open from before: Options → Device Settings with the pad, the menus « cut ».
- [ ] (M6) The Vita's speed, in the order of study/vita-optimisation.md « Planned
      optimisations » (race measured 2026-11-02: 81 ms a frame, 12 fps):
  - [x] A bench on the console (2026-11-02, vita-optimisation.md A4): `--bench`, a
        scenario in lockstep timed per frame, `vita_bench.py`; `arm_static.py` counts
        the ARM code of hot functions. Linux: probe equal with it on. Console: not run.
  - [x] The `arcade` bench once on the console (2026-11-02, `traces/vita_bench_2026-11-02`,
        owner: one run, the noise not measured): race 2500-15000, gate 25.1 ms (the trace's
        writes still in it), draw 21.8, render wait 0.01; RNG equal to the oracle 11 494 steps.
  - [x] The bench's own writes out of `gate` (1 MB buffers, a `harness` column) and the
        game's own ExitProcess closing it (arcade quits itself before `quit`).
  - [x] The console's controls as an XInput pad (`hal_vita.c`, 2026-11-02).
  - [x] The x87 stack without shifting: PCR-32, exact natively (difftest 378/378;
        probe, menus, SALU with gate 1, arcade equal) and on the console (2026-11-02,
        `traces/vita_bench_pcr32`, arcade 2500-15000): step 12.92 → 4.32 ms, draw 22.23 →
        19.53, frame 35.93 → 24.63 ms; both traces equal over every step. No `*.play`
        left on the card. run1 stopped at step 3012 (a prefix of run2's trace).
  - [x] PCR-33 (2026-11-02): `fp_st_recentre` noinline and cold; the `g_icall_*` ring
        behind `RECOMP_ICALL_RING`, off on the Vita (`-DRECOMP_NO_ICALL_TRACE`). Exact:
        difftest 378/378; Linux with the Vita's options (`build/linux_vitadef`) probe,
        menus, SALU (gate 1), arcade equal (`traces/pcr33_*`). ARM, 15 hottest
        (`arm_static.py`): 30 136 → 26 673 instructions (21 932 before PCR-32), icall
        216 → 0, memmove 2.
  - [x] PCR-33 on the console (2026-11-02, `traces/vita_bench_pcr33/run4` against
        `vita_bench_pcr32/run3`, race 2500-15000): gate 4.32 → 4.24, draw 19.53 → 19.09,
        frame 24.63 → 24.12 ms (×0.979); traces equal. A small gain.
  - [ ] **The title screen at ~6 fps** (owner: "7 fps"): bench steps 411-576, draw 156 ms
        a frame. Cause read (native ddrec, steps 420-422): each frame Clear, Lock the back
        buffer (a GPU readback, a wait for the render thread), the background put back,
        Unlock (converted, uploaded), then the draws. Fixed in src/dx6/d3d.c (2026-11-02):
        a Lock right after a whole colour clear fills with the clear colour; an Unlock
        equal to the last one draws the last upload again (`hal_gfx_write(NULL)`). Same
        bytes: title shots 415-1500 0 px differ, probe, menus, SALU (gate 1), arcade equal
        with their shots. On the card: `ux0:/sr2_bench_ctrl_titre.vpk` (→ run5, diff with
        run4 from 0 to 2500) and `ux0:/sr2_ctrl_titre.vpk`.
        Console (2026-11-03, `traces/vita_bench_fast/run5` against `vita_bench_pcr33/run4`,
        steps 411-576): the render wait 23.2 → 0 ms, but draw 156 → 137 ms: run5 is at
        960x544 (run4 640x480), where the widescreen title is a stretched Blt
        (`src/dx6/dx6.c` `stretch()`), and it did a 64-bit division per pixel, a library
        call on 32-bit ARM. Now the per-column positions are computed once a call: the same
        integer arithmetic, 3 000 random cases (852x480 and 640x480 → 960x544, 16 and 32
        bit) byte-equal to the old one. Console: not run yet.
  - [ ] Controls (owner, 2026-11-02): the stick turns the car only lightly on the Vita
        (owner: "vraiment un mouvement léger"), more direct with the PC's pad. Read:
        `0x444500` takes MGInput's actions 4/5 (0..10000) to ±127 at `+0x54` with the
        player's calibration, no ramp 🔶. ❓ the stick's travel: `sr2.log` now notes the
        left stick x seen (`[pad]`). Done (not run on the console): the d-pad steers at
        full lock, the right stick's y an analog accelerator / brake (`hal_vita.c`).
        Console (2026-11-03, play package's sr2.log): `left stick x seen 0..255`: the
        full travel reaches the game, so the light steering is not the stick's range.
  - [ ] **vitaGL pass** (owner, 2026-11-02): the bottleneck at 16:9; menus sometimes cut
        on the Vita.
    - [x] `scripts/setup_vita.py`: vitaGL, vitaShaRK, SceShaccCgExt, math-neon at pinned
          commits (daytona's), built with this project's flags into `extern/vitagl/install`;
          the Makefile links it when present.
    - [x] gfx_gl.c's state cache: each draw sets only what changed (vitaGL's glUseProgram
          dirtied every uniform: two uniform buffers reserved and copied per draw). Same
          picture: 44 shots of probe, menus, SALU, arcade and the title 0 px differ.
    - [ ] On the console: the normal package (`build/vita`) and the diagnostics one
          (`build/vita_diag`) at 16:9: its `[prof]` lines (cpu waits on the gpu, draw,
          swap) say whether the GPU or the CPU bounds the frame there. Bench run5
          (2026-11-03, 960x544, race 2500-15000): frame 24.98 ms against run4's 24.12 at
          640x480, traces equal; the game waits for the render thread 0.03 ms a frame,
          so in lockstep the CPU bounds it. Owner, playing: the CPU no longer always at
          100 %, the GPU looks like the limit: ❓ the `[prof]` lines of a played race
          (the play package's log has none; the diag package's sr2.log does).
    - [ ] The menus cut on the Vita: not reproduced; ❓ vitaGL's vertex pool
          (`vglSetVertexBufferSize`, 8 MB) or the scissor. A photo of the screen, and
          sr2.log, would tell which.
    - [ ] Vertices: vitaGL copies a client array once per draw when the attributes are
          interleaved (custom_shaders.c `is_packed`); left as is.
    - [x] Sorting draws by texture (owner: "dès maintenant pour tester"), behind
          `--fast-inaccuracy` only: runs of opaque draws (no blend, z test LESS/LEQUAL,
          z write) held and drawn sorted by texture. Linux: state equal (menus, arcade,
          SALU), pictures changed by at most 45 px of 307 200 (RMSE ≤ 0.002, race shots),
          menus 0 px. Package `build/vita_fast` (SRCH80002). Console: not run.
    - [x] The Vita at its screen's size (owner): 960x544 (16:9) or 724x544 (4:3), only
          those to choose (platform/vita/resolution.c: the patch's size tables rewritten in
          guest memory, SR2.CFG's Resolution set to 960X544 when it is neither). Tested on
          the target's file bytes (scratch test); console: not run.
    - [x] **Options → Device Settings crashed the game** (owner, 2026-11-02; on Linux
          too, never in a scenario before): Options.dll's patch code returns to the
          original code by `lea eax, [ebx + 0x3cd6]; jmp eax` (0x1015192c), an address no
          seed had: a fallback miss, then a jump into nowhere. `study/tools/patch_sites.py`
          now seeds such base-relative targets (only 0x10003cd6 was new, of the 11
          modules). Linux, the Vita's options: no miss, the trace equal to the oracle's
          over the scenario (Options → Device Settings → RETURN, `traces/device_*`), menus
          equal. With a pad (the Vita): not run.
    - [ ] On the console: `ux0:/sr2_fast.vpk` (SRCH80002, to play) and
          `ux0:/sr2_fast_diag_bench.vpk` (SRCH20002, replays `arcade` alone → `out_arcade/run5`,
          its `[prof]` lines in sr2.log). Not run.
    - [ ] ❓ The card's SR2.CFG ends with two more [Display] sections (`Resolution=1280x800`,
          `Resolution=640x480`, lower-case x: not the game's writing); who wrote them.
  - [ ] Indirect calls: a binary search of ~11 000 entries, then each DLL's table, per
        call; a va → function cache (flushed on DLL load and unload), after measuring
        how many indirect calls a frame makes.
  - [ ] `0x478390` natively, 28.75 % of all time, then its family: design change
        first (docs/design.md: HLE of game code).
  - [ ] The drawing code that can leave the game's thread: `0x452570`, `0x46cfc0`
        (4.8 ms, dropped equal on SALU and arcade): what they read, per frame;
        why `0x47bed0` diverges; `MGameGL:0x1000db40` dropped in the race only.
  - [ ] Code layout from the hot list; MGInput; float x87 only if these fall short.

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
