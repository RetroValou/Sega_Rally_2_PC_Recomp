# src/ — the runtime, common to every platform

No platform call in here (rules.md): only `src/hal/` interfaces.

| Folder | Role | State |
|---|---|---|
| `trace/` | scenario player + state trace, shared with the oracle hook | **done**, tested (`tests/unit/test_sr2trace.c`) |
| `runtime/` | guest memory bus, registers and flags, x87/SSE helpers, original-address → function table, module loader | M3. Until then the lifted code uses pcrecomp's `recomp32` runtime headers; the first native host is the level-2 test's (`tests/emu/l2host.c`: 4 GB guest space, every module's lift loaded, calls routed between modules) |
| `win32/` | the Win32 functions the modules import (`analysis/modules.toml`, imports) | M3 |
| `dx6/` | DirectDraw 4, Direct3D 3, DirectInput 2A, DirectSound, DirectPlay: the ~90 methods called (`docs/game/musashi.md`), emitting neutral commands | M3 |
| `hal/` | interfaces implemented by `platform/<name>/`: video, audio, input, files, time, log | M3 |
| `game/` | native game-specific code: file loader paths, config, original bugs as toggles | M3+ |
| `app/` | main loop: fixed 60 Hz, lockstep test mode driving `trace/` | M3 |
