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

- [x] **Indirect-target census** and **import census**: done 2026-10-31
      (study/log/2026-10-31.md). Run time, every module substituted, 25
      runs (the six scenarios, the 19 CAR demos): `study/tools/census.py`
      → `analysis/<module>/icall_targets.txt` (proof icall),
      `imports_used.txt` (the exe: 35 of 156). Static:
      `study/tools/taken.py` → `study/candidates/taken.txt`, 20 gaps left
      (🔶, none reached), and every module's CreateThread starts →
      `thread_starts.txt` (proof thread-start). Not seen: the start-up
      code (item below).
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
- [x] The 19 `BINDATA/CAR` demos (replay gate 3, CAR half): played by
      CAR PROFILES; the 19 cars are mapped with the full-unlock save
      (docs/game/replays.md § CAR PROFILES, `traces/carpos_all`) and one
      scenario per car is written (`tests/oracle/scenarios/car/`, the save
      put by `#!put`). Done 2026-10-28: two oracle runs per car identical
      → 19 baselines, and **natively all 19 match** (`traces/car_native`,
      ~4 s each). Under Wine with every module substituted (subst.py,
      11 672 functions, `traces/m2_car`): all 19 EQUAL, 2026-10-28.

## M3 spike — native host to the title screen (done 2026-10-26: docs/m3-spike.md)

- [x] The lifted game natively to Title and beyond (win32hle, platform/linux,
      the src/dx6 facade); traces equal the oracle on probe, SALU (gate 1)
      and menus; arcade, championship and attract equal but for heap
      pointers (RNG identical every step).
- [x] Blockers and costs, SEH / C++ exceptions / threads / COM: docs/m3-spike.md.
- [x] design.md §7: M3 estimated at 5–8 weeks.
- [x] D9: win32hle kept for the Win32 base (owner, 2026-10-26).

## M3 — native boot (5–8 weeks, docs/m3-spike.md)

- [ ] The importer (`tools/importer`): maps every module at its fixed base
      (D12) into `generated/image/`.
- [ ] `src/runtime`: guest memory at the original addresses, the address →
      function table (fallback hits logged), SEH and C++ exceptions,
      threads. pcrecomp's `native32` host (MSVC-only) as reference or base.
- [ ] `src/win32`: the Win32 subset the import census measured; file loader.
- [ ] `src/dx6`: DirectDraw 4 and Direct3D 3 emulating the fixed-function
      pipeline with our own shaders on the OpenGL 2.1 / GLES 2.0 subset
      (D11), checked against the ddraw recorder's corpus. **Started
      2026-10-31** (study/wip.md): the game draws natively; its calls equal
      the oracle's (probe, menus); shots within 1 % RMSE but for MODE
      SELECT and the screens with 1:1 tiles (question #21), CAR SETTINGS,
      OPTIONS. Left: those (#21, CAR SETTINGS part of it), every
      scenario's shots. The shot comparison's deliberate fault: done
      (2026-10-31: all 7 probe shots fail with no texture).
- [ ] `platform/linux`: SDL3 + OpenGL; deterministic pictures with llvmpipe.
      2026-10-31: `gfx_gl.c` (a 640x480 FBO, one shader); win32hle unloads
      DLLs (PCR-19).
- [x] A build system for the lifted C and the runtime. 2026-11-01:
      `scripts/build.py [--platform linux|vita] [--relift]` lifts what is
      missing (tools/lifter/lift.py per module of analysis/) then makes the
      platform. From scratch (no generated/, no build/linux): 3 min 26 s
      with -j12, the 159 C files identical to the previous lift, probe's
      trace equal and its 7 shots identical.
- [ ] Title and menus natively, traces equal (traces done in the spike;
      the picture and the controls remain).
- [x] Keyboard **and gamepad** from SDL into the DirectInput facade (the
      game takes both, owner 2026-10-26): 2026-10-26, the virtual pad seen
      and polled by MGInput; the scenario's keys also posted as WM_KEYDOWN /
      WM_KEYUP natively, as the hook does. Left: a real pad's mapping
      checked in a race; the player's keys as messages (play mode).
- [x] The noise map for cars 1–3 and the car table, then new baselines:
      2026-10-27, 688 car + 1 834 data masks; natively all six scenarios
      match the oracle.

## M4–M5

- [ ] The race with replays matching (M4); sound, input and every screen (M5).

## M7 — network (after M6; owner, 2026-10-25)

- [ ] GDI text (moved from M3, 2026-10-31): only the exe's lobby draws
      text through GDI (`TextOutA` and `CreateFontIndirectA` callers all in
      `0x435000`–`0x440400`, the lobby; no DLL imports a text function; no
      census run called one). win32hle draws it with SDL2_ttf, left out of
      the SDL3 build (PCR-18): SDL3_ttf then.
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
