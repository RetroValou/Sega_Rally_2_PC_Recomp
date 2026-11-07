# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md`; session detail:
`study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml` since 2026-11-01, no diagnostic) for **the same behaviour**
as that game under Wine; portable output, not readable source; Linux
first. design D1, D7, D8. Decisions: D1, D8, D9 (pcrecomp, with our
patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` + libm),
D12 (relocated addresses as `BASE_<module> + offset`). The network waits
for M7 (owner, 2026-10-25; rules.md #14).

## State (2026-11-01)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers in TODO.md « Later: M2's leftovers » |
| **M3** | **closed 2026-11-01** (owner's decision, design.md §7): the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's; the small picture differences left (question #21's residue) accepted, for the final polish |
| M4 | **met 2026-11-02**: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`): SALU 24/24 and its trace, the 19 CAR demos, the 12 ADV demos in `attract` |
| M5 | **met 2026-11-02** (owner played the screens; the multiplayer fails, left to M7): sound (validated by ear), XInput pad, widescreen done; every screen played and a name typed by the owner (native speed and MStream done 2026-11-02) |
| M6 | the PS Vita build (early, owner's request): boots, race 12–14 fps; paused until M6 (TODO.md M6) |
| M7 | network: not before M6 |

**The target** (since 2026-11-01): the patcher's default set with its
improvements (pad, widescreen, music from files), minus borderless, lobby,
netplay, starting, dinput8 (manifest/raw-comparison.toml, rules.md #18).

**The oracle**: requalified on the new target 2026-11-01 (probe and SALU
3 runs identical, gate 1; every other scenario 2 runs identical); every
baseline rewritten, every trace equal to the old target's (only the
events gain the patcher's `kernel32.dll` load). Its prefix hides the
host's pads (setup.py, winebus off).

**Natively** (`scripts/build.py`, `build/linux/sr2`): all 25 scenarios equal
their baselines with the final binary of 2026-11-01 (probe, SALU with gate 1,
menus, attract, arcade, champ10_1, the 19 CAR demos; `traces/nt3_*`,
`traces/nt4_*`).

M4 needed no new scenario: `attract` already plays the 12 ADV files as six pairs, each
pair starting at the oracle's step and running to its end, cars 0-3 and the RNG equal
over 31 701 steps; TODO's "one scenario per demo" was never required by rules.md #25
or replays.md. The oracle was requalified on 2026-11-02 with the fixed lockstep clock (every
baseline rewritten; arcade and champ10_1 changed: no catch-up step any more;
natively equal). The Vita builds through
`scripts/build_vita.py` (--diagnostics, --release, --fast-inaccuracy). Its optimisation ideas, ranked: study/vita-optimisation.md. Done since: C1, a render thread on core 1 doing every vitaGL call and
`src/dx6`'s vertex transform (pictures identical on Linux), and A1, a sampling
profiler (`--diagnostics`, `SR2_SAMPLE=1`); not yet run on the console; the diagnostics package is built
(`build/vita_diag/sr2.vpk`, SRCH90002) for the owner to try. Played: keyboard, XInput pad, sound,
any resolution of the patcher's table.

**pcrecomp**: 33 local patches (patches/modification_pc_recomp.md).

**Vita, 2026-11-02:** the freezes since the render thread are settled (a lost
`pthread_cond` wake-up; gfx_thread.c polls; no stall in the owner's next log).
Per-function probes are in (PCR-30). A race measured on the console:
81 ms a frame, the steps 57 ms, the drawing walk 18; `0x478390` alone is 28.75 % of all
time. The plan: study/vita-optimisation-early.md « Planned optimisations ».

**New rule (owner, 2026-11-02):** an optimisation that could change accuracy goes behind `--fast-inaccuracy` (rules.md, Standing engineering rules). The Vita's steps 3 and 5 fall under it.

**2026-11-04 (owner away, autonomous):** copy n°1 removed from d3d_draw (exact,
shots equal); rule « Graphics that give up authenticity » (D14); the `.bg` pictures
drawn natively in fast builds (sr2-patcher's bgrow composite skipped; Linux traces
equal, shots 0 px at 640x480, RMSE ≤ 0.38 % at other sizes); the bench at the
Vita's size. Then the vertices without copies (one loop per format; on the
Vita written in vitaGL's scratch pool, drawn through buffer objects), the
sound on core 2, MGameGL's vertex lighting on the render thread (same bits),
the probe per core, `ux0:data/sr2/options.txt` switches (`sound`, `scratch`,
`native_bg`, `defer_light`, `shader_variants`, `sema`; kernel semaphores for
the thread wake-ups), the 17th Game HLE routine
(exe 0x452570, 0 differ), one GL program per drawing
case in fast builds (src/dx6/README.md: the draws' path), Linux `make FAST=1` (gfx_gl.c had never been built fast
on Linux). Packages built (build/vita_pkg/sr2.vpk release, sr2_diag.vpk diag+bench), on the
card since 18:20 (ux0:/sr2.vpk, ux0:/sr2_diag.vpk, sha256 checked), not run yet:
TODO.md M6 5c lists the tests and the switches. How the game runs on the Vita
(cores, a draw's path, latency, sound): platform/vita/docs/pipeline.html (French). First console run (18:24): sr2_diag crashed at the race's start (an alignment
fault: vitaGL's scratch pool does not align, an odd index list left the next
vertices at an odd address; gl_host_scratch now aligns to 16) and played no
sound (src/dx6/dsound.c was never in the Vita build; now built and registered,
silent only while a bench scenario runs). Rebuilt packages on the card 18:29
(sha256 checked), not yet run. Proof: study/log/2026-11-04.md, traces/vita_crash_2026-11-04. The title on the console (that run): 36 fps steady, core 0 bound (core 1 idle);
its Lock fill of the cleared back buffer (~5 ms) now one row then row copies
(exact, menus equal); the rest in study/vita-optimisation.md « The title screen
on the console, 2026-11-04 ». Packages with it on the card (sha256 checked). run13 (those packages): no crash, bench
to the end; total 21.0 → 18.2 ms a frame, render wait 2.3 → 0.5; its trace
parts from run11's at step 2158 because the bench now runs at 960x544 (16:9
changes the game: Linux exact at 1280x720 parts at the same step), so the
Vita bench needs a new reference (a second equal run). The release crashed
(20:58, MSelect walking a car model): its guest window (128 MB) ran out once
the sound was on — every ended guest thread kept its 4 MB stack (MGAudio makes
one per music command; pcrecomp PCR-34 frees them), dsound.c handed out a
bogus buffer when hle_alloc failed (now DSERR_OUTOFMEMORY), first fit split
the window (PCR-35, window builds only), and the music patch keeps a whole
35-43 MB track in one buffer: tracks of 4 MB and more are now streamed from
their file (PCR-36's ReadFile hook; a ring read ahead on its own thread).
Reproduced and checked natively with the Vita's options and the sound forced
(build/linux_vitarel; menus, arcade, champ10_1 to their end, no refusal, the
streamed samples equal to the file's); a 160 MB window also worked but costs
vitaGL 32 MB, not taken. Not on the console yet. Do not re-propose: the
render thread or TerminateThread as the cause (ruled out in the log).
Shaders: vitaGL's cache on the card lacked most of its folders (vitaGL
makes 512 at its first start, ~0.2 s each on this card: that start had been
interrupted at v/47), so shaders without a folder are compiled at every
start. A folder thread and a made-ahead list were tried and taken out
(owner; they slowed the start: the log of 22:11), a vitaGL patch dropped
(owner: vitaGL is not patched). The port's files are in ux0:data/sr2/port/
(log, options, probes, bench). The release of afd8de8 + the port folder is on
the card (sr2.vpk 22:4x, sha256 checked), not run yet.
The frame gate's clock spin (core 0 at 100 % in the menus) now sleeps to
0.5 ms before its deadline (harness.c, real clock only; Linux menus: game
thread 90 → 31 % of a core, still 60 steps a second; lockstep unchanged).
The release with it is built, not yet on the card.
Core 0 without the console: the effects sweep (62 of 64 hot roots blocked:
their writes are read by other game code; nothing large leaves core 0 as it
is under the single machine lock); the indirect calls' target search was
~14 % of the game thread (perf, Vita options): PCR-37's cache + the DLL
glue's, down ~63 %, parity kept; the hot probe builds with the HLE now
(--hotprobe --fast-inaccuracy); d3d_draw's lighting check reads one copy
fewer; prof buckets rec/vcopy/lcmp for the next diag run. Then PCR-38
(the cache read inside the icall macro: lookups 30.2 → 4.6 in perf, parity
kept; the Vita package +1.8 MB of code, to weigh on the console) and
d3d_draw's header copied only up to its used lights (3.0 → 1.3 % of the
game thread). The release with all of it is built, not on the card yet.
Session: study/log/2026-11-04.md.
**2026-11-05:** the game's own pacing read (owner: « the game adapts its fps
to the load? »): the budget multiplier 0x4b2354 is 1 in a race under the
oracle (dumped at steps 300-3000), so no 30 fps mode; what adapts is the
gate's catch-up (≤ 4 undrawn steps when late). `catchup` (hal_option) off
on the Vita by default: a late frame's first gate read answers its deadline,
the time lost taken out of the game's clock. Found on the way: the gate's
sleep (34efb22) could sleep on the catch-up test's read and its overshoot
cost a catch-up step; a frame's first read never sleeps now. The countdown's
« 3 » heard over the loading picture on the Vita: textures were sent at
their first draw, so the stage's ~25 (PC count) fell on the race's first
frame, after loadhold's 3 s wait; a texture written for the first time is
now sent at its frame's present, during the loading screen (live texture
peak 9.1 → 9.4 MB on Linux). Exact: probe 7/7, menus 9/9, arcade 5/5 (also
with the render thread) traces and shots equal. Not yet seen on the console.
The owner's console run of the hot-probe bench (run15, traces/vita_probe_2026-11-05):
race 19.18 → 17.79 ms a frame against run13 (the 2026-11-04 diag, without the hot
probe's own cost), traces equal; core 1 idle 22 of 29 ms; top own times per frame
MGameGL 0x10003e30 1.30 ms (HLE), exe 0x452570 1.28 ms (1 call: next HLE candidate),
DrawIndexedPrimitive 2.04, PeekMessageA 0.46 → PCR-39 (window scans bounded; but run16, the same build again, shows PeekMessageA at 0.02 ms: the cost is real on Linux's perf, not stable on the console; PCR-39's gain is 0 to 0.4 ms). run15/run16 (same build): 17.79 / 17.25 ms, the console's noise ~3 %.
The countdown's « 3 » is the game's own timing: played at step 1418 while the
loading picture is still up, the race fading in from black two steps later
(lockstep shots); on the Vita the gap is longer, the first race frames being
heavier. A pass over the Vita code: the host's own C (src/dx6, platform,
win32hle, the DLLs' glue) at -O2 -fno-strict-aliasing on the Vita (HOSTOPT;
Linux keeps -O1, checked with HOSTOPT=-O2: probe, menus, arcade, SALU gate 1
24/24, traces and shots equal); fill() row by row; the texture conversion's
16 MB static buffer grown on demand. Then (owner: « the 3 optimisations »):
exe 0x452af0 calls MGameGL's 0x10003e30 routine directly (no lifted entry, no
dispatcher; ~1 500 a frame); the library's floor 0x488a77 as the 17th HLE routine
(check: arcade 2.1 M, SALU 60 k calls, 0 differ); sceClibMemcpy was already
VitaSDK's memcpy (memmove, memset too): nothing to do. GAMEHLE=1 probe, menus,
arcade, SALU traces and shots equal, gate 1. Console gains not measured yet. run18 (the 09:09 diag: -O2, PCR-39, the direct call, floor): race 17.21 → 16.25 ms a frame (draw 12.47 → 11.51), traces equal; frames over 16.67 ms 51 → 37 %. Then the visibility loop in one go (exe 0x452570: verdicts for all but the last test, MGameGL's e30_verdict; check arcade/SALU 0 differ, GAMEHLE=1 traces/shots equal, gate 1; the path is taken once models are attached, a few hundred steps into the race); the hot probe's slow-frame profile (frames over SR2HP_SPIKE_US, default 16 667 us; S/s/h lines; study/tools/hot_spikes.py); sr2.log's build line is the link's time and commit (stamp.sh), not main.o's. The 09:51 diag crashed on the console in the sampler: its lifts kept the old probe records (no Makefile dependency on hotprobe.h, now PROBE_H); rebuilt. [mem] lines (vglMemFree) for the HD textures question (owner): measure first. run20 (0354cca): race 15.67 ms a frame, 24 % of frames over 16.67 ms; the slow frames point at exe 0x454500/0x454360 (an 8-unit-grid placement loop, floor and __ftol): the next HLE candidate. Done: exe 0x454360 the 18th HLE routine (its vector helpers and __ftol inlined; check arcade 884 954 calls, 0 differ; GAMEHLE=1 traces/shots equal, gate 1). The Vita's ASPECT RATIO row: its five places (a constant of resolution.asm, lifted) now alternate 4:3 and 16:9 (resolution.c GROUPS_VITA), each press turns the aspect over; with four 16:9 groups the owner needed as many presses back to 4:3. vsync on by default (options.txt `vsync=0` to undo); options.txt written once with every switch commented. The Vita's 4:3 size is 720x540 (exactly 4:3): at 724x544 the countdown's 3/2/1 was not drawn (reproduced on Linux with the Vita's tables, exact build; 800x600, 960x544, 720x540 draw it); a saved 724X544 becomes 720X540. The owner's SELECT GAME/CAR titles cut at the top at 724x544 do not reproduce on Linux (fast build either); 720 is a multiple of 16, 724 not even of 8 (a guess: vitaGL's render target width): to check on the console. Then the ASPECT RATIO row down to two places on the Vita: its count (resolution.asm's `mov dword [esi + 0x74], 5` at Options 0x1015431A) is a patch site (analysis/Options/patch_sites.txt; PCR-40: the translator's --patch-sites, relocated in a DLL), read from memory by the lifted code; resolution.c writes 2 there after checking the instruction's bytes. Linux keeps five (Graphic Settings page pixel-equal), probe/menus/arcade equal. SELECT GAME / SELECT CAR cut at 720x540 too (owner): still open, not reproduced on Linux. run21/run22 read (the owner's console, bfc4b7e): race 15.4 ms a frame, 16.6 % over 16.67 ms, all in the scenery-dense sections (the draw walk 8 → 13.6 ms; the step 4.35 steady); core 1 and the GPU have room, core 0 alone binds and its profile is flat: study/vita-optimisation.md « Where core 0 goes, and why frames slip » (a 30 fps option, link order, lighter calls, the last 2 HLE slots). Then (owner): the draws' vertices are 65-88 % unchanged frame to frame (SR2_VSTAT=1, Linux), no exact cache saves core 0 that copy; the HLE reviewed (0x452570's verdicts ~340 cycles each: a batch form, no new slot); 20 496 lifted functions, 899 run in a race, the guest's time flat (20 more HLE ~1.8 ms, 100 more ~4.3); the GPU can take only what the game does not read (study/vita-optimisation.md, same day's section). sr2.log logs the screen's refresh rate. The Game HLE limit is now 30 (owner, 2026-11-05; rules.md, D13): 18 used. Then: 0x452570's verdicts in one call (e30_batch, exact, 0 differ); `light_shader` (fast builds, 2 by default: owner, 2026-11-05): MGameGL's lighting by the GPU, 1 per vertex, 2 point lights per pixel (Linux traces equal, shots RMSE ≤ 0.04 % / 0.52 %), not run on the console; frozen models designed, not built (study/vita-optimisation.md). Then the frozen scenery (`freeze`, fast builds, on: MGameGL 0x1000d440 the 19th HLE routine names the draws from a model's own data; kept by the render thread, compared with the game's memory each draw; arcade 60-180 KB a frame not copied, traces and shots equal), not on the card yet. MSAA on the Vita (`msaa`, 4 by default, owner): race frames drawn straight on the display, menus through the framebuffer object, no read back; Linux test SR2_GL_DIRECT=1 equal. The game « reads the picture back » only when MGameD3D 0x10004de0 locks the back buffer to write a whole picture (logos, loading pictures): 9 an arcade run, never in a race (SR2_LOCKLOG=1). Then: the drawing programs made once at a first start (or after a shader change) with « Loading shaders... » and a bar (Dear ImGui, platform/vita/ui.cpp; setup_vita.py fetches it), a cache that lost a program noticed; run25 showed the cache working (programs 9-41 ms, no stall); the freeze's marks carry the stage epoch (the render thread's lag). Then: the grid pass's items but the last placed without the x87/stack emulation (place_fast, exact, check 0 differ); vitaGL's GC thread on core 2; vitaGL's levers read (study/vita-optimisation.md « vitaGL's levers »: GXP binaries in the vpk next, MSAA needs drawing the race to the display). Packages of 2b5bbc8 (NEON) built, not on the card (unplugged). run24 (console, 395cd69): 15.29 → 14.87 ms a race frame, over 16.67 ms 14.4 → 8.7 %; the release's first start made the cache's 181 missing folders. NEON for the verdicts done (Vita only; scalar elsewhere; the diag app checks each lane). Plan from here (owner): NEON for 0x452570's verdicts, then pcrecomp's lighter calls last; the link order and the fog culling taken out (study/vita-optimisation.md « The plan from here »). Then MGameD3D 0x10005170 (22nd HLE: the 3D draws straight to DrawIndexedPrimitive; host functions looked up at each call) and the shader cache made whole on the Vita (missing vitaGL cache folders made once per app; the programs of a former start made at the first loading picture; build times logged). Before: exe 0x454500 (21st HLE: arcade's course-2 grid pass, 3.1 ms a frame there on the console) and exact fast x87 rounding in the HLE. Before: MGInput 0x10008630 (20th HLE: the pad's action update, `pad_curve`). run23 (85970cb on the console): 15.38 → 15.29 ms, over 16.67 ms 16.6 → 14.4 %, 0x452570 1.09 → 0.73 ms, core 1's lighting 1.2-2.0 → 0.03 ms, a 4.5 s stall at the race start (the light programs compiled at their first draw), screen 59.9401 Hz. Packages of 85970cb (light shader on) on the card (release 14:58, diag hot probe + bench 15:06, sha256 checked); the runs to do: TODO.md M6 « Console tests waiting » 0. VitaSDK stays a prerequisite installed by hand (owner, 2026-11-05: as in daytona-arcade-recomp); README.md says so.
Session: study/log/2026-11-05.md.

## 2026-11-06: Game HLE off core 0 (owner)

New rule (rules.md « Game HLE off core 0 », D13): each HLE routine's work goes to the render
thread (core 1, graphics) or core 2 when the game does not wait for it (nothing returned that the
caller reads, or a fixed value; what it writes read only by the draw). The pass over the 31
entries (src/hle/README.md « Which core »): the lighting (`defer_light`), MGameD3D 0x10005170's
draw and Title's `.bg` already run on core 1; every other routine's result is read at once or it
calls lifted code, so stays on core 0; one candidate, exe 0x4810b0's colour-fade loop (TODO 4b,
with item 3). Nothing qualifies for core 2. No code changed.

Then the owner's champ10_1 console bench (sr2_diag 95b3f08f, traces/vita_probe_2026-11-06):
25.73 → 21.72 ms a frame, traces equal. The lag left is two courses (steps 2000-3999: exe 0x4810b0
3.9-5.5 ms; 16000-22999: 0x454cf0, 0x454360 through the new candidate 0x4547b0, 0x10003a80,
0x45d4a0); the >100 ms frames there are the bench's clock spin. 0x4810b0 on Linux: 71 vertices a
fade; its colours are also read on core 0 (cce0's copy, d290), so core 1 takes only part of it:
an exact faster loop first. The ranked plan: TODO 4a, study/vita-optimisation.md « champ10_1 run2 ».
Then (owner: one routine at a time, implemented and tested, the console test at the end):
1. exe 0x4810b0's fast loop (every vertex but the last its colour only): check champ10_1 0 differ,
   GAMEHLE=1 champ10_1 trace and 6/6 shots equal (traces/f1_, fc1_champ10_1). Console: not yet.
2. exe 0x4547b0 new (the second grid pass, place_fast for all but the last item); 3. exe 0x454cf0's
   six helpers inline; 4. exe 0x45d4a0 new. 32 of 50 routines. Check champ10_1/arcade/SALU 0 differ
   (0x4547b0's 64-byte block first differed in the check: the device's +0x8c rewrites the source in
   place, the check's second run copied the rewritten one; proved by a probe, fixed by naming it to
   hle_touch). GAMEHLE=1: probe, menus, arcade, SALU traces equal to gc_*, shots equal to h4_*, gate 1
   24/24, champ10_1 trace equal and 6/6 shots (traces/f5_*, fc5_*, f4_champ10_1).
Packages of f15ea49 on the card (sha256 checked): ux0:/sr2_diag.vpk 9fd17ba4… (fast, hot probe, bench
champ10_1) and ux0:/sr2.vpk f8dfbdb9… (release, LTO). Next: the owner's champ10_1 bench (run3) against run2.
run3 read (study/vita-optimisation.md « champ10_1 run3 »): 21.72 → 20.77 ms a frame, traces equal; the two
courses −1.5 to −2.7 ms but still 100 % over 16.67 ms. 0x4547b0 −1.2 ms, 0x454cf0 −0.45, 0x4810b0 only −0.8
(memory-bound: three strided streams), 0x45d4a0 no measured gain: kept (owner, 2026-11-06: a routine is removed only when it makes the game slower;
rules.md « Game HLE »). Next: 0x4810b0 prefetch, then core 1.
Owner: the core-1 move kept as an idea (TODO 4b, its risks); first a work probe for course 1 (TODO 4c:
per-frame work counters in bench.csv, cold/hot timing of 0x4810b0).
Done: src/hal/work.h (SR2_WORK: the Vita's BENCH=1, Linux's WORK=1), counters in src/hle and src/dx6, 20
columns of bench.csv, `vita_bench.py work RUN` (slices, 0x4810b0 cold/warm ns a vertex, a least-squares
fit of the frame time). Linux champ10_1 (build/linux_fast_work, SR2H_BENCH=1, traces/wk_champ10_1): trace and
6/6 shots equal to h4; course 1 (steps 2000-3999) fades ~4 300-4 900 vertices a frame, and its frozen draws
fall 158 → 50 a frame while the bytes copied for the render thread go 63 → 257 KB (the fades unfreeze the
scenery: TODO 3). The console package: build_vita.py --fast-inaccuracy --diagnostics --bench (fast + release + bench is refused
by build_vita.py; the light prof probe, no hot probe), on the card as ux0:/sr2_diag.vpk 3840a265… (sha256
checked). run4 read (study/vita-optimisation.md « champ10_1 run4 »): 0x4810b0 753 ns a vertex (half cache),
~4.5 ms in course 1; the fades break the scenery freeze (frozen draws 170 → 45-65, bytes copied ×3, ~3-4 ms,
lasting after the fades); course 2's sprite pass ~5-7 ms. Next, in order: TODO 3 (freeze vs fades), 0x4810b0's
loop, 0x454cf0's items, 0x1000d440's lit branch.
Done: the freeze and the fades (TODO 3). exe 0x4810b0's routine names each mesh it recolours
(d3d_fade_hint); a frozen faded mesh stays frozen, its next draw carries its colours (fz_mode 4: 8 bytes a
vertex into the frozen copy), the render thread's comparison leaves a faded mesh's colours out, and a
colours-only difference resends them instead of banning the mesh. Linux (build/linux_fast_work, champ10_1,
traces/fd_champ10_1): « found changed » 1 668 → 30, course 1 frozen draws 50 → 117-123 a frame and bytes
copied 258 → 127-141 KB; 18000-22999 copied 141-203 → 94-142 KB. Trace equal, 6/6 shots; probe, menus,
arcade, SALU traces equal, shots equal to h4, gate 1 24/24 (traces/fd_*).
Then 0x4810b0's loop without compare or branch (cblend_fast: the rounding by a double addition of 1.5 x
2^52, |t| <= 100; 400 M random cases equal to cblend_value) and the three streams prefetched 4 vertices
ahead: check champ10_1 1 026 580 calls 0 differ; champ10_1, arcade, SALU traces and shots equal to h4,
gate 1 (traces/pf_*, pfc_champ10_1).
Packages of 347f14a on the card (sha256 checked): ux0:/sr2.vpk 4f39045e… (release) and ux0:/sr2_diag.vpk
49c31043… (fast, light prof probe, bench + work counters). Next: the owner's champ10_1 run5, `vita_bench.py diff
champ_run4 run5` and `work run5`; then TODO 4a (0x454cf0's items), 0x1000d440's lit branch.

**2026-11-07:** the owner's run6 read (run5 on the card is empty; traces/vita_probe_2026-11-07,
study/vita-optimisation.md « champ10_1 run6 »): traces equal to run4; 19.50 → 18.35 ms a frame, over
16.67 ms 46.0 → 42.9 %; course 1 24.9/24.0 → 19.7/20.0 ms (frozen draws 63 → 146, « found changed »
2 308 → 32: the freeze fix holds on the console), 0x4810b0 753 → 305 ns a vertex. Heavy frames left:
course 1 (draw submission ~4.5 ms, fades 1.7) and course 2 (the sprite pass family ~4.5-5 ms, +1.3 ms
of step ❓). Core 1 idle 12-18 ms a frame there. Found: the sampler charges a sample to the last lifted
function *entered* (g_cur_func never put back at return), so MGameD3D 0x10005dd0 (SetTransform
wrapper) shows the draw after it; read [sample] as « where », not own time. The freeze is full from
step ~10 800 (146 « without room », the `freeze_kb` cap 4096). Ranked: 0x454cf0's items exact (then
maybe its vertex fill on core 1), `freeze_kb=8192` console run, 0x4810b0's pre-lit part on core 1
(4b), 0x1000d440's lit branch HLE. Core 2 takes nothing. A hot-probe bench of 347f14a first.
Then (owner): `freeze_kb` 8192 by default; MGameGL 0x1000d440's lit branches as HLE (same slot):
check champ10_1 3.75 M calls, differences ecx alone (new `ecx only` count in the check report);
GAMEHLE=1 champ10_1/arcade/SALU/probe/menus traces and shots identical, gate 1 (traces/lc2_, lw_, lf_*).
bench.csv's `mesh_lit` was double before this change. Packages of 2c365ce on the card (sha256 checked):
ux0:/sr2.vpk ab5c9fe5… (release, fast) and ux0:/sr2_diag.vpk 3785a10d… (fast, light prof probe, bench +
work counters). Next: the owner's champ10_1 run7, `vita_bench.py diff champ_run6 run7`.
TODO.md cleaned (owner): finished and superseded items (M5, M2's leftovers, the NEXT SESSION list of
2026-11-06, M6's Vita items) moved as they stood to study/findings.md « Finished TODO items: M5, M2's
leftovers, the Vita's items to 2026-11-07 »; the open ones rewritten (NEXT SESSION 1-5, M6's Vita list).
study/vita-optimisation.md cleaned (owner): a « Where it stands » summary at the top (the console runs
in two tables, what is done, where it binds, what was measured and not to re-propose); the early plans
and ideas (2026-11-01 to 11-03, sections « Planned optimisations », A-G, « vitaGL's build options ») moved
as they stood to study/vita-optimisation-early.md, references updated.

## Where the session of 2026-11-05 ended (read this first)

The Vita's race, `arcade` bench 2500-15000: run22 (morning) 15.38 ms a frame, 16.6 % over
16.67 ms → **run27 (318f304) 14.28 ms, 5.0 %** (course 3 3.4 %), traces equal throughout.
Done today, each checked on Linux (check builds 0 differ, traces/shots equal, gate 1) and
measured on the console where said: 0x452570 batched (+NEON on the Vita, 0 differ over 2 M
centres on the console), the light shader (on), frozen scenery (MGameGL 0x1000d440 HLE;
epoch-tagged marks), the pad as HLE (MGInput 0x10008630, `pad_curve`), the course-3 grid pass
(exe 0x454500 + place_fast), MGameD3D 0x10005170, vitaGL's GC on core 2, the shader cache made
whole + programs made at start-up once with « Loading shaders... » (Dear ImGui, platform/vita/ui.cpp),
MSAA 4x with race frames drawn straight on the display (dbbbff7; menus keep the FBO). 22 of 30
Game HLE routines used. Analyses: why the picture is read back (the .bg loader's lock only).

**Evening (after the owner's run28):** run28 read (dbbbff7, MSAA 4x straight on the display):
traces equal to run27, 14.28 → 14.36 ms a race frame, slow frames 5.0 → 5.5 %: MSAA costs
~0.1 ms, at the edge of one run's noise (study/vita-optimisation.md « run28 »). The slow-frame
tail read again (same file, « The slow frames' tail »): a third of the frames over 20 ms were
the diagnostics' own ([prof] report, frames 9/12/15 mod 120); without them 4.2-4.7 % over
16.67 ms, p99 ~18.3 ms; the real tail is the drawing in dense scenery (draw median 12.6 vs 9.5 ms,
the step unchanged), spread over the scene walk, no single routine. Fixed: options.txt was read
to 1 023 bytes, the template is 1 273 (`buffers`, `pad_curve` uncommented in place were
ignored); now the whole file, spaces allowed, each line set logged `[opt]`. Added for the tail:
frames a diagnostic wrote in are marked (prof.c `sr2_prof_writes`, the hot probe's report),
kept out of the hot probe's slow profile and flagged in bench.csv (`diag`); the probe counts
calls per function in slow frames (`c` lines, hot_spikes.py shows them); `vita_bench.py
report/diff` print a `tail:` block. `buffers` compiles (declared in vitaGL.h).

**Later the same evening:** run29 read (the tail probe, `buffers` 2): `buffers` changes
nothing in lockstep; slow frames are the dense scenery drawing ~50 % more meshes (calls
194-219 against 132-141, same cost per call), median 0.6 ms over budget, p90 2.2; the ~175 ms
gate frames are the bench's lockstep clock (the gate's spin reads it a tick at a time after a
timer re-base), not the game. Levers ranked in study/vita-optimisation.md « run29 » (the lit
meshes' copies first). Graphics (owner): `uv_clamp`, `ckey_fix`, `mipmaps` in fast builds, on
by default; Linux at 1280x720: traces equal, menus identical, race shots smoother (same file,
« The textures' edges and mipmaps »). The owner's lines on a menu logo are not reproduced on
Linux: a console screenshot is needed. Diagnostics app: START+SELECT screenshots to
ux0:data/sr2/port/screenshots/ (emptied at start). Harness: `SR2H_FULLSHOT=1` full-size shots.

**Night (owner: the slow frames' levers 1-3 if the picture is unchanged; then their console
test):** 0x1000db40, exe 0x46cfc0 and 0x45e2f0 as Game HLE (25 of 30): Linux GAMEHLE=1 probe,
menus, arcade, SALU traces equal to the exact build's, gate 1, arcade 1280x720 shots identical;
check build exe 0 differ, MGameGL only ecx off by one (the check's double run of a draw).
`freeze_lit` (lever 1) built, then **off by default**: on the console models and the crowd
flickered (a lit mesh's source is sometimes a buffer the game refills: dozens of meshes at
0x03afcba0). Mipmaps now at a texture's first upload only, `mip_bias` -1.0 (« blurred too
near »). The bench pack is `champ10_1` (copied to the card's port/bench/). Details:
study/vita-optimisation.md « The slow frames' levers 1-3 ».

**Later:** the owner confirmed the flickering gone (freeze_lit off). freeze_lit back on by
default (owner) with a ban of lit source addresses seen with two sizes: Linux shots identical
(arcade 1280x720, champ10_1), traces equal; a warning in src/dx6/README.md and options.txt.
champ10_1 console run read (25.2 ms a frame; study/vita-optimisation.md « champ10_1 on the
console »): its hot code is MGameGL's other lighting kinds (0x1000c700 via c830/c840: cce0's
routine declines them), exe 0x4810b0 + 0x491670 (a colour blend per object), exe 0x454cf0 (a
second grid pass), sr2-patcher's projection (MGameGL 0x10003a80 → 0x1009800f). Found: the
scenery's freeze sees 1 791 colour-only changes in champ10_1 (one stale frame each): to fix.

**Night, continued (owner):** the Game HLE limit is 50 (rules.md, D13). The four champ10_1
candidates done: MGameGL 0x1000c700 (+ cce0's kinds c830/c840, deferred to core 1), exe 0x491670
+ 0x4810b0, exe 0x454cf0, MGameGL 0x10003a80 (sr2-patcher's projection): 30 of 50. Linux: traces
equal (probe, menus, arcade, SALU to the exact build; champ10_1 to the fast build without them),
gate 1, shots identical; the check now counts differences per routine (0 for the new ones but
the known ecx draw counts and 0x46cfc0's double run). study/vita-optimisation.md « The
championship's four candidates ».

**State at the end:** build/vita_pkg/sr2_diag.vpk (sha256 95b3f08f…) and sr2.vpk (release,
9ac74289…) built from this tree, copied to the card (ux0:/sr2_diag.vpk, ux0:/sr2.vpk; sha256
checked, 2026-11-06). The card's bench is champ10_1.

**Next, in order** (the full list: TODO.md « NEXT SESSION », written at the session's end, 2026-11-06): the owner's champ10_1 bench → the
four routines' gains (each kept only with one); the scenery freeze's colour-only changes in
champ10_1 (now made by 0x4810b0: a frozen mesh faded is drawn a frame late); pcrecomp's lighter
calls (B3, last).

## Next, in order

**Vita bench (2026-11-02, later):** `scripts/build_vita.py --bench` replays a scenario
on the console in lockstep and times each frame (platform/vita/README.md « The bench »;
`study/tools/vita_bench.py pack/report/diff`); `study/tools/arm_static.py` counts what the
ARM code of hot functions does (846 memmove of 1 203 calls in the 15 hottest: the x87
stack). Not run on the console yet: next, the owner runs `arcade` twice, then step 1 of
study/vita-optimisation-early.md « Planned optimisations » (x87 stack), measured with both.
The owner accepts that the Vita's run does not equal the PC's (portable float mode).
First console bench (`traces/vita_bench_2026-11-02`, race): gate 25.1 ms (the trace's
writes then still in it), draw 21.8, the render thread never waited for; the RNG equal to
the oracle for 11 494 steps. Since: the bench's writes buffered and timed apart
(`harness`), the game's own ExitProcess closes it; the console's controls are an XInput
pad (`hal_vita.c`); **PCR-32**, the x87 stack without shifting, exact natively (difftest
378/378, probe, menus, SALU with gate 1, arcade). **Measured on the console
(2026-11-02, `traces/vita_bench_pcr32`, arcade 2500-15000, one run each):** the step
12.92 → 4.32 ms, draw 22.23 → 19.53, a frame (bench writes apart) 35.93 → 24.63 ms;
both traces equal over every step. The drawing is now the larger half. **PCR-33**
(same day): the recentring out of line and cold, the `g_icall_*` ring off on the Vita;
exact (difftest 378/378; Linux with the Vita's options: probe, menus, SALU gate 1,
arcade equal); 15 hottest 30 136 → 26 673 ARM instructions; on the console only −2 %
(frame 24.63 → 24.12 ms, traces equal). Then (same evening): the title's 156 ms a frame was a GPU readback at every Lock of
the back buffer; two exact shortcuts in src/dx6/d3d.c (Lock after a whole clear, Unlock
unchanged), pictures equal; the d-pad steers, the right stick is an analog throttle and
brake, `[pad]` logs the stick's travel. Packages on the card, not run. Then the vitaGL pass: `scripts/setup_vita.py` builds vitaGL and its libraries
at pinned commits with our flags (the Makefile links them), and gfx_gl.c caches the
GL state (same pictures, 44 shots). Then (owner) the Vita at its screen's
size, 960x544 or 724x544 only (platform/vita/resolution.c), and the opaque draws
sorted by texture behind `--fast-inaccuracy` (`build/vita_fast`). Then the Options → Device Settings crash:
a patcher return address the lift lacked (patch_sites.py seeds base-relative jumps now).
The owner wants two packages: `--fast-inaccuracy` and `--fast-inaccuracy --diagnostics
--bench`; build_vita.py runs setup_vita.py first; the Vita Makefile tracks the lift's
options (lift.flag, mods.flag). Both are on the card (`ux0:/sr2_fast.vpk`, `ux0:/sr2_fast_diag_bench.vpk`); the link redone with padding when vita-elf-create has no room (elf_room.sh). Next: the console with those two (TODO.md M6). **2026-11-03:** their runs read (`traces/vita_bench_fast/`): race 24.98 ms a frame at 960x544 (run4 24.12 at 640x480), render wait 0.03, traces equal; the title still 137 ms: at 960x544 it is a stretched Blt, whose 64-bit division per pixel is now out of the loop (exact, 3 000 random cases). Plan: study/vita-optimisation-early.md « The plan of 2026-11-03 »; on the card the two packages rebuilt, a `--hotprobe --bench` package next. Then (owner, no console time): the hot list of a race (study/tools/hot_split.py, the table in study/vita-optimisation.md), the **game HLE** (rules.md « Game HLE », design D13, daytona's model, at most 20, fast-inaccuracy builds only): src/hle, `0x478390` first, checked call by call (0 differ over arcade and SALU) and the traces equal with it on; and the back buffer's conversion moved to the render thread (hal_gfx_job_space; menus and probe shots equal with the thread on). Then the HLE in the DLLs (a module flag, the file linked into the DLL): MGameGL 0x1000c5f0/c850 (vertex colour) and 0x10003e30/3bf0 (sphere culling), then exe 0x477700 (a triangle's normal) 0x4785a0 (a walk across triangles), 0x479990 (a point through the matrix) and the three rotations 0x4797b0/0x479850/0x4798f0: 11 routines of 20, and the textures' conversion on the render thread too (hal_gfx_texture_id; 26 shots equal with the thread on), 0 differ over 43 M (arcade) and 97 M (SALU) checked calls. The packages built at 08:27/08:33 from 4e3d699 (build/vita_fast, build/vita_fast_diag_bench) and build/vita_hot_bench are on the card since 2026-11-03 (ux0:/sr2_hot_bench.vpk, sr2_fast_diag_bench.vpk, sr2_fast.vpk; sha256 checked). Only two console apps from now on (owner, 2026-11-03): build_vita.py makes `release` (SRCH00002, build/vita_pkg/sr2.vpk) or `diagnostics` (SRCH90002, build/vita_pkg/sr2_diag.vpk: anything with a probe, bench or GPU profile); the kind is in sr2.log's first line. The title screen's 6 fps: 93 % of core 0 in Title's .sr2 code (sr2-patcher's, 0x10131000 per row, 0x10131622 per pixel, 308 000 calls a frame), not the render thread: now the 12th HLE routine (Title:0x10131000, src/hle/Title_hle.c; check 0 differ on menus, menus 9/9 shots and trace equal), and d3d.c's Lock of a just-cleared target fills the surface with the converted colour directly (was 13 ms a title frame of byte-wise conversion on the Vita; menus 9/9 equal on the exact and HLE builds). Then MGameGL 0x1000c2d0 (point lights), 0x1000c870, 0x1000cce0 (the vertex loop, its lighting calls native): 15 HLE routines; the check now puts back and compares the memory each routine writes (hle_touch); 0 differ over probe, arcade, SALU; probe/arcade/SALU/menus shots and traces equal with GAMEHLE=1. The GPU run (run8, traces/vita_gpu_2026-11-03): vitaGL waits 0.45 ms a race frame for the GPU; the GPU is not the bound, core 0 is. exe 0x452af0 too (16 routines; its COM call's target looked up once, kept while sr2_modules_gen holds; 0 differ over 18.8 M arcade and 75.9 M SALU calls; shots and traces equal). The two apps of 8814c6c (16 routines: Title, lighting, 0x452af0) are on the card (sr2.vpk 22:10, sr2_diag.vpk 22:16, sha256 checked). Measured (run9, traces/vita_hle_2026-11-03): title 140.3 → 36.0 ms a frame, race 24.58 → 22.97 ms (guest −2.0 ms; render wait +1.0 ms: core 1 starts to show). Then core 1: the vertex transform moved to the vertex shader in fast builds (one matrix per draw; study/vita-optimisation.md « The vertex transform on the GPU »; Linux fast shots RMSE ≤ 0.08 %, traces equal; the packages of 1614a71 on the card 22:45; measured 2026-11-04, run11 in traces/vita_xform_2026-11-04: race 22.98 → 22.10 ms a frame, render wait 2.80 → 2.01, core 1's xform 5.1 → 2.0 ms, trace equal; title 36.2 → 37.3 ❓). Next: the console's measure of it, per-routine gains (a routine without one is removed: rules.md « Game HLE »), then the last 4 slots (exe 0x452570 is the next by the run7 table: one call a frame, two COM calls and 0x46d240 in its second half). The hot bench ran (run7, traces/vita_hot_2026-11-03): the race's own time per function in study/vita-optimisation.md « The console's hot profile of 2026-11-03 » (study/tools/hot_now.py; the gate's own samples are the bench harness); next HLE candidates exe 0x452af0/0x452570 and MGameGL 0x1000cce0/c2d0/c870. A fourth package, on the card as ux0:/sr2_gpu_bench.vpk (SRCH20003: build_vita.py --fast-inaccuracy --diagnostics --bench --gpu-profile; vitaGL with HAVE_PROFILING+LOG_ERRORS from setup_vita.py --profile gpuprof, installed apart in extern/vitagl/install-gpuprof; its messages in sr2.log as [vgl] lines through --wrap=sceClibPrintf, platform/vita/vgl_log.c), for the GPU's wait. vitaGL's make options read against gfx_gl.c (study/vita-optimisation-early.md « vitaGL's build options »): core-1-only flags gain nothing while the render wait is 0.03 ms; HAVE_PROFILING (GPU wait) is the next diag; the FBO→screen blit is the GPU-side lead. The console tests waiting: TODO.md M6 « Console tests waiting ». The game caps itself at 60 fps (the gate spins on
QueryPerformanceCounter); only the bench, in lockstep, runs unpaced. Vsync stays off
(owner: later). pcrecomp's difftest.py needs `-lm` here: `RECOMP_CC` a gcc wrapper.
Which run is which: run3's sr2.log carries build 16:34:58 (build/vita_bench, after);
run2 is the before package (the owner's order); run1 stopped at step 3012.

3. M2's leftovers: all closed 2026-11-02 (TODO.md), but the pointers into DLLs, measured and left (4 of 2 148 masked words). Code integrity covers the exe and 19 DLLs: 0 bytes changed in known code. A whole-lift UBSan build at `-O1` takes 10.6 GB in one `cc1`, which killed VS Code that day: such builds run at `-O0` under a `systemd-run` memory cap.
4. M6 (the Vita: a per-function profile first), M7, then the final polish
   (#21, #26, widescreen details).

## Findings of the session of 2026-11-01

Detail: `study/log/2026-10-31.md` (continued on 2026-11-01).
- **The target takes the patcher's improvements** (owner): the pad did
  nothing natively because the old target had no xinput patch.
- **Lifting the patcher's code**: it is reached only by computed jumps and
  pointers (continuations after patched jumps, .sr2 entry tables, vtable
  entries swapped for .sr2 functions, entry points and exports moved into
  .sr2) and one `ret` to a continuation written over the return address
  (MGameD3D; PCR-25 `--computed-ret`). study/tools/patch_sites.py seeds
  the rest.
- **XInput** natively (src/dx6/xinput.c, PCR-26): the owner's pad works.
- **The oracle saw the host's pad**: under Wine, XInput reads real pads
  through winebus on any display; a press during the owner's test paused
  five running scenarios. setup.py turns winebus's sources off.
- **win32hle**: its .ini reader ignored SR2.CFG's `key = value` lines
  (PCR-28; the resolution and the pad bindings read as defaults), and a
  slot's exe link resolved to games/Raw_Comparison, so native runs read the
  reference copy's SR2.CFG and saves (PCR-29; the copy checked untouched).
- **Widescreen**: the render target follows the game's size (hal_gfx_resize),
  the title's composed picture needs a stretched Blt (linear, as Wine),
  the window is centred.
- **Sound**: src/dx6/dsound.c (from win32hle's, MIT) on hal_audio_open;
  only when played. Its QueryInterface refuses IKsPropertySet, which
  MGSound asks for and win32hle's generic QI would have faked.
- **The Vita**: -O2 with registers as locals and plain memory (parity on
  Linux), PCR-27 (32-bit divisions: the Cortex-A9 has no divide), cores
  pinned: a race step 37 → 18.7 ms, 6 → 12–14 fps.
- **My own mistakes**, written down: `pkill -f` / `pgrep -f` matched their own shell (three times: wait loops that never end, kills that kill the caller),
  and a manual test opened a window on an oracle slot's display (:97) and
  then killed it, losing one run (delta16v-1, rerun).

## Findings of the session of 2026-11-02

Detail: `study/log/2026-11-02.md`.
- **The console's profile** (race with opponents): the step is 70 % of the frame, the
  walk 22 %; `0x478390` 23.35 ms a frame, 24× its PC time: every `fld`/`fstp` shifts the
  whole x87 stack in global memory (`fp_push_impl`), the likely reason, not yet tested.
- **The PC misled twice**: with one car it showed the walk above the step (the console
  says the reverse); and `0x47bed0`, droppable on SALU, diverges on `arcade`. Only
  `0x452570` and `0x46cfc0` (4.8 ms) pass both.
- Guest sound code is under 1 % on the PC: little to move. `0x442730` first read as a
  sound update: it is a game update that reaches sound calls.
- **The Vita's freezes**: blamed first on the render thread's 32 KB stack, wrongly
  (no measurement; 1 MB stays anyway). The stall report showed a lost wake-up, both
  threads asleep with the state correct, and that its own broadcast had turned the
  endless freeze into 3 s ones.
- **My own mistakes**, written down: the first effects runs read wrong, the import class by a name list that
  missed `dev::`, then a table of 512 shims that dropped every COM method
  silently (the shim index goes beyond); the main loop tagged "graphics" for
  reaching D3D.

## What not to re-propose

- **The patcher's return addresses from the patched bytes alone** (2026-11-02):
  its code also returns by `lea r, [ebx + rva]; jmp r` from code reached through
  pointers, with no patched byte near the target (Options → Device Settings crashed).
  patch_sites.py's base_relative() sweeps for those; a screen no scenario visits can
  still hide one of another form: read the fallback-miss lines of a log first.
- **One scenario per ADV demo for gate 3** (2026-11-02): `attract` covers all 12 files,
  in the order the game plays them, against one baseline (docs/game/replays.md).

- **vitaGL's `INDICES_DRAW_SPEEDHACK`, `DRAW_SPEEDHACK`, `READBACKS_SPEEDHACK`** (2026-11-03):
  the first two hand the GPU our command list's malloc'd vertices and indices, reused
  next frame; the third reads a Lock before the scene is drawn.
- **`pthread_cond` between the game and the render thread on the Vita** (2026-11-02):
  wake-ups get lost (VitaSDK's pthread-embedded, cause unknown).
- **Gate 1 as the proof of a drop test** (2026-11-02). It stays met when the
  particle update is dropped and the RNG diverges at step 2053: compare the trace.
- **Guest memory addressed directly on the Vita** (owner's question, 2026-11-02): the
  kernel places an app's memory, so the guest cannot have its own addresses; and the
  ARM code reads `g_mem_base` once per function and folds it into `[base, index]`
  addressing (`arm_static.py`, `0x478390`): at most a register to win.
- **Comparing Vita builds by frame rate in a hand-played race** (2026-11-02): other
  steps every time, and the catch-up bends the figure; the bench (`--bench`) instead.
- **Ranking the Vita's work from the PC's profile** (2026-11-02): `0x478390` is 0.3 %
  on the PC, 28.75 % on the console. Under llvmpipe the present is 64 % of the samples.
- **A drop test on SALU alone** (2026-11-02): one car. `0x47bed0` passes there and
  diverges on `arcade` at step 1483.
- **Moving `0x478390` to another core**: every caller reads its answer. Rewrite it.

- **Running the oracle with the host's pads visible** (2026-11-01). Wine's winebus
  reads hidraw/evdev/SDL pads on any display; the target's xinput patch then sees
  the owner's pad and a press pauses every running scenario. setup.py keeps them
  off in the prefix.
- **Seeding the patcher's `call $+5` targets, or the address after a
  `jmp` in .sr2** (2026-11-01). The first breaks get-EIP (the lift knows
  the idiom only while the target is no function); the second splits a
  function at its own next block (the exe crashed). study/tools/patch_sites.py
  seeds after `ret` only.

- **Reading made_with.hook_md5 as a behaviour change.** The hook DLL is
  not byte-reproducible (the same source gave c975… then c48d…, 2026-10-31);
  qualify.py is the test (passed then with the current hook).

- **Copying wined3d's draw set-up to close question #21** (2026-10-31).
  Both its paths were reproduced to the expression (matrices, shader,
  ddraw's clip-space fold of Viewport2's clip volume, viewport): with clip
  control 6/27 shots within tolerance (against 13 now), RECORDS and the
  gallery no longer exact, races doubled; without it the races at 37 193
  px. The oracle fits 63/128 px in 2D and 1/2 in 3D, which d3d_math.h
  already does. Numbers: study/questions.md #21.

- **Vita: blaming thread stack sizes for MGAudio's corruption.** It was
  the shared emulated TLS (`pthread_cancel` not linked); check `nm` for
  `w pthread_cancel` first when threads misbehave on the Vita.

- **Colour key: discarding every texel with alpha < 0.5** (the owner's
  "black edges" lead, 2026-10-31). Measured worse: probe f2100 514 →
  1 523 px, SALU end 1 691 → 3 656, attract snwss3 4 650 → 10 486, nothing
  better. The oracle draws the dim, half-transparent edge texels too
  (the key is tested on the filtered colour); the shader keeps
  `a < 0.5 && rgb ≈ 0`. The gaps left are one-pixel shifts (darker and
  brighter pixels in equal numbers on every shot): question #21.

- Recompiling the unpatched `.bak` originals (D1).
- Reimplementing the Musashi COM servers natively (D2).
- A readable or manual decompilation (not the goal).
- A second patched copy of the game (rule 31); a run slot links to the
  files, it copies none but the mutable ones.
- One run at a time: slots exist (run.py --slots).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
- Diagnostic patches in the target (rules.md #18).
- The HUD lap timer `0x5b227c` as a lap time.
- 24-bit (`float`-only) arithmetic in the recompiled game (D10).
- Holding the portable mode to bit-exactness, or a tolerance in the
  parity mode (D10, 2026-10-26: parity bit-exact on the reference
  machine, portable "close", measured).
- Writing our own lifter (D9: pcrecomp kept, owner 2026-10-25).
- Setting XMM registers from the hook's exception handler under Wine.
- Exact `1/x`, `1/sqrtf` for the SSE estimates in a parity build (D10).
- Comparing x87 registers below the live stack (an fp probe's `st1` on a
  depth-0 stack is garbage).
- Inheriting the shell's environment in an oracle run.
- Execution (`ran`) as proof that an address is a function entry: a jump
  target inside a function runs too.
- Substituting the hook's own instruments (int3 sites, the frame gate).
- Exact SSE estimates in a parity run (`subst.py --estimate exact`): the
  probe diverges at step 1854; parity is `host` (the default).
- One set of TLS slots per substitution DLL (25 DLLs × 3 > the TEB's 64),
  or an allocation by the bridge once the game runs.
- Running an indirect jump to real code as a call (the bridge's return
  address lands one slot below the real return slot): PCR-14.
- Checking pcrecomp patches one by one in reverse (a later patch on the
  same lines makes it fail): setup.py compares the whole series.
- Trusting an old lift after a lifter patch: relift every module
  (`tools/lifter/lift.py`, `--module`) when patches/pcrecomp changes.
- Testing an instruction form through its first instance only: the first
  `add r32, i32` of the exe is `add esp, 4`, so the whole form was skipped
  as an esp writer and never tested (fixed 2026-10-25: a non-esp instance
  is chosen).
- Hand-written lists of pointer fields to leave out of traces: the noise
  map finds them (`tests/oracle/noise.py`); rerun it for a new region.
- `wineserver -k` (or any Wine command) in a slot's prefix by hand: a
  run may hold that slot and its game dies (2026-10-26).
- Capturing in level 2 without a lock (concurrent captures from other
  threads mix their maps), or arming a DLL site twice for one load.
- Finding SSE estimate sites from the catalog (3 of MGameGL's 14): the
  lift names every one; or temporary files shared between level-2 checks.
- Calling anything that takes the loader lock inside a capture
  (CreateToolhelp32Snapshot): a capture on another thread waited for it
  while the loader's thread waited for the capture lock (champ10_1 hung
  at step 1615); the module list comes from the load notifications.
- A "known" category broader than the documented difference: the
  deliberate fault must fail every pure function.
- A map larger than `SR2T_MAX_MASKS`: the hook keeps the game running
  without a trace (only `out/hook_error.txt` says so); noise.py checks.
- Long oracle runs with the laptop free to sleep: a suspend kills every
  running game as stalled; inhibit idle sleep and keep the lid open.

