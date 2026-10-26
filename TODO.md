# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items of earlier milestones:
study/findings.md § Finished TODO items). Each phase ends on the replay
gates; the hook and run.py are frozen during a phase and re-qualified
(`tests/oracle/qualify.py`) after a change.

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
      With win32hle (D9, 2026-10-26) its PE loader maps them at run time
      (the exe at 0x400000, DLLs relocated where there is room); fixed
      DLL bases still to choose.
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

## Open questions

[study/questions.md](study/questions.md).

## Not decided yet

- (decided 2026-10-25) D9: pcrecomp stays the lifter, with our patches.
- (decided 2026-10-25) The SSE estimates' half of D10: the recording
  CPU's estimates bit for bit (docs/game/x87.md), now the parity mode.
- (decided 2026-10-26) D10's two modes, parity and portable; the libm
  risk; D12's limit on constrained 32-bit address spaces.
