# Optimising the port — the method

How to choose and carry out a speed change on any platform the port runs on (owner,
2026-11-19: « a reference of the techniques and the reasoning, general, not only the Vita »).
What it does not hold: the measured facts of one platform (the PS Vita's are in
[../platform/vita/docs/performance-facts.md](../platform/vita/docs/performance-facts.md)) and the
binding rules (`rules.md`: « Parity before optimisation », « --fast-inaccuracy », « Game HLE »,
« Game HLE off core 0 », « Readable layer », « Graphics that give up authenticity »,
« Frame gate in C »). The PS Vita, the hardest target so far, gives the examples; each cites
where it was measured.

## 1. What every decision is weighed against

- **The goal.** Every frame within its budget (16.67 ms at 60 Hz), and **never an added frame of
  latency**: no extra display buffer, no pipelining that shows a picture later than the game made
  it, no work moved to another thread that the picture then waits a frame for (owner, 2026-11-18).
- **Exact or not.** A change either computes the same result by construction (it may go in every
  build) or it does not (it goes behind `--fast-inaccuracy`, with what proves it close). Equal
  replays alone do not prove exactness: they show the tested paths. When in doubt, behind the flag.
- **The game's logic stays where it is.** The lifted code and the guest machine (registers,
  memory bus, x87 window) run on the game's thread; what may move or be replaced is described by
  the rules above.
- **Cost per frame is cost per object.** The game's heavy views are heavy for the number of
  objects they draw, not for one routine. The useful question is « what does one more object cost,
  on each thread », measured on the target platform (PS Vita, Riviera: ~15 µs a draw + ~35 µs a lit
  mesh on the game's core, performance-facts.md §4j).

## 2. The loop: find, look, change, prove, measure

1. **Find the frames over the budget and by how much** (the bench's per-frame times: median, p90,
   frames over, their overshoot). Twenty frames 0.8 ms over and two frames 20 ms over call for
   different work.
2. **Find what those frames do more of**: the work counters, the draws by origin
   (`study/tools/hot_draws.py`), a fit of the frame time on the counters. Call and draw counts are
   deterministic in lockstep: any platform's lockstep run gives them, the PC's included.
3. **Find where the time goes on the platform that is slow**: its probe (the hot probe on the
   Vita, perf on the PC), knowing its biases (a native routine's own time includes what it calls;
   the probe's own cost; frames the bench stretches).
4. **Look at the code before changing it**: its callers and callees, what it writes, which of its
   calls go back into lifted code (`study/tools/hle_lifted_callees.py`).
5. **Estimate, then distrust the estimate.** One platform's profile does not rank another's work:
   the PC's instruction counts missed the Vita's costs both ways (a function at 0.3 % on the PC and
   28.75 % on the Vita; a sort 55 % cheaper on the PC and no faster on the Vita; NEON matrix methods
   four times better than estimated). A PC gain under ~2 % says nothing about an ARM console.
6. **Change one thing; prove it** (`GAMEHLE=check` call by call; traces and shots against the
   baselines; gate 1); **measure it on the platform it is for**, against the same build without
   it, with the run-to-run noise known (Vita: ~0.5 %).
7. **Write the result down, a loss as carefully as a gain** (the platform's facts page, HANDOFF
   « What not to re-propose »).

## 3. The techniques, cheapest first

### 3.1 Remove the machinery around the work

A recompiled call is not free: an entry hands registers and flags over, a dispatcher looks the
routine up, an indirect call resolves its target. On a slow in-order core this can cost more than
the body (Vita: 56 small routines made the game slower until their entries were made cheap,
performance-facts.md §4h).
- Native code reaches native code directly (`nat_at`, `call_atn`, `call_va`, `gcall`, the
  modules' `*_method_at`), never through a lifted entry it can skip.
- Keep dispatchers' cold set-up out of the hot path; inline caches for indirect targets.
- Count before converting: what is called a thousand times a frame matters, what is called four
  times does not.

### 3.2 Fuse a sequence of calls into one block

When code calls A, B, C in a row for one result — a loop calling two routines per item, a
push / translate / turn / scale / pop sequence on a matrix — ask whether one native block can
produce the same machine state:
- **Fuse the loop with its per-item calls** (MGameGL 0x1000cd30: copy, light and texture
  coordinates per vertex in one native loop; the gain is the dispatches, not the arithmetic).
- **Keep intermediate state in registers** when only the final store is observable, provided each
  operation keeps its own rounding and order, and the registers, flags and memory left are those of
  the last operation. Replacing the sequence by a different computation (one matrix product instead
  of several steps) changes the rounding: not exact, `--fast-inaccuracy` only, and only where the
  result feeds the picture alone.
- **Fold repeated frames**: work done per item whose stack frames are overwritten by the next item
  can run on locals, the last item's frame written once (`place_fast`).

### 3.3 Vector units (NEON on ARM platforms)

- Worth it where the code is four-lane single-precision arithmetic run hundreds of times a frame:
  matrix rows, vertex transforms, block compares and hashes (Vita: the matrix methods −0.30 ms a
  frame; a NEON compare 2× faster than the library's on 64 KB).
- **Bit-exact only in the right FPU mode.** ARMv7 NEON always flushes denormals and uses the
  default NaN; the scalar VFP gives the same bits only in that mode (RunFast). Keep a scalar path for
  the IEEE mode (`hle_neon_exact()`). On x86-64 the same thinking applies to SSE / AVX lanes.
- Not for: double precision (ARMv7 NEON has no double lanes), x87 sequences rounded in 53 bits,
  branchy per-item tests, pointer-chasing walks (memory-bound: no gain), and bodies so small or
  so rare that the whole gain is microseconds a frame.

### 3.4 Rewrite a hot lifted routine (Game HLE)

The routine budget (200) goes where the probes point: the lifted heads of the slow frames first,
then the lifted callees of routines already native, small hot leaves last. A rewrite keeps the
contract (registers, flags, x87 window, frame slots, every write outside the stack named), declines
before writing anything, is checked call by call, and is removed if it makes the game slower.
The target's patch code counts like the game's: on a screen size other than the oracle's, the
patcher's widescreen paths run and can dominate (the Vita's podium: 1.77 ms a frame in the
patcher's 2D scaling, invisible at 640x480).

### 3.5 Do less: freeze, batch, skip

- **Freeze what does not change** between frames (the scenery's meshes kept by the renderer, sent
  as a header), once every writer is known.
- **Batch many small draws into one generated draw** (the grid's quads, the crowd, the sprites): each
  draw costs the game's thread and the render thread; fewer draws relieve both.
- Skipping or replaying the game's own work tends to be wrong or slower; the HANDOFF lists the
  attempts.

### 3.6 Use the other cores — within the frame

A second (or third) core can take work the game does not wait for: the lighting, vertex
generation and conversion, the graphics API's submission (on the Vita: the render thread on
core 1). Conditions:
- **Same frame, no latency**: the work is joined before the picture that needs it, never a frame
  later.
- **Hand over in bulk**: a cross-core hand-over costs tens of microseconds (Vita: 34 µs a semaphore
  round trip); one or two a frame, never one per draw.
- **The receiving core has its own budget**: moving work to a core already near its limit only
  moves the slow frame.
- **Proofs first** (readable layer rule 7): the moved work's read and write sets, no RNG draw, the
  join point; a snapshot of its inputs taken before the game can change them.
- Thread primitives that lose wake-ups on a platform are not used there (the Vita's
  `pthread_cond`); the game's own state is never split across threads without a design.

### 3.7 Mind the shared cache and memory bandwidth

On parts where the cores share their last-level cache and memory path (the PS Vita: four
Cortex-A9 cores, one 2 MB L2 for all), **memory traffic on one core slows the others**:
- Vita: the game's core ran +46 % slower while the render core streamed 8 MB, +2.7 % while it stayed
  within 256 KB (performance-facts.md §1). Moving memory-heavy work to another core does not help
  the game's core there: the same cache and the same DRAM path.
- Keep each frame's streamed data small (command lists, vertex copies, conversions, checks of kept
  copies): removing a per-frame check of frozen copies gained on both cores (§4b).
- Data the GPU only reads can live in uncached memory; data written then read again by the CPU
  should not.
- Prefetching in the game's walks is a lead to measure.
On a desktop CPU with private L2 and a large L3 the same traffic matters far less; measure before
carrying a cache conclusion from one platform to another.

### 3.8 Picture-only shortcuts (`--fast-inaccuracy`)

When the target's own drawing code is the cost, a native draw of the same thing may replace it if it
touches only the picture (traces equal), stays very close to the target's picture (said how close,
checked by shots), and brings a measured gain.

## 4. Before starting: a checklist

1. Which frames does it help, and at most by how much — its share of those frames' time on the
   platform that is slow?
2. Which thread does it relieve; does it load another thread, the shared cache or the memory bus?
3. Is it exact by construction? If not, behind `--fast-inaccuracy`, with what proof of closeness?
4. Does it add latency (buffering, a wait on another thread)?
5. Is it in HANDOFF « What not to re-propose »?
6. What check proves it (`GAMEHLE=check`, traces, shots, gate 1), and what measurement would
   refute it?
7. Where will the result be written, gain or loss?
