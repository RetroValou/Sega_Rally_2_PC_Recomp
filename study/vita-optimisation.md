# PS Vita: making the static recompilation fast enough

What was measured on the console, what each change gained, and what is left.
The plan of record is TODO.md « NEXT — from 2026-11-15 »; the settled costs, rules and traps are
in platform/vita/docs/performance-facts.md; the Game HLE routines, their
proofs and their cores are in src/hle/README.md. The early plans and ideas
(2026-11-01 to 11-03: « Planned optimisations », the lettered ideas A-G
(« B. » the lift's own costs), « vitaGL's build options ») are in
study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`). Each section below is dated and says how it
was measured; ✅ measured on the console, 🔶 on Linux only.

## Where it stands (2026-11-09)

**The race frame on the console** (bench, lockstep, ms a frame of core 0 without the
harness; every run's trace equal to the one before):

| run | build | arcade, steps 2500-15000 | over 16.67 ms |
|---|---|--:|--:|
| 2026-11-02 | first console build | 81 | |
| pcr32 / pcr33 run4 | x87 stack without shifting, PCR-33 | 24.63 / 24.12 | |
| run9 / run11 | 16 HLE routines; vertex transform on the GPU | 22.97 / 22.10 | |
| run18 / run20 | -O2, direct calls; 0x454360 | 16.25 / 15.67 | 37 / 24 % |
| run23 / run24 | 0x452570 batched, light shader; frozen scenery, pad, grid pass | 15.29 / 14.87 | 14.4 / 8.7 % |
| run27 / run28 / run29 | NEON verdicts, place_fast, GC on core 2; MSAA 4x; tail probe | 14.28 / 14.36 / 14.44 | 5.0 / 5.5 / – % |

| run | build | champ10_1, steps 1500-24300 | over 16.67 ms |
|---|---|--:|--:|
| champ_run1 / run2 | before / after the championship's five routines | 25.2 / 21.72 | 76 / 57 % |
| run3 | 0x4810b0 loop, 0x4547b0, 0x454cf0 inline, 0x45d4a0 | 20.77 | 55 % |
| run4 | work counters (no code gain) | 19.50 | 46 % |
| run6 | freeze vs fades, 0x4810b0 cblend_fast + prefetch | 18.35 | 43 % |
| run8 | 2c365ce: `freeze_kb` 8 MB, 0x1000d440's lit branches | 18.28 | 42 % |
| run16 | 747b8a7: sprites on core 1, 0x1000cf30 | 18.80 (whole run) | 59 % |
| run17 | 2f34a39: steps 1-2 of the slow-frames plan | 17.96 | 47 % |

**Done, by kind** (details in the dated sections and src/hle/README.md):
- The lift: the x87 stack without shifting (PCR-32), the icall ring off, cold paths
  (PCR-33), -O2, direct calls (PCR-39), the lookup cache (PCR-37/38).
- Game HLE: 33 of 80 routines (fast builds only), each checked call by call.
- Core 1 (the render thread): every vitaGL call, the vertex transform (shader), the
  lighting (`defer_light`, `light_shader`), the textures' and back buffer's conversion,
  the title's `.bg`. Core 2: sound, the sampler, vitaGL's GC.
- Copies cut: frozen scenery (`freeze`, `freeze_lit`, the fades' colours resent;
  `freeze_kb` 8 MB since 2026-11-07).
- Picture options (fast builds): MSAA 4x on the display, mipmaps, `uv_clamp`, `ckey_fix`;
  the shader cache made whole with « Loading shaders... » at a first start.

**Where it binds now:** core 0 alone; core 1 has 12-18 ms free in the slow sections, the
GPU waits little. arcade is near 60 fps (5 % of frames late); champ10_1's two dense
courses are not (run6/run8: course 1 ~20 ms, course 2 21-23.6 ms). Left: TODO.md « NEXT SESSION ».

**Measured and not to re-propose** (each in its section):
- A vertex cache for the draw's copy: the vertices are 65-88 % unchanged frame to frame,
  but no exact cache saves core 0 that copy (« The draws' vertices frame to frame »);
  the inexact one is too risky (owner).
- `buffers` 2 changes nothing in lockstep (run29); MSAA costs ~0.1 ms (run28).
- The link order of the hot functions and not drawing objects wholly in the fog: taken
  out by the owner (« The plan from here »).
- The GPU is not the bound (run8: 0.45 ms of wait a race frame); vitaGL's core-1-only
  flags gain nothing while the render wait is near 0.
- `freeze_lit` without the ban of refilled sources made models and the crowd flicker
  (« The slow frames' levers 1-3 »).
- bench.csv's `mesh_lit` counted lit meshes twice before 2c365ce. (A claim that the sampler
  charges the last lifted function entered, written in « champ10_1 run6 », was wrong:
  calls put g_cur_func back.)

## champ10_1's first race: the peaks and which functions make them (2026-11-09) ✅

Owner: « the functions the championship calls, the peaks of the first race; find the hot
ones, the peak-makers first, for the readable layer ». Data: run8's bench.csv and sampler
(console, 2c365ce), run3's hot probe (console, f15ea49), and a new PC run counting every
lifted function's calls in each frame (traces/cs9_champ10_1: build/linux_fast_hot, the
fast build with the hot probe, `SR2HP_CALLS=1300-5800`; trace equal to lw_champ10_1, 6/6
shots identical). In lockstep a frame's calls are the same on both machines (same lift,
same HLE set but the terrain's caller, native since 12cfdc8), so the PC's counts read
against the console's times (`study/tools/call_spikes.py`).

**The race** is steps ~1300-5700 (the load at 5750). Console, ms a frame without the
harness: steps 1500-1999 14-16, **2000-3749 18-22 (57-100 % over 16.67 ms)**, 3750-5699
12-16. The step (gate) stays at 3.5-4.1 ms everywhere: the excess is the draw (10.5 →
16-17 ms). Two kinds of peak:

**1. The plateau, steps 2000-3749** (+5.8 ms a frame over steps 4100-5499: 20.13 against
14.37). Per frame it draws more (draws 168 → 196-224, lit meshes 57 → 90-99, faded vertices
176 → 4 000-6 300, KB copied 98 → 127-171). Calls a frame (PC count), dense against flat: a
light kind found only there (MGameGL 0x10003f40 157 against 0, 0x1000c870 66/1, 0x1000c680,
0x1000c8b0, 0x1000c2d0 47/0: point lights), the draw path +45-47 (0x10005170, 0x10005dd0,
0x1000db40), MGameGL 0x1000f1d0/0x1000f250 +35, exe 0x4810b0 +20 (79/59). Where core 0's
time goes (run8 sampler, ms a frame, dense − flat):

| function | dense | flat | more | state |
|---|--:|--:|--:|---|
| exe 0x4810b0 `object_color_fade` | 1.37 | 0.09 | **+1.28** | Game HLE shim, no kernel |
| MGameD3D 0x10005170 + 0x10005dd0 (the draw hook, SetTransform) | 3.25 | 2.36 | +0.90 | shim / lifted; the time is src/dx6's front end (host) |
| MGameGL 0x1000db40 `mesh_draw` | 0.43 | 0.28 | +0.15 | shim |
| MGameGL 0x1000b520 | 0.10 | 0.00 | +0.10 | lifted |
| exe 0x47bed0 (scene walk) | 0.40 | 0.31 | +0.09 | lifted |
| MGLBackground 0x10002f80, MGameD3D 0x10005360, exe 0x45e2f0, 0x478390, 0x47c050 | | | +0.04-0.06 each | lifted / shims |
| the point-light kinds (0x10003f40, 0x1000c870, 0x1000c2d0...) | | | +0.01-0.03 each | lighting deferred to core 1 (core 1's light +2.8 ms, it has 12 ms idle) |

The sampler's [sample] blocks list the top 30 only (~77 % of the samples); the rest of the
5.8 ms is spread thin, and the copies for the render thread ([prof] vcopy +0.34, rec +0.18).
run3's hot probe (before the freeze fix) gave the same order: 0x4810b0 +2.84, then
DrawIndexedPrimitive (src/dx6) +0.8 and Blt +0.4.

**2. Isolated peaks**: 29 single frames in the race 6 to 30 ms over their 8 neighbours'
median (12.2 ms on average; 2958 +18.9, 2197 +12.9, 2683 +10.3, 2332 +13.2, 4883, 5333,
5513/5514). They are **deterministic**: 29 of the 30 of run6 are at the same steps in run8.
The bench's work counters do not move in them. **They call the same lifted functions as
their neighbours, the same number of times** (2958: 7 436 calls against a median of 7 468,
no function more than ±6; 2197, 2683, 2332, 3304 alike; no function runs only in them, over
the 29). So they are not game code that runs more: they are host work on core 0 tied to the
content (src/dx6's front end, the freeze, the command list's memory, vitaGL ❓), and no Game
HLE or kernel removes them. What does: a console probe of core 0's host parts per frame
(TODO.md « NEXT SESSION » 2: a hot-probe bench with `SR2HP_SPIKE_US=25000`, whose `h` lines
split the slow frames' host time by import).

**For the readable layer** (rules.md « Readable layer », D15): the only game routine that
makes the first race's plateau is **exe 0x4810b0 `object_color_fade`** (+1.28 ms, the
largest single guest cost there), with its leaf **exe 0x491670 `color_lerp`**: both shims
without a kernel. Leaves first: 0x491670's kernel, then 0x4810b0's (its object and item
fields named from proof first, readable-layer.md §4a). A kernel alone gains nothing; it is
what lets TODO.md « NEXT SESSION » 3b move the pre-lit two thirds to core 1 (core 1 has
12 ms idle in this section). Next in weight, all small (≤ 0.15 ms): 0x1000db40 (shim),
0x1000b520 and 0x47bed0 (lifted: worth a look, not yet a case). The draw path's +0.9 ms is
our own host code (src/dx6), not a routine for the layer.

### The isolated peaks are not src/dx6's work either (2026-11-09, later) ✅ on Linux

run9 (the owner's diag bench of 12cfdc8, the reference from now on: traces/vita_probe_2026-11-09/
champ_run9; it stops at step ~10 700, bench.csv cut at 1 MiB) equals run8 over steps 1500-9000
(16.22 against 16.14 ms a frame, traces equal), with the same 30 isolated peaks. New per-frame
bench columns (work.h): src/dx6's time on the game's thread (`dx6_draw_ns`, `dx6_surf_ns`,
`dx6_present_ns`), the command list's bytes and growths, the draws newly frozen, the guest bytes
compared or hashed. Linux run traces/cw9_champ10_1 (build/linux_fast_hot with WORK=1, the render
thread on; trace equal to lw_champ10_1, 6/6 shots): at the 29 peak steps every counter equals its
neighbours' (compared bytes, copied bytes, new freezes, uploads; d3d_draw's time within the
noise), but at the race's end (5333, 5513: the result screen's texture). So the same work, done
more slowly on the console: a cost of the platform there (vitaGL, the memory, the kernel ❓).
The console's answer: sr2_diag 6b59c615… (51d695a + these probes; `--hotprobe --fast-inaccuracy
--bench`) on the card: its hot probe profiles apart the frames 6 ms over the median of the 8
before (`SR2HP_SPIKE_REL`, the Vita's default), and bench.csv carries the new columns.

### run11: the isolated peaks are sr2.log's lines (2026-11-09, evening) ✅

The owner's run11 of sr2_diag 6b59c615 (hot probe with SR2HP_SPIKE_REL=6000, the new bench columns;
traces/vita_probe_2026-11-09/champ_run11, run11_sr2.log, run11_hotprobe.txt): 23 isolated peaks in
race 1, all at run9's steps. The hot probe's slow-frame profile (windows 6-14): **exe 0x452570 6.11 ms
own in a peak frame against 1.29** (its native code: the visibility batch), everything else within
±0.6. In 4 peaks (1436, 2332, 2462, 3810) d3d_draw itself took +7 ms with the same work; in the others
src/dx6 did not move. What both do once in such a frame: **a line of sr2.log**. stderr is line-buffered
to ux0: (main.c), so each line is a write to the memory card by the printing thread, here core 0:
- the diagnostics' NEON self-check (src/hle/MGameGL/cull.c, SR2_DIAG builds) prints at each power of
  two of the centres checked: 25 lines a run, inside 0x452570's batch;
- the freeze's « found changed » and « N vertices changed » (src/dx6/d3d/freeze.c, every fast build,
  release included, up to 32 + 32 lines): 2324 → peak 2332, 2454 → 2462 (fz_frame counts 8 behind).
Neither is the game's: the original writes no such log. Fix (platform/vita/system/log.c, exact, nothing on
screen): stderr's write function replaced by a copy into a 256 KB ring; a thread made by
pthread_create (core 2, cores.c) writes the ring to the card through the stream's own write. Same
lines, same order, a few ms later; `log_sync=1` in options.txt writes directly (a crash then loses no
line). sr2_diag 5bbb73cb… on the card; the owner's next bench says whether the peaks are gone.

### run16: the sprites drawn on core 1, MGameGL 0x1000cf30 natively (2026-11-10) ✅

sr2_diag of 747b8a7 (sr2.log « linked 2026-11-10 19:43:29, commit 747b8a7 »), the owner's run16
(traces/vita_probe_2026-11-10/champ_run16): trace identical to run15's. Whole run **18.80 ms a
frame** (run15 19.17). Against run15, a frame on average:

| steps | what | run15 | run16 |
|---|---|--:|--:|
| 1300-1449 | before race 1's start (0x1000cf30's models) | 26.05 (p50 27.43) | **22.60** (p50 22.12) |
| 16297-22236 | race 2 with the sprite pass (rain) | 25.60 (p50 22.69) | **23.26** (p50 20.24) |
| 17000-21999 | there, draw_us alone | 17.08 | **14.57** |
| 1450-5699 | race 1 (neither) | 18.24 | 18.60 |
| 5700-15999 | (neither) | 15.80 | 16.08 |

The two changes give ~3.5 ms a frame before a start and ~2.5 ms a frame in the rain. The sections
neither touches are 1-2 % slower, the game's logic (gate) as much as the drawing (race 1 gate 3.86
→ 4.01 ms, nothing changed in it): run-to-run variation of the console 🔶, to see on the next run.

### run15: the sorted fades' list on the console (2026-11-10) ✅

sr2_diag of bcccec0 (« linked 2026-11-10 07:28:27, commit bcccec0 »; the sorted list of handed-over
fades, exe 0x425170 as Game HLE), the owner's run15 (traces/vita_probe_2026-11-10/champ_run15): trace
identical to run13's. **Whole run 19.17 ms a frame** (run12 19.65, run13 21.48: the best so far).
Against run12, a frame on average: race 1 (steps 1450-5699) 18.55 → 18.24 ms (p95 24.8 → 23.5),
5700-15999 15.96 → 15.80, races 2-3 (16000-24399) 25.56 → 24.52 (p95 30.1 → 29.3). Race 1's dense
part (2000-3749): dx6_draw_ns 3.31 → 3.47 ms (run13 8.36: the scans gone, sr2.log « scans 0 »),
the bytes copied 150 → 106 KB, draw_us 16.66 → 15.53 ms. The fades on core 1 now give what they
promised: 158 057 handed over by step 3600, 6 183 made on core 0.

### run14: run13's build again (2026-11-10) ✅

The owner's run14 (traces/vita_probe_2026-11-10/champ_run14, run14_sr2.log): sr2.log says « linked
2026-11-10 00:32:29, commit ec75299 », run13's build, though the card held sr2_diag.vpk of bcccec0
(sha256 e08cbff0…, linked 07:28): the package copied, not installed. Its figures repeat run13's
(trace identical; whole run 21.03 ms a frame against 21.48; race 1 steps 2000-3749: dx6_draw_ns 8.2
ms against 8.4 and run12's 3.3): run13's slowdown is reproducible, the sorted list still to measure.
Before reading a run: the build line of sr2.log.

### run13: the fades' list made core 0 slower (2026-11-10) ✅

sr2_diag of ec75299 (the fades on core 1, the lit path's fades, the sprite pass's device methods,
sr2.log from core 2), the owner's run13 (traces/vita_probe_2026-11-10/champ_run13): traces equal to
run12, but **slower: 19.94 → 21.82 ms a frame**, course 1 worst (step 3500: 21.6 → 33.1 ms), course 2
slightly better (17000: 24.3 → 23.1, the sprite pass). The bench's dx6_draw_ns says where: d3d_draw
3.5 → 13.5 ms a frame at step 3500, growing through the race at the same draw count. Cause: the
list of handed-over fades (src/dx6/d3d/freeze.c fd_list): a frozen mesh whose fade is made on core 1
stays stale in guest memory for good, so its entry never leaves; the list grew to thousands and
every draw scanned it (fd_find, fd_cover, d3d_fade_flush), several times. The console confirmed what
the PC could not see (its fades: 270 000 handed over, 91 % made on core 1). Fixed (2026-11-10): the
list sorted by address, lookups by binary search, a range query looks at the neighbours only
(champ10_1 on Linux: 0 full scans; traces and shots identical; d3d_draw 0.11-0.15 ms a frame against
0.11-0.13 before the fades moved). To measure on the console again.

### Why champ10_1's first race is heavier than arcade's (2026-11-09, night)

Owner's question. PC runs of the fast build with the work counters and each frame's calls (traces/
cw9_arcade, cw9_champ10_1, cs9_champ10_1; traces and shots equal to lf_arcade / lw_champ10_1): counts,
the same on the console in lockstep ✅. Arcade's race 1 = steps 1500-5399, champ10_1's dense part =
2000-3749. A frame on average:

| | arcade race 1 | champ10_1 race 1 (dense) |
|---|--:|--:|
| faded vertices (exe 0x4810b0) | 0 | 5 000 |
| lit meshes / their vertices | 23 / 1 694 | 93 / 5 082 |
| point lights (MGameGL 0x1000c870, c2d0, c680, c8b0, 0x10003f40) | 0 | 47-157 calls |
| draws / vertices drawn | 133 / 5 766 | 171 / 9 413 |
| bytes copied for the render thread | 59 KB | 133 KB |
| pre-lit meshes | 103 | 66 |
| exe 0x4770b0 / 0x477600 calls | 0 | 225 / 28 ❓ |
| lifted calls | 6 401 | 6 980 |

Console cost of the difference, from run12's work fit (R² 0.85, a hint: the counters move together):
fades 1.9 ms, bytes copied 1.6 (~40 KB of them the fades' colours resent to the frozen copies), draws
1.3, vertices drawn and lit 0.9: **~5.7 ms**, as measured (arcade ~14.3 ms a frame, champ10_1's race 1
dense part 20-21). The shots (s3000 of champ10_1, s2000 of arcade) show why 🔶: arcade's first course
is a desert in daylight, open and sparse; champ10_1's is a stage at dusk through a village (houses,
palms, the crowd, the helicopter), the cars' lights on: point lights and lit meshes, more models, and
the fades in that village section. Levers, in order: the fades on core 1 with their colours made at
the draw (also removes the 40 KB of colour copies: ~2.5-3 ms here), then the draw count (35 µs a draw).

### run12: the log off core 0, the peaks gone (2026-11-09, night) ✅

sr2_diag 5bbb73cb (log.c), the owner's run12 (traces/vita_probe_2026-11-09/champ_run12, run12_sr2.log).
`vita_bench.py diff champ_run11 champ_run12 --from 1500 --to 24300`: traces equal; race 1's isolated
peaks **23 → 6**, p99 of all frames **47.0 → 32.1 ms**, mean 20.21 → 19.94 ms (hot-probe build). The six
left are the race's edges, not the race: 1432 (its first frame, 210 ms waiting for the render
thread), 1592 and 1612 (the countdown: programs made on core 1, a heavier step), 5333, 5513-5514 (the
finish and the results screen's texture).

## champ10_1 run8 (2c365ce, 2026-11-09) ✅

The owner's bench of the diagnostics app built from 2c365ce (`freeze_kb` 8 MB,
0x1000d440's lit branches as Game HLE), traces/vita_probe_2026-11-09 (run7 on the card
is an interrupted start: empty bench.csv). `vita_bench.py diff champ_run6 champ_run8
--from 1500 --to 24300`: traces equal over every step; total 18.35 → 18.28 ms a frame
(gate 5.10 → 5.16, draw 12.59 → 12.46), over 16.67 ms 42.9 → 42.4 % (without the diag
frames), p99 29.80 → 29.44 ms. The freeze's store is no longer full: 0 meshes refused for
room (run6: 146), at most 4 802 KB kept. Both changes are neutral on the console (within
the noise): kept, as neither makes the game slower (rules.md « Game HLE »). The slow
sections are the same (course 1 steps 2250-3500 at 18.5-22.2 ms; course 2 21-23 ms).
The work fit (R² 0.80) still ranks the kept-copy KB (3.4 ms), the lit meshes (2.6 ms),
the draws (2.3 ms) and the sprite items (1.5 ms) first.

## The console's hot profile of 2026-11-03 (run7) ✅

`build/vita_hot_bench` (SRCH40002, normal accuracy, no HLE) on arcade:
traces/vita_hot_2026-11-03 (hotprobe.txt appends: `hotprobe_run6.txt` is an
aborted first start whose windows 16-29 waited ~60 % for the render thread,
its log overwritten; `hotprobe_run7.txt` the run). run7: 15 961 frames, trace
equal to run5's, 25.66 ms a frame (pre 0.85, gate 4.98, draw 19.82) plus the
harness's 11.78 outside it. The gate `0x4287f0`'s own 31 % of the samples is
that harness (46 reads of the clock a frame, not a spin), so
`study/tools/hot_now.py` leaves it out and scales the rest to 25.66 ms.
Race windows 9-58 (500 s, 13 034 frames). The probe's per-call cost inflates
the functions called most (1 000+ a frame).

| ms/frame | incl | calls/frame | function | status |
|--:|--:|--:|---|---|
| 2.27 | 3.17 | 1420 | exe:0x452af0 | candidate (wrapper reaching 3e30 through COM) |
| 2.21 | 5.36 | 21 | MGameGL:0x1000cce0 | candidate (vertex loop, indirect call) |
| 1.24 | 1.29 | 1540 | MGameGL:0x1000c5f0 | HLE |
| 0.98 | 1.06 | 1582 | MGameGL:0x10003e30 | HLE |
| 0.94 | 0.89 | 874 | MGameGL:0x1000c2d0 | candidate (point lights) |
| 0.84 | 4.15 | 1 | exe:0x452570 | candidate (the loop over 452af0) |
| 0.77 | 0.79 | 24 | exe:0x478390 | HLE |
| 0.49 | 1.56 | 1009 | MGameGL:0x1000c850 | HLE |
| 0.40 | 1.12 | 530 | MGameGL:0x1000c870 | candidate (an icall target) |
| 0.38 | 0.57 | 229 | exe:0x488a77 | library (signature) |
| 0.18 | 0.20 | 286 | exe:0x488630 | library: `__ftol` |

Native imports: DrawIndexedPrimitive 1.38 ms, PeekMessageA 0.47, Blt 0.28.
The step side is smaller than the 2026-11-03 estimate (0x478390 0.77 ms,
not ~2.8): the drawing walk 0x63b9f5 holds ~18 of the 25.7 ms, and its hot
part is MGameGL's vertex path (db40/d440 → cce0 → c5f0/c850/c870/c2d0) and
exe 0x452570/0x452af0. Those are the next HLE candidates, in that order.

## vitaGL's GPU profile on the console (2026-11-03, run8) ✅

`sr2_gpu_bench` (fast, diag, bench, vitaGL HAVE_PROFILING; built 20:36, before the
Title HLE) on arcade: traces/vita_gpu_2026-11-03 (sr2.log, run8). Bench: 24.11 ms a
frame (pre 0.78, gate 6.04, draw 17.29), render wait 2.05, harness 12.90.
vitaGL's own lines, per frame (wall time between swaps, so the harness is in it):

| phase | frame | vitaGL's draw calls (core 1) | draws | waiting for the GPU |
|---|--:|--:|--:|--:|
| title and menus (steps < 1300) | 40.3 ms | 0.68 ms | 87 | 2.25 ms |
| race (steps 2500+) | 38.2 ms | 1.12 ms | 109 | 0.45 ms |

The GPU is not the bound in the race: vitaGL waits 0.45 ms a frame for it. The
render thread's own work is the vertex transform (prof `xform` 5.7-6.9 ms) and
vitaGL's draw calls (1.1 ms): well under the game thread's ~24 ms. Core 0 (the
game's code) bounds the frame; the HLE and core 0's own work stay the lever.

## The HLE measured on the console (2026-11-03, run9) ✅

`sr2_diag.vpk` of 8814c6c (16 HLE routines, the cleared-Lock fill; fast, diag, bench,
GPU profile) against run8 (the same build kind, 11 routines, before the Title and
lighting work): traces/vita_hle_2026-11-03 (sr2.log, run9). Trace equal to run8's.
Per frame, bench.csv (ms; harness outside):

| phase | run8 pre+gate+draw | run9 | render wait run8 → run9 |
|---|--:|--:|--:|
| title (frames 411-576) | 140.3 | **36.0** | 0.00 → 1.37 |
| race (steps 2500-15000) | 24.58 | **22.97** | 1.76 → 2.80 |
| whole run | 24.11 | 21.75 | 2.05 → 3.00 |

prof (race, last three quarters): guest 18.43 → 16.39 ms (the HLE's 2.0 ms of core 0);
xform 4.8, draw 2.4 unchanged; swap 2.83 → 3.73. vitaGL: GPU wait 0.62 → 0.75 ms.
In the race a third of the gain goes back into waiting for the render thread: with
core 0 faster, core 1's frame (the vertex transform, vitaGL's calls, the swap) starts
to show. The title went from 7 to ~28 frames a second in the bench (its frame is no
longer the patcher's per-pixel calls). The diag build's own probe costs ~7.7 ms a
frame (prof `probe`): the release app is faster than these numbers.

## The vertex transform on the GPU (2026-11-03, fast-inaccuracy only)

run9 showed core 1 in the race frame (render wait 2.8 ms). Its per-vertex work was
the transform (prof `xform` ~4.8 ms): a 4x4 product, d3d_viewport_clip's two
divisions and the fog dot for each vertex. With SR2_FAST_INACCURACY, d3d.c's
draw_run folds world x view x projection and the viewport's mapping into one
matrix per draw (or the pretransformed path's scale and offset), and the vertex
shader applies it (hal_draw_state.xform, gfx_gl.c's VS); a vertex is only its
fields copied. Exact builds keep xform 0: their shader path is the old one
(probe 7/7, menus 9/9 shots equal on build/linux). Fast build on Linux
(build/linux_fast: linux_hle + -DSR2_FAST_INACCURACY on d3d.o; since 2026-11-04 `make GAMEHLE=1 FAST=1`, gfx_gl.o too):
probe, arcade, menus traces equal; shots: probe and menus equal but one pixel,
arcade 1 to 5 pixels over a 2 % difference a shot (RMSE ≤ 0.08 %).

Console ✅ (2026-11-04, run11 of sr2_diag.vpk of 1614a71 against run9;
traces/vita_xform_2026-11-04, sr2.log; trace equal to run9's over every step).
bench.csv, ms per frame, mean (harness outside):

| phase | run9 total | run11 total | render wait run9 → run11 |
|---|--:|--:|--:|
| title (frames 411-576) | 36.15 | 37.29 | 1.37 → 0.88 |
| race (steps 2500-15000) | 22.98 | **22.10** | 2.80 → 2.01 |
| whole run | 21.75 | 21.01 | 3.00 → 2.29 |

The race's p50 is unchanged (19.70 → 19.78): the gain is in the frames that waited
for core 1. prof (core 1's `xform`, mean of the windows after the first quarter):
5.08 → 2.00 ms, swap 3.99 → 3.20 (the windows of the two runs are not aligned:
an order of size). vitaGL: GPU wait per frame 0.96 → 0.89 ms, its draw calls
0.99 → 1.05. The title's draw +1.6 ms (33.27 → 34.88) is not explained ❓. The
picture by eye: not yet reported by the owner ❓. run10 (22:53) stopped at step
~1645 without bench.csv: a start cut short, not used.

## The changes of 2026-11-04 (owner away; not run on the console) 🔶

Each checked on Linux (traces equal to traces/gc_*, shots 0 px or as said);
their gain on the Vita is ❓ until the bench (the 2026-11-04 test list, now in study/findings.md). Each can be
switched off in ux0:data/sr2/options.txt.

| change | where | core | Linux check | switch |
|---|---|---|---|---|
| copy n°1 out of d3d_draw | src/dx6/d3d.c | 0 | exact build 0 px | — |
| .bg pictures as one quad (D14) | src/hle, d3d_native_bg | 0 | 0 px at 640x480, RMSE ≤ 0.38 % elsewhere | native_bg |
| fields copied with one loop per format | d3d.c copy_all | 1 | 0 px vs before | — |
| vertices/indices in vitaGL's scratch, buffer objects | gfx_gl.c, hal_vita.c | 1 | held-pointer logic 0 px (SR2_GL_SCRATCH) | scratch |
| MGameGL's lighting on the render thread (D14) | MGameGL_hle.c, d3d.c | 0 → 1 | 0 px (same bits) | defer_light |
| one GL program per drawing case | gfx_gl.c | GPU | 0 px | shader_variants |
| kernel semaphores for the thread wake-ups | gfx_thread.c, hal_vita.c | 0, 1 | render thread 0 px | sema |
| exe 0x452570 (Game HLE 17) | exe_hle.c | 0 | 0 differ (check) | — |
| sound: mixer thread → BGM port | hal_vita.c | 2 | — | sound |
| probe per core; light/wait/busy buckets | prof.c | — | unit test | — |

## The title screen on the console, 2026-11-04 (run12, sr2_diag of d740925)

From traces/vita_crash_2026-11-04/sr2.log (bench arcade, 960x544, native `.bg`):

| window | what | fps | core 0 (ms/frame) | core 1 |
|---|---|---|---|---|
| #4 | title loading and fade-in | 19.1 (p50 7.5 ms, spikes 487-864 ms: loading) | guest 24.1, wait 27.7 | busy 30.4, draw 20.0 |
| #5 | the title, steady | 36.3 (27.6 ms, p95 31.5) | guest 22.5, conv 4.96 | busy 0.55 (idle) |

- ✅ Steady title: core 0 is the bound; core 1 and the GPU idle (one draw:
  the native `.bg` quad, its picture cached). Was 37.3 ms (run11, before
  native `.bg`); now 27.6 ms with the bench's own cost in it.
- ✅ « conv » 4.96 ms = d3d_surface_locked's fill of the just-cleared back
  buffer, a memcpy of 2 bytes per pixel, 522 240 pixels. Now one row then
  row copies (exact: menus trace, events, 9/9 shots equal on Linux).
- 🔶 guest 22.5 ms holds the bench harness (« harness 6.6 ms » a frame in the
  bench's line: the trace written each step), absent from the release.
- 🔶 Title 0x10131000 (the per-row routine, native branch) still 12-27 % of
  the samples: host code under it is d3d_native_bg's check of the source
  (a 600 KB memcmp each frame) and, while the picture changes (fade-in),
  the composite and a 2 MB texture job (core 1 « draw » 20 ms in #4). Not
  measured apart: a probe bucket around d3d_native_bg is the next step.
- ❓ The owner saw the title under 30 fps: run11's 37.3 ms is 27 fps; this
  run's steady title is 36 fps with the bench. To measure on the release.

## Where core 0 goes, and why frames slip (run21/run22, 2026-11-05) ✅

The owner's console runs of the hot-probe bench, sr2_diag of bfc4b7e
(18 HLE routines, vsync on), `arcade`, 960x544: run21 and run22, traces
equal to each other and to run20 over every step (copies in
traces/vita_probe_2026-11-05/run21, run22, hotprobe_run22.txt, run22_log/).
Figures: race steps 2500-15000, the bench's frame (pre + gate + draw, the
harness apart), `vita_bench.py report`, `hot_now.py`/`hot_spikes.py` on
windows 6-37, the per-core lines of sr2.log.

| run | mean | p50 | p90 | p99 | > 16.67 ms | > 20 ms |
|---|---|---|---|---|---|---|
| run18 | 16.25 | 16.00 | 18.43 | 22.87 | 36.8 % | 4.8 % |
| run20 | 15.67 | 15.41 | 17.81 | 21.79 | 24.5 % | 2.6 % |
| run21 | 15.27 | 14.87 | 17.22 | 21.29 | 15.6 % | 1.4 % |
| run22 | 15.38 | 14.95 | 17.37 | 21.08 | 16.6 % | 1.6 % |

- ✅ **Core 0 is the only bound in a race.** Core 1 (render thread) is busy
  ~6.5 ms of a ~22 ms diag frame (xform 1.8, draw 1.8, light 1.4, blit 0.2,
  swap 0.5), idle the rest; the game thread waits for it 0.02 ms a frame.
  The GPU is not the bound (swap 0.5 ms in a race; the 15 ms swaps of the
  menus are vsync's wait at 60 fps). Clocks already at their maximum
  (arm 444, bus 222, gpu 222, xbar 166 MHz).
- ✅ **The frame, core 0, mean 15.4 ms:** the step (`0x470fd0`, 3 calls a frame
  from the gate, one of them a step) 4.35 ms incl, very steady (gate p95 4.33);
  the drawing walk (`0x470ff0` → `0x418b00`) ~9 ms incl, which carries the
  variation; pre 0.8. In the walk: MGameGL 0x1000db40 → 0x1000d440 (draw a mesh,
  119 calls) 3.2 incl, of which DrawIndexedPrimitive's native front end 2.0
  (rec 0.5, vcopy 0.9: one memcpy of ~200 KB of vertices a frame, lcmp 0.25);
  exe 0x47bed0 3.15 incl; 0x46cfc0 1.31; 0x452570 1.24 (HLE); 0x454500 0.96.
- ✅ **The profile is flat.** Own time: the hottest lifted function is 1.09 ms
  (0x452570, already HLE); the top 20 make ~6 ms, the rest a tail of ~900
  functions. At least 7 200 lifted calls a frame (only the sampled ones count).
  No single routine left whose rewrite would save more than ~1 ms; 2 HLE
  slots of 20 remained (12 of 30 since the owner raised the limit, same day).
- ✅ **Slow frames are where the scenery is dense, not random.** By 250-step
  bucket the draw walk goes from 8-9 ms to 12-13.6 ms (steps 6000, 8250,
  10000, 13250, 13750, 14500: 58-82 % of the frames over 16.67 ms), while
  the step stays at ~4 ms. Between them, sections under 1 % slow. So the
  stutter the owner sees is sustained (~50 fps for a few seconds in the dense
  places), and a cut of ~3 ms in the walk would remove most of it.
- ✅ **The frames over 25 ms are the diagnostics' own:** 92 of 119 are exactly
  120 frames apart (the [prof] window report, frame mod 120 = 9/12/15). Not
  in the release. ReadFile/CreateFileA appear only in windows 16 and 28 (the
  stage changes of `arcade`): no file streaming in a race.
- 🔶 **Code layout.** The hot set is small but scattered: 94 % of the own
  samples are in 200 functions, 690 KB of ARM code, spread over 18.5 MB of
  the 40.8 MB of text (168 4 KB pages, 71 64 KB pages; `nm` of
  build/vita_fast_release/sr2.elf). The flat profile with no hot spot fits
  instruction-cache and TLB misses. B5 (a link order putting the hot functions
  together) is exact and cheap; its gain is a guess until measured.
- 🔶 **Calls.** Each lifted call writes the 8 registers and the flags out and
  reads them back, saves g_cur_func and pushes a dummy return (B3): ~40
  instructions, so ~0.7-1 ms a frame at 7 200+ calls. Exact; a lifter change.
- ❓ 60.000 Hz against the screen's ~59.94: with vsync on, one picture shown
  twice every ~17 s (the gate's deadline runs on the clock, not on vblank).

What would make the picture steady, by cost:
1. A fixed 30 fps mode (an option, off by default: rules.md « Enhancements »):
   two steps per drawn frame, the game's own catch-up path at a fixed count.
   Core 0: 2 × (4.35 + 0.8) + ~9-13.6 ≈ 19-24 ms of a 33.3 ms budget: no
   slipped frame even in the dense sections. Changes the state as the
   original's catch-up does (which steps are drawn), so never in parity runs.
2. The link order of the hot functions (B5), measured with the bench.
3. The lifted call without the full spill (B3): every function gains a little.
4. The last 2 HLE slots on what grows in the dense sections (to find: a
   hot-probe of the dense buckets alone, steps 10000-10250 and 13250-14000).
5. Gate on vblank when vsync is on (the doubled picture every ~17 s).
Moving work to core 1 has run out of native work to move: what is left on
core 0 is the game's own code (rec/vcopy are the copies a deferred draw
needs). Lifted code cannot run on two cores at once (one machine lock), so
offloading more means HLE of pure readers from a snapshot (C2), limited by
the 20 slots (30 since the owner's raise, same day).

## The draws' vertices frame to frame, the HLE reviewed, what more HLE or the GPU could take (2026-11-05)

**What d3d_draw copies, and how much of it is unchanged** ✅ (Linux, build/linux_fast
= FAST=1 GAMEHLE=1, `arcade` at 640x480, `SR2_VSTAT=1`: src/dx6/d3d.c hashes every
draw's vertices and indices per address and size, a line every 600 presents;
traces/vstat_arcade, its trace identical to traces/gc_arcade over 16 418 steps).
In a race, a frame draws 70-200 times, 135-260 KB of vertices and 20-36 KB of
indices (the console's vcopy 0.9 ms is that copy). Of those bytes:

| what | unchanged since the last draw at that address and size |
|---|---|
| all vertices, first course (frames 1800-10200) | 78-88 % (and drawn the frame before: the same) |
| all vertices, second course (frames 10800-15600) | 65-80 % |
| pre-lit vertices (FVF 0x1e2) | 69-93 % |
| screen-space vertices (0x1c4: HUD, 2D) | 16-45 % |
| indices | 95-100 % |
| vertices lit where drawn (defer_light): the draw's copy | 59-78 % (one output array, several meshes a frame) |
| ... and their source (MGameGL's model data) | 89-99 % |

So most of what core 0 copies each frame is the same as last frame. A cache cannot
save core 0 that work exactly: to know the bytes are unchanged it must read them
(a hash or a compare costs about what the copy does), the lifted code's stores have
no write tracking, and the game rewrites the rest each frame. What it can do:
- exact: nothing worth it on core 0; on core 1, the unchanged meshes kept in GPU
  buffers instead of converted and uploaded each frame (core 1 and bandwidth only);
- fast-inaccuracy, D14 (the picture only): a draw whose (address, size) has hashed
  the same N frames running and is drawn once a frame sends only its address;
  core 1 reads guest memory itself a frame later and keeps its GPU copy if equal.
  When the game rewrote it meanwhile, that mesh shows a frame early or torn for
  one frame; never game state, and the guest window is always mapped. Gain on
  core 0: the static share of vcopy, ~0.5-0.7 ms a race frame (estimated).
  **An idea kept, not applied (owner, 2026-11-05: too much risk).** Its risks:
  a mesh read by core 1 while core 0 rewrites it (a frame early, or torn
  across old and new vertices: ARM orders no memory between cores); an
  address the game's allocator gives to something else after the mesh was
  trusted (a frame of nonsense triangles, worst at a stage load); none of it
  reproducible, so not provable by the deterministic shots. If ever done:
  an options.txt switch off by default, everything invalidated at loads and
  when a draw's texture, format or index count changes, and core 1 counting
  how often what it read differs from its copy.

**The HLE code reviewed** (src/hle, game_hle.h, gfx_native.h, d3d.c's defer path):
- 🔶 The 18 routines still cost 2.59 ms of own time a race frame (run22): exe
  0x452570 1.09 ms is the 1 420 sphere verdicts (e30_verdict), ~0.77 µs = ~340
  cycles each for 12 multiplies, 12 adds and a few compares: each call reloads
  every global (the matrix pointer, the planes, the near distance, the overlap
  test) through a function pointer the compiler cannot inline. A batch form
  (one call for the whole list, the matrix and planes loaded once, the same
  float operations) stays within the rule (no new slot); estimated −0.4 to −0.6 ms.
- 🔶 The dispatcher (HLE_DISPATCH) is a linear search of the module's table at each
  entry (12 in the exe); a switch would do. Small (a few thousand entries a frame).
- 🔶 icall_fn (exe_hle.c) is a one-entry cache shared by the +0x100 and +0x28
  lookups: 0x452570 misses it 3-4 times a frame. Small.
- ✅ The defer_light path of hle_cce0 returns without setting eax, ecx, edx, the
  flags and xmm0-7 as the lifted loop would (D14, never in check builds). Its six
  call sites (MGameGL 0x1000d36d … 0x1000d4d1, `call [0x10012a04]`) overwrite
  eax/edx and the flags before reading them (lifted code read); ecx and xmm not
  followed to their next write ❓ (traces equal, so no reader seen in the scenarios).
- 🔶 Core 0 goes three times over the deferred vertices: hle_cce0's memmove into the
  output array, d3d_draw's copy, light_still's memcmp against the source (lcmp
  0.25 ms). The source is 89-99 % unchanged; with the D14 scheme above the last
  two could go for the stable meshes.
- 🔶 cvt_m (the deferred lighting on core 1) calls libm's nearbyint per channel;
  hle_cvt_i32's add-and-subtract trick would do in MXCSR's default mode (core 1 only).
- ✅ The published pointers (sr2_hle_e30_*) are compared against the current lookup
  before use, so an unloaded or moved MGameGL cannot be called through them.

**If everything were HLE** ✅ (counts from the lift and run22): the lift holds
20 496 functions (exe 4 208, the 30 DLLs the rest); a race samples 899 of them
(exe 710, MGameGL 82, MGameD3D 60, MGInput 32). Core 0's race frame (15.4 ms)
is 12.5 ms of guest code and 2.9 ms of native imports. Outside the 18 routines
(2.6 ms), the guest's own time is flat:

| next functions not yet HLE | their own time a race frame |
|---|---|
| 2 (MGameD3D 0x10005170, MGInput 0x10008630) | 0.55 ms |
| 10 | 1.84 ms |
| 20 | 3.00 ms |
| 50 | 5.24 ms |
| 100 | 7.13 ms |
| 300 | 9.36 ms |

The routines done so far took 40-70 % off what they replaced. At ~60 %: the 2
slots left ~0.3 ms, 20 more ~1.8 ms, 100 more ~4.3 ms, all ~880 ~6 ms (15.4 →
~9.5 ms): rewriting the game's race code by hand, months, and against the rule's
20. Worth doing: the 2 last slots on MGameD3D's draw chain (0x10005170 /
0x1000517a / 0x10005dd0, 126 calls a frame, 0.70 ms own together: ~5.5 µs of
wrapper per draw) and MGInput's pad update (0x10007106 / 0x10008630 /
0x100056c0, ~0.6 ms incl a frame); then the general levers (B5 link order, B3
lighter calls), which act on all 12.5 ms at once.

**What the GPU could take** 🔶: only work whose result the game does not read.
- Already there in fast builds: the vertex transform, fog, the texture blend and
  colour key.
- The vertex lighting (MGameGL's directional colour and point lights, 1.4 ms on
  core 1 today) as a vertex shader: frees core 1, not core 0 (the copies stay),
  and the picture is no longer bit-equal (D14, measured "close").
- The unchanged meshes as GPU buffers (above): core 1 and bandwidth.
- Exe 0x454500's grid pass (second course only, 1 call a frame there, ~1 ms incl
  with 0x454360's HLE): its points wrapped to an 8-unit grid could be placed by a
  vertex shader in one draw, under D14, if a static look shows it writes no
  game state.
- Not the culling (0x452570's sphere tests): the game reads the verdicts at once;
  not the particles (the RNG); not the scene walk itself.
What stays on core 0 is the game's own code, which the GPU cannot run.

**The limit raised to 30** (owner, 2026-11-05): rules.md « Game HLE », design D13,
src/hle/README.md, game_hle.h. 18 used, 12 left. With the table above (~60 % of each
replaced function's own time): the next 12 candidates' own time is ~2.2 ms, so ~1.3 ms
to win, on top of the batch form of 0x452570's verdicts (no slot).

## Done 2026-11-05 (owner: « point 2, the lighting as a shader »)

- ✅ exe 0x452570's verdicts in one call (src/hle/README.md): exact, checked (0 differ),
  traces and shots equal; the console's gain to measure (estimated −0.4 to −0.6 ms).
- ✅ `light_shader` (src/dx6/README.md): MGameGL's lighting by the GPU, 1 per vertex
  (RMSE 0.02-0.04 % against the CPU's on arcade's shots), 2 point lights per pixel
  (an enhancement; the cars a little smoother). 2 by default in fast builds (owner,
  2026-11-05, against « enhancements off by default »: exact builds and parity checks
  never have it); the console's cost still to measure: it moves ~1.4 ms off core 1 (not the bound) and adds fragment
  work at 2. vitaGL's handling of the uniform arrays and the loop is not seen yet.

## Frozen models: what the code shows, and a design (owner: « detect the 3D models
## that do not move and freeze them at each race load ») 🔶

What draws the meshes: MGameGL 0x1000db40 (119 a frame) sets the matrix (device
+0x148) and calls, by the mesh's type (+0x18), 0x1000d440 (0xa), 0x1000d320 (0xb),
0x1000d1f0 (1) or 0x1000d290. 0x1000d440: with the lights off ([0x10012958] zero)
the draw is given **the mesh's own vertices** ([mesh+0], the model's data as
loaded); with them on, 0x1000cce0 (via [0x10012a04]) writes the lit copy into the
one output array [0x10012920] and that is drawn. Then the device's +0xc4 (MGameD3D,
the patcher's hook, then DrawIndexedPrimitive) with (vertices, count +0xc,
indices +4, index count +0x10). So the pre-lit scenery is drawn straight from its
model data, which matches SR2_VSTAT: the pre-lit vertices 69-93 % unchanged, the
indices 95-100 %, the lit sources 89-99 %.

A design, not built (the same kind of risk as the inexact cache, but bounded):
1. 0x1000d440 as a Game HLE routine (it is short: flags, two stores, the call
   through [0x10012a04], the device call), leaving the machine as its lifted code
   does, which also names the draw for d3d: « the mesh at M, its vertices V, n,
   its indices I, ni, from the model's data » (only on the lights-off branch).
2. src/dx6 freezes such a mesh at its first draw after a race's load: one copy
   made on core 0 then, uploaded once by core 1 into a GPU buffer kept for the
   race; the later draws of (M, V, n, I, ni) send only that key: no vcopy, no
   conversion, no upload. Every frozen mesh is dropped at each stage load
   (a texture flood / the loading screen's present, or the game's load
   function's entry through the harness's watch map).
3. Core 1, idle 16 ms a race frame, hashes a slice of the frozen meshes' guest
   memory each frame (e.g. 128 KB: all of them within ~20 frames) and unfreezes a
   mesh whose bytes changed; reading while core 0 writes can only cause a false
   change, which unfreezes (the safe side). The drawing never reads live memory.
4. « Fixed values in the code »: from Linux runs of every course in the exact
   build (deterministic), the meshes that ever changed, named by their model
   file and offset (the heap moves, a file offset does not; addresses and sizes
   only, rules.md #9), into an exclusion list in analysis/; those never freeze.
Risk left: a mesh that changes in a way no Linux run showed is drawn stale for
at most the verify period (~0.3 s), then corrected; never game state. Gain:
the static share of core 0's copy (~0.5-0.7 ms) and core 1's conversion and
upload of those vertices. A fast-inaccuracy switch, off until measured.

**Built 2026-11-05** (the design above, simplified): 0x1000d440 HLE + `freeze` (src/dx6/README.md).
Not the world-matrix test (MGameGL's world is model x view) nor the analysis/ exclusion
list: a mesh found changed once is never frozen again (arcade: 3-5 of ~1 200 a course).
Core 0 no longer copies 60-215 KB a race frame (Linux); the console's gain to measure.

## run23 on the console (85970cb: 0x452570's batch, light_shader 2) ✅

traces/vita_probe_2026-11-05/run23 (+ run23_log, hot23.txt), race 2500-15000, traces equal to run22:

| | run22 | run23 |
|---|---|---|
| frame mean / p50 / p90 (ms) | 15.38 / 14.95 / 17.37 | 15.29 / 14.64 / 17.19 |
| frames over 16.67 ms | 16.6 % | 14.4 % |
| exe 0x452570 own (ms) | 1.09 | 0.73 |
| core 1 busy / its lighting (ms) | ~6.3 / 1.2-2.0 | ~5.0 / 0.03 |

- The batch: −0.36 ms of 0x452570 (estimated 0.4-0.6). The GPU lighting: core 1
  −1.3 ms, the GPU still not the bound (swap 0.55 ms).
- ❗ A 4.5 s stall at the race's start (frame ~1419, « the game has waited 3000 ms;
  carrying out: job »): the render thread compiling the new programs (the lit
  cases 0x2531…, made at their first draw; vitaGL compiles at run time). Its
  max frame 1 164 ms is that. vitaGL keeps compiled shaders on the card: to see
  whether the next start still stalls. If it does: make the light programs at
  the loading screen.
- The screen refreshes at 59.9401 Hz (sr2.log): the game's 60.000 Hz gate shows
  one picture twice every ~17 s with vsync on.

## The plan from here (owner, 2026-11-05)

1. NEON for the batch of sphere verdicts (exe 0x452570 → MGameGL e30_batch): four at a
   time, scalar when an input is denormal (NEON flushes them); ~0.3-0.4 ms estimated.
2. pcrecomp: lighter calls (B3: the registers and flags not stored and loaded at every
   call when nothing reads them); ~0.7-1 ms on all the lifted code; last (owner).
Taken out of the plan (owner): the link order of the hot functions (B5) and not drawing
the objects wholly in the fog.

## run24 on the console (395cd69: frozen scenery, the pad, the grid pass, MGameD3D, the cache) ✅

traces/vita_probe_2026-11-05/run24 (+ hot24.txt; the release's first start after it:
rel395_log/), race 2500-15000, traces equal to run23:

| | run23 | run24 |
|---|---|---|
| frame mean / p50 / p90 (ms) | 15.29 / 14.64 / 17.19 | 14.87 / 14.28 / 16.46 |
| frames over 16.67 ms | 14.4 % | 8.7 % |
| course 1 / 2 / 3 mean (ms), slow | 14.49 6.6 % / 14.72 10.8 % / 15.44 21.0 % | 14.36 5.0 % / 14.23 6.2 % / 15.01 14.6 % |

- The grid pass (course 3) ~2.9 ms a call (run23 3.1): less than hoped; its own native
  work ~2.1 ms a call (0.63 ms own at 0.3 calls a frame): to look at.
- The release's first start: « vitaGL's shader cache: 181 folders made »; 22 programs made
  at their first draw, 0.4-1 s each (a first start: the cache was empty). The second start
  is the test of the cache (programs made ahead, a few ms each).
- [freeze] on the Vita: 110-140 KB a frame drawn frozen; « found changed » counted in the
  hundreds: the « no room » path (malloc or the 4 MB budget) was counted as a change and the
  KB kept printed « zu » (newlib's printf has no %zu). Now apart (« without room ») and %u.
- The shaders' load (owner: spread it, cores 1 and 2?): GL is the render thread's only
  (vitaGL has one context); the compiler (SceShaccCg) could run on core 2 if our Vita
  shaders were Cg compiled to GXP by us, with our own cache. First: the second start's log;
  then, if a first start still hitches, draw a missing case with the main program (CPU
  lighting) and make its program when core 1 is idle; core 2 only for a perfect first start.

## vitaGL's levers, read (owner, 2026-11-05; vitaGL unchanged)

- Its garbage collector thread had affinity 0 (any core, the game's included): now on
  core 2 (vglSetupGarbageCollector, hal_vita.c).
- The shader compiler runs at SHARK_OPT_UNSAFE (-Ofast): a lower level may compile
  faster; the GPU is not the bound. To measure.
- vglGetShaderBinary / vglShaderGxpBinary: the GXP binaries of our ~25 programs can be
  dumped once on a console and shipped in the vpk (app0:shaders/, built, not committed:
  the console's compiler made them), loaded at start in milliseconds; a program whose
  source hash differs, or one not shipped, is compiled and cached as now. The plan for
  the stall at a first start (owner's « precompiled in the vpk »).
- MSAA: only on the display's render target (vglInit*), not on framebuffer objects. Our
  picture goes through an FBO (readbacks, sizes): MSAA needs drawing the race straight
  to the display (4:3 too: a centred viewport and scissor), the FBO kept for the menus.
- Anisotropic filtering: accepted and ignored (1x). Mipmaps: supported
  (glGenerateMipmap): less shimmer on far textures, an enhancement to try.
- Supersampling: our FBO at a larger size, downscaled at the blit: GPU fill to measure.

## run27 on the console (318f304: NEON, the grid pass's fast placement, vitaGL's GC on core 2) ✅

traces/vita_probe_2026-11-05/run27 (+ run27_log, hot27.txt), race 2500-15000, traces equal
to run25: mean 14.86 → 14.28 ms, p50 14.27 → 13.80, p90 16.44 → 16.03, frames over 16.67 ms
8.5 → 5.0 % (run22 this morning: 15.38 ms, 16.6 %). Course 3 (the grid pass) 14.98 → 13.81 ms,
slow frames 14.0 → 3.4 %. NEON: 2 097 152+ centres, 0 differ from the scalar code. [freeze]:
2 found changed, 0 without room, ≤ 1.2 MB kept. Shaders: the start-up step had run (marker
17:44); this start made 21 programs ahead in 320 ms. run26 is empty (a start cut short).

## run28 on the console (dbbbff7: MSAA 4x, race drawn straight on the display) ✅

traces/vita_probe_2026-11-05/run28 (+ run28_log, hot28.txt), sr2_diag (fast hot probe + bench),
race 2500-15000, traces equal to run27 over every step (`vita_bench.py diff`). sr2.log: « msaa 4x:
drawn straight on the display », vsync on, 59.9401 Hz. `buffers` was not in this build (3 display
buffers, vitaGL's default).

| | run27 | run28 (MSAA 4x) |
|---|---|---|
| frame mean / p50 / p95 (ms) | 14.28 / 13.80 / 16.67 | 14.36 / 13.88 / 16.77 |
| draw mean (ms) | 9.59 | 9.69 |
| frames over 16.67 ms, all / without diag frames | 5.0 % / 4.2 % | 5.5 % / 4.7 % |
| p99 without diag frames (ms) | 18.22 | 18.34 |

- MSAA 4x costs ~0.1 ms a race frame and ~0.5 point of slow frames: at the edge of one run's
  noise (run21 and run22, one build, differ by 0.11 ms). The GPU is still not the bound in a race.
- The owner's eye on the picture: to report.

## The slow frames' tail, read again (run27/run28, 2026-11-05 evening) ✅

`vita_bench.py report/diff` now print a `tail:` block (frames over 16.67 ms and 20 ms, p90,
p99, with and without the frames a diagnostic slowed, the slowest 250-step slices).

- **A third of the slow frames above 20 ms were the diagnostics' own.** Slow frames bunch at
  frame numbers 9, 12 and 15 modulo 120 (the [prof] window: its report's synchronous writes to
  sr2.log), 312 frames of 12 489. Without them: 4.2 % (run27) / 4.7 % (run28) over 16.67 ms,
  0.3 % over 20 ms, p99 ~18.3 ms instead of ~23.4. So the release's tail is smaller than the
  diag bench says, and the hot probe's slow-frame profile was polluted: in windows holding a
  stage load, `surf::Blt` (the present, where PROF_FRAME reports) and ReadFile/CreateFileA
  dominated it.
- **The real tail is the drawing, in the dense scenery.** Slow frames without the diag ones:
  draw median 12.6 ms against 9.5 in the others; the step (gate) median 4.0 ms, as in the others
  (only ~40 slow frames have a gate over 6 ms). Slices: steps 10000 (47-54 % slow), 8250
  (35-37 %), 3250 (22-28 %), then 6000, 13250, 13750. Race windows only (no stage load):
  what grows is spread over the scene walk: exe 0x452570 (+0.3-0.8 ms own, the visibility
  verdicts), 0x47bed0 (+1.45 ms incl), 0x46cfc0 (+0.6 incl), MGameGL 0x1000d440 / MGameD3D
  0x10005170 (+0.4-0.6 incl), DrawIndexedPrimitive (+0.3). No single routine: more objects
  seem to pass the culling there (🔶: the probe did not count calls in slow frames).
- **Built for the next run (sr2_diag of this evening):** the frames in which a diagnostic wrote
  are marked (prof.c's `sr2_prof_writes`: the [prof] report, its CSV, the [freeze] line; the hot
  probe's own window report) and kept out of the slow frames' profile (the S line's 5th field
  counts them) and flagged in bench.csv (`diag` column); the hot probe counts each function's
  calls in the slow frames (`c` lines; sampler side, from the functions it has seen run, up to a
  millisecond of the next frame), shown by `hot_spikes.py` next to the average frame's calls.
  Then: more calls in a slow frame = more objects drawn (the dense sections: a draw-distance or
  per-object cost lever), the same calls = each costs more (a routine to rewrite).

## run29 on the console (the tail probe, `buffers` 2) ✅

traces/vita_probe_2026-11-05/run29 (+ run29_log, hot29.txt), sr2_diag of 123dd8a's tree
(« 95255b9+changes » in sr2.log: built before the commit), race 2500-15000, traces equal to
run28. sr2.log: `[hal] 2 display buffers`, msaa 4x straight on the display; options.txt had
no line set (no `[opt]` line).

| | run28 (3 buffers) | run29 (2 buffers) |
|---|---|---|
| frame mean / p50 / p95 (ms) | 14.36 / 13.88 / 16.77 | 14.44 / 13.84 / 16.68 |
| render wait mean (ms) | 0.05 | 0.05 |
| over 16.67 ms without diag frames / p99 | 4.7 % / 18.34 | 4.2 % / 18.10 |
| diag frames | 312 (inferred) | 124 (the `diag` column) |

- `buffers=2` changes nothing measurable in lockstep (render wait 0.05 ms either way); its
  point is one frame less of latency in play, which the bench does not see. Kept at 2.
- **What the slow frames are** (run29, race 2500-15000, diag frames out, 512 of 12 364):
  - 489 are the drawing: draw median 12.6 ms against 9.5 in the other frames, gate 4.0
    against 3.6. They are just over: **median 0.6 ms over 16.67, p75 1.2, p90 2.2**. A cut of
    ~1 ms in the dense slices would remove more than half of them, ~2 ms about nine in ten.
  - 23 are in the gate, of which the long ones are the bench's own clock: at a few points the
    game re-bases its frame timer and the gate's spin (`0x4287a0`, QueryPerformanceCounter)
    then reads the lockstep clock one tick at a time through a whole budget (166 666 reads at
    10 MHz, ~175 ms on the console: steps 7987, 8303, 13516, 13787; hot window 20: 23 812
    calls of 0x4287a0 per slow frame). In play the spin waits on the real clock: not a cost of
    the game. Others are stage loads (5974-6156 with a 1.34 s frame, 10911-11093).
- **The hot probe's calls (`c` lines, new):** in a slow frame the game draws **~50 % more
  meshes**: MGameGL 0x1000db40 / 0x1000d440 and MGameD3D 0x10005170 194-219 calls against
  132-141 (windows 5-14, 17-26); MGameGL 0x1000fa80, 0x1000cbe0, 0x1000c850 alike. The cost
  per call is about the same. So the slow frames are the dense scenery's object count, not a
  routine that gets dearer. Per extra mesh ~40 µs of core 0: the draw chain (db40 → d440 →
  5170 → DrawIndexedPrimitive's native front end: rec, vcopy, lcmp) ~10-15 µs, and the scene
  walk's per-object code (exe 0x47bed0 +1.6 ms incl in a slow frame, 0x46cfc0 +0.7,
  0x45e2f0 +0.35, the visibility loop 0x452570 +0.4-1.3 own).
- **Where to cut, by what a slow frame adds** (each 🔶 until measured):
  1. The lit meshes' copies. With `light_shader` the GPU lights the vertices, yet core 0 still
     copies each lit mesh into MGameGL's output array (hle_cce0's memmove), then into the
     draw (vcopy: 67-177 KB a frame in run29's [freeze] lines, more on course 2) and compares
     it with its source (lcmp 0.2-0.5 ms). The source is the model's own data (89-99 %
     unchanged): freezing the lit meshes as the pre-lit ones are (their source, not the
     output array) would take vcopy and lcmp off core 0 for most of them: ~0.5-1 ms a frame,
     more in the dense slices where the count grows. Fast builds, picture only.
  2. The draw chain per mesh: MGameGL 0x1000db40 as Game HLE (it picks the mesh type, sets
     the matrix and calls d440: lifted-call overhead ~200 calls a slow frame), and the
     DrawIndexedPrimitive front end's `rec` (0.36-0.41 ms). 8 HLE slots left.
  3. The scene walk's per-object code: exe 0x46cfc0 (shown removable with equal traces,
     2026-11-02: graphics only) and 0x45e2f0 as HLE; 0x47bed0's own time.
  4. General: pcrecomp's lighter calls (B3), every lifted call cheaper.
  5. The bench: mark the frames in which the gate spun more than a few reads (a `spin`
     column) so its re-bases stop counting as slow frames.

## The textures' edges and mipmaps (fast builds, 2026-11-05 evening) ✅ on Linux

Owner: lines on the borders of transparent textures, a dark halo at keyed edges, lines on a
menu logo; mipmaps wanted. Built (src/dx6/README.md « The textures' edges and mipmaps »):
`uv_clamp`, `ckey_fix` (keyed textures are premultiplied as converted: the shader divides by
alpha), `mipmaps` (2 trilinear). Checked on Linux, build/linux_fast (FAST=1 GAMEHLE=1), at
1280x720 (build/res_test scenarios), full-size shots (harness `SR2H_FULLSHOT=1`, new):
- menus (traces/gx0_menus720 → gx1_menus720): trace equal, 11/11 full shots **identical**:
  the menus' pictures do not go through these paths on Linux (the .bg pictures are one quad
  already clamped; the backgrounds are written through the back buffer). The owner's lines
  on a menu logo on the Vita are **not explained yet**: a console screenshot is needed.
- arcade (traces/gx0_arcade720 → gx1_arcade720): trace equal over 16 417 steps (picture
  only); full shots RMSE 2.2-5.7 % (mipmaps: distant textures smoother); by eye: the stray
  red texels on the trees' borders gone, distant fences and grass less noisy, keyed edges
  a little softer.
On the console: not run yet (sr2_diag of this evening on the card; the programs' list now has
the five CKEY 3 cases, so the first start makes the programs again once).

## The slow frames' levers 1-3 (2026-11-05 night, owner: « if the picture does not change »)

1. **The lit meshes' freeze (`freeze_lit`): built, then turned off by default.** Keyed by the
   lit mesh's source (dl.src) and frozen like the scenery. Linux 1280x720: traces equal, but one
   shot 3 568 px off (s11000, 369 « found changed »): a 30-draw probation (the source's hash the
   same each draw) brought the shots to identical. The owner's console run of it (release of
   f99cf10+changes, 19:29): models and the crowd flickering; sr2.log 2 567 « found changed »,
   dozens of different meshes (35-453 vertices) at one source address (0x03afcba0) in one frame:
   the lit source is sometimes a buffer the game refills, not model data. Off (`freeze_lit=0`);
   the lever needs a source known to be static (not found yet).
2. **MGameGL 0x1000db40 as Game HLE** (the 23rd): the 0xa meshes straight to 0x1000d440's routine.
3. **exe 0x46cfc0 and 0x45e2f0 as Game HLE** (the 24th and 25th: 25 of 30 used).
Proofs (Linux, build/linux_fast GAMEHLE=1 FAST=1): probe, menus, arcade, SALU traces equal to the
exact build's (traces/h3_* against traces/gc_*), gate 1 24/24; arcade at 1280x720 full shots
identical to the build without them (gx3 against gx1). Check build (traces/hc3_*): exe 0 differ;
MGameGL's printed differences are ecx off by one only, in 0x1000db40 and 0x1000d440 (a per-draw
count the check's double run of the draw increments twice). Gains: to measure on the console
(each routine stays only with one).

Also (owner, same night): mipmaps made at a texture's first upload only (a texture rewritten in
a race keeps none: vitaGL makes the levels with GPU transfers, a suspect of the flickering);
`mip_bias` -1.0 by default (« blurred too near »). The bench package now plays `champ10_1`
(the 10-year championship, its courses slow per the owner): its hot profile is the next HLE list.

## freeze_lit back on, with the sources' ban (2026-11-05 night) ✅ on Linux

The owner confirmed the flickering gone with freeze_lit off. A source address seen with two
sizes is now banned (fz_src_banned); with it, `SR2_OPT_FREEZE_LIT=1`: arcade 1280x720 full shots
identical to freeze_lit=0 (traces/gx5_arcade720 against gx6_arcade720, same binary), champ10_1
6/6 shots identical (fz5_champ10_1 against fz0_champ10_1), SALU trace equal; arcade 6 « found
changed » (5 without), 103 lit sources banned. On by default (owner), with a warning in
src/dx6/README.md and options.txt.

Found on the way: in champ10_1 the scenery's freeze (pre-lit, on since 2026-11-05) finds 1 793
meshes changed **without** freeze_lit, 1 791 of them colours only (12 vertices median, 902 max):
the championship's courses rewrite some pre-lit vertex colours (exe 0x4810b0 / 0x491670 below,
a colour blend: 🔶). Each such mesh is drawn one frame with its former colours, then copied. Not
seen by the owner; to fix (the same ban does not catch it: same size).

## champ10_1 on the console (sr2_diag a355c4a3, run1) ✅

traces/vita_probe_2026-11-05/champ_run1 (+ _sr2.log, _hot.txt). 24 211 frames, 25.2 ms a frame
(draw 17.8, gate 6.6); 76 % of frames over 16.67 ms. By 1000 steps: 13-43 ms. Hot windows (own
ms a frame, the gate's harness apart; load windows 1-5, 22-23, 36-37, 51-52, 76, 81-83 left out):

| courses (windows) | guest ms | what dominates (own ms a frame) |
|---|---|---|
| lit (4-15, 77-80) | 18-28 | MGameGL lighting: 0x1000c700 1.3-6.3, 0x1000cce0 1-2.4, 0x1000c840/c830 0.6-1.7, 0x1000c2d0 1.3-2.5 |
| (7-15, 26-34, 59-62, 77-78) | 11-28 | exe 0x4810b0 1.5-4.6 and 0x491670 1.6-4.8 (1 021 calls a frame) |
| (53-75) | 19-25 | exe 0x454cf0 1.4-1.8 + 0x454360 1-1.4; MGameGL 0x10003a80 ~1 and 0x1009808c ~1 |
| (24-35) | 8-12 | exe 0x4770b0 / 0x477600 ~0.5 / 0.35, 0x452570 |
| 60-61, 71-72 | — | 0x4287a0: the bench's lockstep clock spin (not the game) |

What they are (static look, MGameGL and exe bytes, 🔶 until checked):
- MGameGL 0x1000c700: c5f0's colour (normal · light, the same SSE steps) and a second term
  (normal · [0x10012880] + [0x100113d0], × [esi+0x2c], + [esi+0x20], max [0x100129d0]) packed at
  +0x14. Called per vertex by 0x1000c830 (c700) and 0x1000c840 (c700 then c2d0) through
  0x1000cce0's [BASE+0x129e8]: kinds the cce0 routine declines, so the whole vertex loop runs
  lifted on core 0, and outside the deferred lighting (core 1 / GPU).
- exe 0x491670: (c0, c1, t) the RGB of c1 - c0 per channel × t (cvtsi2ss, cvtss2si), added to
  c0, packed. Pure. Called ~16 times per object by 0x4810b0 (thiscall, 13 x87 instructions),
  itself per object from 0x46cfc0 (whose drop left the traces equal, 2026-11-02: graphics only).
- exe 0x454cf0: 1 070 bytes, 42 x87, 18 indirect calls, from 0x454357; a grid pass like
  0x454500 (already HLE), calling 0x454360 (HLE).
- MGameGL 0x10003a80: `jmp 0x1009800f`, sr2-patcher's code (its .sr2 section, MIT): the
  projection (x87, 0x1009808c) of the widescreen patch.

## The championship's four candidates as Game HLE (2026-11-05/06 night) ✅ on Linux

Owner: the limit raised to 50 (rules.md, D13, src/hle), the four in order. 30 of 50 used.
1. MGameGL 0x1000c700 (+ 0x1000cce0's routine takes the kinds c830/c840; in fast builds they are
   deferred to the draw: core 1, the CPU's lighting there, the GPU's shader not taking the
   second term).
2. exe 0x491670 (the colour blend) and 0x4810b0 (the per-object fade).
3. exe 0x454cf0 (the screen-space sprites pass; every step as the lifted code, its 15+ indirect
   calls' targets cached).
4. MGameGL 0x10003a80: sr2-patcher's widescreen projection (the original 0x10003a88 left lifted).
Proofs (build/linux_fast GAMEHLE=1 FAST=1): probe, menus, arcade, SALU traces equal to the exact
build's (traces/h4_*), gate 1 24/24; champ10_1 trace equal to the fast build without them over
24 373 steps and 6/6 shots identical (h4_champ10_1 against fz5_champ10_1); arcade 1280x720 5/5
full shots identical (gx7 against gx5). Check build, now counting differences per routine:
c700, cce0 0 differ (champ10_1 580 563 / 1.83 M calls); exe 0x491670, 0x4810b0, 0x454cf0, 0x45e2f0
0; 0x46cfc0's differences (xmm lane 0) are the check's double run (its callee 0x4810b0 rewrites the
items it reads); 0x10003a80 first differed in xmm0/1 at every call: the check's own (out is also
the input, written by the lifted 0x10003a88 before the routine named it: hle_touch moved before
the call); rerun (traces/hc7_champ10_1): 0x10003a80 4 455 572 calls, 0 differ. 0x454cf0's
differences are ecx off by one only (0x17c/0x17d: the 2D device's draw count, as 0x1000db40's).
Gains: to measure on the console (champ10_1 bench). Packages: build/vita_pkg sr2_diag.vpk
(95b3f08f…) and sr2.vpk (9ac74289…, release, LTO); the card was not mounted, not copied.

## champ10_1 run2 on the console, and what still lags (2026-11-06) ✅

The owner's bench of sr2_diag 95b3f08f (the five championship routines in), copied to
traces/vita_probe_2026-11-06/ (champ_run2, sr2.log, hotprobe.txt; hot_run2.txt its last run).
`vita_bench.py diff champ_run1 champ_run2 --from 1500 --to 24300`: traces equal (first
difference at step 24 374, the end); **25.73 → 21.72 ms a frame** (draw 18.40 → 14.43, gate 6.55
→ 6.52); over 16.67 ms 76.4 → 56.9 %. Hot probe build: the release is faster by an amount not
measured (the probe's counting is inside `guest`).

By 1000 steps (bench.csv, diag frames out): the lag is **two courses**, not the loads:

| steps | mean ms | over 16.67 | hot windows | core 0's top own ms a frame (probe) |
|---|---|---|---|---|
| 2000-3999 | 27.6-28.3 | 99-100 % | 6-13 | exe 0x4810b0 **3.9-5.5** (HLE), 0x452570 1.1, 0x47bed0 0.5 |
| 16000-22999 | 24-38 | 72-100 % | 47-67 | exe 0x454cf0 1.9 (HLE), 0x454360 1.2 (HLE, 250 calls at 4.8 µs), 0x452570 1.2, MGameGL 0x10003a80 0.7 (HLE, 388 calls), exe 0x45d4a0 0.5, 0x46b7a0 0.34 |
| the others | 12.6-18.5 | 1-51 % | 20-44 | flat: 0x452570 1.2-1.6, then < 0.7 each |

The frames over 100 ms at 18000-21000 (windows 54, 63) are the bench's lockstep clock spin
(0x4287a0, 63 000 calls a frame there: study above, « What the slow frames are »), not the game.
Core 1 has room: idle 11-17 ms a frame in both courses (sr2.log [prof] core 1).

**exe 0x4810b0** (the candidate of src/hle/README.md « Which core »). Measured on Linux with a
temporary count (build/linux_fast, champ10_1, traces/fs_champ10_1: trace equal to h4_champ10_1):
995 k calls, 213 k of them fade (21 %), **15.1 M vertices, 71 a fade** (8 to 2 047; most 16-128),
3 649 distinct meshes. The faded meshes' draws: MGameGL 0x1000d440's pre-lit branch 526 k (src/dx6
reads the colours, on core 0 for the copy or the freeze's compare), its lit branch 248 k (0x1000cce0
copies the 32-byte vertices on core 0, then the lighting), 0x1000d290 175 (lifted). So the
colours are read on core 0 in a third of the draws: moving the loop to core 1 needs the fade made
on core 0 before those reads (cce0, d290) and at the draw for the pre-lit ones. On the console
it costs ~1 µs a vertex: the routine copies the lifted loop's stack and register traffic for every
vertex, three conversions through `double` each. Plan: first an exact faster loop on core 0 (only
the last vertex leaves the stack slots and registers, the conversions in `float` on the VFP's
round-to-nearest, the colour sets read once), then the core-1 move for the pre-lit draws if
course 2000-3999 still lags.

**Course 16000-22999**, new and reworked routines, by core-0 time to win (probe ms a frame):
1. exe **0x4547b0** (new): the second grid pass, the sibling of 0x454500; its ~250 calls of
   0x454360 a frame run the faithful routine (4.8 µs each). The same `place_fast` (items but the
   last get only the result): ~1.2 ms.
2. exe **0x454cf0** (HLE, 1.9 ms own, 3.9 incl): the items but the last without the x87/stack
   emulation, calling MGameGL 0x10003a80's projection and the sphere test natively, and the
   vector helpers 0x46b7a0, 0x46b730, 0x46b7c0, 0x46b660, 0x46b580, 0x46b5a0 inline (~0.8 ms of
   them a frame): ~1.5-2 ms.
3. exe **0x45d4a0** (new): 5 calls a frame, a loop of 128 items each through the 3D device's
   +0x90, +0xa8, +0xe8 (the projection), +0xf8, +0x1c, +0x98: 0.5 ms own, 0.9 incl.
4. exe 0x452570 (HLE, 1.1-1.6 ms in every course, ~0.85 µs a visibility entry): after the above.
Champagn 0x10006e10 (0.8 ms own, 2.2 incl, windows 68-70) is the end screen, not a race.
Expected: course 2000-3999 ~22 → ~18 ms of guest a frame, course 16000-22999 ~20 → ~16
(probe build); whether only the loads lag then is for the release bench to say.

## champ10_1 run3: the round of 2026-11-06 on the console ✅

sr2_diag 9fd17ba4 (f15ea49, hot probe + bench), traces/vita_probe_2026-11-06/champ_run3 (+ run3_sr2.log,
run3_hotprobe.txt, hot_run3.txt). `vita_bench.py diff champ_run2 champ_run3 --from 1500 --to 24300`:
traces equal over every step; **21.72 → 20.77 ms a frame** (gate 6.52 → 5.94, draw 14.43 → 14.07);
over 16.67 ms 56.9 → 55.3 %. The two lagging courses: steps 2000-3999 28.3/27.6 → 26.5/25.2 ms,
16000-22999 −1.5 to −2.7 ms a slice; both still 100 % over 16.67 ms.

Per routine (hot probe, own/incl ms a frame, the same windows by content):

| routine | run2 | run3 | gain |
|---|---|---|---|
| exe 0x4810b0 (fast loop), steps 2000-3999 | 4.69 (46.7 µs a call) | 3.91 (38.3 µs) | −0.8 |
| exe 0x4547b0 (new) incl, with its 0x454360 calls | 1.59 | 0.38 | **−1.2** |
| exe 0x454cf0 incl (helpers inline) | 3.86 | 3.41 | −0.45 |
| exe 0x45d4a0 (new) incl | 0.90 | 0.85 | −0.05: within the noise (~3 %) |

0x4810b0 barely moved without the per-vertex emulation: its cost is not the code. ~20 fades a
frame of up to hundreds of vertices, three 32-byte-strided streams (the two colour sets and the
vertices): each vertex misses the cache three times (~1 µs a vertex on the console). Next: prefetch
ahead in its loop (exact), then the move to core 1 for the pre-lit draws (src/hle/README.md « Which
core »). 0x45d4a0 has no measured gain, and no loss: kept (owner, 2026-11-06: removed only when slower).

## champ10_1 run4: the work probe on the console (2026-11-06) ✅

sr2_diag 3840a265 (749e45d, fast, light prof probe, bench, work counters: src/hal/work.h),
traces/vita_probe_2026-11-06/champ_run4 (+ run4_sr2.log). Traces equal to run3; 19.50 ms a frame (the
hot probe's own cost gone, not a code gain), 46 % of frames over 16.67 ms. `vita_bench.py work`:

| steps | ms | >16.67 | faded vertices | draws | frozen draws | KB copied | lit meshes | sprite items |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 1000 | 15.8 | 29 % | 0 | 203 | 172 | 62 | 184 | 0 |
| 2000-3999 (course 1) | 24.9 / 24.0 | 100 / 93 % | 6 018 / 5 098 | 196 / 209 | 63 / 67 | 293 / 289 | 206 / 177 | 0 |
| 12000-15999 | 14.0-15.1 | 1-17 % | 0-200 | 94-103 | 65-78 | 88-100 | 139-149 | 0 |
| 16000-17999 | 19.0 / 21.3 | 72 / 100 % | 0 | 139 / 137 | 87 / 98 | 92 / 97 | 121 / 141 | 193 / 224 |
| 18000-20999 | 25.4 / 25.0 / 23.5 | 99-100 % | 1 801 / 8 / 317 | 124-148 | 56 / 52 / 44 | 201 / 214 / 185 | 134-171 | 217-249 |

- **0x4810b0: 753 ns a vertex** as the game runs it, 364 ns again at once warm: half of it is the cache,
  and even warm it is ~160 cycles a vertex. 6 000 vertices a frame in course 1: **~4.5 ms**.
- **The fades break the scenery freeze.** Where they run (course 1, then 18000-20999) the frozen draws
  fall from 170 to 45-65 and the bytes copied for the render thread rise from ~60-100 KB to 200-300 KB a
  frame; and they stay broken after the fades stop (19000: 8 faded vertices, 214 KB copied, 25 ms): a
  mesh found changed is never frozen again. sr2.log: 2 308 « found changed », 146 « without room »,
  99 lit sources banned. Slices with the same draws but 2-3× the bytes cost ~3-4 ms more (19000 against
  17000: +117 KB, +3.7 ms). Fitted cost: 16 µs a KB copied (the counters move together: a hint).
- Course 2 (16000-22999) adds ~220-270 sprite items (0x454cf0) a frame: ~5-7 ms over the 14-15 ms of
  12000-15999 with the same draws (the fit's 26 µs an item is inflated by the course's other costs).
- Lit meshes (MGameGL 0x1000d440's lit branch, lifted): ~23 µs each by the fit, 120-200 a frame.

Order of work this gives: (1) the freeze and the fades (done 2026-11-06): a faded mesh keeps its frozen copy,
its colours sent to it instead of the mesh being banned, which also brings the core-1 idea (TODO.md « NEXT SESSION » 3b) in
at no extra risk of a stale reader for the frozen draws; (2) 0x4810b0's loop (prefetch; its warm cost);
(3) course 2's sprite pass (0x454cf0's items but the last without the emulation); (4) 0x1000d440's lit
branch as HLE.

## champ10_1 run6: the heavy frames on core 0, and what can move (2026-11-07) ✅

sr2_diag 49c31043 (347f14a: freeze vs fades, 0x4810b0 cblend_fast + prefetch; fast, light prof
probe, sampler, bench + work counters), traces/vita_probe_2026-11-07/champ_run6 (+ run6_sr2.log). run5
on the card is empty (an aborted start). Traces equal to run4 over every step.

| | run4 | run6 |
|---|--:|--:|
| ms a frame (1500-24300) | 19.50 | 18.35 |
| over 16.67 ms (no diag frames) | 46.0 % | 42.9 % |
| course 1 (2000 / 3000) | 24.9 / 24.0 ms | 19.7 / 20.0 ms |
| course 1 frozen draws, KB copied | 63-67, 289-293 | 145-147, 140-161 |
| 18000-20999 | 25.4 / 25.0 / 23.5 | 23.5 / 23.6 / 22.5 |
| « found changed » | 2 308 | 32 |
| 0x4810b0, ns a vertex (cold / warm) | 753 / 364 | 305 / 184 |

The freeze fix holds on the console (course 1 −4 to −5 ms). Still slow: course 1 (89 % of frames over
16.67 ms) and course 2 (steps 16000-22999, 72-100 %).

**Slow frames (> 17 ms) against fast ones, per course** (bench.csv, diag frames out; ms of core 0
without the harness):

| | frames | total | step (gate) | draw | faded v. | draws | frozen | KB copied | lit meshes | sprite items |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| course 1 > 17 | 1 824 | 20.3 | 3.9 | 15.6 | 5 784 | 210 | 154 | 147 | 201 | 0 |
| course 1 ≤ 16.67 | 296 | 15.9 | 3.6 | 11.6 | 1 333 | 184 | 134 | 104 | 145 | 0 |
| course 2 > 17 | 6 296 | 25.0 | 7.1 (median 4.9-5.0) | 17.2 | 635 | 163 | 103 | 117 | 147 | 216 |
| course 2 ≤ 16.67 | 476 | 13.3 | 2.9 | 9.7 | 78 | 101 | 43 | 65 | 66 | 112 |

Course 2's gate mean is the bench's lockstep clock spin (0x4287a0, 1.3 ms a frame in the sampler there,
not the game); its median is +1.3 ms over the flat sections (3.65): some step work grows there too ❓.

**The sampler, per course** (sr2.log's [sample] blocks mapped to the [bench] step lines; ms a frame,
heavy section against the flat steps 4200-15000; the frame gate 0x4287f0 and the clock spin 0x4287a0
left out: the harness). A sample is the innermost lifted function running (`g_cur_func`, put back
by every call at its return), host code it calls included. MGameD3D 0x10005dd0 is a 30-byte
SetTransform(WORLD) wrapper (device +0x64, src/dx6 dev_SetTransform: a 64-byte copy); its 1.64 ms
here against 0.20 ms own (+0.06 SetTransform) in run3's hot probe is not explained ❓. **Corrected
2026-11-07, later:** this paragraph first said the sampler never puts g_cur_func back at a return
and charges the last function entered, and read 0x10005dd0's share as the draw after it: wrong
(pcrecomp's RECOMP_CALL and RECOMP_ICALL restore it, and so does every HLE routine's call). The
« draw submission » rows below add 0x10005dd0 to 0x10005170 on that wrong reading.

| course 1 (1800-3699) | ms | flat | | course 2 (15600-22699) | ms | flat |
|---|--:|--:|---|---|--:|--:|
| draw submission (0x10005170 + the 0x10005dd0 tail) | 4.49 | 2.56 | | 0x454cf0 sprite pass (HLE) | 1.77 | 0 |
| exe 0x4810b0 fades (HLE) | 1.66 | 0.19 | | draw submission | 2.73 | 2.56 |
| exe 0x452570 visibility (HLE) | 1.35 | 1.53 | | exe 0x452570 | 1.52 | 1.53 |
| exe 0x47bed0 scene walk | 0.61 | 0.25 | | MGameGL 0x10003a80 + a88 projection | 0.76 | 0 |
| exe 0x478390, 0x46cfc0 (HLE) | 0.79 | 0.47 | | exe 0x45d4a0 (HLE) | 0.54 | 0 |
| MGameD3D 0x10005360 | 0.35 | 0.21 | | MGameGL 0x1000fa80 | 0.43 | 0.14 |
| MGameGL 0x1000cce0, 0x1000db40 | 0.54 | 0.31 | | exe 0x4547b0 (HLE) | 0.36 | 0 |
| core 0 vcopy / rec ([prof]) | 1.19 / 0.71 | 0.69 / 0.42 | | 0x47af90, 0x47b030, 0x45a310, 0x46d240 | 0.72 | 0.04 |
| | | | | MGameGL 0x1000c2d0, 0x1000f1d0, 0x10003e30 | 0.62 | 0.03 |

Core 1 in the same windows ([prof], frame incl. the harness ~28-31 ms): busy 15.9 ms in course 1
(light 4.2, xform 3.4, draw 3.1), 12.0 in course 2; **idle 12-18 ms a frame**. The work fit
(R² 0.76): a draw 16 µs, a KB copied 14 µs, a lit mesh 29 µs (lifted 0x1000d440 branch), a sprite
item 27 µs.

**Each heavy element: rewrite, core 1, core 2** (rules.md « Game HLE », « Game HLE off core 0 »,
« Graphics that give up authenticity »):

1. **Course 2's sprite pass** (0x454cf0 + 0x45d4a0 + 0x4547b0 + the projection + its MGameGL/exe
   helpers, ~4.5-5 ms, the largest). *Rewrite* (exact, core 0): 0x454cf0's items but the last
   without the x87/stack emulation (TODO.md « NEXT SESSION » 3a, est. 1.5-2 ms) and the projection batched (NEON as
   0x452570's verdicts; sr2-patcher's three factors). *Core 1*: not as it stands — it calls the
   2D device (lifted) and MGameD3D counts its draws. A later form: the HLE builds the sprites'
   vertices and hands them to src/dx6 directly (as 0x10005170 does), the projection and vertex
   fill done at the draw on core 1 from a snapshot (camera, items, factors) — allowed only if no
   core-0 reader of those vertices, registers and the draw counter left as the lifted code, and the
   pass draws no RNG (state at 0x4cdc20: a trace would show it) ❓. Core 2: no (it is graphics).
2. **The draw submission** (0x10005170 / src/dx6 front end, ~2 ms over the flat sections in course 1,
   ~4.5 total). It is the snapshot core 1 needs, so it cannot move; it shrinks by copying less:
   the freeze is full from step ~10 800 (146 meshes « without room », 4 095 KB kept, the cap) and
   99 lit sources banned. First a console run with `freeze_kb=8192` in options.txt (the cap is
   that option, d3d.c fz_decide, default 4096; memory read from [mem]); then a recycled store
   (meshes not drawn for long given back), the lit sources' ban by mesh instead of by address.
   Exact, picture-neutral.
3. **exe 0x4810b0** (1.66 ms in course 1, was 4.5). *Core 1* (TODO.md « NEXT SESSION » 3b): the pre-lit two thirds
   at the draw from a snapshot, ~1 ms; the lit third stays (cce0 copies the colours on core 0).
   Same bits, so nothing to see. *Rewrite*: NEON is single-precision; the double rounding of
   cblend_fast would need a proof of equality over every (colour, t) before a float form.
4. **Lit meshes** (MGameGL 0x1000d440's lit branch, lifted, +56 a slow frame in course 1, +81 in
   course 2; ~1-2 ms by the fit). *Rewrite* as HLE (done 2026-11-07, same slot); the lighting itself is
   already on core 1 (defer_light); the copy stays on core 0.
5. **Course 2's step** (+1.3 ms median): game logic, core 0 only; which function is ❓ (0x45a310 /
   0x45a4e0 calls double): a hot-probe run of this build first.
6. **exe 0x452570** (1.35-1.5 ms): the same in every section, not a heavy-frame cause.

Core 2 takes nothing here: everything left is graphics (core 1) or read at once by the game.
Before writing code: a hot-probe bench of 347f14a (per-function own and calls in the slow frames;
the last, run3, predates the freeze fix), which also settles 0x10005dd0 (above) ❓.

**Then (2026-11-07, owner):** `freeze_kb` 8192 by default (d3d.c, options.txt's template,
src/dx6/README.md; the owner: « the impact is positive »). MGameGL 0x1000d440's lit branches as Game
HLE (no new slot: the same routine, 32 of 50): check champ10_1 every difference ecx alone, GAMEHLE=1
traces and shots identical (src/hle/README.md). Correction to the tables above: bench.csv's
`mesh_lit` counted each lit mesh twice until this change (champ10_1 has ~1.21 M lit draws, not
2.42 M); the « lit meshes » columns and the fit's 29 µs a lit mesh read as half the meshes at twice
the cost (~59 µs each: the lighting copy, its snapshot, the draw that cannot freeze). Expected gain
of the HLE alone: small (the branch's own lifted code and two indirect calls, ~0.1-0.3 ms a slow
frame); the console's run says.

## Copies and NEON: a pass over the rewritten code (2026-11-10) ✅ / 🔶

Owner: are the array-style copies needed, can they be faster, where would NEON gain? Read in
src/hle, src/game, src/dx6, platform/gl and the lifted code's runtime (pcrecomp's recomp_types.h);
volumes from run16's bench.csv (console, champ10_1), call counts from traces/cs9_champ10_1.

What the code does, read ✅:
- On the Vita, memcpy, memmove and memset are one branch to sceClibMemcpy/Memmove/Memset (VitaSDK's
  libc.a, lib_a-memcpy-stub.o etc.); **memcmp is newlib's C**: 4 bytes a loop when both pointers are
  4-aligned, else one byte a loop, no NEON.
- The lifted `rep movs` is recomp_rep_movs → memmove; on the Vita each site is a `blx` to
  __memmove_veneer even for the game's small fixed copies (exe 0x47bed0 ×3 of 5 dwords, 0x479040
  ×2 and 0x453d20 ×3 of 13, 0x4547b0 and 0x46c510 of 16, 0x4247a0 of 11; disassembly of
  build/vita_fast_hot_bench/sr2.elf). `rep stos` is MEMSET32, an inline loop. 900 sites (exe 666,
  MGameD3D 122, MGInput 89, MGameGL 27).
- Core 0 never waits for core 1 (render_wait 20-83 µs a frame in run16's race windows): work on
  core 1 (copy_fields, the lighting, the fades, the freeze's compares) does not set the frame time.

Core 0's copies a race frame (run16, course 1 steps 2000-3749 / course 2 16000-22999):

| copy | where | bytes a frame | needed? |
|---|---|--:|---|
| a lit mesh's vertices into MGameGL's output array | src/hle/MGameGL/mesh.c hle_cce0, memmove | 170 KB / 109 KB (lit_verts × 32), not in copy_bytes | the draw reads them there; under defer_light the array already holds what the lifted code would not (unlit); only the draw is known to read it 🔶 |
| the draw's vertices and indices into the job | src/dx6/d3d.c draw_body | 103 KB / 104 KB | yes: core 1's snapshot (the frozen meshes already send only the header) |
| a lit draw's copy against its source | defer_light.c light_still, memcmp | 57 KB / 44 KB | only to catch a write into the output array between 0x1000cce0 and the draw |
| small fixed `rep movsd` | lifted code | ~0.5-1 k calls of 20-64 bytes 🔶 | yes (the game's), but not through a call |

Levers, by expected gain on core 0 (each 🔶 until the console measures it):
1. **The lit meshes' second and third pass** (D14, fast builds): if nothing but the draw reads the
   output array (to prove: a read watch over [lo, hi) between 0x1000cce0 and the draw, and a count
   of light_still's misses, over arcade and champ10_1), hle_cce0 records the range without the
   memmove and draw_body copies from the source; light_still goes. 170 + 57 KB a frame less in
   course 1: ~0.3-0.7 ms. Traces and shots must stay equal.
2. **exe 0x452570, ~10 % of core 0's work outside the gate** (run16 own samples 26 411 of 270 907):
   its batch (cull.c e30_batch) walks the ~2 000 entries (48 KB, the L1 is 32 KB) twice, once in
   visibility.c to find the last entry with a model, then for the tests. Exact and simple: find
   `last` from the end (it is the last or near it). Then the verdicts four at a time on NEON (the
   plane tests are float compares and selects: vbsl, under e30_neon_matrix_ok's denormal guard,
   bits equal by construction), entries loaded with a prefetch ahead, the table written as a
   vector. ~0.3-0.6 ms.
3. **light_still's memcmp** if lever 1 is not done: a NEON equality compare (16 bytes a step,
   only == used by every caller of that site), exact: ~0.1-0.2 ms.
4. **Small `rep movs` inline** (pcrecomp runtime patch): for a constant count up to 16, the
   elements copied in the CPU's order without the call (the x86 semantics, any overlap); exact,
   every module: ~0.05-0.15 ms in a race, also the menus.
Not worth it: the terrain (double: NEON has no double lanes), mesh_color_fade in NEON integers and
copy_fields / the lighting on NEON (core 1, not on the frame's path), the job copy (needed),
the sprite pass's copies (~200 items, a few KB).

**Where the levers stand (2026-11-10, Linux only)** ✅ on Linux, 🔶 on the console: lever 2
done (71c08aa, traces/nvc_*, nvf_*), lever 1 done (`lit_direct`, c6a5c88, traces/ldf_*, ldp_*
with the array poisoned), lever 4 done (pcrecomp PCR-41, traces/rqe_*, rqf_*), lever 3 not needed
since lever 1 removes light_still's compare on the deferred draws. None measured on the console.

## Steps 1 and 2 of the slow-frames plan, without the console (2026-11-11) ✅ on Linux / 🔶 on the console

The plan (from run16, champ10_1): course 1's dense part 20.9 ms a frame (97 % over 16.67 ms),
course 2 in the rain 23.1 ms mean, 20.2 p50 (89 %), the flat sections 15.9 ms (31 %).
Step 1: course 1 (the draw path, the fades, the scene walk's routines); step 2: course 2
(its step's +1.4 ms, the grid and strip passes' native draws, MGameGL's small methods).
The owner had no console: every change is proved on Linux (check, traces, shots, gate 1) and
weighed by **the PC's instruction count** (below), not by time.

**The PC's instruction count** (`study/tools/perf_ins.py`): the fast build at the Vita's -O2
(`build/linux_perf`: LIFTOPT=-O2, HOSTOPT='-O2 -fno-strict-aliasing'), champ10_1 with the render
thread on (SR2_GFX_THREAD=1, as the Vita) under `perf record -e instructions:u -c 100000`; the
game thread's samples summed by function. The game thread mostly waits for llvmpipe on the PC,
so its time says little; its instructions are what the Cortex-A9 would execute (an in-order
core: its time follows them more closely than a PC's does) 🔶. The harness (the trace writer,
the lockstep clock's spin) is listed apart. Runs: generated/study/opt2/oi0 (before), oi1 (step
1a), oi3 (all below; window markers: race 2 is where 0x45a310 runs).

| change | where | PC instructions, game thread |
|---|---|--:|
| 1a: dxrec's arguments not evaluated when not recording (src/dx6 dx6.h `dxrec_line`) | every DirectX call | rec_file + dxrec −480 M |
| 1a: MGameD3D 0x10005170 calls `d3d_draw` directly, new routine 0x10005dd0 (SetTransform → `d3d_transform`) | ~200 draws and ~200 matrices a frame | −1 070 M (the two wrappers, the import lookups and shims) |
| 1a: the freeze tables' next probes prefetched from the frame before's draw order (freeze.c `fz_prefetch_next`) | each draw | (cache misses: not seen in a count) |
| 1a: `mul` (src/dx6's 4x4 product, two a draw) in NEON in fast builds, the same bits under a guard (`mul_neon_ok`) | each draw | +727 M on the PC (lane by lane in neon_emu.h); 4 lanes an instruction on the Vita 🔶 |
| 1c: exe 0x477600 with 0x4770b0 (the walls' edges, x87) | ~100 calls a frame, race 1 and 2 | −1 115 M |
| 1c: exe 0x47bed0 (the scene walk's exchange sort natively) | 1 a frame, ~100 entries | −1 188 M |
| 1c: exe 0x46d240 (the scene list's quads, 0x1000fa80 natively) | 1 a frame | −280 M (and 0x1000fa80's calls) |
| 1c / 2c: exe 0x47c050 (the scene's nodes, 0x1000fa80 and 0x10003da0 natively) | ~20 a frame, recursive | −270 M, its methods' lookups |
| 2a: exe 0x45a310 (an object's view check, race 2's step only) with five helpers | 72 a frame in race 2 | −300 M |
| the HLE dispatcher: a hash made at load instead of a scan of the table | every HLE call | (w4: to count) |

Whole run: oi0 → oi3 −3.2 % of the game thread's instructions (the race-1 window), with
`mul`'s PC penalty in it. MGameGL's device methods now run through `gl_method_at` for 0x46d240
and 0x47c050: the count moved from the lifted 0x1000fa80/0x10003da0 (−622 M) to it
(+1 150 M); its own cost per call is to look at (MGameGL/device.c) 🔶.

**Step 1b, the fades:** not changed. champ10_1 (w1f): 228 612 handed over, 15 688 made on core 0
(6.9 %: 11 809 for meshes drawn unfrozen, 2 633 at loads, 1 114 newly frozen); at ~0.3 µs a
vertex on the console that is ~0.05 ms a frame in course 1. Making them in the job's copy on
core 1 (as `fd_apply` does for lit draws) would save that much at most: not worth the risk now.

**Step 2b, the native draws of the strip and grid passes:** done for the grid pass (below), not for
the strip. Previously: not done. The grid passes' items go
through MGameGL's +0x70 (0x1000e710 → 0x1000e500, then one of four builders 0x1000e040, e1e0,
e370, e430, each ~100 SSE instructions): a native draw needs all four, written and checked, and
the vertices made on core 1 from a snapshot (as the sprites). On the PC, race 2's window:
0x1000e040 1.1 %, 0x1000e500 0.6 %, 0x1000f370 0.6 % of the game thread. The next candidate.

**Checks** (GAMEHLE=check): every new routine 0 differ over arcade, SALU and champ10_1 (the only
known differences remain 0x46cfc0's 653 and 0x454cf0's « ecx only »); fast builds: probe, menus,
arcade, SALU, champ10_1 traces and shots identical to lf_*/lw_champ10_1, gate 1 24/24 (traces/w1*,
w3*, w4*). One check artefact found: an argument slot a routine reuses as scratch beyond
[esp-0x30, esp+0x10) must be named by hle_touch, or the check's second run reads it rewritten.

**To measure on the console** (the next bench, sr2_diag of this commit against run16): course 1
and 2's frame times, dx6_draw_ns, and the hot probe's own time of 0x47bed0, 0x46d240, 0x47c050,
0x477600, 0x45a310, MGameD3D 0x10005dd0.

## Step 2b: the grid pass's quads on the render thread (2026-11-11, later) ✅ on Linux / 🔶 on the console

What the counts said first (the hot probe's tags traces/tg_*, the effects runs' call edges
traces/fxall/*): exe 0x4547b0 draws nothing (it places the sprite pass's items, already drawn
natively); exe 0x454500 is the grid pass that draws, through MGameGL's batch (+0x68, +0x70 =
0x1000e710 per item, +0x6c), and runs 170 times in champ10_1's second race but ~4 000 in arcade
(its second course, ~220 items a frame) and in champ10_1's middle sections (643 257 of the run's
1.08 M calls of 0x1000e710). The second race's other callers of +0x70: exe 0x456f90, 0x46c210.

**Done** (docs/game/hle/exe/grid.md « The grid pass's native draw »; option `native_grid`): each
item's depth test and the batch's counters on core 0 (what 0x1000e500 decides, the same float
operations); its quad (0x1000e040 / 0x1000e1e0) made on the render thread from a snapshot
(`d3d_draw_gen_indexed`, new in src/dx6: indexed, untransformed vertices with the transforms of
the call); MGameD3D's draw path's memory as its routine leaves it. `grid_verify`: 0 batches
differ over 557 833 (arcade) and 642 369 (champ10_1) quads; native: traces and shots identical,
gate 1 (traces/g1*, g3*). PC instructions, arcade, the game thread: −1.9 % over the whole run
(0x1000e040/e500/e000 611 M → 99 M, the new depth test 67 M; generated/study/opt2/oa6 → oa8).

**Found on the way, fixed**: a crash of the render thread under perf (arcade, frame 1411, the
MSelect screen's exit): a frozen lit draw's comparison read guest memory the game had just freed
(VirtualFree: PROT_NONE on the PC) — the render thread a frame late, its job of the stage before.
The freeze's reset (a texture made or released, with something frozen) now waits for the render
thread's queue (`hal_gfx_sync`), once a stage change. On the Vita the freed memory reads as
whatever is left (no crash, at worst a copy marked changed) 🔶; the fix applies there too.

**The strip (exe 0x425170)**: not drawn natively. Its weight is 0.11 ms a frame with its callees
on the console (run13), most of it the per-node visibility test and the height clamp that the
step reads (they stay on core 0); the vertices left to move are a few hundredths of a ms.

## run17 on the console: steps 1 and 2 (2f34a39), 2026-11-11 ✅

sr2_diag of 2f34a39 (sr2.log « linked 2026-11-11 06:12:10, commit 2f34a39 »: the steps 1-2 build,
without 2b's grid and the freeze's sync), the owner's run17 (traces/vita_probe_2026-11-11/
champ_run17, run17_sr2.log, run17_hotprobe.txt). `vita_bench.py diff champ_run16 champ_run17
--from 1500 --to 24300`: **traces equal over every step**; **19.05 → 17.96 ms a frame (−5.7 %)**,
p95 26.3 → 24.5, p99 30.2 → 27.9; over 16.67 ms 59.0 → 46.7 %, over 20 ms 25.4 → 17.7 %. The NEON
verdicts' self-check: 16.7 M, 0 differ.

| section (steps) | run16 mean / p50 | run17 mean / p50 | over 16.67 ms | step p50 | draw mean | dx6_draw |
|---|--:|--:|--:|--:|--:|--:|
| before race 1's start (1300-1449) | 22.64 / 22.12 | 21.43 / 20.18 (−5.4 %) | 74 → 67 % | 2.50 → 2.47 | 15.46 → 13.94 | 2.52 → 2.49 |
| race 1's start (1450-1999) | 17.18 / 16.86 | 15.54 / 15.23 (−9.6 %) | 56 → 25 % | 4.07 → 3.75 | 12.55 → 11.09 | 2.69 → 2.52 |
| race 1 dense (2000-3749) | 20.88 / 20.64 | 19.09 / 18.86 (−8.6 %) | 97 → 87 % | 4.35 → 4.17 | 15.72 → 14.12 | 3.55 → 3.30 |
| race 1's end (3750-5699) | 16.94 / 17.05 | 15.94 / 16.03 (−5.9 %) | 57 → 32 % | 3.86 → 3.63 | 12.47 → 11.64 | 2.86 → 2.69 |
| flat sections (5700-15999) | 15.91 / 15.57 | 15.06 / 14.82 (−5.3 %) | 31 → 16 % | 4.08 → 3.77 | 10.85 → 10.14 | 1.99 → 1.82 |
| race 2 in the rain (16300-22236) | 23.10 / 20.23 | 21.87 / 19.17 (−5.3 %) | 89 → 80 % | 5.50 → 5.09 | 14.25 → 13.48 | 2.19 → 2.01 |
| the end and ceremony (22237+) | 22.76 / 18.80 | 22.16 / 19.66 (−2.7 %) | 89 → 93 % | 3.48 → 3.42 | 17.65 → 17.10 | 4.58 → 4.61 |

The hot probe, own ms a frame, run16 → run17 (race 1 dense windows 6-10 / 6-11; race 2 47-64 /
45-61): exe 0x47bed0 0.52 → 0.17 and 0.17 → 0.07; MGameD3D 0x10005dd0 0.31 → 0.05 and 0.17 →
0.05; 0x4770b0 + 0x477600 0.31 → 0.11 and 0.10 → 0.00 (+0.477600's); MGameGL 0x10003da0 0.16 →
0.04, 0x1000fa80 0.09 → 0.04 (race 2 0.20 → 0.02); 0x45a310 and its helpers 0.44 → 0.24 in race 2.
Attribution moved: MGameD3D 0x10005170 now holds src/dx6's draw time (3.27 ms in race 1, as
dx6_draw_ns; before, the import's own line), 0x46d240 and 0x47c050 the device methods they run
natively. The flat sections' step and every section's draw fell: the per-call savings
(dispatcher, dxrec, the methods' imports) are spread over the whole frame.

Still slow: race 1's dense part (19.1 ms, 87 %) and race 2 (21.9 mean, 80 %); the ending's
ceremony (410 draws, dx6 4.6 ms). Next on the console: c5cb76d (2b's grid pass and the freeze's
sync), then TODO.md « NEXT ».

## Step 3, first part: pcrecomp PCR-42, lighter calls (2026-11-11) ✅ on Linux / 🔶 on the console

What a lifted call costs on the console's code, read in the Vita build's disassembly (exe
`sub_0046B730`, three float subtractions: ~250 ARM instructions): each register, flag word and
`g_cur_func` a global of its own, its address built before each access (movw/movt, two
instructions), some forty such accesses a call and return; `g_mem_base` loaded again after
every guest store (the store's type aliases everything); the rare `ret` to a rewritten address
compiled inline at every return, with its lookup and call, the register pressure spilling the
common path. Race 1's dense part on the console: ~6 400 lifted entries a frame (run17's hot probe;
the Game HLE routines removed many).

PCR-42 (patches/pcrecomp/0042, patches/modification_pc_recomp.md), exact by construction: the
registers, flags, function running and x87/SSE state words in one structure (`g_cpu`, one base
address); `g_mem_base` copied into a local of each lifted function; that return out of line.
Linux: fast builds (default and the Vita's flags) traces and shots identical, exact builds match
the oracle's baselines, gate 1 (traces/p1f_*, p2f_*, p3e_*, q4e_*). The game thread's
instructions with the Vita's flags (-O2, local registers, plain memory), champ10_1: **−6.0 %**
(generated/study/opt2/pv1 → pv2). Not built for the Vita yet (owner: no packages now).

Left of B3: the registers a direct call writes out and reads back limited to those the callee
reads and writes (a lifter analysis: leaves first; push/pop of saved registers make the simple
analysis useless beyond leaves: 38 % of race 1's lifted entries are leaves without such pushes).

## run18 on the console: b935330 (PCR-42, vis_defer, native_quads, cars' draw), 2026-11-11 ✅

sr2_diag of b935330 (sr2.log « linked 2026-11-11 16:46:40, commit b935330 »), the owner's run18
(traces/vita_probe_2026-11-11/champ_run18, run18_sr2.log, run18_hotprobe.txt). `vita_bench.py diff
champ_run17 champ_run18 --from 1500 --to 24300`: **traces equal over every step**; **17.96 →
14.73 ms a frame (−18 %)**, p95 24.5 → 20.6, p99 27.9 → 23.4; over 16.67 ms 46.7 → 17.3 %, over
20 ms 17.7 → 5.7 %. gate (the step) 5.09 → 4.44, draw 12.09 → 9.70.

| section (steps) | run17 mean / over 16.67 | run18 mean / over 16.67 | gate | draw |
|---|--:|--:|--:|--:|
| before race 1's start (1300-1449) | 23.57 / 66 % | 22.55 (−4 %) / 66 % | 6.74 → 5.98 | 13.86 → 13.38 |
| race 1's start (1450-1999) | 15.61 / 25 % | 13.36 (−14 %) / 4 % | 3.71 → 2.86 | 11.09 → 9.86 |
| race 1 dense (2000-3749) | 19.13 / 87 % | 16.41 (−14 %) / 38 % | 4.18 → 3.50 | 14.13 → 12.26 |
| race 1's end (3750-5699) | 15.98 / 33 % | 12.73 (−20 %) / 5 % | 3.53 → 3.05 | 11.64 → 9.02 |
| flat sections (5700-15999) | 15.16 / 17 % | 12.32 (−19 %) / 2 % | 4.17 → 3.75 | 10.15 → 7.79 |
| race 2 in the rain (16300-22236) | 21.94 / 80 % | 18.06 (−18 %) / 34 % | 7.65 → 6.55 | 13.49 → 10.86 |
| the end and ceremony (22237+) | 22.14 / 93 % | 18.83 (−15 %) / 49 % | 4.24 → 3.62 | 16.99 → 14.55 |

(means of the frames per step from bench.csv, pre + gate + draw + render wait.) Where it comes
from 🔶: the gain is about the same in every section, the flat ones too, where the scene list
weighs little: mostly PCR-42 (the lifted calls). The scene list itself (hot probe, % of core 0 ×
the section's frame): 0x452570 (with e30_defer, which the probe counts in it) race 1 dense ~0.92
→ ~0.74 ms, race 2 ~1.73 → ~1.01 ms; 0x46d240 race 2 ~0.42 → ~0.19 ms. On the console the
deferred path's comparison of the 1 420 entries with the snapshot costs most of what the NEON
batch did (memory reads): its gain is smaller than estimated (0.9 / 1.9 ms). Core 2: vis_defer's
« late » count is 0 over 16 384 frames (16 205 deferred), its job always done in time; its load
is not otherwise measured ❓. To separate vis_defer's share: a run with `vis_defer=0`.

### What stays heavy in run18 (owner's question, 2026-11-11) 🔶

The hot probe's last session in run18_hotprobe.txt (run18_hotprobe_last.txt: the file holds every
launch since run17); its windows mapped to steps by bench.csv's cumulated frame times (windows
6-10 race 1 dense, 39-53 race 2, 55-58 the end). Shares of the game's work on core 0: the samples
less the bench's harness (the frame gate's own time, its clock spin 0x4287a0) and idle (61 %,
52 %, 57 % of the samples); ms = share × the section's mean frame. The probe's own cost inflates
lifted code against native code.

| | race 1 dense (16.4 ms) | race 2 (18.1 ms; 15.8 without the bench's spin) | the end (18.8 ms) |
|---|--:|--:|--:|
| MGameD3D 0x10005170, the draws' submission (src/dx6 d3d_draw) | 27.8 % 4.6 ms | 15.4 % 2.8 ms | 16.9 % 3.2 ms |
| MGameGL 0x1000db40 mesh draw (incl: lighting, vertices) | 32.8 % incl | 19.7 % incl | 20.5 % incl |
| exe 0x47bed0 scene walk (incl, 0x46cfc0's objects 24.9 %) | 41.0 % incl | | |
| exe 0x452570 scene list (with e30_defer) | 4.5 % 0.73 ms | 4.6 % 0.82 ms | 2.6 % 0.49 ms |
| exe 0x4810b0 fades | 4.2 % 0.69 ms | | |
| exe 0x479040 terrain (logic) | 3.1 % 0.51 ms | 2.5 % 0.46 ms | |
| exe 0x45d4a0 objects near a point | | 4.8 % 0.86 ms | |
| exe 0x4547b0 / 0x454cf0 grid pass 2 / sprites | | 3.2 % / 2.1 % | |
| MGameD3D 0x10005120/26, 0x10017c94/de9/d69 (2D and the patcher's draw paths) | | | ~22 % ~4.1 ms |
| ReplayGallery, Champagn, Record (the end's screens) | | | ~10 % |

**The big frames** (over 16.67 ms; bench.csv, diag frames out): race 1 dense 38 % (median 1.35 ms
over, p90 3.7): frame side 14.0 against 11.2 ms, +49 draws (+26 %), +2 300 vertices, +32 KB
copied, dx6 4.05 against 2.90 ms: more objects in view. Race 2 34 % (median 1.6 over, p90 5.0):
its measured mean 18.0 ms is 15.8 without the bench's clock spin in the gate (0x4287a0, the
« What the slow frames are » note above: not a cost in play); the big frames are the drawing,
13.4 against 9.6 ms, +56 draws (+49 %), +1 500 lit vertices. The end 48 % (median 4.9 over): the
race's scene drawn behind the end screens (+10 000 vertices, 70 fades, 4 700 lit vertices) on top
of their 2D. So: the draws (their count and src/dx6's cost per draw) make the big frames; the
levers left are TODO.md's « draws of one state merged, states and matrices not sent again » and
fewer far objects.

## run19 on the console: d3d_draw's split (894298a), 2026-11-11 ✅

sr2_diag of 894298a (run18's build plus bench.csv's d3d_draw counters), the owner's run19
(traces/vita_probe_2026-11-11/champ_run19, run19_sr2.log, run19_hotprobe.txt): traces equal to
run18; total 14.73 → 15.19 ms (the counters' own cost, draw +0.48 ms: one draw in four timed). The
timed steps sum to 111-120 % of dx6_draw_ns (each lap holds part of the clock's own call): the
shares below are of their sum, scaled to dx6_draw_ns.

| section | d3d_draw on core 0 | its steps: share (ms a frame) |
|---|---|---|
| race 1 dense | 3.83 ms, 205 draws, 18.7 µs a draw | litof 7 % (0.27 ms) rec 23 % (0.89 ms) state 9 % (0.36 ms) fz 21 % (0.80 ms) fade 14 % (0.52 ms) copy 24 % (0.93 ms) lstill 2 % (0.06 ms) |
| race 2 | 2.32 ms, 132 draws, 17.5 µs a draw | litof 8 % (0.18 ms) rec 25 % (0.57 ms) state 10 % (0.23 ms) fz 18 % (0.42 ms) fade 10 % (0.22 ms) copy 27 % (0.64 ms) lstill 2 % (0.05 ms) |
| the end | 5.56 ms, 412 draws, 13.5 µs a draw | litof 9 % (0.50 ms) rec 22 % (1.21 ms) state 11 % (0.62 ms) fz 16 % (0.87 ms) fade 10 % (0.55 ms) copy 26 % (1.43 ms) lstill 7 % (0.36 ms) |

What the steps are (src/dx6/d3d.c draw_body): litof, is it a lit draw and read from where; rec, the
viewport, the matrices (world × view × proj multiplied again in 194 of 205 draws in race 1: the
world changes with each object) and the lights' snapshot; state, draw_state (the render states into
the draw's state, the texture); fz, fz_decide (the frozen scenery: a hash table probed, the banned
sources', the fades' generation table, the dirty marks: several random reads in large tables a
draw; 151 of 205 draws are frozen); fade, the handed-over fades (fd_find / fd_cover, a binary
search a draw); copy, the job's space and the header (three matrices, the state, the lights:
~0.5 KB) then, when not frozen, the vertices and indices; lstill, light_still. State calls 372 a
frame in race 1 (1.8 a draw), texture changes 45. The big frames: everything grows with the draws
(race 1: 228 against 183 draws, dx6 4.44 against 3.24 ms; race 2 165 against 111).

Levers, each exact (the picture the same by construction) 🔶 estimates: the matrices multiplied on
core 1 (core 0 sends the world, the view and projection by a version number); a smaller header
(matrices and state sent only when changed); the freeze's decision remembered by the draw's place
in the frame's order (the order is the same frame to frame: no hash probe when draw i is last
frame's draw i); draw_state rebuilt only after a state that changed value; the fades' search
skipped when no fade covers the draw's range.

## run20 on the console: steps 1, 1b, 2 (efdf27a), 2026-11-11 ✅

sr2_diag of efdf27a (the matrices' products on the render thread, the smaller header, core 2's
[prof] line, fz_decide's split), the owner's run20 (traces/vita_probe_2026-11-11/champ_run20,
run20_sr2.log, run20_hotprobe.txt). `vita_bench.py diff champ_run19 champ_run20`: traces equal;
total 15.19 → 14.96 ms (−1.5 %), draw 10.18 → 9.95. Race 1 dense 16.96 → 16.63 (frames over
16.67: 49 → 42 %), race 2 18.40 → 18.15, the end 19.87 → 19.56. (Both runs carry the counters'
own cost; run18, without them, was 14.73.)

| race 1 dense, ms a frame | run19 | run20 |
|---|--:|--:|
| d3d_draw (dx6_draw_ns) | 3.83 | 3.66 |
| rec (viewport, matrices, lights) | 0.99 | **0.55** |
| copy | 1.05 | 1.00 |
| fz (with its five inner laps in run20) | 0.89 | 2.14 |

**The counters' own cost**: a clock read is ~1.2 µs on the console (fz_decide 0.89 → 2.14 ms with
five reads more on the sampled quarter of 205 draws; lstill, timed on the 54 unfrozen draws only,
0.07 ms). So each lap over every draw holds ~0.25 ms of clock; less it, race 1 dense in run20:
copy ~0.75, fz ~0.64 (its probe ~0.2, the rest within the clock's noise), fade ~0.33, rec ~0.30,
state ~0.15, litof ~0.05 ms. Finer laps on the console need a cheaper clock ❓.

**Core 2** ([prof] « core 2 », 160 windows): the worker's jobs (vis_defer) 1.15 ms a frame on
average, 1.46 at most; the sound's mixing 0 (no sound in the bench, as the oracle); vitaGL's GC
not counted. Core 2 has room.

## run21 on the console: the draws prepared on core 2 (c94c211), 2026-11-11 ✅

sr2_diag of c94c211 (run20's build plus the draw merge 299fb0e and the core-2 preparation),
the owner's run21 (traces/vita_probe_2026-11-11/champ_run21, run21_sr2.log, run21_hotprobe.txt):
traces equal to run20; total 14.96 → 15.11 ms (bench frames are core 0's), core 0's wait for
the render thread 0.12 → 0.35 ms (p95 2.07).

| race 1 dense, ms a frame ([prof]) | run20 | run21 |
|---|---|---|
| core 1 busy | 14.4-18.5 (lighting 4.1-5.1, vertices 2.3-3.0, draws 2.5-3.6, swap ~1) | ~18 of which **waiting for core 2 10.3-10.9**; draws 5.2, swap ~1 |
| core 2 | vis_defer ~1.2 | vertices 3.2-3.8, **lighting 4.1-4.7**, plus the frozen copies, fades, generated vertices, vis_defer, and the diagnostics' sampler and vitaGL's GC sharing the core |

So the work moved, and core 2 became the render pipeline's limit. The next build (76d1ded)
lights every kind on the GPU (−4-5 ms on core 2). Core 1's draw time rose 2.5-3.6 → ~5.2 ms:
🔶 the draw merge (in this build for the first time), whose joined runs copy their vertices on
core 1; to measure with `merge_draws=0`; a merge without that copy (one base in the list's block,
the indices rewritten only) is the next step if it is the cause.

## run22 on the console: 0a01175 (render back on core 1, GPU lighting of every kind, draw merge), 2026-11-11 ✅ / 🔶

sr2_diag of 0a01175 (sr2.log « linked 2026-11-11 20:40:45, commit 0a01175 »), the owner's run22
(traces/vita_probe_2026-11-11/champ_run22, run22_sr2.log, run22_hotprobe.txt; the last launch alone in
run22_hotprobe_last.txt). `vita_bench.py diff champ_run20 champ_run22`: **traces equal over every
step**; total 14.96 → 15.41 ms (+3 %), **core 0's wait for the render thread 0.12 → 0.50 ms** a frame
(p95 0.04 → 1.07), over 16.67 ms 21.1 → 23.3 %. run20 is the reference: the same render on core 1,
the CPU lighting, no merge.

**Core 1 now binds part of the race** (the owner saw it in play). Big frames (over 16.67 ms) with
core 0 waiting over 1 ms: flat sections 108 → 626, their median wait 0.02 → 3.67 ms; the slices
8 750-10 750 wait 1-3 ms a frame on average. [prof] core 1 there, run20 → run22: draw (`hal_gfx_draw`,
batch.c and vitaGL) **1.4-3.4 → 7-11.5 ms a frame** while the CPU lighting there was 0.05-0.3 ms: the
growth is not the lighting's move. Race 1 dense: light 4.94 → 0, draw 3.15 → 7.08, busy 18.5 → 17.8.

Cause 🔶 (code read, not measured alone): vitaGL's scratch pool, where `gl_host_scratch` puts each
draw's vertices (`hal_gfx_vertex_space`) and indices (`map_draw`), is **uncached** memory
(`vglInitExtended` without `vglUseCachedMem`: mem_utils.c allocates `USER_RW_UNCACHE`). batch.c's
`draw_joined` (the merge, 299fb0e, first on the console in run21) **reads** the held draws' vertices
and indices back from there to copy them end to end: ~36 bytes a vertex read uncached, several
thousand vertices a frame. Writes there are cheap, reads are not. To confirm: a run with
`merge_draws=0` in options.txt (expect core 1's draw back to run20's 1.5-3.5 ms).

Other findings:
- Core 1 holds **6-9 ms a frame of work no counter names** (busy less xform, draw, light, swap, blit; run20
  and run22 alike): draw_run's part before its xform lap (fz_raw, fd_apply's fades with
  `mesh_color_fade`, d3d_draw_gen's sprites, grid and quads, r_products), the texture jobs, and
  flush_held when a clear, a target or a texture flushes it.
- GPU-lit draws flush the held run (batch.c: their `hal_light` is one static struct, overwritten by the
  next draw): the sort by texture and the merge are cut at every lit draw; each sets ~16 vec4 uniforms
  and up to five uniform arrays unconditionally.
- Before race 1's start (steps 1 330-1 449, 67 % over 16.67): ~243 draws a frame, **none frozen**, 240 KB
  copied a frame on core 0 (the four-vertex faces' models, 0x1000cf30), draw ~16 ms; core 1's draw 12.5 ms.
- The race (core 0 binds, wait ≈ 0): the big frames are more draws (race 1 dense +46, race 2 +56): core
  0's d3d_draw 3.1 → 4.3 ms, the game's per-object code with it. Hot probe, share of the game's work
  (the bench's gate spin out): MGameD3D 0x10005170 (src/dx6 d3d_draw) ~27 % race 1, ~16 % race 2;
  MGameGL 0x1000db40 own ~5 %; exe 0x452570 (the scene list, with the snapshot's comparison) ~4 %;
  0x4810b0 (fades) ~4 % race 1; 0x45d4a0 ~4.5 % race 2.
- **Divisions** are not a cost here: in the release ELF the hot functions hold few (`vdiv.f64` ×2 in
  MGameD3D 0x10005170's lifted part, one or two in the HLE routines, none in a per-vertex loop on core
  0); software integer divisions only in MGInput 0x10008630 (~0.07 ms) and native_bg's set-up.
  sprite_vertices (render thread) has 14 `vdiv.f64` a sprite (~0.2 ms a frame in race 2).

Proposals, ranked (each 🔶 until measured): see HANDOFF « run22 » and TODO.md « NEXT ».

**Confirmed by the owner**: `merge_draws=0` on the console removes core 0's wait (in play).

**The merge without a vertex copy** (2026-11-11 night; platform/gl gfx_gl.c `gfxgl_vertex_space`,
batch.c): the draws' vertices are given out side by side in one scratch block (the arena, 8 192
vertices, a new one at each present and when full); a merged run of one block is drawn from the
block's start, each draw's indices moved by its place in the block. The held draws' indices are kept
in ordinary memory (held_i) and read from there; no vertex is copied and the scratch memory is never
read by the CPU. What the merge still costs: the indices written once into scratch (2 bytes each,
as the unmerged path did); what it saves: ~4 vitaGL draws per join (champ10_1 606 196 draws into
167 936). Linux, the Vita's path (SR2_GL_SCRATCH=1, SR2_GFX_THREAD=1): probe, menus, arcade, SALU,
champ10_1 traces identical to rv_*/ls1_*, gate 1; shots identical but probe f2100 and SALU's end,
which the scratch path draws differently from the client arrays already before (pp2_*, mgf_*), and
which are identical with `merge_draws=0` on the same binary (traces/ar0_*): the merge changes no
pixel. Console: to measure (packages 22b6b6f5… release, 6c68f134… diagnostics).

## The GPU crash at championship race 1 (2026-11-11 night) ❓ cause not found

Release builds since the GPU lighting crashed at race 1's first frames (dumps/vita/*GPUCRASH*,
deterministic). Owner's bisect: `merge_draws=0` crashes, `arena=0` crashes, `scratch=0` does not.
Cause (vitaGL dca4b9d custom_shaders.c): attributes on one buffer object whose first two lie within
one stride are drawn as one interleaved stream, each attribute's offset in a 16-bit field; the
normals sat after the vertices (offset nv x 36) in the same buffer: read through the 36-byte stream
at a truncated offset, past the draw's memory. Fix: the normals on a buffer object of their own
(`bind_normals`), every attribute then its own stream. Ruled out on the way: the merged draws' size
(at most 9 714 indices, champ10_1), their index bounds (0 out over champ10_1), the texture uploads at
the race's start (87 in two frames: vitaGL defers their memory's release with TEXTURES_SPEEDHACK
too), the vertex layout cache (versioned on every pointer or buffer change).

Update: with the normals on their own buffer object the release still crashed at the same place
(owner). So that lead, though a real misuse of vitaGL's packing, was not (alone) the cause. The
scratch path is off by default; TODO.md keeps the leads.

## run23 on the console: 0f117b7 (scratch=0, merge on client arrays, held vertices in place, lit draws not cutting the run), 2026-11-12 ✅ / 🔶

sr2_diag of 0f117b7 (sr2.log « linked 2026-11-12 07:00:48, commit 0f117b7 »; hot probe + bench),
the owner's champ10_1 bench (traces/vita_probe_2026-11-12/champ_run23, run23_sr2.log,
run23_hotprobe.txt). `vita_bench.py diff champ_run22 champ_run23`: **traces equal over every step**.

| | run20 | run22 | run23 |
|---|---|---|---|
| total ms a frame (mean) | 14.94 | 15.42 | 15.04 |
| over 16.67 ms | 20.5 % | 22.5 % | 22.0 % |
| core 0's wait for core 1, mean / p95 | 0.42 / 1.72 | 0.85 / 3.74 | **0.36 / 0.49** |

[prof] over the 148 windows of more than 100 draws a frame (run22 → run23, ms a frame): core 1
busy 14.50 → 13.20, its draw (batch.c + vitaGL) 5.51 → 4.46, xform 2.69 → 2.31, swap 0.92 → 0.81;
core 0's wait 0.62 → 0.13. The merge runs on the console with scratch=0: ~4.2 draws a merged draw,
every merged draw drawn in place (sr2.log « draws merged »). No GPU crash over the whole bench.

- **Core 1 no longer limits the race** (wait p95 0.49 ms); the frame time is core 0's, as in run20.
  Core 0's own time per function (hot probe) is run22's within 1-4 % (the probe's noise): exe
  0x452570 (scene list), MGameD3D 0x10005170 (d3d_draw), MGameGL 0x1000db40, 0x478390 (terrain).
  The next gains are core 0's (TODO.md « NEXT — after run22 » item 7, the slow-frames plan).
- **Autosave (the 3 s version in this build)**: the game's writer took 7.9 ms a run on the console
  (diagnostics build: the hot probe slows lifted code), 37-42 ms with the card's write. A periodic
  run would have cost a frame in a race; bce674b runs it only at a change of screen (a loading).

## run24 on the console: d4723f0 (core 1's laps, 48-byte lit vertices, scratch removed), 2026-11-12 ✅ / 🔶

sr2_diag of d4723f0 (sr2.log « linked 2026-11-12 20:13:39, commit d4723f0 »; **bench without the
hot probe**, run23 had it), the owner's champ10_1 bench (traces/vita_probe_2026-11-12/champ_run24,
run24_sr2.log). `vita_bench.py diff champ_run23 champ_run24`: **traces equal over every step**;
total 15.04 → 14.41 ms, over 16.67 ms 22.0 → 16.9 % (the hot probe gone from core 0 counts in it:
not a like-for-like gain); core 0's wait for core 1 mean 0.36 → 0.45, **p95 0.49 → 2.05 ms**: without
the probe slowing core 0, core 1 limits again in places, as the owner sees in the release.

Core 1 in the 153 windows of more than 100 draws (182 draws, 8 536 vertices a frame), and in the 15
busiest (270 draws, 14 235 vertices), ms a frame, from sr2.log's « [prof] core 1 » lines:

| | busy | fz | draw | xform | prod | gen | light | swap | blit | fade, flush, texgl | unnamed |
|---|---|---|---|---|---|---|---|---|---|---|---|
| > 100 draws | 12.78 | **2.96** | 4.00 | 2.22 | 0.37 | 0.24 | 0.46 | 1.01 | 0.20 | ~0.04 | 1.27 |
| 15 busiest | 20.40 | **6.77** | 6.28 | 3.75 | 0.71 | 0.20 | 0 | 0.69 | 0.22 | ~0.03 | 1.74 |

- ✅ **`fz` is the largest of what was unnamed, and it grows the most in the heavy windows**: fz_raw
  compares every frozen draw's stored copy with the game's bytes at every frame (memcmp of all its
  vertices and indices; same_nocol for faded meshes: two newlib memcmp calls a vertex). The
  render thread reads the frozen scenery twice a frame to check it unchanged.
- The fades, the flushes and the texture uploads are negligible in a race.
- Next, exact: the comparison in NEON (equality only, no early exit per vertex), then the plan's
  2a (frozen meshes kept converted, which also spares `xform` for them).

## run25 on the console: 9f09793 (fz's compare in NEON), 2026-11-12 ✅

sr2_diag of 9f09793 (bench, no hot probe, as run24), the owner's champ10_1 bench
(traces/vita_probe_2026-11-12/champ_run25, run25_sr2.log): **traces equal to run24 over every step**;
total 14.41 → 14.29 ms, over 16.67 ms 16.9 → 15.5 %, p99 23.20 → 22.54 ms; core 0's wait for core 1
p95 2.05 → 1.69 ms. Core 1, ms a frame: windows of more than 100 draws busy 12.78 → 12.01, **fz 2.96 →
2.10**; run24's 15 busiest windows (the same windows in run25) busy 20.49 → 17.85, **fz 5.80 → 3.69**,
draw 5.71 → 5.48, xform 3.25 → 3.01. The compare is still ~20 % of core 1 in the busiest windows:
reading the frozen copies and the game's bytes is memory-bound now, not call-bound.

## The slow race frames, both cores (owner: what to optimise next), 2026-11-12 ✅ / 🔶

From the results at hand: run25's bench.csv (9f09793, no probe) for core 0's work counters, frame by
frame; run23's hot probe (0f117b7) for core 0's functions, its 10 s windows split by draws a frame;
run25's « [prof] core 1 » lines for core 1. Stage loads (131 frames whose gate took ~161 ms) left out.

**Core 0, run25, slow race frames (> 16.67 ms, 3 512) against fast ones (≤ 14 ms, > 60 draws,
13 757), ms a frame:** the gate (the step) 3.37 against 3.00; **the drawing pass 14.77 against 7.81
(+6.95)**, with 272 draws against 123 (+149: 47 more frozen, 20 more lit, 57 more sprite items, 1 700
more faded vertices). src/dx6's d3d_draw is 4.21 against 2.00 (+2.2); its laps (one draw in four,
scaled): **fz_decide 2.28** (+1.12), the job's copy 1.22 (+0.60), the record 0.72, the fades' lookup
0.56, the state 0.51, the lit check 0.40, light_still 0.21. The rest of the +6.95 is the game's own
per-object code, flat (run23's hot probe, heavy windows against light: no lifted or HLE function
grows by more than 0.3 ms; MGameD3D 0x10005170, our d3d_draw, +2.07).

**Core 1, run25's busiest windows:** fz (the frozen copies' compare) 3.69, draw (batch + vitaGL)
5.48, xform 3.01 (before plan 2a), prod 0.64.

What is worth doing, by the slow frames' gain (🔶 estimates):
1. core 0, **fz_decide by the draw's place in the frame** (the draws come in the same order frame
   after frame: draw i checked against last frame's entry i, the hash table only on a miss): the
   same entry found, exact; most of its 2.3 ms in slow frames.
2. core 1, **fz's compare on core 2** (TODO.md): up to 3.7 ms of core 1 in the busiest windows.
3. core 1, **plan 2b, frozen meshes in GPU buffers**: vitaGL's copy of their vertices gone from
   `draw` (5.5 ms in the busiest windows; frozen are ~47 % of the slow frames' draws).
4. core 0, d3d_draw's smaller laps (exact): draw_state rebuilt only after a state that changed, the
   fades' lookup skipped when no fade can cover the draw, the lit check by place too: ~1 ms together.
5. The game's per-object code is a flat tail: no single HLE rewrite there is worth more than ~0.3 ms.

## run26 on the console: 1b7806c (plans 2a and 3), 2026-11-12 ✅

The owner's champ10_1 bench of 1b7806c's diagnostics (as run24/run25): **traces equal to run25**;
total 14.29 → 14.44 ms (+1 %, core 0's draw 9.43 → 9.57: noise, neither plan touches core 0).
Core 1, windows of more than 100 draws: **xform 2.21 → 1.56, draw 4.06 → 5.07, busy 12.01 → 12.37**;
run25's 15 busiest windows: xform 2.82 → 1.90, draw 5.44 → 6.41, busy 18.44 → 18.29. 1 048 576+
frozen draws from their kept conversion on the console too.
- ✅ **2a moved the cost, it did not remove it**: a frozen draw's converted vertices are copied into
  the batch's held_v (36 bytes a vertex, counted in `draw`), about what the conversion from 32
  bytes cost. On core 1 what costs is moving vertex data: the conversion or that copy, then
  vitaGL's own copy of every client array.
- Plan 3 (lit draws held) shows no gain of its own in these figures.
- Measurement note ✅: each lap of the bench's work counters (work.h) holds one clock read (~1.2 µs
  on the console) times four (one draw in four): ~0.33 ms a frame of clock per lap at ~270 draws.
  fz_decide's five sub-laps and its own make most of its 2.28 ms in slow frames; its real cost is
  a few tenths of a ms 🔶. The d_* laps are inflated the same way.

## run27 on the console: 7d244f4 + 03837fc (plan 2b, MGInput, dev_fa80, ph_* columns), 2026-11-13 ✅

The owner's champ10_1 bench of the diagnostics package 13b02b00 (7d244f4 with the profiler's
deadlock fixed, 03837fc). Files: traces/vita_probe_2026-11-12/champ_run27, run27_sr2.log.
**Traces equal to run26 over every step.**

Bench (`vita_bench.py diff` run26 run27, 24 212 frames): total 14.44 → **14.17 ms** (−1.9 %),
draw 9.57 → 9.32, gate 4.31 → 4.30; over 16.67 ms 15.8 → 16.9 %, over 20 ms 4.94 → 4.89 %;
core 0's wait for the render thread 0.43 → 0.53 ms, p95 1.67 → 3.01.

Core 1 ([prof] windows of more than 100 draws, 151/149 windows; parsed by a scratch script):

| ms a frame | run26 | run27 |
|---|--:|--:|
| busy | 12.12 | 13.74 |
| draw | 4.94 | **3.36** |
| xform | 1.50 | 1.32 |
| fz (fz_raw) | 2.18 | 1.96 |
| swap | 1.08 | **4.24** |

- ✅ **2b removed what 2a moved**: core 1's `draw` −1.6 ms (−32 %); run26's 15 busiest windows
  7.25 → 4.98.
- ❌ ~~But the GPU got slower~~ (written 2026-11-13 from the « cpu waits on the gpu » line,
  withdrawn the same day): core 1's swap went 1.08 → 4.24 ms and that line's share 8.4 → 22.2 %
  (windows called GPU-bound 15 → 70), but that line counts the whole of vglSwapBuffers, and
  under vsync (the default) the swap also waits for the display: vitaGL's
  sceGxmDisplayQueueAddEntry blocks until a display buffer is free (2 buffers, the flip at a
  vblank: gxm.c's display callback, sceDisplayWaitVblankStartMulti), then the swap waits for
  vitaGL's garbage collector (gc_mutex) before returning. ✅ run26 already shows it: windows
  of fewer than 60 draws, where the GPU has almost nothing to do, spend **9.0 ms** in swap.
  By draw count (run26 → run27, core 1, ms a frame):

  | draws | swap | draw | idle |
  |---|--:|--:|--:|
  | 60-100 | 2.29 → 5.66 | 3.87 → 2.38 | 13.19 → 9.75 |
  | 100-200 | 1.15 → 4.83 | 4.63 → 3.04 | 12.46 → 10.20 |
  | 200+ | 0.82 → 2.35 | 5.95 → 4.34 | 11.85 → 14.46 |

  🔶 The likelier reading: core 1 now has slack and spends it in the swap waiting for the
  display, as run26 did in its light windows; whether the GPU itself got slower is not
  measured. What vitaGL's code shows (dca4b9d): GL_STATIC_DRAW buffers go to its CDRAM heap
  first (gpu_alloc_mapped_for_gpu), read by the GPU in place, indices too; client arrays are
  copied each draw into its circular pool (the `draw` cost 2b removed). The one GPU-side
  difference found: static draws are never joined (batch.c joins()), so more sceGxmDraw calls
  a frame (draw_frozen ~100-145). The tests, the owner's to set in options.txt, same package:
  `vsync=0` with `static_vbo=1` then `static_vbo=0` (without vsync the swap waits for the GPU
  only); `static_vbo=0` alone gives run26's split back if nothing else moved.
- The `[prof] cpu waits on the gpu` line and its « GPU-bound likely » are wrong under vsync:
  they read the display's wait as the GPU's. Read the swap by draw count, or run with vsync=0.
- MGInput (0x100078b0, 0x100056c0) and dev_fa80: inside gate/draw's −0.25 ms, not separable here.

Core 0 by phase (the new ph_* columns: core 2's sampler reads the game thread's phase ~45-60
times a frame; the bench's own work, ph_harness, left out and the rest scaled to the frame):

| frames | n | ms | game | d3d_draw | of which fz | copy | litof | rec | fade | state | lstill | wait |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| ≤ 16.67 | 19 946 | 12.02 | 9.63 | 1.89 | 0.52 | 0.51 | 0.30 | 0.25 | 0.13 | 0.16 | 0.03 | 0.49 |
| 16.67-20 | 2 857 | 17.73 | 14.41 | 3.18 | 0.82 | 0.84 | 0.50 | 0.37 | 0.33 | 0.23 | 0.09 | 0.14 |
| > 20 | 1 060 | 22.22 | 16.39 | **4.91** | 1.28 | 1.21 | 0.76 | 0.63 | 0.47 | 0.39 | 0.17 | 0.92 |

- ✅ In the slowest frames d3d_draw is **22 %** of core 0 (4.9 ms), more than the laps said
  (+2.2 ms over the fast frames, run25): fz_decide 1.3 ms and the job's copy 1.2 ms first.
  The sampled laps' own clock reads fall inside these phases (one draw in four, ~0.7 µs each):
  🔶 ~0.5 ms of the 4.9 at ~430 draws.
- The rest, 74 %, is the game's own code (the lifted code and the HLE), as before.

### run27: where each core's time goes, and the candidates (2026-11-13) ✅

Core 0, by phase (bench.csv ph_*, the bench's own work left out; % of the frame):

| frames | game's code | d3d_draw | fz | copy | litof | rec | fade | state | lstill | wait core 1 |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| ≤ 16.67 ms (84 %) | 80.1 | 15.7 | 4.3 | 4.2 | 2.5 | 2.1 | 1.1 | 1.3 | 0.2 | 4.1 |
| > 20 ms (4.4 %) | 73.8 | 22.1 | 5.8 | 5.4 | 3.4 | 2.8 | 2.1 | 1.8 | 0.8 | 4.1 |

Core 0, by subsystem (the [sample] reports over the whole bench, menus and end screens
included; frame_gate, its clock spin 0x4287a0 and the wait left out): MGameD3D 28.0 % (of which
0x10005170 patcher_draw_indexed_hook with our d3d_draw 17.5 %, 0x10005120/26 the patcher's 2D
paths 3.6 %), exe draw side 14.0 % (scene_list_draw 4.4, grid passes 2.3, near_models_draw 1.3,
0x47c050 1.2, object_* 1.5, fade 0.6), exe logic 12.8 % (ground_contact 2.1, 0x476dd0 1.9,
0x476e90 1.2, 0x4036e0 0.6), MGameGL 8.2 % (mesh_draw 2.8, faces_light 1.1), MGInput 1.7 %,
other modules 4.5 %; functions under ~0.25 % are not reported: ~31 % spread thinly.

Core 1, its work (busy less swap; idle and swap are slack under vsync, see above):

| windows | work ms | draw | fz | xform | other | light | prod | gen | blit |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| all (201) | 8.68 | 35.1 % | 20.4 % | 13.6 % | 18.8 % | 4.2 % | 2.8 % | 2.4 % | 2.3 % |
| > 200 draws (35) | 11.55 | 37.6 % | 18.9 % | 14.1 % | 22.3 % | 0.7 % | 3.1 % | 1.3 % | 1.7 % |

`fz` on core 1 is fz_raw: each frozen mesh's kept copy compared with the game's bytes at each
draw (vertices and indices, NEON). `other`: vitaGL's per-draw state, uniforms, the list's reading.

Candidates, core 0 first (it binds): (1) d3d_draw's per-draw cost, 22 % of the slow frames
(fz_decide, the job's copy, light_of and the record: ~11 µs a draw at ~430 draws; ~0.5 ms of it
the laps' own clock, absent from the release); (2) lifted hot spots with no HLE yet: 0x476dd0,
0x476e90 (car/terrain logic, read first), MGameD3D 0x10005360, 0x10005d90, the patcher's 2D
paths 0x10005120/26 (mostly the end screens); 48 of 80 used. Core 1, for when core 0 is
lighter: fz_raw's compare (move to core 2, TODO), vitaGL's copies of the non-static draws, and
the draws 2b stopped joining (one shared buffer for the frozen meshes would let them join).

### The bench's own probes on the game thread (2026-11-13) ✅ counted, 🔶 their total

run27's diagnostics package read the clock about 8 times a draw on core 0: PROF rec and vcopy
(4 reads, sceKernelGetProcessTimeWide, 713 ns each in run27's log), d3d_draw's dx6_draw_ns (2
reads, clock_gettime, 950 ns), and on one draw in four ~14 more for the work laps (d3d_draw's 7,
fz_decide's 6): ~8 µs a draw on average, ~3.5 ms of a 430-draw frame, inside the ph_* phases
that showed d3d_draw at 4.9 ms. So the release's d3d_draw is likely nearer 1.5-2 ms in those
frames 🔶, and the bench's slow frames are slower than the release's. Changed: the work laps
and dx6_draw_ns only with options.txt `work_laps=1` (their columns 0 otherwise), PROF rec and
vcopy timed on one draw in four (PROF_SAMPLE) and scaled. Also light_still's memcmp (a byte
loop in the Vita's newlib) replaced by fz_equal's NEON (the same answer). Linux fast arcade:
trace and the 5 shots byte-identical to sv1_arcade. Package sr2_diag.vpk f4a36b00….

run28 (vsync=0, static_vbo=1, the owner): swap in windows under 60 draws 8.76 → 0.74 ms (the
vsync wait, confirmed), but in 100-200-draw windows still 4.15 ms (run26, vsync on, no 2b: 1.15):
a real wait remains there, the GPU's or vitaGL's GC; run29 (static_vbo=0) will say which.

## run28 / run29: plan 2b without vsync, on and off (2026-11-13) ✅

The owner's champ10_1 benches of the same package (13b02b00), options.txt `vsync=0` and
`static_vbo=1` (run28) then `=0` (run29). Traces equal to run27 in both. Core 1, ms a frame:

| draws | swap vbo=1 | swap vbo=0 | draw vbo=1 | draw vbo=0 | busy vbo=1 | busy vbo=0 |
|---|--:|--:|--:|--:|--:|--:|
| < 60 | 0.74 | 0.62 | 0.65 | 1.02 | 4.41 | 4.99 |
| 60-100 | 3.34 | 0.53 | 2.37 | 3.38 | 10.03 | 8.48 |
| 100-200 | 4.15 | 0.54 | 3.01 | 4.13 | 12.87 | 10.62 |
| 200+ | 1.99 | 0.53 | 4.35 | 5.35 | 13.60 | 13.24 |

- ✅ **The first reading was right, its withdrawal wrong**: without vsync the swap waits 0.5 ms
  with vbo=0 and 3.3-4.2 ms with vbo=1. 2b saves core 1 ~1.1 ms of `draw` and adds ~3.6 ms of
  waiting in the swap: core 1 is busier with it. The vsync waits seen in run27's light windows
  were real too, but they were not the whole story.
- The frame times are equal (total 13.87 vs 14.06 ms, over 16.67 ms 17.1 vs 17.0 %): core 0
  binds, core 1 has room either way.
- The merges ([gfx] draws merged, whole run): vbo=1 213 143 draws into 53 248, vbo=0 865 331
  into 212 992: with 2b the frozen draws are never joined. 🔶 What the swap waits for: the GPU
  (more draws reaching it; frozen meshes read from vitaGL's CDRAM heap) or vitaGL's GC (the
  swap waits for its last job); the heavier windows wait less (1.99 ms over 200 draws), as a
  GPU working in parallel with a busier core 1 would.
- **Decision**: `static_vbo` off by default (gfx_gl.c static_on), the code kept. Its next form,
  if core 1 binds again: one shared buffer per texture for the frozen meshes, so they join.

## run30: static_mem=1, and the first bench without the per-draw laps (2026-11-13) ✅

sr2_diag.vpk 2137c06c (e5baf5c + b6fa7b6: laps off unless work_laps=1, PROF rec/vcopy sampled,
light_still in NEON, static_vbo off by default, static_mem), the owner's options vsync=0,
static_vbo=1, static_mem=1. Trace equal to run27.

- ✅ **Not the memory**: the frozen meshes' buffers in vitaGL's RAM heap (GL_DYNAMIC_DRAW) keep
  the swap wait: 3.21 / 3.67 / 1.79 ms in the 60-100 / 100-200 / 200+ windows (run28, CDRAM:
  3.34 / 4.15 / 1.99; run29, no 2b: 0.53). Left: the unmerged draws, or vitaGL's GC.
- ✅ **The bench was slowed by its own probes**, as counted above. Against run29 (same build
  but its laps): total 14.06 → **12.35 ms** (−12 %), draw 9.52 → 7.85, over 16.67 ms 17.0 →
  **6.7 %**, over 20 ms 4.7 → **1.0 %**. Core 0's d3d_draw by ph_*: 1.95 → 1.23 ms in the
  frames under 16.67 ms; ~2-2.7 ms in the slow ones (5.0 before).
- With core 0 lighter, the frames over 20 ms (130) wait 5.66 ms for core 1: with static_vbo=1
  core 1 now binds in places. static_vbo stays off by default.

## run31: static_min=128 (2026-11-13) ✅

sr2_diag.vpk b0bc601e (0b448fc), options vsync=0 static_vbo=1 static_min=128. Trace equal to
run27 (also the console's first proof of exe 0x47b610's shim over champ10_1). 13 % of the frozen
draws from their buffers (133 457 of 1 048 576 counted), the rest copied and merged: merges back
to 758 261 draws (run29 865 331, run30 213 143). Core 1, ms a frame (run29 off / run30 full / run31):

| draws | swap | draw | busy |
|---|--:|--:|--:|
| 60-100 | 0.53 / 3.21 / 0.96 | 3.38 / 2.48 / 2.79 | 8.48 / 10.13 / 8.12 |
| 100-200 | 0.54 / 3.67 / 1.00 | 4.13 / 3.01 / 3.63 | 10.62 / 12.40 / 10.61 |
| 200+ | 0.53 / 1.79 / 0.67 | 5.35 / 4.29 / 4.75 | 13.24 / 13.29 / 12.74 |

- ✅ The swap wait follows the unmerged draws: it goes when the small frozen meshes merge again.
- Net: core 1 slightly less busy than with 2b off (−0.36 / 0 / −0.5 ms), the frame time unchanged
  (12.59 vs run30 12.35 ms: core 0 binds). Frames over 20 ms wait 2.08 ms for core 1 (run30 5.66).
- Next: static_min=256, then the default.

## run32: static_min=256, the default (2026-11-13) ✅

Same package, options vsync=0 static_vbo=1 static_min=256; trace equal to run27. Core 1, ms a
frame (run29 no buffers / run31 min 128 / run32 min 256):

| draws | swap | busy |
|---|--:|--:|
| 60-100 | 0.53 / 0.96 / 0.60 | 8.48 / 8.12 / 8.25 |
| 100-200 | 0.54 / 1.00 / 0.64 | 10.62 / 10.61 / 10.36 |
| 200+ | 0.53 / 0.67 / 0.55 | 13.24 / 12.74 / 12.99 |

The swap wait gone, core 1 0.23-0.26 ms a frame less busy than without buffers in every
bracket; the frame time unchanged (12.56 ms, over 20 ms 1.01 %: core 0 binds). **Default since
then: static_vbo=1, static_min=256** (gfx_gl.c).

## run33: vitaGL e1473ff (2026-11-13) ✅

sr2_diag.vpk 32af1d7b (vitaGL dca4b9d → e1473ff), options as run32. Trace equal to run27. The new
vitaGL did not take the old shader cache: 42 programs made in the run at ~700-750 ms each
(frames of 0.7-2.4 s near the start; once only, the cache rewritten). Without the frames over
100 ms (run32 / run33): mean 11.55 / 11.47 ms, over 16.67 ms 6.6 / 6.1 %, over 20 ms 0.57 /
0.52 %; core 1 busy by draws 60-100 / 100-200 / 200+: 8.25 / 8.15, 10.36 / 10.24, 12.99 / 12.80
ms. A small gain, kept.

## run35: vscratch=1 (2026-11-13) ✅

sr2_diag.vpk ceb85399 (vitaGL e1473ff + HAVE_CUSTOM_HEAP), options vsync=0 static_vbo=1
static_min=256 vscratch=1. Trace equal, no crash, no GPU dump: 2 097 152+ draws through it.
**Slower**: core 1 draw 60-100 / 100-200 / 200+ draws 3.04 / 3.72 / 4.95 (run33) → 5.05 / 6.43 /
7.64 ms; busy 200+ 12.80 → 15.28; the swap 0.55-0.64 → 0.14 (the GPU waits less). Frames (under
100 ms): mean 11.47 → 11.59, over 20 ms 0.52 → 0.79 %. 🔶 Why: vitaGL's data pool lives in its RAM
heap, allocated uncached (SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE without vglUseCachedMem):
each of our 36/48-byte stores goes to the bus, where vitaGL's own copy is one bulk copy; and the
unfolding writes a vertex per index. For a ring (TODO item 2) the memory must be cached (the
newlib heap vitaGL maps is), and the written range cleaned from the data cache
(sceKernelDcacheCleanRange) before its draw: the GPU does not see the CPU's cache.
vscratch stays off by default.

## run36: HAVE_CUSTOM_HEAP alone (2026-11-13) ✅

The same package as run35, vscratch=0. Trace equal. Against run33 (vitaGL e1473ff without the
custom heap), core 1 by draws 60-100 / 100-200 / 200+: swap 0.60 / 0.64 / 0.55 → 0.14; busy 8.15 /
10.24 / 12.80 → 7.52 / 9.69 / 12.50; draw 3.04 / 3.72 / 4.95 → 2.96 / 3.67 / 4.87. Frames (under 100
ms): mean 11.47 → 11.43, over 16.67 ms 6.1 → 5.9 %, over 20 ms 0.52 → 0.51 %. 🔶 The swap waits for
vitaGL's GC (its semaphore): with the custom heap its frees end sooner. The 0.14 ms swap of
run35 came from the heap, not from its non-indexed draws (corrected). **Kept** (setup_vita.py's
profiles).

## run37: ring=1 (2026-11-13) ✅ — no gain, core 0 slower

sr2_diag.vpk 445b7cfe, options as run36 plus ring=1 (8 x 2 MB from the newlib heap, cached).
Trace equal, no crash, the picture whole; 2 097 152+ draws through the ring. Core 1 draw by
draws 60-100 / 100-200 / 200+: 2.96 / 3.67 / 4.87 (run36) → 2.95 / 3.53 / 4.77 ms: vitaGL's own
copy and index scan were not what `draw` costs. Busy 7.52 / 9.69 / 12.50 → 8.03 / 9.95 / 12.64.
**Core 0 ~4 % slower**: its game phase 9.74 → 10.15 ms in the frames under 16.67 ms, pre, gate and
draw all up alike; frames mean 11.43 → 11.99 ms, over 16.67 ms 5.9 → 8.1 %, over 20 ms 0.51 →
0.82 %. 🔶 The cores share the L2 cache: core 1 streaming ~1 MB a frame of cached writes evicts
the game's data. Lessons: (1) vitaGL's copy is not `draw`'s cost; (2) large cached writes on
core 1 slow core 0 through the shared L2 (to weigh before moving work between cores).

## run39: the course's routines as Game HLE (2026-11-13) ✅

sr2_diag.vpk 578ee478 (9288ed6: the course's drawing as Game HLE, 62 of 80; vsync off by
default), options.txt without lines. Trace equal. Against run36 (frames under 100 ms): mean
11.43 → 11.54 ms, core 0's draw 7.93 → 8.07, over 16.67 ms 5.9 → 6.4 %, over 20 ms 0.51 → 0.53 %;
core 1 unchanged. The readable shims buy no speed (none was expected) and may cost ~0.1 ms
(each method looked up by icall_fn4), at the edge of run-to-run noise. Kept: the base of the
course's optimisation (a frozen, unchanged item's whole chain replayed).

## run41: the hot probe with the course in Game HLE (2026-11-13) ✅

sr2_hot.vpk 7b49697f (9288ed6, fast hot probe bench), champ10_1; trace equal. Its windows are
the lines after run23's in the card's hotprobe.txt (traces/vita_probe_2026-11-12/run41_hotprobe.txt
holds both; run41 from line 1 307 138). The gate's spin (the bench's lockstep) is ~40 % of the
samples; shares below are of the race frame 0x418b00 (28.95 % incl):

| part | of the race frame | own | calls/s |
|---|--:|--:|--:|
| the scene drawn (0x47c280 → 0x47bed0) | 48 % | | 39 |
| its collection (0x47b470, 0x47b8b0, 0x47bdb0, 0x47bb00, 0x47c050) | 7 % | 5 % | |
| the material sort (in 0x47bed0) | 1.2 % | 1.2 % | |
| the opaque items 0x46cfc0 | 19 % | 1.9 % | |
| their states 0x46cdd0 (with the state methods) | 3 % | 1 % | 2 800 |
| their draws 0x46cef0 + 0x46d050 | 9 % | 1.1 % | 1 230 |
| the fades 0x4810b0 | 1.9 % | 1.6 % | 2 370 |
| the second pass and transparents 0x47b610 | 13 % | 1.6 % | |
| every model's mesh_draw (MGameGL 0x1000db40) | 36 % | 7.5 % | 5 150 |
| the patcher's hook with src/dx6's d3d_draw (0x10005170) | **26 %** | 26 % | 5 440 |
| the scene list 0x452570 | 10 % | 10 % | |
| the cars 0x44aec0 | 18 % | | |

The course's own logic (collection, sort, states, item loop) is ~12 % of the race frame; the
largest single part is d3d_draw itself (26 %), our layer, which redoes for every frozen draw what
the frame before did (state, viewport, lights, freeze lookup, header). Next: a fast path there
for a frozen draw whose state did not change (no game state touched), then mesh_draw's own 7.5 %.

## run42: the enhanced diagnostics (2026-11-13) ✅

sr2_diag_enh.vpk c6bc228d (9288ed6, --enhanced: msaa 4x on the display, trilinear mipmaps with
bias -1.5, anisotropic filtering, draw_far 150, lod_far 200, view_far 150, course_lod 200), vsync
off. Trace equal. Against run39 (the normal diagnostics, same commit):
- the GPU keeps up: core 1's swap 0.14 → 0.18-0.20 ms;
- core 1: draw 3.00 / 3.68 / 4.88 → 3.33 / 4.46 / 5.37 ms (60-100 / 100-200 / 200+ draws), busy up to
  +1 ms; core 0 still almost never waits for it (0.04 ms);
- core 0 pays: frames (under 100 ms) mean 11.54 → 12.12 ms, over 16.67 ms 6.4 → 9.6 %, over 20 ms
  0.53 → 1.82 % (more objects drawn: the game's drawing code for each).

## The state cache in d3d_draw (2026-11-13)

A frozen draw's viewport and draw_state kept and reused while the viewport (the same one, no
SetViewport2 change), the 19 render states draw_state reads, the texture (not rewritten) and the
size hold. Two keys failed first: a global generation of every state change (0 of 1 048 576 over
arcade: the course's items change textures at every draw) and the world matrix (it holds the
camera: 2 203 of 1 048 576). Linux: reused for 1 031 506 of 1 048 576 frozen draws over arcade,
1 012 177 of 1 048 576 over champ10_1, 276 860 of 524 288 over SALU; traces and shots identical
(traces/sc2_arcade, sc3_*). sr2_diag.vpk 2191f2a5 to bench against run39.

## Lines around the 2D in the enhanced build (2026-11-13) 🔶

Owner: lines around the HUD's gauges and a stroke on the SEGA logo with --enhanced on the console.
Cause deduced, not measured: the mipmaps (trilinear, bias -1.5) and the anisotropy reached the
pretransformed (2D) draws, whose sprites share textures with neighbours. Now only the 3D
(`xform != 2`) takes them (platform/gl/gfx_gl.c). Linux: arcade and menus traces and shots
unchanged (the lines were not seen there). sr2_diag_enh.vpk ab041331 to check on the console.

## run43: the state cache on the console, removed (2026-11-13) ✅

sr2_diag.vpk 2191f2a5 (state_cache on), champ10_1, vsync off; trace equal to run27. Reused for
1 918 172 of 2 097 152 frozen draws. d3d_draw's split per frame (frames ≤ 16.67 ms), run39 → run43:
rec 0.12 → 0.49 (fz_decide moved into it), state 0.13 → 0.06, fz 0.26 → 0.02: rec + state + fz
0.51 → 0.57 ms; d3d_draw 1.20 → 1.26 ms. Frames mean 11.54 → 11.89 ms (the game's part 9.84 →
10.01, noise between runs). No gain: what it skipped cost 0.5 ms a frame; removed (the rule:
code without a gain goes). d3d_draw is ~1.2 ms of ~11 ms on the console (the hot probe's 26 % was
the probe's own weight); left in it: the copy 0.38, light_of 0.19, the fade 0.10.

Next: the gpu-profile diagnostics (sr2_diag.vpk fbe3f6e6, vitaGL HAVE_PROFILING): where vitaGL's
time per draw goes on core 1 (the uniforms are the lead, not measured).

**Update, the same day ✅**: the lines remained on the console. Linux enhanced boot (a scenario of
shots every 20 steps to 700, traces/logo_*): the Empire and title pictures differ from the normal
build's (190 515 pixels on the title); with `aniso=0` they are equal, the mip bias changes
nothing. Two faults: anisotropy stays on a texture once set (a texture used in 3D then in 2D kept
it), and the native .bg picture (xform 0, no mipmaps) took it. Now tracked per texture
(`tex_param[t][3]`, gl_host_tex_aniso(on) sets or clears it) and on only for a mipmapped texture
in a 3D draw. Linux: 35 of 35 boot shots equal to the normal build's; arcade normal trace and
shots equal to sv0_arcade; arcade enhanced still sharper on the ground.

## run44: vitaGL's own profile (2026-11-13) ✅

sr2_diag.vpk fbe3f6e6 (vitaGL HAVE_PROFILING, c86471d), champ10_1; [vgl] blocks of 30 frames
(traces/vita_probe_2026-11-12/run44_gpuprof_sr2.log). Over the 739 race blocks (> 60 draws a
frame; the profile itself slows the frame, 23 ms):
- vitaGL's draw call processing **1.75 ms a frame** (141 draws): about half of core 1's `draw`
  (3-4.9 ms in run39); the rest is ours (the batch, the copies);
- the GPU wait 0.03 ms a frame: the GPU is not the limit (and the enhanced run42 agrees);
- the **vertex layout cache misses 73 %** (38 hits, 103 misses a frame) and each draw patches its
  vertex shader (103 a frame, all found in the table, 158 us a frame): a lead, our attribute setup
  changes between draws (stride, offsets, buffers) more than it needs to; not yet measured what a
  miss costs;
- the uniforms are not in its profile: still a lead.
- **A bug it showed**: `glTexParameteri(..., 0xffff812f)` refused 60 times: GL_CLAMP_TO_EDGE
  stored in gfx_gl.c's int16_t parameter cache became negative; no texture was ever clamped
  (Mesa refused it as well). Fixed (32 bits): arcade's trace equal, its shots change at the
  textured edges (1 400-2 900 pixels each: fence, hill, a seam on the road), the D3D clamp the
  game asks for (TEXTUREADDRESS 3). **The Linux fast and exact shot baselines must be taken
  again** (sv0_*, lt_*). glPixelStorei 0xcf5/0xd05 (UNPACK/PACK_ALIGNMENT) are refused by
  vitaGL too: harmless (rows are tight).

## Core 0 and the catch-up steps (2026-11-13) ✅ / 🔶

Owner: « what takes time on core 0 now », and the functions the catch-up runs (« enabling it
gives a lot of 30 fps »). Read from run41 (the console's hot probe, champ10_1, 9288ed6; units ms,
probe overhead included) crossed with which functions run under the simulation step
(traces/tg_champ1, tg_champ2: SR2HP_TAG, the Linux hot build):
- **The frame on core 0** (the gate's lockstep spin left out, ~10.5 ms a frame): the drawing
  pass ~6 ms (0x418b00 race frame: the scene 0x47bed0 with mesh_draw and d3d_draw, the cars
  0x44aec0, the scene list 0x452570), **one step ~3.4 ms** (0x470fd0 → 0x471010's tasks), the
  rest the present, input and frame code. As in run27: no single hot spot left.
- **What a catch-up step costs is one step**: ~3.4 ms on the console (bench gate 3.5-4.1 ms in
  earlier runs). Under it the own time is flat: of ~2.5 ms own a frame (apportioned by the share
  of calls under the step), the terrain 0x479040 (HLE) 0.22, then ~40 functions of 15-85 µs:
  0x4547b0 (HLE), 0x453d20, 0x47af90 (a loop of virtual calls), MGameD3D 0x10003f90, 0x449db0
  (an object's update in the step, draws the RNG: study/graphics-vs-logic.md), 0x4036e0 (the car's dynamics), 0x477600 (HLE),
  MGLBackground 0x10003360/0x10002f80, 0x424e90 (the particles, RNG), 0x45a310 (HLE). HLE
  routines are 0.5 ms of the 2.5. A rewrite of one of the others buys tens of µs (the shims of
  call-heavy routines bought nothing in run39); the step gets faster only broadly (pcrecomp's
  lighter calls, TODO « pcrecomp, step 3's rest »).
- **Why `catchup=1` showed 30 fps** ✅ (read, docs/game/hle/exe/gate.md): the game's gate waits
  for the end of the *next* 1/60 s once it has run a catch-up step, so any frame over 16.67 ms
  (6.4 % of run39's race frames) is shown for 33.3 ms, and ~12 ms of it is spent waiting. The
  cost of the step itself is not the cause; the gate's arithmetic is.
- **The fix**: the gate in C (SR2_GATE, every build) with a smooth pacing (`catchup=2`): ends
  on the 60 Hz line, lateness under a step carried and repaid. Linux, real clock, arcade to step
  9000 with a slower machine simulated (`SR2_PACE_SIM=w:8:7:3`: w ms of work a frame, +8 ms in
  7 %, 3 ms a catch-up step; llvmpipe's own cost on top), frames drawn for the same steps and the
  share of frames of one step (traces/gp<w>_m1, _m2):

| w (ms) | game's: frames | one-step frames | smooth: frames | one-step frames |
|--:|--:|--:|--:|--:|
| 5 | 6 802 | 74 % | 8 513 (+25 %) | 95 % |
| 8 | 5 851 | 56 % | 7 051 (+21 %) | 74 % |
| 10 | 5 167 | 41 % | 6 519 (+26 %) | 64 % |
| 13 | 4 396 | 22 % | 5 415 (+23 %) | 40 % |

  Without the simulation (traces/gp0_m*) both draw ~1 step a frame. 🔶 on the console until
  played (TODO « NEXT — on the console » 5).

## run48: 98619ff, the gate in C and the two RNG routines (2026-11-13) ✅

sr2_diag.vpk d80af545 (fast diagnostics bench, normal), champ10_1, vsync off; the card's run48
(traces/vita_probe_2026-11-12/champ_run48, run48_sr2.log). **Traces equal to run39 over every
step**: the gate in C keeps the game's pacing in lockstep (the exe's clock is the bench's, so no
« [harness] catch-up » line: the smooth pacing is a release matter). Against run39 (the like-for-
like base; run43 had the state cache, removed since):

| ms a frame | run39 mean / p95 | run48 mean / p95 |
|---|--:|--:|
| gate (the step, present) | 3.92 / 4.25 | 3.87 / 4.16 |
| draw | 8.07 / 13.28 | 8.00 / 13.27 |
| total | 12.54 / 17.59 | 12.45 / 17.45 |

Over 16.67 ms 6.9 → 6.7 %, over 20 ms 1.02 → 0.92 %, p99 20.07 → 19.88. The step −0.05 ms mean
(−0.09 at p95): the size expected from 0x424e90 and 0x453d20 (~0.13 ms own in run41's probe),
near the run-to-run noise (~0.1 ms). Core 1 busy 7.76 ms, idle 11.12 (the last window). The gate
in C's count: 24 194 frames of one step, 90 of two (the bench's own clock at loads; traces equal,
so the game's gate does the same).

## Core 1 when 3D models appear or change (2026-11-13) ✅ / 🔶

Owner: « when 3D models update or are new (the start's animation), core 1 coughs a little ».
Read from run48 (champ10_1, 98619ff, traces/vita_probe_2026-11-12/champ_run48) ✅:
- **The large waits are the courses' loads**: core 0 waits 120-145 ms for core 1 at frames
  1429-1431, 6004-6006, 11552, 16293-16298 (27-50 textures uploaded, their mipmaps made by
  vitaGL on core 1: `texgl` 1.24 ms a frame over that 120-frame window). Not the race.
- **The start's animation is the lit meshes' probation** (FZ_LIT_PROBATION 30, d3d/freeze.c):
  frames 1432-1459, 44-77 lit draws not frozen, 108-115 KB a frame copied for core 1 and
  37-65 KB hashed on core 0; at 1459 `fz_new` 33 (their 30th draw) and from 1460 11 lit draws,
  76 KB copied, 9 KB hashed. Each probation draw costs core 1 three passes over its vertices
  (the normals interleaved, the conversion, vitaGL's copy). Again whenever a lit model comes
  into view (the podium: 64 new at 22148, 95 lit).
- **A mesh newly frozen** cost core 1 a copy (malloc + memcpy, fz_mode 1), then at its next
  draw a second conversion and a second malloc + memcpy (fz_conv_put), then (≥ 256 vertices) a
  GPU buffer (glGenBuffers + glBufferData). Frames with ≥ 20 new: core 0's wait 6.4 ms mean
  (22 frames, inflated by load frame 11552), against 0.05 ms for frames with none.
- **A fade** (fz_mode 4 and 5) freed the frozen mesh's conversion and its GPU copy; after the
  fade the conversion was made, allocated and uploaded again.
- Core 1 in the race windows (prof, 120 frames): busy median 9.4 ms a frame, p90 14.1, max 21;
  `fz` (the frozen copies checked against the game's bytes) median 1.5, p90 3.8 ms: the
  largest steady item tied to the freeze.

**Changed (same picture by construction, core 1 only)**:
1. A draw newly frozen (fz_mode 1) keeps its conversion when its copy was kept: the same
   bytes fz_mode 2 would convert at the next draw, converted once (d3d.c `kept1`).
2. A fade makes the conversion stale instead of freeing it (freeze.c fz_conv_stale): its GPU
   copy is given up as before, its allocation kept and reused by the next fz_conv_put (no free
   and malloc at each fade's start and end). The drawing paths are those of before.
Linux fast (build/linux_fast_c1, HEAD + these only; the other session's src/hle/exe/objects.c
left out): arcade, SALU, champ10_1 traces and shots identical to gf_* (traces/c1_*), gate 1.
With the render thread (SR2_GFX_THREAD=1), HEAD (build/linux_fast_c0) against these: arcade and
champ10_1 traces and shots identical (traces/c0t_*, c1t_*).
First reading of the columns, Linux (PC, Mesa in software: not the console's costs; traces/
c1w_champ10_1, WORK=1, render thread, trace and shots = c0t_): 13 945 conversions kept, 8 040 of
them in their former allocation (the fades' ends); 5 137 copies kept at 0.9 µs each, conversions
kept at 0.5 µs, 448 GPU uploads at 15.9 µs each (at most 9 in a frame, 118 µs); fz compares
184 KB a frame on average (p99 486 KB). The console's own figures: the next diagnostics bench.

**Measured per frame from now on** (bench.csv `r_*`, src/hal/work.h WR_*; the render thread's
work in that frame's interval): busy, fz (sampled 1 in 8) and the bytes it compares, copies
kept, conversions made, kept (reused), drawn from a kept conversion, fades made in a copy,
GPU uploads (count, bytes, time) and copies given up. They judge: spreading the GPU uploads
(owner: not wanted for now, to be judged on r_gpu_up_ns), an arena for the copies
(r_fz_keep_ns, r_conv_put_ns), and fz (r_fz_ns). Linux's Makefile now gives platform/gl
SR2_WORK (the Vita's already did).

**fz, ways to lighten it** (proposed, not done; order: same picture first) 🔶. Today fz_equal
(d3d.c) compares our copy with the game's bytes in NEON, 64 bytes a loop, and tests each 64
bytes with four `vgetq_lane_u32` (NEON to ARM moves, which stall the Cortex-A9's pipeline);
two full streams are read (~150-160 KB each a race frame on the console, run48 [freeze]).
1. *Same picture*: test once per 256-512 bytes (OR the lanes in NEON, one `vpmax`/`vorr` to a
   single lane, one move), and `pld` both streams 2-4 cache lines ahead. The memory latency
   overlapped, the moves cut by 4-8.
2. *Same picture*: don't compare a mesh's indices at each draw when its index bytes lie in
   the model's own data (shint's range): the 5 096 « vertices changed » lines of every console
   sr2.log (runs 23-48) all say « indices same »; to measure on r_fz_cmp_bytes first. Only
   same picture if the indices are proven never written (a rule to check, not assumed).
3. *Same picture*: if a mesh is drawn several times in one frame (one key; not counted yet ❓),
   checked once a frame and its verdict reused.
4. *Picture may differ, behind a flag*: a mesh unchanged for N frames checked one frame in K,
   in rotation (its change seen up to K frames later instead of one).
5. *Picture may differ, behind a flag*: a 64-bit NEON checksum of the game's bytes against the
   copy's, one stream read instead of two (a change missed only on a collision).

### run49: the r_* columns on the console (2026-11-13) ✅

sr2_diag.vpk c8ece9e5 (988d144, with 064a9d7's near_models_draw), champ10_1, options.txt without
lines (traces/vita_probe_2026-11-12/champ_run49; its sr2.log was overwritten by a later release
start). `vita_bench.py diff champ_run48 champ_run49 --from 1500`: traces equal over every step;
total 12.67 → 12.47 ms a frame (−1.5 %, core 0's; both commits in it), over 16.67 ms 6.7 → 5.9 %,
over 20 ms 0.91 → 0.72 %. Core 1, race frames (21 976, diag ones out):
- busy mean 9.92 ms, p50 9.56, p99 20.8; over 16.67 ms in 1 306 frames (5.9 %), where fz averages
  4.26 ms.
- **fz is 19.9 % of core 1's busy time**: mean 1.98 ms a frame, p50 1.46, p99 7.03, for 206 KB
  compared on average: **9.8 µs a KB (~100 MB/s)**, far under the memory's speed: the
  NEON-to-ARM moves and the cache misses (proposals above, 1 first).
- What a newly frozen mesh costs is small: a copy kept 11.8 µs (5 562), a conversion kept 5.1 µs
  (16 937, 10 629 of them reusing their allocation), a GPU upload 130 µs (533; at most 11 in a
  frame, 1.29 ms). Together 0.1 % of core 1's busy time; the uploads' peaks ≤ 1.3 ms a frame.
  Spreading the uploads (step 3) would buy at most that, on a few frames.
- The start of race 1 after its load: core 1 10.4-11.9 ms a frame from 1434 (fz 1.0-3.2 ms), not
  over the budget; the 143 ms at 1431 is the load's textures (fz 0). The busiest race frames
  (27-56 ms) are loads and screen changes (fz 0, texture work), then the podium (fz 5.2-5.3 ms).

### fz's NEON loop, proposal 1 done (2026-11-13) ✅ (Linux) / ❓ (console)

d3d.c fz_equal and freeze.c same_nocol: the differences of 256 bytes ORed in NEON and tested once
(fz_any: vorr, vpmax, one move to the ARM side, against four moves each 64 bytes before); both
streams prefetched `fz_pf` bytes ahead (option, 256 by default, 0 none). Same answers: a
scratch test of both against memcmp and a plain per-vertex reference, 400 000 random cases (sizes
0-64 KB, offsets 0-63, 1-3 bytes changed anywhere), 0 differ (on the PC, through neon_emu.h's new
vget_low/high_u32, vorr_u32, vpmax_u32). Linux fast (build/linux_fast_fz, HEAD 3a2331f + this
only): arcade, SALU, champ10_1 traces and shots = gf_* (traces/fz_*), gate 1; with the render
thread = c1t_* (traces/fzt_*). Console: not built yet (owner: wait while the other session works
on core 0); then bench champ10_1 and read r_fz_ns against run49 (1.98 ms a frame), with fz_pf=0
for the prefetch's share.

## run50: fz's NEON loop and the course objects' Game HLE on the console (2026-11-14) ✅

sr2_diag 168748b9 (1a96a56: 988d144, c94ebde's fz NEON loop with fz_pf 256, the eight routines of
study/crowd.md), champ10_1, options.txt without lines; traces/vita_probe_2026-11-12/champ_run50,
run50_sr2.log. `vita_bench.py diff champ_run49 champ_run50 --from 1500`: **traces equal over
every step**; total 12.47 → 12.37 ms (−0.8 %), over 16.67 ms 5.8 → 5.7 % (without diag frames).
- **Core 1** (race frames from step 1500, diag frames out): r_fz_ns mean 1.96 → **1.28 ms**
  (p50 1.44 → 0.94, p99 7.00 → 4.88), 9.8 → 6.4 µs per KB compared (same bytes: 204.5 KB a
  frame); r_busy_ns 9.80 → 9.17 ms, its frames over 16.67 ms 1 309 → 971.
- **Core 0 by course** (mean ms; run48 / run49 / run50, run-to-run spread ~±0.1 on gate, ±0.15
  on draw): the town's gate 6.12 / 6.18 / **5.63** (−0.55 ms: the step's object loops 0x47af90 /
  0x47b530, ~500 objects a step there 🔶 — the only change on core 0's step side); the other
  courses' gate −0.0 to −0.12; draw within the spread everywhere (town 9.61 / 9.27 / 9.23, jungle
  village 9.97 / 9.81 / 9.84): the draw-side routines (lamps, billboards, crowd walks, 0x47b030)
  do not show.
- So the PC's instruction count (study/crowd.md: neutral) understated the step loops on the
  console: the lifted indirect calls cost more there than the instructions say.
- Still to do (TODO.md « NEXT — on the console » 6): c (fz_pf=0), d (a race of the release).

## Game HLE candidates in the heavy frames (2026-11-16, from the console's hot probe of 2026-11-15)

Data: traces/vita_card_2026-11-15/hotprobe.txt, its last run (champ10_1, 57 windows of 10 s),
`hot_report.py time --steps`, the 95 entries of analysis/hle/registry.toml left out. In these
windows 1 % of the samples ≈ 0.3 ms a frame (40 s, ~1 320 frames); the gate 0x4287f0's own 37 %
is the lockstep pacing, and its clock 0x4287a0 (32 000 calls/s) belongs to it. Caveat: this probe
predates 2026-11-16's light routines; a new hot probe of the current code before choosing.

- **The slowest slices of the bench are the end screen, not Riviera**: steps 21 900-23 400 hold
  Champagn's podium (0x10006e10 the figures, incl 7.9 %; 0x10009760 a figure's mesh between two
  states, incl 8.0 %, 4 286 calls/s; 0x1000fb10 own 0.9 %, 2 835 calls/s; 0x10003c30, 0x10003010)
  and MGameD3D 0x10005120/26 (sr2-patcher's 2D draw path, incl up to 4.1 %). run61's worst slices
  (22 250: 91 % of frames over 16.67 ms, 23 000: 87 %) are there; the race's own worst is 19 500-
  19 750 (31-60 %). 🔶 (the step ranges of the scenario's screens to confirm).
- **Race (steps 1 500-21 900), not yet HLE, by own time:** MGameGL's matrix stack 0x1000f1d0
  (push) / 0x1000f250 (pop) / 0x1000f580, ~11 000 calls/s each, natively written already for the
  sprite pass (MGameGL/device.c dev_f1d0, dev_f250) but not as entries; 0x10003b50 / 0x10003b90
  (a vertex's position / normal through the matrix, the starter's figure 0x10003fb0); exe 0x4036e0
  (the car's dynamics, incl 2 %: logic, RNG and exactness to study first); 0x449db0 (a car's
  draw update, incl 1.2 %); MGLBackground 0x10002f80 / 0x10003360 (0.4 / 0.3 %); MGameGL 0x1000cd30
  (the lit mesh loop's lifted part), 0x1000c180. Each 0.3-0.5 % own: 0.1-0.15 ms a frame.
- **Wrong, corrected the same day:** « MGameD3D 0x10005170's own 12.9 % is d3d_draw, ~3.9 ms a frame:
  NEXT 2a first ». The hot probe inflates host code under a lifted function (« run43 »: d3d_draw is
  ~1.2 ms of ~11 ms; the probe had said 26 %); two attempts at lightening it gave nothing (run43,
  run57). What weighs is the game's drawing code per object (~55 µs a draw, run51).
- The lit vertices' path (proposed 2026-11-16 as a memory lever): already lightened, `lit_direct`
  leaves MGameGL's output array unwritten and d3d_draw reads the source; what is left is the
  lit draws not frozen (refilled sources, ~27 % of them in the town) copied into the job.
