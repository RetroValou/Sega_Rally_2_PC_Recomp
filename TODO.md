# TODO — what remains, in order

State at 2026-10-26. The plan is design.md §7 (re-planned and validated by
the owner 2026-10-25: M0b closed as "enough for M1", M2 split into M2a/M2b,
D12 for module bases); the context of each item is in HANDOFF.md, the task
in progress in study/wip.md. Tick an item in the commit that finishes it.
Each phase ends on the replay gates; the hook and run.py are frozen during
a phase and re-qualified (`tests/oracle/qualify.py`) after a change.

## Phase 0 — close M0b (done 2026-10-25)

Done in M0b: function card; x87 study; pcrecomp evaluation, level 1 against
Unicorn and the CPU (7 pcrecomp patches); function catalog with proofs
(exception tables, vtables, direct calls, execution); CRT tagging; noise
map; progress report; level 0 on the exe; run.py and the hook hardened
(lock, `--stop`, stall detection, clean starts); runs in parallel slots;
the ddraw recorder deterministic (two records identical).

- [x] Collect the running results: `study/tools/cover.py` (67 of the 521
      candidates run: 23 in probe, 56 in SALU, 36 in attract → catalog
      2 989 verified, 454 candidates; then 2 921 / 522 once `ran` stopped
      counting as a proof alone), the attract-mode reference run.
- [x] The 12 ADV demos as one scenario with a baseline
      (`tests/oracle/scenarios/attract.txt`, two runs identical).
- [x] `tests/oracle/qualify.py`: the whole re-qualification (3× probe,
      3× SALU, gate 1, identical traces) and the baseline rewrite in one
      command; its runs in parallel.
- [x] Freeze the hook (format v5), re-qualify (passed 2026-10-25,
      baselines rewritten).
- [x] Commit, with the attract baseline.

## M1 — one lifted function inside the running game (done 2026-10-25)

- [x] Hook directive `substitute <addr>` (trace format v6): sr2sub.dll
      (`tests/oracle/sub`), registers, private stack, x87 stack and XMM
      handed over; `tests/oracle/subst.py` runs and checks it.
- [x] A checkpoint per step in the baselines (`expected/*.steps`) and an
      early stop at the first difference (`run.py --early-stop`).
- [x] First function: the RNG `0x46b5f0`; then the helpers `0x46b560`
      (atan2), `0x46b5a0` (rcp), `0x46b770` (rsqrt normalisation: question
      #15 answered, the CPU's estimate is needed: PCR-8), the rotations
      `0x4797b0`/`0x479850`/`0x4798f0`: each equal on probe, all seven
      together on probe and on SALU (gate 1 met, 341 525 calls).
- [x] Re-qualify the oracle with hook v6 (passed 2026-10-25, baselines
      rewritten).
- [x] Calls from lifted code into real code (our GCC bridge, pcrecomp's
      hybrid rules): unlifted callees, imports, calls through pointers;
      reentrant.
- [x] Automatic bisection over sets of substituted functions
      (`tests/oracle/bisect.py`).
- [x] D9 decided by the owner (2026-10-25): pcrecomp stays the lifter.

## M2a — the whole exe lifted, inside the original process (done 2026-10-26; open items moved to « Plus tard »)

- [x] Substitute every function of the exe (the exe stays at `0x400000`);
      level 3 of the progress report written by the runs. 2026-10-26:
      probe, SALU and attract equal with all 2 930 installed; 1 060
      functions at level 3.
- [x] **Jump tables with bounds** exported from pcrecomp →
      `analysis/exe/jumptables.txt`, with a level 0 check; **byte
      classification** of the code sections. Jump tables done 2026-10-26
      (`study/tools/jumptables.py`): 135 tables (258 lifted switches, the
      rest duplicates), every entry read from the exe is a case of the
      lifted switch (no gap); 34 sizes overestimated by the bound
      heuristic. Byte classification done (`study/tools/byteclass.py`,
      `analysis/exe/byteclass.txt`): .text is 75.1 % verified functions,
      20.7 % candidate functions (not substituted: the next thing to prove
      or drop; the largest, 0x407c20, 36 KB, pcrecomp only), 0.4 % jump
      tables, 3.4 % padding, 0.4 % unknown (43 ranges of 16+ bytes).
- [x] probe, SALU and the 12 ADV demos equal the oracle (2026-10-26,
      every verified exe function substituted).

## M2b — the DLLs lifted, inside the original process (closed 2026-10-26, the rest in « Plus tard »)

- [x] **D12**: a pcrecomp patch writing relocated addresses as
      `BASE_<module> + offset`; the hook fills `BASE_<module>` at load
      (PCR-13, with get-EIP).
- [x] The bridge thread-safe (MUSASHI is entered from COM's and Wine's
      threads), 2026-10-26.
- [x] **Catalog, vtables and level 0 for the 31 DLLs** (2026-10-26):
      `catalog.py --module` (proofs: both tools, exception tables,
      exports, direct calls, vtables; get-EIP targets left out),
      `vtables.py --module`, `level0.py --all-modules` (32 pass).
      Seeds from the DLLs' exception tables: only where crt_tag.py made
      them (ReplayGallery's 45).
- [x] Screen DLLs shortest first, then the MUSASHI servers; same gates.
      probe, SALU (gate 1) and attract with all of them: equal
      (2026-10-26), also with the extended catalogs (11 672 functions);
      menus equal too. Recorded by the owner: arcade, champ10_1
      (baselines written 2026-10-26).
- [x] Level 2 tool (2026-10-26, tests/emu/): `capture` / `capture @list`
      in the hook, the original under Unicorn, every module's lift
      natively on Linux x86-64, compared. probe: 511 of 711 exe functions
      pass, 0 fail, 200 not pure.
- [x] Level 2 over SALU, menus, arcade, champ10_1 (the race code): 0
      fail; 1029 distinct exe functions pass.
- [x] Level 2 for DLL functions as capture targets (2026-10-26): probe,
      1 803 functions (exe and DLLs), 960 pass, 0 fail.
- [x] Level 2 with every module's functions over SALU, menus, arcade,
      champ10_1 (2026-10-26): 0 fail; 1 038 exe and 1 211 DLL functions
      pass (champ10_1's capture stall was two hook bugs, fixed).
- [x] Requalification after the hook changes (2026-10-26, hook
      `db6ec895…`; arcade and champ10_1 baselines written).

## Plus tard (après le spike M3)

Deferred by the owner's re-plan (2026-10-26, design.md §7): M2b is closed
and the native host comes first. Nothing here is dropped; each item keeps
its context.

- [ ] **Indirect-target census** (static): every function whose address is
      taken → a file of analysis/exe/ (to write); the function table holds
      them all. **Indirect-call sampling** (oracle) checks it covers what
      runs: started 2026-10-25, sr2sub.dll logs every call through a
      pointer to exe code with no lifted body (`fallbacks.txt`, call vs
      jump), `study/tools/icall_targets.py` makes them catalog proofs
      (19 on probe, 10 of them new entries); SALU and attract to collect.
- [ ] **Import census** (oracle): every Win32 import counted by an IAT
      thunk, `CreateThread` start routines and system callbacks logged
      (seeds; the scope of `src/win32`). Started 2026-10-25: sr2sub.dll
      logs the first call of each import from lifted code
      (`imports.txt`) → `analysis/exe/imports_used.txt`: 26 of the exe's
      156 on probe + SALU. Still to see: start-up code (runs before the
      hook), the screen DLLs' imports (M2b), the attract and menus.
- [ ] **Code integrity** (oracle): code sections late in a run equal the file.
      `tests/oracle/integrity.py`: probe and SALU, `.text` and `.sr2` equal
      to the file but for the hook's int3 sites (2026-10-25); attract and
      the DLLs (M2b) still to check.
- [ ] **Lifted-C hygiene**: gcc and clang warnings, `-O0` vs `-O2`, UBSan.
      Started 2026-10-26 (`subst.py --cflags`): probe with every function
      at `-O0` equal; UBSan (`-fsanitize=undefined`, alignment and null
      left out: unaligned and low-address guest accesses are the guest's)
      found one UB, the `idiv` dividend (PCR-11), then none. SALU at
      `-O0` and under UBSan: equal, no trap. clang 18 on the whole lift:
      undeclared calls across files (PCR-12), then 3 cosmetic warnings.
      Attract still to run.
- [ ] Confirm or drop the candidates the coverage runs did not reach.
- [ ] **Start-up code**: the hook installs at the first DirectInput call,
      so what runs before (WinMain's start, the first initialisation) is
      neither substituted nor measured. A proxy loaded at process start
      (`winmm.dll`: the exe imports it, not a KnownDLL) could install it
      earlier, but must forward every winmm export (the exe and MGAudio
      import 10, but Wine's own dsound imports winmm too and would load the
      proxy). Cleaner: a launcher that starts the game suspended and loads
      the hook before WinMain (changes the oracle: re-qualify). Deferred
      (2026-10-26): M3 runs the start-up code lifted anyway.
- [ ] Trace regions and the noise map express pointers into DLLs relative to
      their module.
- [ ] Modules no scenario executes (docs/game/overview.md): miscdll runs
      before the hook (test it at level 2, Unicorn); spcArcdll, SR2.dll and
      MEvent are never loaded; MStream needs audio (question #19, M5).
- [ ] The 19 `BINDATA/CAR` demos (replay gate 3, CAR half): played by
      CAR PROFILES; the 19 cars are mapped with the full-unlock save
      (docs/game/replays.md § CAR PROFILES, `traces/carpos_all`) and one
      scenario per car is written (`tests/oracle/scenarios/car/`, the save
      put by `#!put`, 12 000 steps after RETURN, untested). Left: two runs
      per car → baseline, then every module substituted. The first batch
      (38 runs) was stopped at the owner's re-plan, 2026-10-26.

## M3 spike — native host to the title screen (2 weeks, owner 2026-10-26)

- [ ] `tools/importer` minimal: the exe and the DLLs mapped at their fixed
      bases (D12) into the guest space (`mmap` `MAP_FIXED`, Linux x86-64).
- [ ] `src/runtime` minimal: guest memory, the address → function table,
      every fallback logged.
- [ ] `src/win32`: the imports of `analysis/exe/imports_used.txt` and those
      needed to go on; the rest stubs logging name and arguments.
- [ ] `src/dx6`: a facade that accepts the calls and draws nothing (no
      OpenGL in the spike).
- [ ] SEH, C++ exceptions, threads, COM: what blocks, precisely, and what
      it needs (a list, not a solution).
- [ ] Exit: the title screen natively with a trace compared to the
      oracle, or a written report of the blockers ranked by cost; either
      way design.md §7 gets a realistic M3 estimate.

## M3 — native boot (estimate after the spike)

- [ ] The importer (`tools/importer`): maps every module at its fixed base
      (D12) into `generated/image/`.
- [ ] `src/runtime`: guest memory at the original addresses, the address →
      function table (fallback hits logged), SEH and C++ exceptions,
      threads. pcrecomp's `native32` host (MSVC-only) as reference or base.
- [ ] `src/win32`: the Win32 subset the import census measured; file loader.
- [ ] `src/dx6`: DirectDraw 4 and Direct3D 3 emulating the fixed-function
      pipeline with our own shaders on the OpenGL 2.1 / GLES 2.0 subset
      (D11), checked against the ddraw recorder's corpus.
- [ ] `platform/linux`: SDL3 + OpenGL; deterministic pictures with llvmpipe.
- [ ] A build system for the lifted C and the runtime.
- [ ] Title and menus natively, traces equal.

## M4–M5

- [ ] The race with replays matching (M4); sound, input and every screen (M5).

## M7 — network (after M6; owner, 2026-10-25)

- [ ] LAN and online play: `MUSASHI/MGNetWk.dll`, the exe's Winsock imports
      (`WSOCK32.dll`), the network and lobby screens. Not worked on before
      M6 is done (rules.md #14); until then "no network" natively.

## Whenever useful (no milestone needs them yet)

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

## Open questions (study/questions.md)

Medium: #4 RNG users in the race,
#12 car fields that follow pacing, #17 the CAR demos. Low: #8, #9, #10
(oracle speed), #13 `car+0x6f8`'s writer, #14 (the hook cannot set XMM
registers under Wine), #16.

## Not decided yet

- (decided 2026-10-25) D9: pcrecomp stays the lifter, with our patches.
- (decided 2026-10-25) The SSE estimates' half of D10: the recording
  CPU's estimates bit for bit (docs/game/x87.md), now the parity mode.
- (decided 2026-10-26) D10's two modes, parity and portable; the libm
  risk; D12's limit on constrained 32-bit address spaces.
