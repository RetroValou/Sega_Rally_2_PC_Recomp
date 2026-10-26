# platform/linux

The native Linux host (M3; docs/m3-spike.md): the lifted game on
pcrecomp's win32hle (design D9) and SDL3 (D11), with no Wine.

```bash
make -C platform/linux            # build/linux/sr2 + build/linux/mods/<stem>.so
tests/oracle/run.py tests/oracle/scenarios/replay_salu.txt --target recomp
```

Needs the lift (`tools/lifter/lift.py`, every module: generated/, never
committed) and SDL3 built into `build/sdl3` (the Makefile builds it from
`extern/sdl3` when missing). Run in a game folder (run.py uses a slot's).

| File | What |
|---|---|
| `main.c` | registers our answers first (they win over win32hle's), boots the exe, starts the harness, runs |
| `modules.c`, `module_glue.c`, `module_base.h` | the 31 DLL lifts as `.so` files loaded with their DLL (DllMain, imports), COM classes from the patcher's manifest |
| `shims.c` | the Win32 imports win32hle lacks, each the answer of a machine without the device (DirectSound: none, as the oracle) |
| `harness.c` | the test hook's work natively: scenario, trace (`src/trace`), lockstep clock on the exe's IAT, steps, counters, keys (DirectInput and window messages) |
| `hal_sdl3.c` | `src/hal` on SDL3: the window, the keyboard as DIK codes, gamepads (`SR2_FAKE_PAD=1`: a virtual one, `SR2_HEADLESS=1`: no window) |
| `hle_omitted.c` | stand-ins for win32hle's SDL2 files left out of the build |

Not here yet: the picture (`src/dx6` draws nothing; not started without
the owner's approval), sound (M5).
