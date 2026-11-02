# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## PS Vita test build (owner's request, 2026-10-31; paused until M6 since 2026-11-01)

The optimisation ideas, ranked, with daytona-arcade-recomp's for
comparison: study/vita-optimisation.md (2026-11-01).

**For:** learn early what the Vita port costs (design.md §7 M6, the
owner's exception); renderer vitaGL as in the owner's
daytona-arcade-recomp (its platform/vita folder; its setup_vitagl.py
pins vitaGL and builds it into its own extern/vitagl). VitaSDK is
installed at `/usr/local/vitasdk` (gcc 15.2, SDL2 only, no SDL3).

**Before-you-start:**
1. What: a platform/vita host, the same lifted code, `src/` unchanged.
2. Blockers seen: memory (D12: the guest at its own addresses; Vita is
   32-bit with no mmap), the DLL lifts as `.so` (no dlopen on Vita), SDL3
   (absent: Vita APIs or SDL2), the SSE estimates (`RECOMP_SSE_ESTIMATE_HOST`
   is x86: portable mode, D10), the code size (x86-64 -O1: 42 MB of text
   over the exe and 31 modules; bss 27 MB), speed (Cortex-A9 444 MHz).
3. Result: a `.vpk` that boots to the title on the owner's Vita; each
   step checked on Linux first where it can be (the window, static
   modules).

**Plan:** 1. guest window (done: PCR-20). 2. the modules linked in
statically (each lift a relocatable object, its symbols local but its
lookup; a table instead of dlopen), checked on Linux. 3. `platform/vita/`:
main, hal (sceCtrl, vitaGL, `ux0:data/sr2/`), gfx_gl.c's GL calls through
vitaGL, the portable float mode; a compile check, then a `.vpk`.
4. The owner tries it on the Vita.

**Stopped until M6 (owner, 2026-10-31, late):** the `.vpk` with the
sched_yield fix is on the owner's console, not yet measured there.
What the profiles found (PROF=1, platform/vita/README.md "Profiling"):
the race at 6-7 fps held 5 steps a frame; the game thread slept 70 of 131
ms (VitaSDK's sched_yield sleeps 1 ms: platform/vita/sched.c), its own
work 42 ms; menus spent 35 ms a frame converting the back buffer (fast
paths in d3d.c, done). Left for M6, in order: the owner's next profile
with the fix; the lift's speed (pcrecomp PCR-23, registers as locals,
`LIFTDEF=-DRECOMP_LOCAL_REGS`; PCR-24, guest memory without volatile,
`-DRECOMP_MEM_PLAIN`, written, never measured; `LIFTOPT=-O2`), each
checked on Linux by the traces first; a joystick for the game; sound; a
pinned vitaGL build.

**Freeze with the render thread (owner, 2026-11-02; fix awaiting the console):**
no crash, in the logos or the menu. First reading, wrong: the render thread's default
stack (32 KB by libpthread's disassembly); it got 1 MB and that stays, but it was not
the cause. Measured on the console with the stall report (build of Nov 2 07:08,
`sr2.log`): three stalls on the Title screen, each `handed -1 drawing 0`, carrying out
nothing, the render thread asleep on the cond's semaphore (status 8, wait type 0x20),
ending 3 013 ms later when the report's own broadcast woke the game: **a lost wake-up
of `pthread_cond`** with the state correct. The owner's "no more block, random
freezes" was that broadcast turning an endless wait into 3 s. Why VitaSDK's
pthread-embedded loses it is not known (its atomics and malloc's lock are sound):
study/questions.md. gfx_thread.c no longer uses a condition variable: it polls under
the mutex (100 us sleeps), the only cond of the project. Next: the owner's run; settled
when no `[gfx] STALL` appears in menus and a race. `gfx_thread.off` and the report stay.

**Hot code (owner, 2026-11-02):** the probes are in, the PC's reading in
study/vita-optimisation.md A3. Next: `build/vita_hot/sr2.vpk` on the console once
the freeze is settled: a race, then `hotprobe.txt`, with the probe's cost compared
to a `--diagnostics` run. Then the `0x47bed0` reader pairs; a drop on the demos and
the arcade scenario. HLE or moving code off the thread is a design change first.

**Resumed 2026-11-01 (owner: points 1 and 2 of the proposal):**
1. The lift's speed: `-O2 -DRECOMP_LOCAL_REGS -DRECOMP_MEM_PLAIN` checked on
   Linux (`build/linux_fast`: probe, SALU with gate 1, menus equal), now the
   Vita Makefile's default. PCR-27: a 32-bit `div`/`idiv` whose dividend
   fits in 32 bits divides in 32 bits (the Cortex-A9 has no integer divide;
   990 sites); difftest 378/378, native probe and SALU equal. Float
   divisions: exact rewrites are almost never possible (of the exe's 99
   divisions by a constant in memory, 1 is `x / 2^n`; 73 are `2^n / x`).
2. Cores pinned (platform/vita/cores.c): the game's thread on user core 0,
   every pthread_create'd thread on core 2 (`--wrap=pthread_create`),
   core 1 kept for a render thread (point 3, not started). The game
   thread cannot be split: its steps are sequential.
Measured on the console (2026-11-01, PROF=1, `traces/vita_prof_2026-11-01_fast.log`):
race windows #9-#11, 5 300 triangles a frame: one step 18.5-18.9 ms (was 35-40),
game thread 55-68 ms a frame (was 130-148), 11.7-13.8 fps (was 5.8-6.7), still
3.6-5 steps a frame (catch-up: a step must cost under 16.7 ms to keep up). The
ARM clock read 500 MHz this time (444 before): about 1.8x from the code itself.
Our rendering 8-9 ms a frame (xform + draw); the PROF entry probe 8 ms a frame.
Cores: the game thread on core 0, 2 threads on core 2 (log).
Ideas not started: a render thread on core 1 (src/dx6 records, the thread
replays: ~10-15 ms of a 150 ms race frame); HLE of hot guest functions
(a design change, M6 "portable"), which needs a per-function profile first.

**Where it stood:** step 1 done (`traces/window_probe`,
`traces/window_replay_salu`: equal to their baselines). Step 2 done:
`make -C platform/linux static OUT=../../build/linux_static GUEST=...`
links the 31 lifts in (`ld -r`, `objcopy --localize-hidden`, a table
`static_mods.c`); with the 128 MB window probe, SALU and menus equal their
baselines (`traces/static_*`), the DLLs packed from `0x01600000`, 0
fallback miss. The binary: 43.9 MB of text, 28 MB of bss (x86-64 -O1).
Step 3 started: licence settled (owner: the Vita binary links vitaGL /
vitaShaRK / SceShaccCgExt, rules.md #11 exception, GPL-3.0 when
distributed). gfx_gl.c moved to `platform/gl/` behind `gl_host.h` (probe
natively: trace equal, 7 shots pixel-identical to `traces/gl_native2`).
The lift and all of `src/` compile for ARM unchanged; win32hle needed
PCR-21. `platform/vita/` (main, hal_vita, Makefile) written. The first full
cross build: 6 min 30 (-j10); links with `-lstdc++` (vitaShaRK is C++)
and PCR-21 grown by `popen` and `hle_ws_poll`. **`build/vita/sr2.vpk`
exists (21 MB)**: text 35.4 MB, bss 30.2 MB (a 16 MB static RGBA buffer
of src/dx6 among it), newlib heap 192 MB. Not run anywhere yet. Next: the
owner installs it (README.md: `ux0:data/sr2` = the game folder,
`libshacccg.suprx`) and sends `ux0:data/sr2/sr2.log`. Unknown until the
console runs it: paths (`C:` mapped to `ux0:data/sr2`), thread stacks
(pthread defaults), memory (224 MB heap + vitaGL + ~50 MB of code),
vitaGL's GLSL, the per-frame back-buffer read-back's cost, speed.
