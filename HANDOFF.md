# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md` (the sessions' narrative to
2026-11-12 there too); session detail: `study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml`, no diagnostic) for **the same
behaviour** as that game under Wine; portable output; Linux first, then the
PS Vita. The lifted C is not readable; the readable layer (D15) is
hand-written beside it. Decisions (docs/design.md): D1, D8, D9 (pcrecomp,
with our patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` +
libm), D12 (relocated addresses as `BASE_<module> + offset`), D13 (Game
HLE), D14 (graphics that give up authenticity), D15 (the readable layer).
The network waits for M7 (owner, 2026-10-25; rules.md #14).

The README states it the same way since 2026-11-13 (owner): the final aim is
portability, any platform with standard OpenGL (the GL 2.1 / ES 2.0 subset,
D11). Only the README changed; `docs/design.md` M6 still says « not designed
yet », and no platform beyond the Vita is a declared target.

## State (2026-11-17)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

- **Checks**: the oracle requalified 2026-11-01/02; the exact native build equals every baseline;
  every change is checked on probe, menus, arcade, arcade_v2, SALU (traces, shots, gate 1) and
  champ10_1, the fast build (`FAST=1 GAMEHLE=1`) against its fast baselines (newest: `traces/nf_*`,
  `cn_*`).
- **Build flags**: `--fast-inaccuracy` (speed paths, D14), `--corrected` (the original's bug fixes,
  on by default: the smooth catch-up; docs/issues.md « Corrections »), `GAMEHLE=1` / `check`.
- **pcrecomp**: 44 local patches (patches/modification_pc_recomp.md; PCR-43 withdrawn); PCR-45 (fistp and
  rcpss/rsqrtss edges as x86) the last.
- **Game HLE**: 151 of 200 routines (the cap raised from 100 to 150, then 200, by the owner, 2026-11-16: the small
  lifted functions each object calls first, then the cars' draws; TODO NEXT 0). 2026-11-17: 50 small ones (MGameGL's
  device methods, MGameD3D's state methods, exe's vector helpers, MGLBackground's sky, the car body's levels
  of detail, the wheels' effects 0x449db0 (trace-only), the course's section walk 0x47bb00): `GAMEHLE=check`
  over arcade, arcade_v2, SALU, champ10_1 (traces/m9c_*), fast traces and shots identical to cn_* on six
  scenarios, gate 1 (traces/m8f_*). Then step (2), the cars' draws' leaves (exe/carparts.c: 0x46ce90,
  0x46cf70, 0x44c320, 0x443720; traces/cpc_*, cpf_*) and the draws 0x413e30, 0x442b30 (traces/cdc_*,
  cdf_*), the effects 0x4855f0 / 0x4856a0 (traces/fxc_*, fxf_*; 0x485920 left lifted). Step (2) done.
  On the console they are slower so far: run67, « On the card » below. Fast builds only
  (`analysis/hle/registry.toml`, src/hle/README.md); readable kernels in src/game/.
- **The check tool (2026-11-17)**: a routine of the same module reached during another's native run now runs
  natively, unchecked, inside the outer routine's touch log (it used to restart that log); the log holds
  16 384 writes. Many older routines' artefact counts fell with it (0x1000d440 to 0, 0x46cdd0 from
  254 343 to 13 797 in arcade): their registry lines quote the older runs.
- **The PS Vita** (study/vita-optimisation.md, platform/vita/docs/performance-facts.md): release and
  diagnostics apps (`build_vita.py`). Bench champ10_1 run60 (cf11ffc's code, RunFast FPSCR):
  12.18 ms a frame, 5.1 % of frames over 16.67 ms; core 0 binds in the busy parts (Riviera's end,
  17-19 ms). The console's flashes and the crowd's broken polygons are solved (2026-11-15).
  Fast builds keep the FPU in RunFast (−1.5 %), exact builds IEEE (docs/issues.md).
- **Heavy frames** (2026-11-16, the hot probe of 11-15): the bench's slowest slices are champ10_1's end
  screen (Champagn's podium), not Riviera; d3d_draw (through MGameD3D 0x10005170)
  is not the largest cost (the probe inflated it: ~1.2 ms of ~11, run43); the game's drawing code per object is. Candidates: study/vita-optimisation.md; the podium: TODO NEXT 2.
- **Known problems**: the menu titles cut at 720x540 (4:3) on the console (not the scissor;
  postponed); the fog's reach still short on the console; question #30 (a rare divergence of
  champ10_1 with the render thread on, Linux).
- **Next**: TODO.md « NEXT — from 2026-11-15 »: NEXT 2a, d3d_draw's per-draw cost (the scenery skip
  of NEXT 1 was built, measured on the console and removed, 2026-11-16: below). Earlier: (1) the frozen scenery's skip (lit items
  included): step (1) answered 2026-11-16 (the skip keeps each item's 0x1000b520 call: the lights'
  off bits it leaves are read by the draws outside the scenery pass); step (2) measured
  (docs/game/hle/exe/scene_rec.md: the replay's fields, the three words, 0.06-0.28 % wrong skips to
  catch); step (3) for the unlit items: `scene_skip=1` (docs/game/hle/exe/scene_rec.md: d3d_draw's
  recorded arguments called again; 56-86 % of items; traces and shots identical), off by default
  until a console bench; next the bench, then the lit items; (2) d3d_draw's per-draw cost, course 2's step; (3) the inherited off bits as a
  `--corrected` picture fix (owner, 2026-11-16).
- **Last checks (2026-11-16)**: GAMEHLE=check traces/lc_* (arcade, arcade_v2, champ10_1, SALU);
  fast traces/lf_* equal cn_* (champ10_1: lf_ diverged once at step 18574, lf2_/lf3_/lp_ equal:
  question #30), gate 1 24/24. Study build LIGHTPROOF=1 (platform/linux/lightproof.c).
- **History**: each session's detail in study/log/; the narrative up to 2026-11-14 (moved from
  here on 2026-11-15) and every finished item in study/findings.md.

## On the card
2026-11-17: sr2_diag.vpk 0d7ab52f (6b609d9, --fast-inaccuracy --diagnostics --bench: the 52 new
Game HLE routines of 2026-11-17, 149 in all): run67 12.36 ms against run65's 12.05 (+2.6 %, the gate
+6.6 %), traces equal (traces/vita_card_2026-11-17). Next bench (later, owner): platform/vita/
hle_skip.txt's six sets by `hle_skip_set=N` (performance-facts.md §4h). The next package must be
built again: 0d7ab52f predates the option. Built, not yet on the card: build/vita_pkg/sr2_diag.vpk
ae9e42d3 (046d4cd: the option, the effects; copy platform/vita/hle_skip.txt to ux0:data/sr2/port/).
After that bench (owner, 2026-11-17): for each group slower than its lifted code, find why before
removing it, with platform/vita/docs/performance-facts.md and study/vita-optimisation.md; optimise what
can be (exact), measure again (TODO.md NEXT 0 (a2)).
2026-11-18, read on the binaries without the console (performance-facts.md §4h « Why they are
slower »): the loss is the entries' cost (~2 900 a frame, a nine-register save in every dispatcher,
bodies no shorter than the lifted ones), the natives calling natives through the lifted entries,
and the large shims reloading g_mem_base after each guest store. Plan (a2.1-a2.4), then (a3, owner)
the small routines inlined in the larger HLE routines, NEON where it pays: TODO.md; the
ae9e42d3 skip-set bench is still worth running, but a package with (a2.1)-(a2.4) first is better.
The Vita's performance notes moved to platform/vita/docs/performance-facts.md (owner, 2026-11-18).
2026-11-18 evening: (a2.1)-(a2.4) done and checked (TODO.md NEXT 0). On the card (copied 2026-11-18):
build/vita_pkg/sr2_diag.vpk 24eef1b1 (--diagnostics --fast-inaccuracy --bench; copy
platform/vita/hle_skip.txt to ux0:data/sr2/port/): bench champ10_1 against run67 (12.36 ms) and run65
(12.05 ms), then the hle_skip sets on it.
run68 (2026-11-18): **11.66 ms a frame** (run67 12.36, run65 12.05; over 16.67 ms 4.3 %), trace equal;
the draw −0.55 ms, the gate still above run65's: next the hle_skip sets on this package
(traces/vita_card_2026-11-18, performance-facts.md §4h).

2026-11-16: sr2_diag.vpk afd50fe9 (memcmp in place: run66, no gain, the change removed). The card
still holds sr2_bench_skip.vpk, _skip2, _skip3 (superseded, to delete). Runs 61-66:
traces/vita_card_2026-11-16.

2026-11-15: sr2.vpk b1e4ec95 (release, fast, cf11ffc: RunFast, the native crowd, the NaN guards);
sr2_bench_champ.vpk ae2615d0 (diagnostics bench, port/bench set to champ10_1; runs run59 IEEE and
run60 RunFast read: traces/vita_card_2026-11-15b). The older packages there are superseded.
options.txt: no ieee_fp line. The card's earlier bench results: traces/vita_card_2026-11-15.

## What not to re-propose

- Reading g_mem_base in native code through a const noinline function (2026-11-18): the compiler
  calls it again on every branch (0x46b670: 6 calls where it had 3 loads). A one-instruction asm
  with no memory input does it (hle_helpers.h). And converting the large shims' guest registers to
  locals: counted, 10-70 µs a frame at most (performance-facts.md §4h).
- A Game HLE routine whose native code writes memory outside the stack without `hle_touch` before
  each write: the check's lifted run starts from the native run's writes. exe 0x47bb00 (2026-11-16,
  no touch) appended its draw-chain entries twice, a chain looped, the check build left at step 1418
  while the fast build's traces were equal (one run only). Every new routine's writes: touched.
- Checking a routine whose lifted callees write state the check cannot name (particles, the RNG,
  the wheels): touching the callees' objects whole does not settle it (exe 0x449db0: 96 % of SALU's
  calls different, then 40 %); such a routine is trace-only (`HLE_TRACE_ONLY_VAS`), proved by the fast
  traces, shots and gate 1.
- Skipping an unlit scenery item's mesh_draw (exe 0x46cfc0's item chain) by replaying its d3d_draw
  calls (`scene_skip`, 2026-11-16, removed): exact (traces equal on eight scenarios and the console)
  but +2 % a frame on the console (run64 against run61/62): mesh_draw is already native, d3d_draw is
  paid anyway. Traps met on the way, for any replay of draws: the freeze needs MGameGL's static hint
  around each draw (without it the scenery is copied: run63 +7 %, seen only in the [freeze] lines and
  the work counters, not in traces or shots); mesh_draw sets the world matrix first (+0x148) at every
  call; MGameD3D's draw path writes BASE+0x11fc4, +0x12764, +0x12d64 (docs/game/hle/exe/scene_rec.md).
- Skipping or caching 0x1000b520 (the lamps chosen per item) in the scenery's short-circuit: the
  off bits it leaves are read by later draws outside the scenery pass (30 883 lit draws in
  champ10_1, traces/lp_*), and its choice can change by rounding as the lights are re-added
  through the current matrix (2026-11-16, docs/game/hle/MGameGL/lights.md).
- Frozen meshes in GPU buffers of their own (plan 2b, `static_vbo`): one-frame nonsense polygons on
  the console (a buffer replaced while the GPU still drew from it; gone with static_vbo=0, owner
  2026-11-15), for −0.25 ms of core 1 (run32) now that core 1 has 1-2 ms more room: removed.
- Keying the frozen lit sources by address and size (the « two sizes » ban relaxed): the sources
  are buffers the game refills, they change in probation; +2 frozen draws a frame, removed
  (2026-11-15, performance-facts.md §4f).
- A slow round-robin re-check of the frozen copies once the per-frame check is gone: the owner
  wants none (2026-11-15); a missed writer is looked into with fz_check=1 or the audit build.
- The freeze lookup by the draw's place (the entry found at the same place a frame before tried
  first): 70-82 % of lookups on the PC, no gain on the console (run57); withdrawn by the owner
  (2026-11-14) for the course's scenery frozen as a whole (performance-facts.md §4c).
- PCR-43, host calls resolved first (the lifted indirect calls' shim range sent to the import lookup):
  PC −1.6 % instructions, no gain on the console (run57 +1.0 % against run53, noise 0.5 %); withdrawn
  by the owner (2026-11-14) as complex for a small gain (performance-facts.md §4d).
- Skipping 0x47bed0's material sort (« the depth buffer orders the picture »): the trackside banners are
  layers in one plane (background, then text), the material order draws them right; unsorted, arcade's
  s11000 differs in 16 633 pixels (the banners, a magenta patch), for ~0.17 ms (2026-11-13, traces/nos_*).
- vitaGL's per-draw copy as the target: removing it (vscratch: vertices unfolded into its uncached
  data pool, slower; ring: our own cached ring, no core-1 gain and core 0 4 % slower through the
  shared L2) bought nothing (2026-11-13, runs 35, 37). Large cached writes on core 1 cost core 0.
- static_mem (the frozen meshes' buffers in RAM): the swap wait stayed (run30); the cause was the
  unmerged draws (static_min).
- Reading `[prof] cpu waits on the gpu` / « GPU-bound likely » as the GPU's time under vsync: the
  swap holds the display's wait too (2026-11-13, run27).
- A `__thread` read or written from a profiler path (prof.c, prof_wrap.c) on the PS Vita: emulated
  TLS takes a mutex the probe itself wraps; deadlock at start (2026-11-13).
- **0x46d240's depth tests on the render thread too** (`quads_depth`, 2026-11-11, removed
  2026-11-12): exact, but core 0 slower (every entry's vertices copied for the render thread,
  the refused ones too: a copy costs more than the test). docs/game/hle/exe/visibility.md.

- **The draws' preparation on core 2 with the render thread issuing them** (c94c211, reverted
  2026-11-11): on the console core 1 waited 10-11 ms a frame for core 2 (run21) and the owner saw
  big synchronisation problems in play. Before another split of the render's work across cores,
  a design that keeps each thread's state its own and a plan to test it in play, not only in the
  bench.

- **Removing the game's draw sorts in fast builds** (2026-11-10): there are two, exe 0x418b00
  (the ≤ 8 cars back to front: blended parts need it, the depth buffer does not replace it) and
  0x47b610/0x47b810 (a pass's groups by state key: fewer state changes); together < 0.02 ms a frame
  on the console. Nothing sorts meshes by depth (study/graphics-vs-logic.md, last section).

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
- A readable decompilation **of the whole game, or replacing the lifted code**
  (not the goal). Reversed in part on 2026-11-07 (owner): a readable layer of
  kernels beside the lifted code, for the hot and the multi-core routines
  (D15, docs/readable-layer.md). What stays out: readable code for cold code,
  and any kernel not checked against its lifted function.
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

- **Vita speed, measured and dropped** (study/vita-optimisation.md « Where it stands »):
  an exact vertex cache for the draw's copy (no exact cache saves core 0 that copy; the
  inexact one too risky, owner); `buffers` 2 (nothing in lockstep); the link order of the
  hot functions and not drawing objects wholly in the fog (taken out, owner, 2026-11-05);
  vitaGL's core-1-only flags while the render wait is near 0; a folder thread or a
  made-ahead list for vitaGL's shader cache (slowed the start; vitaGL is not patched,
  owner).
- **`freeze_lit` without the ban of refilled sources** (2026-11-05): models and the
  crowd flickered on the console.
- **« The sampler charges the last lifted function entered »** (written 2026-11-07,
  wrong): calls put g_cur_func back at return (pcrecomp's RECOMP_CALL and RECOMP_ICALL,
  and every HLE routine's call). Why MGameD3D 0x10005dd0 shows 1.64 ms a frame in run6's
  sampler and 0.20 ms own in run3's hot probe is open ❓ (TODO.md « NEXT SESSION » 2).
- **bench.csv's `mesh_lit` before 2c365ce**: each lit mesh counted twice.
- **A routine removed for lack of a measured gain** (owner, 2026-11-06): only when it
  makes the game slower (rules.md « Game HLE »).
- **The render thread or TerminateThread as the release's crash cause** (2026-11-04):
  it was the guest window running out (thread stacks, a whole music track in one buffer).
