# src/ — the runtime, common to every platform

No platform call in here (rules.md): only `src/hal/` interfaces.

| Folder | Role | State |
|---|---|---|
| `trace/` | scenario player + state trace, shared with the oracle hook | **done**, tested (`tests/unit/test_sr2trace.c`) |
| `runtime/` | guest memory bus, registers and flags, x87/SSE helpers, original-address → function table, module loader | empty: pcrecomp's `recomp32` headers and win32hle provide them (design D9, docs/m3-spike.md); the module loading of the DLL lifts is `platform/common/modules.c` |
| `win32/` | the Win32 functions the modules import | empty: pcrecomp's win32hle answers them (D9, decided 2026-10-26); the few it lacks are `platform/common/shims.c` |
| `dx6/` | DirectDraw 4, Direct3D 3, DirectInput 2A: the methods called (`docs/game/musashi.md`) | M3: DirectInput done, DirectDraw/Direct3D a facade drawing nothing (`src/dx6/README.md`) |
| `hal/` | interfaces implemented by `platform/<name>/`: video, audio, input, files, time, log | M3: window and input (`hal.h`) |
| `game/` | native game-specific code: file loader paths, config, original bugs as toggles; the readable kernels of D15 (`types.h`, one file per subsystem) | M3+; kernels from 2026-11-07 |
| `app/` | main loop: fixed 60 Hz, lockstep test mode driving `trace/` | the game's own loop runs; lockstep and the trace are `platform/common/harness.c` |
