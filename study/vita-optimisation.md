# PS Vita: ideas to make the static recompilation fast enough

Ideas, not decisions (owner's request, 2026-11-01). Each says what it
gains, what it costs, and whether it keeps the game exact. Nothing here is
done unless marked so; the plan of record is TODO.md « NEXT SESSION ». Sources: our
own Vita profiles (study/wip.md « PS Vita », `traces/vita_prof_2026-11-01_fast.log`),
our lift (pcrecomp's `recomp_types.h`, the generated C), and what the
owner's daytona-arcade-recomp did on the same console
(its Vita README, its GEO_ASYNC and build_vita there).

**The plan to follow is section « Planned optimisations », measured on the
console on 2026-11-02.** The sections after it are the older ideas it draws on.

## The plan of 2026-11-03 (after PCR-32/33, at 960x544)

Measured (✅ `vita_bench.py`, `traces/vita_bench_fast/run5`, arcade in lockstep,
960x544, race 2500-15000): pre 0.8, step 4.7, **drawing 19.5**, render wait 0.03 ms a
frame. In normal pacing 🔶 a frame ≈ 20.3 / (1 − 4.7/16.7) ≈ 28 ms, ~35 fps. The
section below (12.4 ms a step, 81 ms a frame) predates PCR-32: its ranking is stale,
the drawing is now the larger part. 60 fps needs step + drawing under 16.7 ms.

1. **Measure.** The title with the diag package's `[prof]` buckets (conv, texup,
   write, read) after the stretch fix; the race with `--hotprobe --bench` (the walk's
   functions on the same steps: `0x63b9f5`, `MGameGL:0x1000db40`, `0x452570`,
   `0x46cfc0`...); a hand-played race with the diag package, whose `[prof]` says
   whether the game waits for the GPU outside lockstep (owner: CPU not always 100 %).
2. **Title and menus, exact:** the back buffer's conversion word-wise or NEON, the
   2 MB `written` copy avoided, the stretch on the GPU only if the guest never
   reads the back buffer back.
3. **The race's drawing, by the new ranking:** HLE of the 3-5 dearest (exact, a
   design change first); behind `--fast-inaccuracy` the graphics-only functions
   shown removable (`0x452570`, `0x46cfc0`, ~4.8 ms) on another core, `db40` dropped
   in the race; free and exact: `--release` (LTO, never measured on the console),
   the hot functions linked together.
   **Done on the PC (2026-11-03, owner: daytona's model, limit 20):** the game HLE
   (rules.md « Game HLE », src/hle/README.md): exe `0x478390`, `0x477700`, `0x4785a0`;
   MGameGL `0x1000c5f0`, `0x1000c850`, `0x10003e30`, `0x10003bf0`; each checked call by
   call against the lift (0 differ over arcade and SALU) and the traces equal with it
   on. The hot list behind the choice: `study/tools/hot_split.py` (the old console
   profile split between the step and the drawing, scaled to the bench) 🔶. And
   src/dx6's two conversions (the back buffer's, the textures') now on the render
   thread. All waiting for the console (TODO.md M6 « Console tests waiting »).
4. **GPU, only if 1 says so:** vitaGL's vertex copies (interleaved attributes),
   724x544, vsync.
5. **`float` x87** (inexact, behind the flag) if 3 falls short.

## Planned optimisations (console, race, 2026-11-02)

Source: `scripts/build_vita.py --hotprobe`, the owner's race with opponents, 14
windows of 10 s (1 724 frames, 115 041 samples; `traces/vita_hot_2026-11-02/`),
read with `study/tools/hot_report.py`. Effects and drops: PC, SALU (one car) and
`arcade` (with opponents). The probe's own cost is not isolated: a step reads
18.2–19.8 ms under it against 18.2 ms in the last run without it, another race.

**Rule (rules.md, owner, 2026-11-02):** whatever could change accuracy goes behind
`--fast-inaccuracy`. Here: step 3 (drawing code moved or dropped, shown equal only on
replays) and step 5 (`float` x87, fewer steps a frame). Steps 1 and 2 stay in the
normal build only if they keep the same results by construction and pass their checks.

### What a race frame is

| ms per frame | | |
|--:|---|---|
| **81.2** | a frame (12.3 fps) | 4.3–5 steps, the catch-up saturated |
| **57.2** | the steps | about 12.4 ms a step, for 16.7 ms |
| 31.8 | of which `0x479040` and what it calls | 136 calls a frame: a family of queries on what lies under an object (🔶 from its reads; ❓ exactly what) |
| **23.35** | of which **`0x478390` alone** | **28.75 % of all time**, 122 calls a frame, 191 µs a call |
| 16.9 | `0x442730`, one per step | game update; it reaches sound calls but holds much else, and calls the family too |
| **17.7** | the drawing walk `0x63b9f5` | once a frame |
| 7.3 | of which `MGameGL:0x1000db40` | 117 calls a frame |
| 3.0 | input `0x4522a0` | MGInput, per step |
| 8.5 | `src/dx6` and vitaGL | on core 1, outside the frame; the game waits for it 0 % of a race |
| 0.0 | guest sound | the Vita has no sound yet; 0.72 % on the PC with sound forced |

By module: exe 65.1 ms, MGameGL 7.4, MGInput 2.9, MGameD3D 1.2 (own time). 576
functions run, 22 408 calls a frame; the top 10 hold 48 % of the time, the top 50
73 %: unlike daytona's flat profile, **a few routines are worth rewriting**.

The catch-up explains the leverage: with S the step and D the rest, a frame holds
about n = D / (16.7 − S) steps. S = 12.4 and D = 24 give 5.6, capped at 5 (measured
4.3–5). **A millisecond off the step counts several times.** Estimates below use
this model: 🔶, each to be measured.

The owner's idea, leaving the game's thread, has a measured answer: **little can
leave as it is, and most of the time is not graphics.** The step is 70 % of the
frame and cannot move; the walk (22 %) is entangled with the game.

### 1. The x87 stack without shifting (lift, exact, about a day)

`fp_push_impl` and `fp_pop_impl` (pcrecomp `recomp_types.h`) move all of `g_st[8]`
and `g_st_i64[8]` at each `fld` and `fstp`: 14 values of 8 bytes in global memory, a
vector move on the PC and a loop on the Cortex-A9. This is the likely reason
`0x478390` costs 24× its PC time (8 µs a call there). Change: `_st` a pointer sliding
over a larger buffer (a push decrements it, a pop increments it and zeroes the slot
now at `st[7]`, as today); the shadow alike, or kept only where `fild qword` needs it.
`host_lite.c`'s register save must follow the pointer. A local pcrecomp patch.
Gain: not known, the first thing to measure; the exe has 19 548 x87 instructions of
290 127. Check: difftest, probe, SALU with gate 1, menus; then `--hotprobe`.

**Measured on the console (2026-11-02, PCR-32, ✅ `vita_bench.py diff`, `arcade` in
lockstep, frames 2500–15000, 12 489 frames, one run each, `traces/vita_bench_pcr32/`
run2 before, run3 after):** the step (`gate`) 12.92 → **4.32 ms** mean (p95 17.69 →
5.11), ×0.335; draw 22.23 → 19.53; a frame without the bench's writes 35.93 → 24.63 ms.
The traces of both runs are equal over every step: exact on the ARM as on the PC.
The drawing walk is now the larger half. In normal pacing 🔶 (model above, S = 4.3,
D ≈ 20.3): a frame ≈ D / (1 − S/16.7) ≈ 27 ms, about 36 fps; to measure with a race.

### 2. `0x478390` and its family natively (HLE, exact, days; a design change first)

`0x478390` is the best candidate there is. Measured with opponents: no write outside
the stack, no RNG, no import, stack and x87 balanced, 451 guest reads a call. It only
hands back an answer, in eax and in its caller's frame. Rewritten in C with values in
locals and the same `double` arithmetic, results stay bit-equal, as daytona's HLE
(≤ 10 routines, each kept only with a measured gain). Its answer is awaited: this is
for **speed, not for another core**.
Then, by their own time: `0x477700` 2.60 ms, `0x004036e0` 2.57, `0x004785a0` 1.96,
`0x00479990` 1.87. Reassess after step 1.
Gain 🔶: `0x478390` three times faster is −15.6 ms a frame directly, S ≈ 9.0, about 3
steps, **~52 ms, 19 fps**. Check: level 2 per function (`tests/emu`), then every trace.
Needs first: docs/design.md (HLE of game code), `study/tools/card.py exe 0x478390`.

### 3. Drawing code on another core (the owner's idea; only after 1 and 2)

| Function | ms per frame | Dropped, SALU | Dropped, `arcade` | Reading |
|---|--:|---|---|---|
| `exe:0x00452570` (with `0x452af0`, 1 022 calls a frame) | 3.1 | equal | **equal** | candidate |
| `exe:0x0046cfc0` | 1.7 | equal | **equal** | candidate |
| `exe:0x0047bed0` | 4.0 | equal | differs at step 1483 | its writes are read by `0x47ad20`, `0x453fb0`, `0x47b530` |
| `exe:0x00418b00` | 16.8 | not run | differs at step 1419 | |
| `exe:0x00470ff0` | 16.9 | differs at step 1336 | not run | |
| `MGameGL:0x1000db40` | 7.3 | equal | the game **ends at step 1418** | it also serves the loading: to retry dropped in the race only |
| control `exe:0x00424e90` | 1.5 | differs at step 2053 | not run | RNG, as expected |

So **4.8 ms are shown removable today**, in two replays, on `rng` and the cars. Both
have their return ignored by every caller. To really move them: freeze what they read
(`0x452570` reads 79 150 distinct words, 73 340 of which the game rewrites; `0x46cfc0`
334 238 and 40 946: words over the whole race, the per-frame size is to measure), run
them at a place that keeps order. `SALU` alone was misleading: `0x47bed0` passed there
and failed with opponents; **a drop counts only on `arcade` too**, and on the demos.
Gain 🔶: D 24 → 19, with step 2: ~42 ms, 24 fps. Next: which reads make `0x47bed0`
diverge; `db40` dropped in the race only (a `from step` for `SR2FX_DROP`).
The whole walk off the thread would need a rewrite (C2 below), at ~26 ms a frame on
its core with `src/dx6`: **38 fps at best**.

### 4. Smaller, exact, by measured weight

- **Code layout** (B5): the hot list now exists; link the top 50 functions together.
  Cheap; gain unknown on a 32 KB instruction cache.
- **MGInput** 2.9 ms: `0x10007106`, `0x10008630` (754 calls a frame) run per step for
  a state read once. An HLE candidate at the end of the list.
- **Indirect calls and calls** (B2, B3): 22 408 calls a frame is not a large count;
  behind 1 and 2.

### 5. If that is not enough

- **`float` x87** (E): the A9's VFP is much faster in single precision. Inexact,
  replays "close" (D10). The largest global lever left, and only if 1 and 2 fall short.
- **At most one or two steps a frame** (G): a player's option, the game slows down.

### Not worth doing now

- **Sound on another core**: nothing to gain in guest code (0.72 % on the PC, its
  mixing already ours); C3 when the Vita has sound. `0x442730` is not a sound routine
  though it reaches sound calls (2026-11-02: it was first read as one).
- **`0x478390` on another core**: every caller reads its answer.

### Where this leads

| After | S | D | steps | frame | fps |
|---|--:|--:|--:|--:|--:|
| today, measured | 12.4 | 24 | 4.3–5 | 81 ms | 12.3 |
| `0x478390` ÷ 3 🔶 | 9.0 | 24 | 3.1 | 52 ms | 19 |
| + step 3's 4.8 ms 🔶 | 9.0 | 19 | 2.5 | 42 ms | 24 |
| 30 fps needs 🔶 | ≤ 7 | ≤ 19 | 2 | 33 ms | 30 |

60 fps needs S + D under 16.7 ms: not in sight without step 5.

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

(The "one step" figure below is the gap between two steps: under the 2026-11-02 probe
a step proper is ~12.4 ms; the gap holds what lies between them too.)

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

**A1. A sampling profiler of guest functions** (superseded by A3). *Done 2026-11-01:*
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

On the PC with one car, the draw walk costs several times the step. **The console
says the opposite** (section « Planned optimisations »): opponents, and x87 code
far slower there. These PC percentages rank nothing for the console.

**Which can be removed** (superseded by the table with `arcade` in « Planned
optimisations »: SALU in lockstep, the function dropped, trace of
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
already (`src/dx6/dsound.c`, its own thread). Below the update `0x442730` the game
makes ~18 buffer calls a frame, among them `GetCurrentPosition` and `GetStatus`,
whose answers it reads. The Vita has no sound yet to measure.

**A4. The bench and the static count.** *Done 2026-11-02* (owner: measure the
current ARM code and its slowness on the same steps every time; the game need not
match the PC exactly). `scripts/build_vita.py --bench`, `platform/vita/bench.c`,
`study/tools/vita_bench.py` (pack, report, diff), `study/tools/arm_static.py`;
platform/vita/README.md « The bench ». A scenario in lockstep: no catch-up, so
two linear figures per frame (the step, the drawing) instead of a frame rate
that the catch-up bends; the same steps from one build to the next, and the two
Vita traces compared (an exact change leaves them equal on ARM). On Linux
(probe, the bench on): the trace equal to the oracle's over 2 400 steps, so the
timing does not move the game. Console: not run yet.
First static count (`arm_static.py --hot traces/vita_hot_2026-11-02/hotprobe.txt
--top 15`, build/vita): the 15 hottest functions make 1 203 calls, **846 of them
`memmove`** (the x87 stack shifted: two per push or pop), 698 references to
`g_st`/`g_st_i64`; `0x478390` 52 memmove for 32 f64 operations. Each lifted
indirect call also writes the `g_icall_*` trace ring (4 stores, 216 references
in these 15): a debug aid of pcrecomp's runtime, in the normal build too.
`g_mem_base` is read once per function and the guest address folded into ARM's
`[base, index]` addressing: a flat guest memory would gain at most a register.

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

## Order

Section « Planned optimisations ».

Every exact change is checked on Linux by the traces before the console;
every inexact one is a design decision first (docs/design.md, D10).

## vitaGL's build options, read against our calls (2026-11-03)

Read in `extern/vitagl/src/vitaGL` (pin dca4b9d1) against what
`platform/gl/gfx_gl.c` calls: two GLSL programs, client-side vertex
arrays (five `glVertexAttribPointer` per draw, no VBO), 16-bit indices,
an FBO at the game's size blitted to the screen, `glReadPixels` on a
back buffer Lock. Today's profile: `NO_DEBUG HAVE_VERTEX_LAYOUT_CACHE
HAVE_SHADER_CACHE TEXTURES_SPEEDHACK INDICES_SPEEDHACK`, vitaGL itself at
`-O3 -ffast-math`.

What frames the choice ✅ (run5): the game waits 0.03 ms a frame for the
render thread. Every option that only saves CPU time inside vitaGL saves
it on core 1, which is not the bound; it gains nothing per frame until
core 0 gets faster. Only GPU-side options, or a measurement, matter now.

| Option | What it does (source) | For us |
|---|---|---|
| `HAVE_PROFILING` | logs « ms spent waiting for GPU » (gxm.c:784, 949) | **diag build**: says whether the GPU bounds the frame, the owner's question 🔶 |
| `SAMPLERS_SPEEDHACK` | drops a null test per texture unit per draw (custom_shaders.c:810) | safe (our programs bind every sampler they declare), tiny, core 1 only |
| `CIRCULAR_POOL_SPEEDHACK` | one vertex pool instead of one per display buffer (vgl.c:138) | core 1 only; risk: a pool reused while the GPU still reads it |
| `INDICES_DRAW_SPEEDHACK` | indices given to the GPU as is, not copied (draw.c:28) | **unsafe**: our indices live in the command list (plain malloc, reused next frame), not GPU-mapped memory |
| `DRAW_SPEEDHACK=1/2` | vertices given to the GPU as is (=2: above 32 KiB) | same reason: unsafe; =1 also drops the layout cache |
| `BUFFERS_SPEEDHACK` | glBufferSubData without reallocation | not used (no VBO) |
| `READBACKS_SPEEDHACK` | glReadPixels without finishing the scene (framebuffers.c:684) | **wrong picture**: a Lock reads what is drawn so far |
| `DISABLE_W_CLAMPING` | GPU's W clamp off (gxm.c:433) | GPU-side, tiny; changes clipping of near vertices: fast-inaccuracy only, untested |
| `NO_TILE_CLIPPER` | no region clip for the scissor (gxm.c:700) | the game's scissor is needed: no |
| `HAVE_SINGLE_THREADED_GC` | the garbage collector in the swap, not a thread | one thread less; neutral |
| `MATH_SPEEDHACK`, `HAVE_WVP_ON_GPU`, `NO_TEX_COMBINER`, `DISABLE_FFP_MULTITEXTURE`, `HAVE_FIXED_ATTRIBUTES` | fixed-function or matrix stack paths | not used (own shaders, pre-transformed vertices) |
| `PRIMITIVES_SPEEDHACK`, `HAVE_UNFLIPPED_FBOS` | already left out | reasons above (setup_vita.py) |

Worth more than any flag, not done 🔶:
- **the FBO → screen blit**: a full-screen pass at 960x544 every frame on
  the GPU; drawing straight into the display buffer when the game's size
  equals the screen's would remove it (a change in gfx_gl.c, not a flag);
- **the vertex copies**: vitaGL copies every draw's vertices and indices
  into its pool (custom_shaders.c:80-97, draw.c:67); writing the command
  list's vertices into vitaGL's GPU-mapped memory directly would make
  `INDICES_DRAW_SPEEDHACK`/`DRAW_SPEEDHACK=2` safe and save one copy, on
  core 1 only.

Plan: a `--profile` with `HAVE_PROFILING` for the diag package first; if
the GPU waits, the blit next; `SAMPLERS_SPEEDHACK` can join the release
profile at no risk but gains nothing measurable now.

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
their gain on the Vita is ❓ until the bench (TODO.md M6 5c). Each can be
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

Order of work this gives: (1) the freeze and the fades (TODO 3): a faded mesh keeps its frozen copy,
its colours sent to it instead of the mesh being banned, which also brings the core-1 idea (TODO 4b) in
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
left out: the harness). **Caveat found today:** the sampler reads `g_cur_func`, set at a lifted
function's entry and never put back at its return, so a sample is charged to *the last lifted
function entered*: work a caller (or an HLE routine's host code) does after a callee returns lands on
the callee. MGameD3D 0x10005dd0 is a 30-byte SetTransform(WORLD) wrapper (device +0x64); its 1.64 ms
is the draw after it (the HLE 0x10005170 / src/dx6 DrawIndexedPrimitive: copy, freeze comparison).
The hot probe (run3) charges it 0.20 ms own. Read the table as « where the time goes », not as own time.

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
   without the x87/stack emulation (TODO 4a, est. 1.5-2 ms) and the projection batched (NEON as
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
3. **exe 0x4810b0** (1.66 ms in course 1, was 4.5). *Core 1* (TODO 4b): the pre-lit two thirds
   at the draw from a snapshot, ~1 ms; the lit third stays (cce0 copies the colours on core 0).
   Same bits, so nothing to see. *Rewrite*: NEON is single-precision; the double rounding of
   cblend_fast would need a proof of equality over every (colour, t) before a float form.
4. **Lit meshes** (MGameGL 0x1000d440's lit branch, lifted, +56 a slow frame in course 1, +81 in
   course 2; ~1-2 ms by the fit). *Rewrite* as HLE (TODO, 32 of 50 used); the lighting itself is
   already on core 1 (defer_light); the copy stays on core 0.
5. **Course 2's step** (+1.3 ms median): game logic, core 0 only; which function is ❓ (0x45a310 /
   0x45a4e0 calls double): a hot-probe run of this build first.
6. **exe 0x452570** (1.35-1.5 ms): the same in every section, not a heavy-frame cause.

Core 2 takes nothing here: everything left is graphics (core 1) or read at once by the game.
Before writing code: a hot-probe bench of 347f14a (per-function own and calls in the slow frames;
the last, run3, predates the freeze fix), since the sampler's attribution is skewed (above).

**Then (2026-11-07, owner):** `freeze_kb` 8192 by default (d3d.c, options.txt's template,
src/dx6/README.md; the owner: « the impact is positive »). MGameGL 0x1000d440's lit branches as Game
HLE (no new slot: the same routine, 32 of 50): check champ10_1 every difference ecx alone, GAMEHLE=1
traces and shots identical (src/hle/README.md). Correction to the tables above: bench.csv's
`mesh_lit` counted each lit mesh twice until this change (champ10_1 has ~1.21 M lit draws, not
2.42 M); the « lit meshes » columns and the fit's 29 µs a lit mesh read as half the meshes at twice
the cost (~59 µs each: the lighting copy, its snapshot, the draw that cannot freeze). Expected gain
of the HLE alone: small (the branch's own lifted code and two indirect calls, ~0.1-0.3 ms a slow
frame); the console's run says.
