# vita_drawbench

The draw bench (owner, 2026-11-27: « réouvre le [chantier d3d_draw] mais fait de très très très
nombreux tests avant de faire quoi que ce soit. Fait un package spécial psvita qui reproduit tout
ce code afin de tester précisément la partie lourde »). The heavy part is src/dx6's recording of
a draw on core 0 (d3d_draw behind the patcher's hook MGameD3D 0x10005170: 4.2-5.0 ms a frame,
~15 µs a draw under the hot probe on the special course at 150 %,
platform/vita/docs/performance-facts.md §4z5).

The bench is the game's own code: the release, enhanced build of the console (LTO, the code
layout, the same options), with the game replaced by a replay of what the game asks src/dx6.
Nothing is reimplemented: the calls go into the same d3d.c, freeze.c, defer_light.c..., the render
thread and vitaGL draw them as in the game (the race plays on the screen).

## How it works

1. **The capture, on the PC** (`src/dx6/d3d/drawcap.c`, `SR2_DRAWCAP`): a Linux build with
   `DRAWCAP=1` and the console's 128 MB guest window runs the special course at 960x544
   (`tests/oracle/scenarios/study/special_960.txt`) in lockstep. From the step asked it writes
   every call the game makes into src/dx6's drawing, with its arguments, and the guest memory
   they read: the whole window once, then before each call the bytes it reads that changed, and
   at each present the rest of what the frame changed. Each frame ends with the fingerprints of
   the jobs src/dx6 made (draws, matrices, light snapshots, textures). The file is game-derived
   (vertices, textures): it stays in `traces/` and on the card, never committed (rules.md #8).
   The textures' list is also written beside it (`cap.bin.tex`): the replay reads it first (finding
   it at the end of 555 MB on the card took minutes: the first console run sat there).
2. **The replay, on the console** (`SR2_DRAWBENCH`, `scripts/build_vita.py --drawbench`, the
   app SRCH90011 « SR2 draw bench »): it reads `ux0:data/sr2/port/drawbench/cap.bin`, writes the
   guest bytes before each call (outside its clock), carries the call out and times it alone
   (sceKernelGetProcessTimeLow; its own cost measured at the start and taken off). Several passes
   (`drawbench.txt` beside the capture, below); then it exits.
3. **The check**: a pass with `hash=1` makes the jobs' fingerprints again and compares them
   with the capture's, frame by frame. Equal means the console's src/dx6 made the same command
   list from the replay as the PC's from the game: the timings are those of the game's work.
   (With the render thread, a frozen mesh found changed by core 1 is seen by core 0 a little
   later than on the PC, where the jobs run at once: a few frames may differ for that reason.)
   The same replay runs on the PC (`SR2_DRAWBENCH=<dir>` with the capture build), where it must
   be equal on every frame.

### Since 2026-12-03 (capture format 2)

The game's course no longer reaches src/dx6 through d3d_draw alone (since 2026-11-28: `course_native`,
`scene_cache`): the course's job (`d3d_course_begin` / `d3d_course_add` / `d3d_course_end`, one
render-thread job a pass) and the scenery's kept draws (`d3d_kept_send`) are recorded too
(`DC_COURSE_*`, `DC_KEPT_SEND`; each kept draw as 40 bytes, its freeze entry as its index: the freeze
is forgotten at the capture's start, so the replay makes the same entries). Captures of format 1 are
refused. The report gives **core 1's time** too (the render thread's lists carried out less the present's
swaps, and the swaps: platform/gl/gfx_thread.c `sr2_gfx_busy_ns`, read only while the bench runs; on the PC with
`SR2_GFX_THREAD=1`). Known: the first ~35 frames of a capture may differ from the capture by a job
(the same frames at every run; traces/dbp_mid4, dbp_r4): compare a variant's equal frames with the
base pass's. Race 4's heavy views: traces/dcap_r4 (champ10_1 steps 18 400-18 600, 157 frames, ~162
draws and 28 course nodes a frame on the PC at 150 %), its plan card_drawbench.txt beside it.

## The passes

`drawbench.txt`, one pass a line: `pass NAME key=value ...`; without the file, the default plan:

| key | what |
|---|---|
| `loops=N` | the capture replayed N times (the first loop of the run uploads the textures) |
| `hash=1` | the check above (the hashing is inside the timed calls: not a timing pass) |
| `thrash_kb=K` | K KB of a 4 MB buffer read and written before each draw: the game's own work between two draws, which leaves d3d_draw's data cold in the caches |
| `gap_us=U` | U µs waited before each draw: the render thread draws meanwhile, as in the game |
| `thrash_every=N` | the thrash before one draw in N only: those « cold » draws timed apart (a pass N times quicker) |
| `warm=MASK` | after the thrash, what the coming draw reads touched again outside the clock: 1 src/dx6's state, 2 the freeze's slots for this draw, 8 its guest vertices; a cold draw less the same with warm=X is what X's misses cost |
| `laps=1` | d3d_draw's work laps (WORK builds only; not the drawbench's) |
| `pace_us=U` | each frame's present waits until U µs after the last (outside the clock): the game's pace (16667), so core 1 is not fed faster than the display takes frames |
| `c1split=1` | core 1's time split by op (draw, job, texture, clear, the present's swap) and by job function (draw_run, course_run, light_job...): two clock reads an op |
| `c1split=2` | also core 1's draws by part, exclusive times (platform/gl/gfx_gl.h `SR2_DS_*`): our draw_exec (freeze, conversion, state), the backend's batching (held draws, sort, merge), vitaGL's state calls (draw_now less its call), the draw call from client arrays or from GPU buffers (with their vertices), a frozen mesh's upload; two clock reads a region (~8 a draw), their cost printed |

The default: `check` (hash, 1 loop), `base` (3 loops), `thrash256`, `thrash1024`, `gap20`.

## Results

`ux0:data/sr2/port/drawbench/drawbench_out.txt`: a block a pass and loop: core 0's time in
src/dx6 a frame (mean, percentiles; the present's own waits apart), each kind of call (count,
µs a frame, µs a call), each draw by what it became (frozen header, frozen with colours, copied,
copied and kept, lit, generated). `drawbench_frames.csv`: each frame (pass, loop, step, draws,
core 0 µs, the present's µs, jobs equal). `sr2.log`: the run's log.

## Making it

    # the capture build (PC): FAST=1 GAMEHLE=1 ENHANCED=1 at the console's 150 %, the 128 MB window
    make -C platform/linux OUT=../../build/linux_drawcap GAMEHLE=1 FAST=1 ENHANCED=1 DRAWCAP=1 \
        GUEST="-DRECOMP_GUEST_WINDOW=0x8000000u -DSR2_ENH_DIST=150" -j10
    # the capture: steps FROM to TO of the special course
    SR2_RECOMP_BIN=build/linux_drawcap/sr2 extern/venv/bin/python tests/oracle/run.py \
        tests/oracle/scenarios/study/special_960.txt --target recomp --out traces/dcap_X \
        --env SR2_DRAWCAP=$PWD/traces/dcap_X/cap.bin --env SR2_DRAWCAP_STEPS=FROM:TO
    # its replay on the PC (must be equal on every frame)
    SR2_DRAWBENCH=traces/dcap_X build/linux_drawcap/sr2
    # the console's app
    extern/venv/bin/python scripts/build_vita.py --drawbench
    # cap.bin (and drawbench.txt) into ux0:data/sr2/port/drawbench/, the app run from its bubble

The host functions src/dx6 is handed (d3d_draw_gen's vertex makers, the deferred lighting's) are
named by `D3D_CAP_NAME` (src/hle) so that a PC capture finds them in the console's build.

The plan of run 2 (a 500-frame capture of steps 3300-3800, traces/dcap_mid): `drawbench_mid.txt`.
