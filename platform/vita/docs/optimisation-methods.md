# How we optimise the port — the methods

The thinking behind the port's optimisations, written as a method to follow (owner, 2026-11-19:
« a reference document of the techniques and the reasoning »). The facts and the measured
results are in [performance-facts.md](performance-facts.md); the rules that bind every change
are in `rules.md` (« Game HLE », « Readable layer », « --fast-inaccuracy », « Graphics that
give up authenticity », « Frame gate in C »). This page says **how to choose and how to do**.
Each technique cites the run or the section that proved or refuted it.

## 1. The frame of every decision

- **The goal** (owner, 2026-11-18): no frame over 16.67 ms on the PS Vita, and **never an added
  frame of latency** (no third display buffer, no pipelining that shows a picture later, no work
  moved to another core that the picture then waits for).
- **Two kinds of change, two builds.** Exact (same result by construction: the normal build) or
  not exact (`--fast-inaccuracy`: Game HLE, NEON lanes under RunFast, the native draws). When in
  doubt, behind the flag. Equal replays alone do not prove « exact »: they show the tested paths.
- **Two cores matter, and they share one 2 MB L2.** Core 0 runs the game (lifted code + Game HLE),
  core 1 the render thread (conversion, vitaGL). A frame is late when either is over; large memory
  traffic on one slows the other (§0, §1: +46 %).
- **The budget is per frame, the cost is per object.** A heavy view is heavy for the number of
  objects drawn (Riviera's slow frames: twice the draws, §3, §4k), not for one routine. So the
  question is always « what does one more object cost, on each core » (~15 µs a draw + ~35 µs a lit
  mesh on core 0 in Riviera, §4j).

## 2. The loop: look, measure, change, prove, measure again

1. **Find where the frames over the line are, and by how much.** `vita_bench.py report/diff` and
   per-slice reading of `bench.csv` (median, p90, frames over 16.67 ms, their overshoot: §4j). A
   frame 0.8 ms over and a frame 20 ms over need different answers.
2. **Find what those frames do more of.** The work counters (`bench.csv`), the draws by origin
   (`hot_draws.py`, the probe's `[hdb]` slices), and a least-squares fit of the frame time on the
   counters (µs a draw, µs a lit mesh). Draw counts and calls are deterministic in lockstep: the
   PC gives the console's counts (§4k).
3. **Find where the time goes.** The console hot probe (`build_vita.py --hotprobe`, `hot_now.py`,
   `hot_spikes.py`) by windows; remember its traps (§5): a routine's own time includes the native
   code it calls; the probe costs ~9 %; its « slow frames » are mostly the bench's spins.
4. **Look statically before changing** (rules « Look before you measure »): the function, its
   callers and callees (`hle_lifted_callees.py` for who calls what at run time), what it writes.
5. **Estimate, then distrust the estimate.** The PC's instruction count is not the console's time
   (`0x478390` 0.3 % on the PC, 28.75 % on the console; the depth sort −55 % instructions, no gain
   on the console; NEON lot 1 gained four times its estimate). A PC gain under ~2 % does not show.
6. **Change one thing**, prove it exact (`GAMEHLE=check`: 0 differ over `arcade`, `arcade_v2`,
   `SALU`, `champ10_1`; fast traces and shots equal to `cn_*`; gate 1), then **measure on the
   console** against the same package's previous run (noise ~0.5 %: run56, run69, run74).
7. **Write it down, the failures first** (`performance-facts.md`, HANDOFF « What not to
   re-propose »). A measured « no » saves the next week.

## 3. The techniques, from the cheapest to the most invasive

### 3.1 Remove the machinery around the work (call cost)

On this console the cost of a call can exceed its body (§4h: 56 small routines made the game
slower until their entries were fixed).
- **Cheap entries**: the dispatcher's first-call set-up out of line (no nine-register save on
  every call), the memory base read by a one-instruction asm (a2.1, a2.4).
- **Natives call natives directly** (a2.2): `nat_at`, `call_atn`, `call_va`, `gcall`,
  `gl_method_at`, `sr2_hle_d3d_method_at`. A native that reaches another Game HLE routine through
  its lifted entry pays the entry, the register and flag traffic and the dispatcher for nothing.
  Find them with the edges probe (§4k: 919 such calls a frame on 2026-11-19, then routed through
  `method_at`, `ocall`, `mesh.c`'s `d3d_call`).
- **Inline caches for indirect calls** (`RECOMP_RESOLVE` in `icall_fn`: a3).
- Not a lever here: integer divisions and small copies were already replaced at link time
  (fastdiv, fastmem: no gain, §4b); converting guest registers to locals in the big shims (§4h:
  10-70 µs at most).

### 3.2 Fuse a sequence into one block

When a routine calls A, B, C in a row (a loop calling two routines per vertex, a push / translate
/ turn / scale / pop sequence), ask whether one native block can do the same work:
- **Fuse the loop and its per-item calls**: MGameGL `0x1000cd30` (each vertex: copy, light,
  texture coordinates) became one native loop calling the lighting and `0x1000cbe0` without their
  entries (2026-11-19). The saving is the two dispatches a vertex, not the arithmetic.
- **Keep the state in registers across the sequence** when only the last store is observable: a
  matrix pushed, translated, turned and scaled could stay in NEON registers and be stored once.
  **Only if** each operation keeps its own rounding in the same order (SSE single: each op rounded
  to float; NEON in RunFast gives the same bits, `hle_neon_exact`), and the registers, flags and
  memory left are the last operation's. A single matrix product instead of the sequence is **not**
  exact (another rounding order): it would go behind `--fast-inaccuracy` as a picture-only change
  at most, and only where the matrix feeds no game state.
- **Fold the per-item frames**: when a routine builds guest stack frames for each item but only
  the last item's survive (overwritten by the next), compute the others on locals (`place_fast` in
  `grid.c`; the same idea pending for `grid_pass2`'s 0x46b6f0 frames, §4j).

### 3.3 Vectorise (NEON) where there are four float lanes

- **Worth it** where the code is four-lane float arithmetic called hundreds or thousands of times a
  frame: the matrix methods (lot 1: −0.30 ms a frame, four times the estimate, §4i), the freeze's
  compare and hash (§1: 2× on 64 KB), the sphere cull.
- **Exact only in RunFast** (flush-to-zero, default NaN, nearest): the fast builds' FPSCR; the
  scalar path stays for IEEE (`hle_neon_exact()`, `dev_turn_s`).
- **Not NEON-able**: double precision (ARMv7 NEON has no double lanes: `grid_pass2`'s floor /
  chop / double sums, §4j), x87 sequences that round at each store in 53 bits, branchy per-item
  tests, memory-bound walks (pointer chasing gains nothing: the depth sort, §4).
- **Not worth it**: a two-lane, dozen-operation body called ~100 times a frame (`0x1000cbe0`'s uv,
  ~1 µs a frame); a single transform per item (`sprite_cull`).

### 3.4 Rewrite a hot lifted routine (Game HLE)

The 200-routine budget (155 used on 2026-11-19) goes to what the probes rank, in this order:
lifted heads of the slow frames first (the podium: half of core 0 lifted, §4j), then the lifted
callees of the HLE routines (610 calls a frame, ~0.75 ms, spread, §4k), small hot leaves last.
- Rules that bite: every write outside the stack `hle_touch`ed (else the check lies); registers,
  flags, x87 window and frame slots as the lifted code leaves them; declines before any write;
  checked call by call; a routine that slows the game is removed.
- A routine whose callees write state the check cannot name is trace-only (wheelfx, §4h).
- Sr2-patcher's code counts like the game's: the podium's 2D quads go through its `wide2d`
  scaling (1.77 ms a podium frame at 960x544, skipped at 640x480 so invisible to the oracle, §4j).

### 3.5 Do less work: skip, freeze, batch

- **Freeze what does not change** (the scenery's draws as headers, the GPU copies kept): the
  per-frame check dropped once every writer was found (the audit build, §4e: −2.7 % a frame).
- **Batch many small draws into one** (the grid's quads, the standing crowd: one generated draw
  instead of hundreds). The strongest lever for « more objects in view » (§4k): each draw costs
  both cores.
- Tried and dropped (HANDOFF « What not to re-propose »): replaying a frozen item's draws
  (`scene_skip`: +2 %), skipping the material sort (wrong picture), caching the lamps' choice, the
  frozen meshes' own GPU buffers (`static_vbo`: one-frame garbage), a slow round-robin re-check.

### 3.6 Move work off core 0 — within the frame

Allowed when the game does not wait for it (rules « Game HLE off core 0 »): the lighting
(`defer_light`), the sprites' and the grid's and the crowd's vertices, the vertex conversion and
the GL submission, all on core 1. Conditions and limits:
- One hand-over a frame, never per draw (34 µs a semaphore round trip, §1).
- Core 1 is near its own wall (15.1 ms in Riviera's slow frames, 17.4 ms on the podium, §4j):
  moving work there must be paid back on core 1 first.
- Core 2 shares the L2 and the DRAM path: memory-bound work moved there does not help (§0).
- Lifted code and the guest machine stay on core 0; a moved kernel needs its read and write sets,
  no RNG draw, and its join point proven (readable layer rule 7).
- Never: a frame of latency, `pthread_cond` (lost wake-ups), splitting the render's state across
  threads without a design (c94c211, reverted).

### 3.7 Reduce memory traffic (the shared L2)

- Every large stream on any core costs core 0 (§1: +46 % while core 1 streams 8 MB). Keep each
  frame's streamed data small: the frozen copies' check removal gained on both cores (§4b).
- What the GPU reads is already uncached; the copies and the command list are cached (§0).
- Prefetch in core 0's walks is a lead (§0), unmeasured.

### 3.8 Picture-only shortcuts (`--fast-inaccuracy`, D14)

When the target's own drawing code is the cost, a native draw of the same thing may replace it if
it touches only the picture, stays very close to the target's (said how close, checked by shots),
and brings a measured gain. Native sprites, grid quads, crowd, background are the models.

## 4. A checklist before starting an optimisation

1. Which frames does it help (the slices over the line), by how much at most (its share of those
   frames' time on the console, not the PC)?
2. Which core does it relieve, and does it load the other one or the L2?
3. Is it exact by construction? If not: behind `--fast-inaccuracy`, and what proves it close?
4. Does it add latency? (any buffering, any wait on another core)
5. Is it in « What not to re-propose »?
6. What is the check (`GAMEHLE=check`, traces, shots, gate 1, a verify option), and the console
   measurement that would refute it?
7. Where will the result, gain or loss, be written?
