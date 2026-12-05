# platform/common — what every native host shares

Compiled into `platform/linux` and `platform/vita` alike; nothing here calls
a platform API (SDL, OpenGL, the Vita's). Moved out of `platform/linux` on
2026-10-31, when the Vita build started using them.

| File | What |
|---|---|
| `modules.c`, `module_glue.c`, `module_base.h` | the 31 DLL lifts as `.so` files loaded with their DLL (DllMain, imports), COM classes from the patcher's manifest; `make static` links them in instead (no dlopen: the PS Vita's way, tested here), and `GUEST=-DRECOMP_GUEST_WINDOW=...` puts the guest in a heap window (PCR-20) |
| `shims.c` | the Win32 imports win32hle lacks, each the answer of a machine without the device (DirectSound: none, as the oracle; when the game is played `src/dx6/dsound.c` is registered first and answers instead) |
| `harness.c` | the test hook's work natively: scenario, trace (`src/trace`), lockstep clock on the exe's IAT, steps, counters, keys (DirectInput and window messages) |
| `sampler.c` | which guest function runs, sampled from `g_cur_func`; hands over to `hotprobe.c` in a probe build; calls the render thread's stall check |
| `hotprobe.h`, `hotprobe.c` | the per-function probes of a probe build (`scripts/build_hotprobe.py`, `scripts/build_vita.py --hotprobe`): time per function; on the PC also what each function does to the game; read with `study/tools/hot_report.py` |
| `hle_omitted.c` | stand-ins for win32hle's SDL2 files left out of the build |
