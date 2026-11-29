# platform/vita — the PS Vita build

The port to the PS Vita (docs/design.md §7 M6).
The same lifted game as `platform/linux`; `src/` is unchanged.
A picture of how it runs (cores, a draw's path, frames of latency, sound),
in French: `docs/pipeline.html`.

## The folder (tidied 2026-11-23, owner)

| folder | what |
|---|---|
| `system/` | the host: `main.c` (start, options), `hal_vita.c` (src/hal for the console: picture, sound, pad, files), `log.c`, `vgl_log.c`, `sched.c`, `cores.c` (threads on cores 0-2), `pad.c` (the ELF's padding), `vita.h` |
| `screens/` | the console's own screens and settings: `ui.cpp` (Dear ImGui: start screen, Enhanced options), `graphics.c/.h` (Classic / Enhanced and their values), `ime.c/.h` (the keyboard for text fields), `resolution.c` |
| `speed/` | link-time replacements, exact: `fastdiv.c` (divisions), `fastmem.c` (small copies) |
| `measure/` | `bench.c` (the bench mode), `record.c` (the audit build's recordings), `prof_wrap.c` (the probe's waits) |
| `tools/` | the link's scripts: `stamp.sh` (the build stamp), `elf_room.sh` (room after the code segment) |
| `config/` | `hle_skip.txt`, the template of the console's list of Game HLE routines to skip |
| `layout/` | `order.ld`, the hot code's order (tools/layout/gen_order.py) |
| `docs/` | `performance-facts.md` (every speed finding), `pipeline.html` |

The Makefile finds the sources through `vpath` and the headers through `-Isystem -Iscreens`.

## Building

Needs VitaSDK (`$VITASDK`, default `/usr/local/vitasdk`, with taiHEN), git,
make and cmake. `build_vita.py` first runs `scripts/setup_vita.py`, which
fetches vitaGL, vitaShaRK, SceShaccCgExt and math-neon at pinned commits into
`extern/vitagl/src/` and builds them with this project's vitaGL flags (each
one's reason in the script) into `extern/vitagl/install/` (once; afterwards a
check). Local changes to those sources go in `patches/vitagl/<name>-*.patch`.

```bash
extern/venv/bin/python scripts/build_vita.py --release --fast-inaccuracy            # to play: build/vita_pkg/sr2.vpk
extern/venv/bin/python scripts/build_vita.py --release --enhanced                   # to play, the picture enhanced (slower)
extern/venv/bin/python scripts/build_vita.py --diagnostics --fast-inaccuracy --bench # timed bench: build/vita_pkg/sr2_diag.vpk
extern/venv/bin/python scripts/build_vita.py --hotprobe --fast-inaccuracy --bench    # the same with every function's time
```

There are three apps on the console: **release**
(SRCH00002, `sr2.vpk`: no probe, link-time optimisation), **diagnostics**
(SRCH90002, `sr2_diag.vpk`: anything that measures: `--diagnostics`,
`--hotprobe`, `--bench`, `--gpu-profile`) and, since 2026-11-13 (owner: the two
builds' load side by side), **diagnostics enhanced** (SRCH90003,
`sr2_diag_enh.vpk`: the same with `--enhanced`); a new build replaces the
previous one of its app. They share `ux0:data/sr2/port/options.txt`: a line set
there wins in every app, so leave the enhancements' lines commented to compare. Each kind keeps its objects in its own folder under `build/`
(`build_vita.py --help`). Without `--fast-inaccuracy` the build is the exact
one; with it (rules.md « --fast-inaccuracy », D13, D14): the Game HLE
(src/hle/), the lighting and vertex transform on the render thread, the frozen
scenery, the picture options of `options.txt` (src/dx6/README.md).

`--enhanced` (implies `--fast-inaccuracy`; its objects in `<folder>_enh`, the
release app): the picture's enhancements on by default, `SR2_ENH(normal,
enhanced)` in src/hal/hal.h choosing each option's default. Each stays an
option of `options.txt`, which wins over the build's default:

| Option | Default | `--enhanced` | What |
|---|---|---|---|
| `mipmaps` | 0 | 2 | the textures' smaller levels, trilinear: no shimmer far away |
| `mip_bias` | -10 | -15 | the mipmaps' bias in tenths: lower is sharper far away (owner, 2026-11-13: the far road looked blurred), a little more shimmer on fine patterns |
| `msaa` | 0 | 4 | the display's 4x multisampling: smooth edges |
| `aniso` | 0 | 1 | anisotropic filtering: the road and walls sharp at a grazing angle (🔶 the sceGxm filter value, platform/vita/system/hal_vita.c `gl_host_tex_aniso`, not yet checked on the console) |
| `draw_far` | 100 | 150 | the scenery drawn to 150 % of the game's distances, the course's sections and their detail pieces too (since 2026-11-22; the game's fog still applies); not 100, the game's state differs from the game's (docs/game/hle/exe/course.md « draw_far ») |
| `lod_far` | 100 | 150 | the cars' detailed models to 150 % of the game's distances |
| `view_far` | 100 | 150 | the cars the game hides far away drawn to 150 % of its threshold |
| `obj_view` | 0 | 1 | « Increase object view »: what the game hides near the camera though still in the picture is drawn (the scene list's quads with a vertex behind the camera; the cars passed and their lamps, no longer hidden for the logic either: the state may differ from the game's; docs/game/hle/exe/visibility.md « obj_view ») |
| `course_lod` | 100 | 150 | the course's sections keep their detailed models to 150 % of the game's switch distance (10000: always detailed; more geometry for both cores and the GPU) |

**The release asks at start (2026-11-20, owner):** a screen before the game (ImGui, ui.cpp;
platform/vita/screens/graphics.c) offers « Enhanced » (first, the default), « Classic » and « Enhanced
options » (each value above but `msaa`'s 2x/4x/off, the mipmaps, the bias, aniso, draw_far,
lod_far, view_far, obj_view, course_lod, with these defaults; Triangle restores them). The choice is kept in
`ux0:data/sr2/port/graphics.txt` and comes back under the cursor at the next start (Cross goes
on). Under Enhanced those values replace the defaults (a line of `options.txt` still wins);
Classic keeps the plain ones. A choice that changes the antialiasing starts the application
again once (vitaGL's context is made with it). The measuring builds (--diagnostics, --bench) do
not ask: they keep their build's defaults. The fog is the game's in every mode (owner, 2026-11-20: a fade tied to draw_far was tried and
removed, it made the fog thicker than the game's).
**The adaptive detail** (owner, 2026-11-20; `draw_adapt`, off by default since 2026-11-27 evening (owner: the distances at 150 %, the slow frames looked for first), on in Enhanced before, and `draw_min`, 80 % by
default, the floor of all three, both in « Enhanced options »): one pressure, moved by core 0's work
alone (owner, 2026-11-27; present to present, the gate's 60 Hz wait, the bench harness's own and the
wait for the render thread taken off) judged on a window: the 90th percentile of the frames since the
last change (30 at most): up, +0.05 and 0.05 more a ms past 15.5 ms, at most 0.2, when it passed
15.5 ms over 10 frames or more (one slow frame in ten moves nothing); down, -0.05, when it is under
14.5 ms over 8 frames; options.txt `adapt_rate` r, 2 by default since 2026-11-21 (owner: faster
changes), multiplies the lowering's notches by r; the settings then move to their new values a little
every frame (owner: the sky and the scenery smooth, a movement every frame): 1/32 of what is left a
frame coming back (`adapt_ease`), 1/8 going down (`adapt_ease_down`); the scene list's deferred
verdicts keep the previous frame's distance (one frame late, within 2 %); a frame of core 0 over 16.67 ms lowers at once; the pressure an
overload left is remembered 10 s, coming back past it needs 120 frames under 13.5 ms; a distance going under the game's own (100 %) only when the window (30 frames) holds 5 frames over 16.67 ms of core 0 (`adapt_below`, owner 2026-11-27), a slow frame or window lowering the detail only when its draws pass by 10 % those of the calm frames (under 13.5 ms; `adapt_geo`; owner 2026-11-27: the race's core 0 works 11-14 ms at any detail, its spikes are the game's own), the way up judged on the window's mean, core 0 judged on its CPU time (owner, 2026-11-27: `adapt_cpu`, 1; the wall clock counted its blocked waits as work, the pressure held at 1), the detail coming back only while core 0 stays under 90 % of a frame (`adapt_up_pct`) and on the way up all three back to 100 % of the game's together (pressure 1-0.85), then all on to their values, the course the fastest (it reaches its value at 0.45, the scenery at 0.2, the cars at 0), the way back up braked by the draws a frame holds (owner, 2026-11-27: `adapt_draws`, 1; core 0's µs a draw averaged, a budget of 14.5 ms of them; past `adapt_room` 95 % of it a setting coming back stops where it is), a late frame that froze new meshes left to the window (`adapt_fz_late`, 1), `fz_new_max` the most meshes frozen a frame (0: no limit; performance-facts.md §4z4); between 14.5 and 15.5 ms the detail holds (before
2026-11-27 frame by frame, core 1 too: a yoyo, performance-facts.md §4z3),
(defaults, owner 2026-11-27 evening: all four at 150 %; earlier that day: all four at 350 % (SR2_ENH_DIST, the Makefile; the PC's enhanced build keeps 500; the special course's sweep: 400-500 % within ~25 px of 2000 %); 2026-11-26: all four at 500 % (Riviera on the PC: 500 % draws what 1000 % draws); 2026-11-25: 200 %, set by tens; 2026-11-20 to 11-25: draw_far and view_far 130 %, course_lod and lod_far 150 %) lowers three settings in turn, the least visible first (owner: weighted): course_lod over pressure
0-0.5, draw_far over 0.25-0.85, lod_far over 0.6-1, each from its value down to draw_min (it may go
below the game's own). Picture only: champ10_1's trace equal with all three moving (PC, enhanced,
2026-11-20). Off: one test a frame. The start screen shows no help text (owner) but « Triangle: reset to defaults » under « Enhanced options »'s title, its font at 72 %.

All touch the picture only: the game's state is the same (arcade's trace with
the last four on, Linux, traces/en_arcade). They cost GPU time (`msaa`,
`mipmaps`, `aniso`) and draws (`draw_far`, `lod_far`, `view_far`); the game's
thread already binds in a race, so this build runs slower than the plain
release. An `options.txt` written by an earlier build keeps its lines: a line
uncommented there (`mipmaps=0`, say) still wins.

| File | What |
|---|---|
| `vita.h` | the game's folder (`ux0:data/sr2`), the screen's size, the functions the files share |
| `main.c` | starts in the game's folder, stderr to `sr2.log` there, the newlib heap (192 MB) and an 8 MB main stack, the clocks |
| `hal_vita.c` | the console's controls as one game pad (XInput), vitaGL's context for `platform/gl/gfx_gl.c` |
| `resolution.c` | the game at the screen's size: 960x544 (16:9) or 720x540 (4:3, exactly) only |
| `cores.c` | the game's thread on user core 0, the render thread (`platform/gl/gfx_thread.c`: every vitaGL call, and `src/dx6`'s vertex transform) on core 1, every other `pthread_create`d thread on core 2 (`--wrap=pthread_create`) |
| `sched.c` | a `sched_yield` that yields (VitaSDK's sleeps 1 ms) |
| `bench.c` | `BENCH=1` (`--bench`): a scenario replayed in lockstep and timed (« The bench ») |
| `prof_wrap.c` | `PROF=1` (`--diagnostics`): the game thread's sleep and lock time |
| `stamp.sh` | the link's time and commit (`+changes` for an uncommitted tree), sr2.log's first line |
| `elf_room.sh`, `pad.c` | vita-elf-create needs 3.4 KB after the code segment: when the data segment starts too close, the link is redone with 8 KB of padding |
| `Makefile` | the exe's lift, each DLL's lift as one relocatable object (no dlopen), win32hle with the guest window (pcrecomp PCR-20, 128 MB) and PCR-21, `src/dx6`, the shared files of `platform/common`, the `.vpk`; flag files rebuild what an option change reaches |

`--undefined=pthread_cancel` in the link is required: without it
libgcc's emulated TLS shares every `__thread` between threads (main.c
checks it at start and refuses to run otherwise).

How it differs from Linux: the guest's memory is a heap window (PCR-20),
the DLL lifts are linked in, the float mode is portable (design D10: no
SSE estimate of the host, so replays are "close", not bit-exact), no
network (PCR-21: Winsock answers nothing); the sound since 2026-11-04 (below).

Speed (the bench, `champ10_1` in lockstep, run23 of 2026-11-12, fast build):
15.04 ms a frame; the game's thread (core 0) binds, the render thread (core 1)
no longer does. Measured history and the plan: study/vita-optimisation.md.

**Resolution:** the game draws at the screen's size, 960x544 for 16:9 or
720x540 for 4:3 (exactly 4:3: 724x544 lost the countdown), the only two sizes in Options → Graphic Settings
(`resolution.c` rewrites the patch's size tables in guest memory, the files
unchanged; SR2.CFG's `[Display] Resolution` becomes 960X544 at start when it
is neither, the bench's own SR2.CFG included since 2026-11-04: no build draws
at a size the screen scales). In the fast builds the `.bg` screens (title,
loading, course cards) are one quad per picture at any size (docs/design.md D14).

**Sound** (2026-11-04): src/dx6's mixer on a thread of its own on core 2, into
a BGM port at 44 100 Hz (hal_vita.c). A bench scenario (sr2_diag with
`bench/bench.txt`) stays silent, as every test run: the oracle has no audio.

**options.txt** (`ux0:data/sr2/port/options.txt`, `name=value` a line, `#` a
comment): written at the first start when missing, every switch commented out at
its default (platform/vita/system/main.c's template lists them), so it changes nothing
until a line is uncommented; each line set is written to sr2.log as
`[opt] options.txt: ...`. Set a switch to 0 when a build misbehaves, to tell
which path is at fault. (`scratch`, vertices written straight into vitaGL's
scratch memory, was removed on 2026-11-12: it crashed the GPU on the console,
TODO.md « Crashes still open ».) Picture switches of the fast builds (never in exact builds or parity
checks): `uv_clamp` (a draw whose texture coordinates stay within [0, 1] is
clamped at the edge: no line from the texture's opposite side at quads'
borders), `ckey_fix` (colour-keyed textures premultiplied as converted: no dark
halo at their edges), `mipmaps` (2 trilinear, 1 nearest level, 0 none; **0 by
default on the Vita** while its speed is short) and `msaa` (2 or 4; **0 by
default** for the same reason). Other switches added 2026-11-15: `ieee_fp` (1 the FPU in IEEE mode as
x86, 0 the system's RunFast: denormals flushed; **0 by default in fast builds** (−1.5 % a frame),
1 in exact ones; platform/vita/system/cores.c), `native_crowd` (1: the standing crowd's quads made on
the render thread, the fix of the crowd's broken polygons; docs/game/hle/exe/grid.md) and
`crowd_verify` (a study check). Added 2026-11-20: `static_vbo` (1: the frozen meshes of
`static_min` vertices or more, 64, kept in GPU buffers instead of copied by vitaGL at each draw;
platform/gl/gfx_gl/static.c, performance-facts.md §4s (e)), `static_age` (8 draws unchanged before
a mesh is uploaded) and `static_ban` (60: a mesh given up twice within that many frames keeps its client arrays for the stage). Added 2026-11-28/29 (the scenery's draw chain, each 1 by default in fast builds, the
template lists them): `scene_cache`, `course_native`, `course_vbo` and `course_kb` (16384), `fade_gpu`,
`fade_lit_step`, `fz_short`, `vis_trust`, `grid_fast`, `sec_pretest` (HANDOFF.md « The fast build's draw
chain today », docs/graphics-flow.html). The build flag `--corrected` / `--no-corrected`
(scripts/build_vita.py, on by default) holds the original's bug fixes (docs/issues.md
« Corrections »).
`catchup` (the catch-up of late frames) is **2, smooth**, by default in the release (since
2026-11-13, the frame gate in C: docs/game/hle/exe/gate.md; **0** in the diagnostics, bench and
hot-probe apps, owner): a frame a little late is repaid by the next ones,
a step is skipped only when a whole step is lost. `catchup=1` is the game's own (a frame a
little late is shown twice: the 30 fps flicker); `catchup=0` draws every step and a slow frame
slows the game (platform/common/harness.c). The log's last `[harness] gate:` lines say how many
frames were late and how many steps each frame held.

**Licence:** this binary links vitaGL, vitaShaRK (LGPL-3.0) and
SceShaccCgExt (GPL-3.0), the owner's exception to rules.md #11: it is
GPL-3.0 when distributed. It also holds the lifted game code
(game-derived, rules.md #8): the `.vpk` is for the owner's own console,
never published.

## The VPK's icon and LiveArea

Your own images in `platform/vita/logo/` (its README: names, sizes, 8-bit indexed PNG) go into
every VPK the build makes; that folder's images are never committed (`.gitignore`).

## On the console

VitaShell to install the `.vpk`; `ur0:data/libshacccg.suprx` (vitaGL's shader
compiler); the contents of `games/Raw_Comparison/` (the patched game, the
recompilation target), or of the folder `scripts/prepare_game.py` makes from your discs
(README.md « Your game files »), copied to `ux0:data/sr2/`, `SEGA RALLY 2.exe` directly
in it. The `*.bak` can be left out; `music/` (394 MB) must be there, or the
`music` patch falls back to the CD (MCI: answered "no device", PCR-22, a path
no test has run). The application writes `ux0:data/sr2/port/sr2.log` from its first
instruction on (it creates both folders if they are missing): a missing exe is said there.
The release writes it only with `log=1` in `options.txt`; that line also shows, top right over
the picture, core 0's load, the four distances the game draws with now, in % of the game's (owner,
2026-11-27): `course_lod`, `draw_far`, `lod_far` as the adaptive detail moves them, `view_far`
as set, each « now / as set », and the pressure (hal_vita.c `detail_overlay`, ui.cpp
`sr2_ui_overlay`: ImGui on the render thread, before the swap).

**The save.** The game writes `SR2_SAVE.DAT` (settings, records, the
championship's progress) only when it is quit from its own menu; an
application closed from the LiveArea is killed before that. The port
therefore runs the game's own writer at each change of screen (a screen is a
DLL the game loads and frees: the menus, the championship, the records) and
writes the file only when its contents changed (`platform/common/autosave.c`; `autosave=0` in
options.txt turns it off). The file is written as `SR2_SAVE.TMP`, then put in
place of `SR2_SAVE.DAT`.

The port's own files live in `ux0:data/sr2/port/`, apart from the game's:
`sr2.log`, `options.txt`, `prof.cfg`, `hotprobe.txt`,
`trace.on`, `gfx_thread.off` and the bench's `bench/`. vitaGL keeps its
compiled shaders in `ux0:data/shader_cache/<title id>/`; it makes that
cache's 512 folders on its first start, which takes minutes on a slow card
(about 0.2 s a folder measured 2026-11-04): a first start interrupted then
leaves the cache incomplete, and every later start compiles the shaders
whose folder is missing.

Controls: the console is one Xbox pad to the target's xinput patch
(`hal_vita.c`), nothing as keys; the bindings are the patch's defaults
(`SR2.CFG` `[1P Controller]`, rebound in the game's pad menus).

| Vita | Game |
|---|---|
| left stick | steering (analog) |
| d-pad left / right | steering at full lock; the menus |
| right stick up / down | accelerator / brake (analog, full a little before the edge) |
| R / L | accelerator / brake (full) |
| cross | shift up, confirm |
| square | shift down |
| circle | handbrake, back |
| triangle | view |
| START / SELECT | start / back |

`sr2.log` notes how far the left stick's x has gone (`[pad] left stick x
seen lo..hi`), to check the stick's travel.

## What is known about its performance

**Read [docs/performance-facts.md](docs/performance-facts.md) before any optimisation**: the console's
measured costs (a division, a copy, a call, a clock read, the shared cache), what the frames are
made of, what was tried and what it gave, and the traps met. Add to it after each measurement.

## The bench

To compare two builds on the same steps, not on two races played by hand:

```bash
extern/venv/bin/python scripts/build_vita.py --diagnostics --fast-inaccuracy --bench   # the diagnostics app (SRCH90002)
extern/venv/bin/python study/tools/vita_bench.py pack champ10_1     # build/vita_bench_pack/bench/
```

Copy `build/vita_bench_pack/bench/` to `ux0:data/sr2/port/bench/` and start the
bench app without touching the pad: it replays the scenario in lockstep (one
step per drawn frame, the harness's virtual clock, no catch-up) and quits at
its end (`arcade`: 16 417 steps). The player's `SR2.CFG`, save and the other
mutable files are set aside as `<name>.play` and put back at the end, or at
the next start after a crash (`bench/swapped.txt`). Each run writes
`ux0:data/sr2/port/bench/out_<scenario>/runN/`: `trace.txt`, `events.txt`,
`bench.csv` (per frame: pre, gate, draw and the wait for the render thread,
in µs; `diag` 1 when a diagnostic wrote during the frame, since 2026-11-05
evening), `bench.txt`; `[bench]` lines every 600 frames in `sr2.log`. On the PC:

```bash
extern/venv/bin/python study/tools/vita_bench.py report RUN --from 2000 --to 16000
extern/venv/bin/python study/tools/vita_bench.py diff RUN_A RUN_B --from 2000
extern/venv/bin/python study/tools/vita_bench.py work RUN    # the work counters, by slice and fitted
extern/venv/bin/python study/tools/vita_bench.py stages RUN  # every column's mean a frame, per race
```

A bench build also writes per-frame work counters as more columns of `bench.csv`
(`src/hal/work.h`: faded vertices, draws, frozen draws, bytes copied, lit meshes,
sprite and grid items…); `work` sums them per 1 000 steps and fits the frame time
on them.

`gate` is the step (and the Present and the gate's spin, a read or two in
lockstep), `draw` the drawing walk `0x63b9f5` and the rest of the frame.
`report` and `diff` end with a `tail:` block: the frames over 16.67 and 20 ms,
p90 and p99, with and without the frames a diagnostic's writing slowed (the
`diag` column; inferred for older runs), and the slowest 250-step slices. The
trace does not equal the oracle's (portable float mode, D10): `report` says
where it first differs, as information. Between two Vita builds, `diff`
compares the traces: an exact optimisation keeps them equal.
`study/tools/arm_static.py` counts, without the console, what the ARM code of
chosen functions does (memmove of the x87 stack, global registers, VFP).

## Screenshots (the diagnostics app)

In the diagnostics app (any measuring build, SRCH90002), START and SELECT pressed
together write the picture on the screen to
`ux0:data/sr2/port/screenshots/shot_NNNN.bmp` (the display's buffer as shown, 24-bit
BMP; `[shot]` lines in sr2.log). They accumulate during a run; the folder's `shot_*.bmp`
are removed at each start of the app. The game does not see that START+SELECT press;
the frame of the copy is marked as a diagnostic's (bench `diag` column).

## When it freezes

A stall of the game waiting for the render thread is reported in `sr2.log` every
3 s in a profiling build: `[gfx] STALL` (the command being carried out, the
hand-over's state) and `[gfx] render thread: status...` (what the kernel says:
status 32 killed, the semaphore it waits on, run clocks growing if it spins). An
empty file `ux0:data/sr2/port/gfx_thread.off` runs without the render thread.

## A crash on the console

The console writes a core dump to `ux0:data/` (`psp2core-<n>-<title>.psp2dmp`,
`...-GPUCRASH.psp2dmp` for the GPU's). Copy it with that run's `sr2.log` and the
`.elf` of the same build. For a GPU crash, `extern/psp2-gpucrash-parse`
(scripts/setup.py, component `gpucrash`):

```bash
cd extern/psp2-gpucrash-parse
../venv/bin/python psp2-gpucrash-parse analyze <dump>.psp2dmp     # the whole report
../venv/bin/python psp2-gpucrash-parse gpu faults <dump>.psp2dmp  # the fault alone
```

Read first `FAULT_GROUP_0`: the GPU unit that faulted (`Requestor`), the
condition (`Page not mapped`) and the GPU address (`GPU virtual page`); then
`LOADED_MODULES`: an address inside `sr2.elf`'s `rw-` segment is our own data
(a static buffer: find it with `arm-vita-eabi-nm -S` on the build's ELF, the
segment's base differing between the ELF and the dump), which the GPU cannot
read: only vitaGL's pools are mapped for it. The crash of 2026-11-11 read so:
the index fetch faulted on a page of sr2.elf's data, the indices a `scratch=1`
draw handed through an element buffer (a path since removed). A `GPU_TA_LOCKUP`
(the GPU stuck in vertex processing, no address) says less: garbled vertices
are a lead.
`LOADED_MODULES` also lists the console's plugins loaded into the game
(VitaGrafix and FuckPSSE on the owner's console).

## Which functions are hot

`scripts/build_vita.py --hotprobe` adds to `--diagnostics` a counter and a shadow
call stack in every lifted function, sampled from core 2:
`ux0:data/sr2/port/hotprobe.txt` gets a window every 10 s, `[hot]` lines in `sr2.log`
the top of each. The frames over 16.67 ms are profiled apart (`study/tools/hot_spikes.py`),
with each function's calls in them; frames in which a diagnostic wrote are kept out. On the PC:
`extern/venv/bin/python study/tools/hot_report.py time --hot hotprobe.txt --windows N-M`; since
2026-11-14 each window's steps follow it (a `P <first> <last>` line, in a bench run), so
`--steps A-B` takes the windows of a part of the scenario (`hot_report.py steps` lists them).
The method: study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) A3; the results: study/vita-optimisation.md.

**The probe's own cost (2026-11-23, owner: measures without its slowdown, or with it known).**
- **One run is enough (hp_mode 3, the default since 2026-11-23, owner)**: in a bench the probe is on
  for one frame and off for the next. bench.csv gets `hp` (1 probed) and `hp_calls` (that frame's
  probed calls, all of them). `study/tools/probe_cost.py bench RUN_DIR hotprobe.txt` prints the real
  times (the frames without the probe: mean, over 16.67 ms), the cost a call measured against the
  neighbouring frames, every frame corrected, and the profile per probed frame corrected with it.
  No setting to change between runs.
- `hp_mode` in `options.txt` (other modes): 1 on everywhere, 0 compiled in but off (each lifted entry and
  return costs a test: the real times with the same binary and code layout), 2 a window on, a
  window off (an `M 0|1` line per window). Each window has an `F <frames> <us>` line, the frames'
  work summed (bench runs).
- At start the probe times itself: a `C <ns on> <ns cold> <ns off> <calls>` line and a `[hot]
  calibration` line (a probed call against a plain one; cold: records past the caches).
- `study/tools/probe_cost.py correct hotprobe.txt [--steps A-B] [--ns hot|cold|N]`: each
  function's own time a frame with its calls' probe cost taken out; `fit ON_RUN OFF_RUN --hot
  ON_HOT`: two bench runs of the same build (hp_mode 1 and 0, lockstep: the same frames) give the
  probe's real cost a frame and the cost a call that fits it, to pass as `--ns`.

## Profiling

`make -C platform/vita PROF=1 -j8` builds the same game with a performance
probe (`src/hal/prof.h`, `platform/common/prof.c`; the title reads "(test
prof)"). It is off by default: without `PROF=1` no probe code is compiled
(the code of `src/dx6/d3d.c`, `platform/gl/gfx_gl.c` and `hal_vita.c` was
compared with and without the patch on the host compiler: identical). Changing `PROF` rebuilds only the few objects
that see it, not the lifts.

The report goes to `ux0:data/sr2/port/sr2.log`, three lines per window of 120
frames (`interval`), each starting with `[prof]`:

```
[prof] #3 (window) mode=none mask=0x0 frames=120 fps=23.41 | frame ms avg 42.7 p50 41.9 p95 55.2 p99 61.0 max 70.3 | over 16.7: 120, 33.3: 118, 50: 20
[prof] core 0 ms/frame: guest 18.20 conv 1.40 write 0.60 sleep 0.10 wait 2.00 | probe 0.40
[prof] core 1 ms/frame: busy 9.90 idle 32.80 | xform 2.00 light 1.80 draw 1.20 conv 0.40 texup 1.00 blit 0.30 swap 3.10
[prof] cpu waits on the gpu (swap+read+finish): 13.60 ms = 32% of the frame: GPU-bound likely
[prof] scene/frame: draws 412 verts 5120 tris 1890 (>25% screen 6.0, near-clipped 12) texups 3.0 (0.04 MB) | screens drawn: all 3.41 blend 1.20 key 0.80 fog 2.10 tex 2.90 noz 0.30
```

(the numbers are an example, not a measurement)

- **Frame**: the period between two presents, in wall-clock microseconds
  (`sceKernelGetProcessTimeWide`), with percentiles and the count of frames
  over 16.7, 33.3 and 50 ms. The time spent printing is never in a frame.
- **core 0 / core 1 ms/frame** (per core since 2026-11-04; before, the
  render thread's buckets were taken off the game's `guest`, which came out
  too small): where each core's time goes, buckets with time only. Core 0 is
  the game's thread: `guest` is the rest of its frame, the lifted game and
  win32hle (wall-clock, locks included), `wait` its waits for the render
  thread. Core 1 is the render thread: `busy` the time it carries out the
  frame's list, `idle` the rest; inside `busy`, `light` the deferred lighting
  (src/hle/gfx_native.h), and the buckets below. `xform` is `d3d_draw`'s
  vertex work, `draw` the GL state and submission, `conv` the CPU pixel
  conversions (textures, Lock, Unlock), `texup` the texture uploads, `read`
  `glReadPixels` of the 640x480 target (it waits for the GPU), `write` the
  Unlock's upload and draw, `blit` the pass to the 960x544 screen, `swap` the
  swap. Since 2026-11-12, what those leave out of core 1's `busy`: `gen` the
  vertices d3d_draw_gen makes (the sprites, grid and quads drawn natively),
  `fade` the handed-over fades made in a draw's copy, `fz` the frozen
  scenery's copy found or stored, `prod` the matrices' products (these four
  sampled: one draw in four timed, times four, the clock being a system call),
  `flush` the held run drawn from a clear, a texture, a target, a read or the
  present (from a draw it stays in `draw`), `texgl` a texture's GL upload and
  mipmaps where the picture calls run. `probe` is the probe's own work (the
  area computation): subtract it.
- **cpu waits on the gpu**: `swap + read + finish`. The GPU runs behind the
  CPU; when the CPU has to wait for it (a full display queue, a readback) the
  frame is GPU-bound. Over 25 % of the frame it says "GPU-bound likely", under
  10 % "CPU-bound likely". A heuristic, valid with vsync off, as `hal_init`
  has it. The GPU's own time is not read: that would need a stall per draw.
- **scene/frame**: what the game asks of the GPU. `screens drawn` is the area
  of every triangle in screens of 640x480 (3.0 = every pixel drawn three
  times), clipped to the scissor by the bounding box, near-clipped triangles
  not counted; split by state: `blend`, `key` (colour-keyed textures: the
  shader's `discard`), `fog`, `tex`, `noz` (no depth test: the 2D layers).

Buttons: **SELECT** pressed and released alone closes the window with a
report (`mark`) and opens a new one: press it when the scene is set up.
**SELECT held + RIGHT / LEFT** picks the next / previous ablation, **+ DOWN**
none (the game sees those d-pad presses too). Each ablation removes one cost
from the same scene, live; the first `settle` frames after a change are
dropped. Compare the `fps` and the buckets of each against `mode=none`:

| mode | removes | a big gain means |
|---|---|---|
| `nodraw` | every `hal_gfx_draw` | the GPU (or the submission) is the limit; what is left is the CPU |
| `tiny` | the fragments (scissor 1x1), keeps vertices and set-up | the fill rate / fragment shader, not the vertex count |
| `notex` | the texture fetch | texture bandwidth or cache |
| `noblend` | blending | the blended layers (`blend` screens) |
| `nofog` | the fog | nothing, usually |
| `nodiscard` | the colour key's `discard` (the shader is rebuilt) | `discard` costs the GPU its early depth rejection: the shader needs another way |
| `nearest` | bilinear filtering | the filtering |
| `noreadback` | the Lock readback and the Unlock write-back | the 2D background path (`read`, `write`, `conv` buckets) |
| `noblit` | the 640x480 -> 960x544 pass (the swap stays) | the final scale pass |

The picture is wrong in most of them: they measure, they do not play.

`prof.cfg` in `ux0:data/sr2/port/` (next to the exe on Linux) (`key=value`, `#` comments, all optional):
`interval=120` frames per report, `settle=30`, `area=1` (0 skips the area
computation), `csv=N` (each mark also records the next N frames, one row per
frame, to `prof_frames_<mark>.csv`: for a graph of the spikes),
`ablate=<mask>` (ablation bits of `prof.h` on from the start, kept on while
cycling), `sync=1` (a `glFinish` before the swap, timed as `finish`:
experimental, it depends on vitaGL's `glFinish`; leave it off if the first
frames hang). The log also gives the clocks the console really runs at
(arm / bus / gpu / xbar): a measurement at other clocks is another
measurement.

**The gate line.** The game's frame gate runs one step, presents, then up to
4 catch-up steps without drawing while it is behind 1/60 s (docs/game/runtime.md
"Frame loop"), so on a slow scene one presented frame holds several steps and
`guest` mixes them with the drawing. With `PROF=1` the exe's lift carries the
entry probe and a fifth line says how many steps a frame held and what one
catch-up step costs (the gap between two steps with no present between them):

```
[prof] gate: steps/frame 4.80 | one catch-up step 27.10 ms (460 samples) | steps x cost 130.1 ms of the 148.6 ms frame (the rest: drawing, present, spin)
```

(an example, not a measurement). `area=0` in `prof.cfg` drops the area
computation: the `probe` column (6 to 9 ms in a race) is inside the frame
period, so a run with `area=1` measures slower than the game is.
A/B builds: `make -C platform/vita -j8 LIFTOPT=-O2 OUT=../../build/vita_O2`,
then the same scene in both (the attract mode is deterministic).

The unit test of the probe's arithmetic is `tests/unit/test_prof.c`
(`ctest`, no console needed).
