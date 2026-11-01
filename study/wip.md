# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## The picture: src/dx6 on OpenGL (M3; owner's go, 2026-10-31)

**For:** M3's largest item (design §7, D11; docs/m3-spike.md blocker 1):
the native build draws what the game asks of DirectX 6, and its pictures
compare with the oracle's screenshots.

**Before-you-start (rules.md #33):**
1. What: `src/dx6/dx6.c`, the facade of DirectDraw 4 / Direct3D 3 that
   answers every call and draws nothing. The corpus (`traces/ddrec_a`,
   probe, every step, 345 111 calls) says what is used: 3D only as
   pre-lit untransformed vertices (FVF `0x1e2`, `DrawIndexedPrimitive`
   triangle lists; no `0x112`, so no lighting to emulate), 2D as
   pre-transformed (`0x1c4`, `DrawPrimitive` strips); render states 1–4,
   7–9, 14, 17–23, 26–30, 34–38 (linear table fog, start/end in eye
   units), 40, 41; no texture stage state; textures 1555 and 4444 loaded
   by Lock/Unlock (through IDirectDrawSurface v1), colour key `{0,0}`
   (SRCBLT) on some; present = `Blt` of the back buffer to the primary
   (windowed, the `windowed` patch); `Clear2` of target and Z.
2. Target's code: the calls come from MGameD3D / MGameGL (patched:
   `texfmt`, `restoreall`, `zdetach`, `surfmem`), read at run time.
3. Runs: every drawn frame; outside the simulation step (it can change
   pictures, not traces). Check: the six native scenarios still match.
4. What can lie: the oracle's desktop is 24-bit (Xvfb), so its windowed
   back buffer is 32-bit and the game takes its 32-bit paths (`bgrow`,
   `anydepth`); the facade said 16-bit. Pixel centres (D3D integer,
   GL half), wined3d's fog and filtering choices: pictures are compared
   with a tolerance, not bit for bit.
5. Result: (a) the native ddraw record equals the oracle's on probe for
   the calls that carry content (states, transforms, vertex hashes,
   viewports, clears), ids normalised; (b) native shots against the
   oracle's shots of the same step, `compare -metric RMSE`, tolerance
   stated after the first measurements; a deliberate fault (no texture)
   must fail.
6. Recorded here, then docs/game/musashi.md § Rendering and src/dx6/README.

**Plan:**
1. The native record: `src/dx6` writes `<out>/ddraw.txt` in ddrec's
   format when `SR2D_STEPS` is set; `tests/oracle/ddrec_compare.py`; ddrec
   records v1 Lock/Unlock too (texture pixel hashes).
2. `src/hal` picture interface (textures, draw, clear, present);
   `platform/gl/gfx_gl.c` on the GL 2.1 / ES 2.0 subset (SDL3);
   transforms, viewport and fog factor computed once in `src/dx6`.
3. 2D (logos, title), then 3D (attract, SALU), then menus' text (GDI).
4. Shots natively (`shot.req` as the hook does) and their comparison.

**Where it stands (2026-10-31 evening):** steps 1, 2 and 4 done, step 3
largely. The native game draws on GL (llvmpipe under Xvfb). Its calls
equal the oracle's on probe and menus (`ddrec_compare.py`). Shots
(`shots_compare.py`, tolerance RMSE 0.01) of `traces/gl_native2`:
- probe: f600–f1800 pixel-identical, the race f2100 514 px (0.7 %), the
  publisher logo f300 (VendorLogo) 15 453 px (8 %, question #21);
- SALU: gallery identical, race 0.2 %, lap1 0.2 %, end 1 %, the MODE
  SELECT shot 2.7 %;
- attract: 0.7–4 % (the six demos' screens);
- menus: RECORDS identical, MODE SELECT 2.4 % (15 413 px, ±1 level of 5
  bits: the 1:1 tiles' sampling, #21), OPTIONS 2.9 %, CAR SETTINGS 6 %.
Traces of the four still equal their baselines.

**Next:** question #21 (read wined3d's position fixup for offscreen
rendering in the pinned Wine's source; a 1:1 test tile; OPTIONS' gap is
its tiled background's lines); CAR SETTINGS: part of #21 (study/questions.md: a 2D sprite scaled with
bilinear filtering, one row lower natively; the calls and texture pixels
are equal). The deliberate fault: done (`SR2_GFX_FAULT=notex`, below);
shots of arcade, champ10_1 and the CAR demos (their scenarios have none
yet).

**Deliberate fault (2026-10-31):** probe natively with every draw
untextured (`--env SR2_GFX_FAULT=notex`): all 7 shots FAIL (RMSE 0.05 to
0.97, tolerance 0.01) while the state trace still equals its baseline: the
comparison catches a rendering fault the trace cannot see.

**Known:** the facade's answers can change the game's own state (the
32-bit display; reference counts shared by a surface and its texture, as
ddraw does); win32hle's FreeLibrary did not unload (PCR-19); MGameD3D's
texture table is per slot; the record shows any such divergence as a
first differing step.

---

## PS Vita test build (owner's request, 2026-10-31)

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
