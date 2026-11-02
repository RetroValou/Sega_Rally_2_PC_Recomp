# PS Vita: ideas to make the static recompilation fast enough

Ideas, not decisions (owner's request, 2026-11-01). Each says what it
gains, what it costs, and whether it keeps the game exact. Nothing here is
done unless marked so; the plan of record is TODO.md « M6 ». Sources: our
own Vita profiles (study/wip.md « PS Vita », `traces/vita_prof_2026-11-01_fast.log`),
our lift (pcrecomp's `recomp_types.h`, the generated C), and what the
owner's daytona-arcade-recomp did on the same console
(its Vita README, its GEO_ASYNC and build_vita there).

## Where the time goes (measured, race, 2026-11-01)

| | per drawn frame |
|---|---|
| one simulation step (the game's logic: physics, AI, the scene update) | 18.5–18.9 ms for a 16.7 ms budget |
| steps per drawn frame | 3.6–5 (the gate catches up, up to 4 extra) |
| the game's thread, all guest code | 55–68 ms |
| our rendering (`src/dx6` transforms + vitaGL draws) | 8–9 ms |
| GPU wait | ~0 (CPU-bound) |
| result | 12–14 fps |

What it says:

1. **The step is the problem.** Above 16.7 ms a step, the gate runs up to 5
   steps per frame and the frame rate collapses (a death spiral). Below
   ~13 ms the game would run one step per frame. Every idea is judged by
   what it takes off the step first.
2. **Drawing is ~10–15 % of a race frame today.** Moving it to another core
   is worth it, but only pays fully once the step fits its budget: then a
   frame is one step plus the drawing, and the drawing decides 60 fps.
3. **We do not know which guest functions are hot.** "Guest 60 ms" is one
   number. The first task is a per-function profile (A1).

## What daytona did, and what carries over

| daytona-arcade-recomp | here |
|---|---|
| Per-core accounting, `perf.log`, block counters per CPU (`--i960-profile`, `--sharc-profile`) | we have frame-level `PROF=1` only: A1 |
| `--fast-inaccuracy`: checks once per block instead of per instruction, direct RAM access instead of the bus, chunk chaining | B2–B4 (exact) and E (inexact) |
| LTO (`--release`) so generated code inlines the runtime's small accessors | done: `scripts/build_vita.py --release` (not measured yet) |
| Geometry on core 1, one frame late, from a snapshot taken at vblank; game-visible state unchanged | C1 at the D3D boundary; C2 (the owner's idea) for the game's own drawing code |
| Sound worker on core 2 | C3 when the Vita has sound |
| HLE of at most ten very hot coprocessor routines, each kept only with a measured gain | B6 (the CRT), D (game functions) |
| Code layout from a profile (chunks cut by measured transfers) | B5 |
| Pinned vitaGL with release flags (`NO_DEBUG`, shader and layout caches, speed hacks) | F |
| At most one emulated frame per present: the game slows down instead of skipping | G |

## A. Measure first

**A1. A sampling profiler of guest functions.** *Done 2026-11-01:*
`platform/common/sampler.c` (on in `--diagnostics`, `SR2_SAMPLE=1` on Linux),
the time the game waits for the render thread counted apart, a total per
module; first PC reading (SALU, llvmpipe): ~49 % waiting for the render
thread (the PC's GPU is software), exe ~15 %, MGameD3D ~8.5 %, MGameGL ~7 %,
MGAudio ~18 % (likely the shared-`g_cur_func` bias). The console's reading is
the one that counts. A thread on core 2 reads
`g_cur_func` (set by every lifted function's `RECOMP_ENTER`) about a
thousand times a second and counts per function and per module; the
report goes to `sr2.log` every few seconds with the hottest 30. It costs
the game thread nothing (one store it already does) and says where the
55–68 ms go. Exact: it only reads. Caveat: `g_cur_func` is the innermost
lifted function, so a library routine (memcpy) shows as itself, which is
what we want. Cost: ~half a day. **Do this before anything in B–E.**

**A3. Per-function probes, time and effects.** *Done 2026-11-02* (owner: find
the hot graphics and sound code that could leave the game's thread, as
daytona's HLE list). `platform/common/hotprobe.h` / `.c` (pcrecomp PCR-30),
`scripts/build_hotprobe.py`, `scripts/build_vita.py --hotprobe`,
`tools/lifter/probe_effects.py`, `study/tools/hot_report.py`. Two builds:
- **Time** (console and PC): a counter and a shadow call stack in every lifted
  function, sampled from another thread: each function's own time, its time
  with its callees, and each import's. Replaces A1's `g_cur_func` and its two
  biases (per guest thread; a thread asleep counts as idle). Its cost on the
  console is not measured yet.
- **Effects** (PC only, shadow memory): every guest access noted. For a chosen
  root and all it calls: who outside reads what it wrote, writes to its caller's
  frame, RNG use, imports reached, eax at return and whether callers read it
  (static, from the listing of each call site the run took), stack and x87
  balance, words read (what a snapshot would hold) and how many of them the game
  rewrites ("live").
- **Drop**: `SR2FX_DROP=module:va:pop:eax` skips a function and emulates its
  `ret`: the measurement of "the game does not need this".

Neither probe changes the game: probe and SALU equal their baselines under
each, gate 1 met, every guest access noted (2026-11-02).

Measured on the PC only (SALU, 2026-11-02, the time build at the Vita's lift
options). Percentages of the samples minus idle and `surf::Blt` (the present,
64 % of all samples here because GL is llvmpipe: meaningless for the console):

| | % | |
|---|--:|---|
| `dev::DrawIndexedPrimitive` (our transform and GL) | 50.4 | import |
| `0x470ff0` root tree, with callees and imports | 80.7 | |
| `0x47bed0` (in that tree) | 40.5 | |
| `0x46cfc0` (in `0x47bed0`) | 27.6 | |
| `0x452570` | 14.1 | its callee `0x452af0`: 6.7 % alone, ~6 300 calls a frame |
| `0x470fd0` the simulation step, per step about 0.5 ms | 6.8 | |

So on the PC the **draw walk costs several times the step**, against section
« Where the time goes » which reads the console's 18.7 ms step as the problem.
❓ The ratios need not carry over to the Cortex-A9: the console's run decides.

**Which can be removed** (SALU in lockstep, the function dropped, trace of
`rng`, `car0a`, `car0b` over 12 111 steps, against the baseline):

| Dropped | Trace | Effects probe says |
|---|---|---|
| `exe:0x424e90` (control: the particle update, draws the RNG) | **differs at step 2053** (`car0a`, `rng`) | RNG 395 102, blocked ✓ |
| `exe:0x470ff0` the whole tree | **differs at step 1336** (`car0a`, `rng`) | RNG 0 but read by the step's code; it also runs in menus |
| `exe:0x47bed0` | equal | two reader pairs outside the graphics code: `0x47b470` → `0x47ad20`, `0x4784b0` (237 897 reads), ❓ |
| `exe:0x46cfc0` | equal | readers all graphics; return ignored |
| `exe:0x452570` | equal | readers all graphics; return ignored |
| `MGameGL:0x1000db40` | equal | readers all graphics; always returns 0 |

🔶 Limits: one replay; the trace holds the RNG and the car, not all memory, so
"equal" says the race plays the same, not that no other state moved; gate 1 stays
met even for the two that diverge (a drop test must compare the **trace**, never the
gate alone). The dropped code runs at its place: it is **not** yet shown to run
*later or elsewhere*, which also needs its inputs frozen (the "live" words:
208 958 for the whole tree, 114 for `0x47bed0`, 1 274 for `0x46cfc0`).

**Sound** (a race with `SR2_FORCE_SOUND=1`, SDL's dummy driver): the guest's
MGSound, MGAudio and MStream are 0.72 % of all samples, and their mixing is ours
already (`src/dx6/dsound.c`, its own thread). The exe's per-frame sound update
`0x442730` is 3.1 % with callees and makes ~18 buffer calls a frame, among them
`GetCurrentPosition` and `GetStatus`, whose answers the game reads. Little to win
on the PC's figures; the Vita has no sound yet to measure.

**A2. Split the frame**: step, the game's draw walk (`0x470ff0` and the HUD),
our `src/dx6`, vitaGL, present, each timed by `PROF=1`; tells how much C1/C2
can win.

## B. The lift and the runtime, exact (the parity of the traces holds)

Each is checked on Linux first: probe, SALU (gate 1), menus equal their
baselines, as PCR-23/24/27 were.

**B1. Already done (2026-11-01):** `-O2`, registers as locals (PCR-23),
memory without `volatile` (PCR-24), 32-bit division when the dividend fits
(PCR-27; the Cortex-A9 has no integer divide): a step 37 → 18.7 ms.

**B2. Indirect calls.** The exe has ~5 000 `RECOMP_ICALL`/`ITAIL` sites, and
the game is C++ (vtables everywhere). Each one writes a four-word trace ring,
then binary-searches the module's table (`own()`, ~12 compares over ~3 000
entries), through `sr2_lookup_any` for another module. Ideas:
- the trace ring off outside diagnostics builds;
- a per-site cache (last VA, last function): a vtable call site nearly
  always sees the same few targets;
- a dense table per module indexed by `(va - base) >> 4` (entries are
  16-byte aligned more often than not; collisions fall back to the search).
Exact. Expected: large in the C++ object updates (to be measured by A1).

**B3. Calls.** Every lifted call pushes a dummy return address, writes the
flags and the eight registers out to globals and reads them back
(`RECOMP_CALL` with `RECOMP_LOCAL_REGS`). A calling convention that passes
the registers in C arguments, or spills only those the callee reads, is a
lifter change (pcrecomp patch) with a large gain on small functions
(getters, vector ops). Exact. Cost: days; the lifter tests (difftest,
level 1, the scenarios) cover it.

**B4. Guest memory base.** On the Vita every guest access adds `g_mem_base`,
a global load (`ADDR` with the guest window, PCR-20). If the window were a
static array (its address a link-time constant) the compiler would fold
it into the addressing. Exact; small per access, but there are billions.

**B5. Code layout.** The eboot is 28 MB of code for a 32 KB instruction
cache and a shared L2: the hot path is spread over the whole binary.
`-ffunction-sections` is there already; a linker order file built from A1's
hot list puts the hot functions together, and cold modules could be built
`-Os`. Exact (where code sits, not what it does), as daytona's SHARC layout.

**B6. The C runtime natively.** `analysis/exe/library.txt` lists 239 MSVC
CRT functions of the exe (memcpy, memset, strlen, `_ftol`, the math
helpers…), each with its proof; the screen DLLs carry their own copies.
Lifted, a `memcpy` is a byte loop in emulated registers; native, NEON.
Replacing them by native code with the same results (the guest's calling
convention kept, registers it leaves as the CRT does) is exact for the
integer ones; `_ftol` and the math ones must give the same bits (D10).
Check: level 2 (`tests/emu`) per function, then the scenarios. Likely one
of the best gains for the cost, if A1 shows them hot.

## C. Other cores (the owner's idea)

Today: the game's thread on core 0 alone, every other thread on core 2,
core 1 free (`platform/vita/cores.c`). The lifted code runs under
win32hle's single machine lock (one guest thread at a time, registers in
globals), so **two pieces of guest code cannot run at once** without
changing the runtime. That decides what can move.

**C1. Rendering at the D3D boundary (no guest code moves).** *Done
2026-11-01, with the vertex transform:* `platform/gl/gfx_thread.c` (a render
thread owns the GL context: every vitaGL call on core 1, `cores.c`) and
`hal_gfx_job` (`src/dx6/d3d.c`'s transform, lighting and clipping run there
from a copy of what they read). Linux, `SR2_GFX_THREAD=1`: probe and menus
equal their baselines, their 16 shots pixel-identical to the drawing on the
game's thread. Not yet run on the console. `src/dx6`
already turns the game's calls into neutral commands (`src/hal`). They go
into a frame's command list; a render thread on core 1 owns the GL context
and does what `d3d.c` and vitaGL do now: transforms, lighting, fog,
clipping, texture conversion, submission, present. One frame late, as
daytona's geometry: the game draws frame N+1 while core 1 renders N.
Synchronisation only where the game reads the picture back (Lock of the
back buffer: menus, Title; few in a race) and at present. The game's state
cannot change (no guest code moved): exact. Gain: the 8–9 ms of our
rendering plus vitaGL's own CPU work, off core 0. Cost: a week; the
riskiest part is the readbacks.

**C2. The game's own drawing code on core 1 (HLE).** The guest's draw walk
(the scene tree's draw `0x470ff0`, MGameGL's transforms, the HUD) is
lifted code on core 0 today. To run it elsewhere it must stop being guest
code: rewrite it in native C (HLE) that reads the game's objects and emits
`src/hal` commands, from a **snapshot** of what it reads taken at the end
of the step, while core 0 runs the next step. Constraints:
- **It must not write game state.** It does, in at least one place: the
  particle update `0x424e90` draws from the shared RNG once per drawn frame
  (docs/game/runtime.md « Frame pacing changes the state »). Everything on a
  drawn frame that touches the RNG, counters or caches stays on the game's
  thread and in order; only pure readers move. Finding them is a static
  study (Ghidra, `study/ghidra/`) plus a check: the traces must not change.
- **What it reads must be copied** (car states, the scene tree, matrices,
  textures' handles): the size of that snapshot decides whether it pays.
- **It is a design change** (rules.md: the generated code is the game; HLE
  of game code is not in design.md): D10's portable mode or a new mode,
  written into docs/design.md first.
Gain: the guest's draw time (unknown: A2) plus C1's. Cost: weeks, and a
second implementation of the game's rendering to keep equal. Worth it
only after the step fits its budget (section « Where the time goes »).

**C3. Sound mixing on core 2** (`src/dx6/dsound.c`'s mixer is already the
platform's audio thread: pin it), once `hal_audio_open` exists on the Vita.

## D. Hot game functions natively (HLE), the daytona way

Daytona's rule: at most ten routines, each replaced only with a measured
gain, each checked to give the same results. Here: A1's top functions of
the step (likely vector/matrix maths in MGameGL and the exe, collision,
the car physics' inner loops) rewritten in C from what they compute, with
NEON where the results stay bit-equal. Check: level 2 per function
(`tests/emu`, Unicorn), then the replays (gate 1 in the parity build on
Linux). A design change like C2 (HLE of game code), but local and
verifiable one function at a time.

## E. The fast-inaccuracy build (`scripts/build_vita.py --fast-inaccuracy`)

`SR2_FAST_INACCURACY` is defined in every file and does nothing yet. What
could go behind it, each giving up exactness on purpose (replays measured
"close" by `tests/oracle/replay_metrics.py`, D10):
- x87 code in `float` instead of `double` (the A9's VFP is much faster in
  single precision, and NEON only does single);
- the SSE scalar and packed ops on NEON vectors (`rcpss`/`rsqrtss` as
  NEON's own estimates);
- `-ffast-math` on the lift only (reassociation, no NaN/Inf care);
- no `g_cur_func`/`RECOMP_ENTER` bookkeeping, no flag spill at calls;
- the lockstep checks daytona dropped per instruction have no equivalent
  here (we have no per-instruction check), so the gain comes from the
  maths above.
Only after A1 shows the floating point hot.

## F. vitaGL

Pin it (daytona's setup_vitagl: fixed commits, built into
`extern/`) and take its release flags where our renderer allows: `NO_DEBUG`,
the shader cache and the vertex layout cache are safe; daytona refused
`DRAW_SPEEDHACK`, and our renderer uses a framebuffer object and
`glReadPixels` (readbacks), which some speed hacks assume absent: check
each against `platform/gl/gfx_gl.c`. Also: no readback at all in a race
(already true), textures written in place instead of `glTexImage2D`
re-uploads.

## G. When the Vita cannot keep up

The original catches up to 5 steps per drawn frame; on a slow machine this
is the death spiral we see. Daytona runs at most one emulated frame per
present: the game slows down instead. Here that is a change of pacing,
which changes the game's state (docs/game/runtime.md), so an
**enhancement** (off by default, rules.md « Enhancements »): a cap of one
or two steps per drawn frame. At 18.7 ms a step plus ~10 ms of drawing it
would give ~35 smooth frames a second at ~60 % speed instead of 12–14
jerky ones at full speed. Cheap (the gate's `cmp ebx, 5` at `0x4288b0`,
or the lockstep clock's logic natively); it buys playability, not speed.

## Suggested order

1. **A1**, **A3** the profilers (done) on the console; **A2** the frame split.
2. Exact lift/runtime work by A1's numbers: **B2** indirect calls, **B6**
   the CRT, **B4** the memory base, **B5** layout; then **B3** if calls
   dominate. Measure `--release` (LTO).
3. **C1** rendering on core 1 (exact, a week).
4. **F** vitaGL pinned with release flags.
5. Then, if the step still does not fit: **D** (≤ 10 hot functions,
   measured) or **E** (fast-inaccuracy), and **G** as a player's option.
6. **C2** (the game's drawing code natively on core 1) last: the largest
   rewrite, the only one that must prove it writes no game state, worth it
   once the step fits.

Every exact change is checked on Linux by the traces before the console;
every inexact one is a design decision first (docs/design.md, D10).
