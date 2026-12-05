# The PS Vita's performance facts

What is known, measured, about making this port fast on the PS Vita (owner, 2026-11-14: « very
important for the optimisations »). Read it before choosing an optimisation; add to it after
every measurement that teaches something, the wrong turns included. Each fact says how it was
measured (✅) or that it is a lead (🔶). How to choose and carry out an optimisation (the method,
the techniques, the checklist, for every platform): [docs/optimisation-methods.md](../../../docs/optimisation-methods.md). The detailed runs: study/vita-optimisation.md,
study/arcade-v2-town.md, study/heavy-stages.md; the micro-measurements: study/vita_microbench
(its raw output under traces/, not committed).

The console as the port runs it: 444 MHz ARM Cortex-A9, four cores (the game's thread on core 0,
the render thread on core 1, the sampler, the aux worker and the probes on core 2), bus 222 MHz,
GPU 222 MHz (platform/vita/system/main.c). One L2 cache shared by the cores.

**A constraint on every optimisation (owner, 2026-11-18): no added frame of latency.** No more
display buffers (`buffers` stays 2), no pipelining that shows a picture a frame later than the game
made it, no work moved to another core that the picture then waits a frame for. Allowed: deferring
a memory release (a GPU buffer freed some frames later changes no picture's timing), work moved off
core 0 within the same frame, and what is computed a frame early from the previous frame's data
without delaying the picture (vis_defer's verdicts, D14).

## Where it stands (2026-11-29) ✅

The champ10_1 bench (enhanced diagnostics app, lockstep, traces equal run to run), whole run:

| | ms a frame | over 16.67 ms | over 20 ms | where |
|---|--:|--:|--:|---|
| before the course's work (run125) | 12.51 | 7.91 % | 270 | §4z12 |
| 4a, the course native (run126) | 12.09 | 7.53 % | 273 | §4z12 |
| 4b + 4c, one job, the GPU arena (run127) | 11.72 | 6.56 % | 257 | §4z13 |
| F1, the fades blended by the GPU (run129) | 11.87 | 6.10 % | 219 | §4z15 |
| **F2, the faded nodes native (run130)** | **11.69** | **4.47 %** | **188** | §4z16 |

Left heavy: Riviera's fading frames (17.4 % over), the podium (Champagn: 50 % over in its fades);
race 1's fades went from 21.0 to 2.8 %. Measured and dropped on the way: the first scene replay
(§4z10), `run_vbo` (§4z10), the lighting's bake (§4z14). The sections below are in the order they were
written; the newest are the §4z ones at the end.

## 0. The memory hierarchy, from public sources (2026-11-18) 🔶

Second-hand (rule 12: leads until measured here); what our own measures say is in §1-2.
- Four Cortex-A9 cores (r2p10: MIDR 0x412FC09A), each with 32 KB instruction and 32 KB data L1;
  cache lines of 32 bytes; hardware prefetch of forward and backward strides. Coherency between the
  cores' L1 by the Snoop Control Unit. (psdevwiki « CPU »; ARM's A9 MPCore benchmarking deck.)
- **One L2 of 2 MB shared by all the cores**, an ARM PL310 (L2C-310) controller at 0x1A002000,
  configurable from direct-mapped to 16-way (copetti.org « PlayStation Vita »; the wikis give the
  controller's 0-4 MB range only). Its prefetch offset and RAM latencies are set by the system, not
  by an app.
- Memory: 512 MB LPDDR2 (the CPU's), 128 MB CDRAM beside the GPU on two 512-bit buses; the cores
  reach the rest over AXI then OCP (copetti.org).
- ARM's measures on other A9 MPCore boards: with four cores loading memory at once the L1 bandwidth
  scales ×4 but the DRAM's only ×2, and a core's memory latency rises ~20 %: the shared path to DRAM
  is the bottleneck, not the cores. Research on embedded multicores: one core's write-back buffer
  and prefetches can block a shared cache for the others.
- What fits our measures (§1-2): core 0 slowed +46 % while core 1 streams 8 MB (four times the L2:
  core 0's lines evicted and the DRAM path busy) but +2.7 % while it stays in 256 KB; moving memory
  work to core 2 does not help (the same L2 and the same DRAM path). The frame's streamed data
  (the frozen copies' check ~270-540 KB, the command list ~150 KB, the copies ~80 KB, vertex
  conversion) is a sizeable part of 2 MB. 🔶 levers to measure: keep each frame's streamed data
  small; prefetch (PLD) in core 0's walks.
- **What the GPU reads is already uncached** ✅ (read 2026-11-18): vitaGL's pools are
  `SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE` unless the app calls vglUseCachedMem (hal_vita.c does
  not; extern/vitagl source/utils/mem_utils.c), and its per-frame circular pool, where it copies the
  client arrays, is taken from them (gpu_alloc_mapped_for_cpu → VGL_MEM_RAM). Still cached: core 0's
  copies in d3d_draw (~80 KB, needed: the game may rewrite its buffers at once), the command list
  (~150 KB) and core 1's converted vertices `held_v` (~8 000 × 36 B ≈ 290 KB a frame, written then
  read again by vitaGL's copy). Making held_v uncached would make that copy read uncached (slow);
  converting straight into vitaGL's pool removes ~580 KB of cached traffic a frame but is the
  `scratch=1` path given up on 2026-11-12 (garbled vertices, GPU_TA_LOCKUP: study/log/2026-11-12.md).
  Its worth is unmeasured: first a bench that adds ~300 KB of core 1 traffic on purpose.

## 1. The hardware, measured apart from the game (vita_microbench run 1, 2026-11-14) ✅

| what | cost | so |
|---|---|---|
| a 32-bit integer division (`__aeabi_uidiv`: the Cortex-A9 has no divider) | **~367 ns** | every x86 `div` of the lifted code pays it; a double division is 4.5 ns (see §2) |
| a 32-bit multiply / a 64-bit multiply | 11 / 23 ns | 64-bit arithmetic is twice the 32-bit on this 32-bit core |
| double multiply-add / float | 4.6 / 3.5 ns | the emulated x87's doubles are cheap |
| double sqrt / float sqrt | 87 / 53 ns | |
| an aligned / unaligned 32-bit load (through memcpy, as the lift reads guest memory) | 17 / 29 ns | |
| a direct call / through a pointer / a lookup then a pointer / a shim through memory registers / an import | 23 / 23 / 39 / 40 / 44 ns | each lifted → host call costs ~20 ns more than a direct one |
| a clock read: sceKernelGetProcessTimeWide / ProcessTimeLow / SystemTimeWide / clock_gettime / sceRtc | 689 / 388 / 1 930 / 875 / 2 237 ns | timing laps distort what they measure: a few per draw is microseconds |
| a core 0 → core 1 → core 0 round trip by semaphores | **34 µs** | never hand over inside a loop; once a frame is fine |
| memcpy (newlib's is a jump to sceClibMemcpy) against a NEON copy, warm | 32 B: 238 against **126** ns; 1 KB: **1.08** against 1.29 µs; 64 KB: **66** against 122 µs | **keep memcpy** from ~512 B up; a NEON copy only for tiny blocks (the call is the cost) |
| the same, cold source | 64 KB: **199** against 340 µs | sceDmacMemcpy is slower still at these sizes |
| equal-bytes compare of 64 KB: newlib memcmp / sceClibMemcmp / NEON | warm 320 / 243 / 184 µs; cold 889 / 805 / **446** µs | NEON compare with prefetch (src/dx6 fz_equal) is right |
| prefetch distance for that compare, cold 64 KB | none 680 µs; 64-2 048 B ahead all ~446 µs | prefetch, any distance from a line up |
| a 16 KB hash: 64-bit FNV-like / four NEON 32-bit lanes | warm 75.6 / **37.6** µs; cold 195 / **125** µs | hashes in NEON 32-bit lanes |
| **core 0's work while core 1 streams 8 MB** / stays in 256 KB | **+46 %** / +2.7 % | the shared L2: core 1's large transfers slow core 0 |

## 1b. vitaGL and the GPU, measured apart from the game (vita_gpubench run 1, 2026-11-20) ✅

study/vita_gpubench with the port's vitaGL, settings, clocks and core 1 (traces/vita_card_2026-11-20/
gpubench_1.txt). **B, a draw's cost on the drawing thread**, 32-byte vertices, 16-bit indices:

| a draw | client arrays (the port) | GPU buffers | GPU time after (glFinish), client / buffers |
|---|--:|--:|--:|
| 81 vertices (2.5 KB) + 384 indices, ×200 | 12.9 µs | 4.1 µs | 2.78 / 3.37 ms |
| 289 vertices (9 KB) + 1 536 indices, ×200 | 43.4 µs | 4.1 µs | 7.99 / 8.48 ms |
| 1 089 vertices (34 KB) + 6 144 indices, ×40 | 164.0 µs | 4.6 µs | 6.34 / 7.49 ms |
| 4 225 vertices (132 KB) + 24 576 indices, ×40 | 639.2 µs | 4.6 µs | 10.44 / 11.38 ms |

- **vitaGL's copy of client arrays costs ~3.5 µs a KB** (vertices + indices; 2.7 µs at 2.5 KB) on
  core 1, about three times a memcpy (§1: ~1 µs a KB): it writes into uncached memory. A draw
  from GPU buffers costs ~4-4.6 µs whatever its size.
- With the port's 230-335 KB a frame given to vitaGL (§4s: 200-300 KB of vertices, 26-39 KB of
  indices), **vitaGL's copies would be ~0.8-1.2 ms of core 1 a frame** 🔶 (this rate, not measured
  in the game); the frozen meshes' share (111-152 KB of vertices and their indices) ~0.4-0.6 ms.
- The GPU is not lightened: its time after the draws is the same or 0.5-1 ms more with buffers
  (with client arrays part of the GPU's work overlaps the slow submission; not separated).

**A, buffer lifetimes**: the same 600 frames drawn seven ways, each frame read back three frames
later (vitaGL does not wait for a target not in use) and compared with client arrays + glFinish:
**0 of 600 frames differ in every mode**, the control (client arrays pipelined) included, and:
static_vbo as it was (824 buffers made, 776 deleted at once), glBufferData again on the same
buffer, a new buffer every frame deleted right after its draw (28 800), the plan (none deleted
while drawing), and an attribute left on a deleted buffer. **vitaGL's deferred frees
(`mark_as_dirty` within FRAME_PURGE_FREQ 4 frames, buffers.c) hold: deleting or replacing a
buffer the GPU still reads is not what broke static_vbo** 🔶 (in these patterns). What the bench
did not have and the port had: lit draws (48-byte vertices with normals, a sixth attribute),
the fog attribute, strides changing between draws (vitaGL's vertex layout cache), a render thread
apart from the game's, VRAM nearly full (60-73 MB free then), merged runs of up to 65 535 vertices.
**Run 2 (gpubench_2.txt), part C**: those, one at a time then together, the drawing on a thread
of core 1 (vitaGL made on the main thread, as the port); each variant its own reference:

| variant (static_vbo as it was / the plan: frames wrong of 600) | ref ms | as it was | the plan |
|---|--:|--:|--:|
| run 1's scene (32-byte vertices) | 10.97 | 0, 6.30 ms | 0, 6.32 |
| 36-byte vertices with a fog attribute (hal_vertex then) | 9.34 | 0, 6.37 | 0, 6.40 |
| + lit draws (48 bytes, normals, an attribute on and off, a second program) | 9.61 | 0, 6.46 | 0, 6.48 |
| + textures (one uploaded again every 50 frames) | 9.49 | 0, 6.48 | 0, 6.49 |
| fog + lit + textures | 9.70 | 0, 6.52 | 0, 6.54 |
| the same, VRAM nearly full (8.2 MB free) | 9.71 | 0, 6.52 | 0, 6.55 |
| the same, a heavy frame (96 big meshes, 3 300 buffers made, a 20 000-vertex client run) | 32.36 | 0, 21.54 | 0, 21.63 |

**No pattern breaks vitaGL's buffers** ✅ (in these settings). With the record of 2026-11-15 read again
(§4g, corrected), static_vbo was very likely not the cause of the console's polygons. And the frame
with GPU buffers is ~3 ms shorter than its reference here (the reference also waits on glFinish;
the heavy frame 32.4 → 21.5 ms).

## 2. Rules that follow ✅ / 🔶

- **Large memory traffic on any core costs core 0** (§1: +46 %). Lightening core 1's big transfers
  (the frozen copies' check, ~270 KB a frame in champ10_1's jungle; vertex conversions; uploads)
  helps core 0 too. Moving such work to core 2 does not help the cache (one L2). run37 (a ring of
  cached writes on core 1: core 0 ~4 % slower) and run4 (32 GPU lights: core 1 +0.1-0.2 ms, core 0
  slower at the arcade's end) said the same. ✅
- **Integer division is the costliest common operation** (367 ns). ✅ An exact 32-bit division
  through the VFP's double (the truncated quotient corrected once by a multiply): vita_microbench
  run 2, unsigned 320 → **115 ns**, signed 249 → **128 ns**, **4 000 000 hard pairs, 0 wrong** (the
  conversions and the check cost more than the division itself: not the ~10 ns first hoped).
  Applied to every function of the build at link time (platform/vita/speed/fastdiv.c, `-Wl,--wrap` of
  `__aeabi_uidiv`, `__aeabi_idiv` and their `divmod`s; a zero divisor and INT_MIN / -1 to libgcc's;
  options.txt `fastdiv=0` to undo). The binary holds ~420 call sites of 32-bit divisions (lift,
  host, vitaGL) and ~130 of 64-bit ones (`__aeabi_uldivmod`: not replaced; mostly the C library and
  the probes). The bench's `divs` column counts them a frame.
- **Small copies and memcmp, link-time too** (platform/vita/speed/fastmem.c): memcpy and memmove of 64 bytes
  or less copied in place (the call to sceClibMemcpy cost more), memcmp through sceClibMemcmp,
  (memcmp of 64 bytes or less compared in place, 2026-11-16: run66 12.06 against run65 12.05 ms,
  no gain though 1 766 calls a frame: removed);
  `fastmem=0` to undo; the bench counts them (`mem_small`, `mem_big`, `memcmps`).
- **memcpy is fine; NEON wins for compares, hashes, tiny copies.** ✅
- **Avoid 64-bit integer arithmetic in hot loops** (the probation hash: 2× faster in 32-bit lanes). ✅
- **Measuring costs**: a clock read is 0.4-2 µs; the bench's per-draw laps (`work_laps=1`) moved
  Riviera's median from 14.86 to 15.44 ms (run52). Compare runs with the same options only. ✅
- **Cross-core hand-overs are slow** (34 µs a semaphore round trip): one a frame, never per draw. ✅

- **Large transfers on core 1: the plan** (owner's question, 2026-11-14). The frozen copies' check
  reads ~540 KB a frame in dense views (the game's bytes and the kept copy), about the whole L2.
  First measured: `fz_check=0` (a test option, diagnostics: the check skipped) against the same
  bench. Then, in order: compare a kept hash instead of the kept bytes (half the reads, the same
  detection); check the long-stable meshes less often, the risky ones (lit, faded, once changed)
  every frame; drop the kept copy and the check for model data proven never rewritten (a
  write-protection run on the PC over every scenario, a slow round-robin check left as a net).
  Moving the work to core 2 would not help core 0 (one L2).

## 3. What the port's frames are made of (bench and hot probe) ✅

- **A draw costs core 0 ~19 µs in d3d_draw** on every course (run52, laps on): the freeze decision
  45 %, the copies of vertices and indices 31 %, the rest the states, matrices, lights, fades.
  The game's own code around each object adds more: **~55 µs of core 0 per extra draw** in
  Riviera's heavy frames (run51). A heavy view is heavy for **the number of draws**, not one routine.
- **Riviera (the town course)**: core 0-bound (23 % of frames over 16.67 ms in champ10_1); its heavy
  frames draw twice the objects of its light ones (183 against 88). The opponents' AI is not where
  the time goes (the race update costs the same as on other courses). The town's object loops
  (people, lamps, billboards) ~0.9 ms of the step.
- **The jungle (champ10_1 race 1)**: core 1-bound in its village: busy 13-16 ms, of it vitaGL's draw
  submission 5-6.5, the frozen copies' check 2.7-3.7, the vertex conversion 2.1-2.6.
- **The arcade's podium**: Champagn.dll draws ~200 people a frame (0x10006e10): 6.4 ms of core 0.
- The lifted → host call path (ocall, shim_entry, lookups, gl_method_at) is ~8 % of the game
  thread's instructions in the town (PC perf).

## 4. What was tried, and what it gave ✅

| change | result on the console |
|---|---|
| deferred lighting's snapshot 64 → 256 lights (`sr2_light_snap_max`): the town has up to 72 point lights on | mesh_draw own 0.92 → 0.56 ms a town frame; p99 26.5 → 17.7 ms (run3) |
| the freeze's meshes' table 16 384 → 65 536 (`sr2_fz_tab`) | never full again (SALU had 73 817 draws not frozen); bytes copied for core 1 −31 % in SALU; VRAM free 73 → 60 MB |
| GPU point lights 8 → 16 (HAL_LIGHTS_MAX), the shader's loop stopping at the lights on | kept |
| GPU point lights 16 → 32 | **not kept**: no gain in the town, the arcade's end 60 → 87 % of frames late (run4): the light arrays sent at the cap's size cost core 1 on every lit draw |
| the deferred list's depth sort 0x46c510 as Game HLE | 37 k → 16.6 k instructions on the PC, **no change on the console** (0.15 ms): its time is memory |
| near_models_draw's far slots no longer writing their frame | PC −15 % for the routine; small |
| the state cache in d3d_draw (2026-11-13, run43) | no gain, removed |
| core 1's ring of cached writes (run37) | core 0 ~4 % slower (shared L2), removed |

## 4b. run53-55: the link-time replacements and the check's cost (2026-11-14) ✅

The diagnostics bench (no hot probe, sr2_diag.vpk 9fdc496d) of champ10_1 three times: run54 A
(`fastdiv=0 fastmem=0`), run53 B (defaults), run55 C (`fz_check=0`); **the three traces equal over
every step** (the replacements exact on the console). Counts a frame (B): **29 divisions**, 246
small and 608 larger memcpy/memmove, 1 870 memcmp.
- **B against A: no measurable gain** (mean 12.15 → 12.13 ms, every race within 0.05): too few
  divisions and small copies a frame for their per-call saving to show. Kept (exact, free), but
  divisions and small copies are not a lever in this game.
- **C against B, the frozen copies' check skipped**: core 0's median −0.17 to −0.45 ms (jungle
  11.83 → 11.46, tunnel 9.33 → 8.88, Riviera 13.41 → 13.12, podium 17.61 → 17.00) through the shared
  L2 alone (core 0 does none of that work); core 1 busy −0.9 to −2.0 ms (tunnel 8.02 → 5.99, podium
  18.07 → 16.08); whole run over 16.67 ms 5.5 → 4.9 %. The check is a real lever for both cores.
  Hashing instead of comparing would halve its reads but not its time (a cold NEON hash costs
  about a cold compare a byte, §1): checking less often what never changes is the way.
- Without the hot probe the medians are lower than in run51: jungle 11.8 (13.2), Riviera 13.4 (14.9):
  the probe cost ~1.4 ms; compare runs of the same build only.

## 4c. d3d_draw: the freeze lookup by the draw's place (2026-11-14) — withdrawn

The draws come in nearly the same order frame after frame (run25's lead 1): fz_decide first tries
the entry this draw's place found in the frame before, the hash table only on a miss; the same
entry by construction (a key is never twice in the table). Found by place: 80 % of the lookups in
arcade_v2, 82 % in arcade, 70 % in champ10_1, 70 % in SALU's replay (the [freeze] « lookups » line);
fast traces and shots identical, gate 1 (traces/bp_*). Console gain: to bench. Note: run52's
fz_decide 1.14 ms was inflated by its own five laps (a clock read each, run26's note): its real
cost is a few tenths of a ms; d3d_draw's whole is ~1.5 ms a Riviera frame, its realistic gain
0.3-0.5 ms.
**Console: no gain** (run57, with PCR-43: +1.0 % against run53, noise 0.5 %); **withdrawn by the
owner** (2026-11-14): the freeze of the course's scenery as a whole (its chain short-circuited) is
the stronger lever, and makes a cheaper lookup moot. Why 80 % fewer table probes do not show on the
console is not measured (🔶 the probes may already be in cache through fz_prefetch_next).
- Next for the check (owner, 2026-11-14): a Fletcher-like NEON checksum kept instead of comparing
  the kept copy (one stream read instead of two, adds only: ~half core 1's check time and half its
  L2 traffic; a missed change ~2^-64, picture only: fast-inaccuracy), with the long-stable meshes
  checked less often and the risky ones every frame.

## 4d. The game's calls into the host: imports resolved first (PCR-43, 2026-11-14) — withdrawn

An indirect call to a host function (a Direct3D method, a Win32 shim) missed the lookup cache and
searched the module tables before the import lookup; PCR-43 sent the shims' range (≥ 0x7F000000)
to the import lookup at once. Exact (every oracle baseline). PC town: game thread −1.6 %
instructions. Console, run57 (with the lookup by place) against run53: total +1.0 % (12.26 against
12.13 ms, noise ~0.5 %), p99 19.42 against 19.16: no gain. **Withdrawn by the owner the same day**
(a patch to pcrecomp and three companion changes for a gain too small to see on the console). A
gain in PC instructions under ~2 % does not show on the Vita.

## 4e. The plan for the frozen copies' check (owner, 2026-11-14)

Not a proof per course: the code that rewrites model vertices is shared by every course. Find every
writer once, make each tell the freeze (as the colour fades already do, d3d_fade_hint), and the
per-frame check becomes unnecessary (a slow round-robin check kept as a net):
1. the course's loading and model structures (where the vertex arrays are, docs/game/hle/exe/course.md,
   objects.md);
2. statically, every code that writes through those vertex pointers (Ghidra's references to the
   fields);
3. on the PC, the model vertices write-protected over the scenarios we have: every writer met must
   be in the static list, else the static search has a hole;
4. **on the PS Vita, an audit build (a build flag of its own)** that keeps the full check and logs
   every change it finds (the mesh, its course, the frame, what changed, the writer when known);
   the owner plays every course of the game with it, and the log says whether any writer is
   missing (owner, 2026-11-14).
   **Built** (2026-11-14): `scripts/build_vita.py --release --fast-inaccuracy --freeze-audit` (the
   `AUDIT=1` flag, SR2_FREEZE_AUDIT; installed as the diagnostics app). The check always on; in
   sr2.log one « [audit] change » line per mesh found changed (frame, course from the race block
   [0x50b108]+0x54/+0x58, address, size, what changed), « [audit] notice » for the known writers,
   « [audit] stage left » with each stage's count. Arcade and the first year are covered by the PC
   scenarios; the owner plays years 2 and 3.
   **Results (2026-11-14):** the owner's years 2 and 3 on the Vita: no new writer; then on the PC
   every change explained (two podium writers in Champagn, the starter's MGameGL 0x10003fb0,
   decommits, and a freeze defect on lit draws whose output array was refilled): 0 changes left
   over arcade_v2, arcade and champ10_1 (study/wip.md).
   **The per-frame check dropped (owner, 2026-11-15), with no slow net either**: off by default
   (`fz_check=1` brings it back; the audit build always checks). The shots with it off first
   showed a wrong sky in champ10_1 (RMSE 0.22-0.25): colour-only changes, which the audit did not
   log, by exe 0x480460, 0x480790, 0x480c60 (the sky's and sea's colours), now fade notices; then
   identical over six scenarios. To measure on the console: run55 (check off) gave core 1 -0.9 to
   -2.0 ms a frame, core 0 -0.17 to -0.45 ms.
   **Measured, run58** (2026-11-15, bench package 600f485, check off by default, champ10_1,
   traces equal to run53): total 12.13 → 11.80 ms a frame (−2.7 %), p99 19.16 → 18.79, over
   16.67 ms 5.5 → 5.1 %. Core 1 medians: jungle 10.95 → 9.88, tunnel 8.02 → 5.99, snow 6.80 →
   5.93, Riviera 10.40 → 9.55, podium 18.07 → 15.97. Core 0: jungle 11.83 → 11.52, tunnel 9.33 →
   8.88, Riviera 13.41 → 13.14 (over 16.67 ms 8.9 → 7.7 %), podium 17.61 → 17.22. As run55.

## 4f. The lit draws and the freeze (PC, arcade_v2's town, 2026-11-15) ✅

A temporary count (SR2_FZ_LITSTAT, removed since) of the lit draws by what the freeze made of
them, per 600 frames in the town: frozen 24 500-26 400 (~70 %), banned for two sizes 9 400 (~27 %),
probation and changed a few %. So most lit draws already go as a header: what lit objects still
cost core 0 is the game's chain and mesh_draw's copy into the lit output, not d3d_draw's copy.
Keying the lit sources by address and size (`fz_lit_sizes`, tried and removed, owner): banned 9 400
→ 7 400 but changed in probation 300-900 → 1 500-2 300 (they are buffers the game refills), frozen
+~2 draws a frame: nothing gained. Traces and shots were identical.

## 5. Traps met ✅

- **Run-to-run noise** (run56 = run53 repeated, the same package and options, 2026-11-14): mean 12.13
  against 12.20 ms (+0.5 %), p99 19.16 against 19.28, over 16.67 ms 5.5 against 5.6 %, traces equal.
  A difference under ~0.5 % between two runs is not a result.
- **Check the package in sr2.log's first line** before reading a run: run56 ran the package installed
  before, not the one copied to the card (the vpk must be installed with VitaShell).

- **A frame count « over 16.67 ms » is unstable near the line**: the arcade's podium sits at 16.7 ms,
  so 0.1 ms moves the share from 60 to 87 %. Read the median and p90 too.
- **The bench's lockstep has a pacing artefact** (study/questions.md #32): a frame that reads the
  clock once more makes a catch-up step and spins ~160 ms; read medians, or leave those spans out.
  The hot probe's « slow frames » are mostly that.
- **The hot probe counts host code as its caller's own time**: a Game HLE routine's own time
  includes the native code it calls (0x4547b0's 0.46 ms is its draw), and the gate's own time
  includes the harness's trace writing.
- **A header change must rebuild everything that includes it**: the HLE objects did not depend on
  src/hal/*.h, and an 8-light MGameGL met a 16-light renderer (garbled lighting). Fixed in both
  Makefiles; suspect a stale object first when the picture breaks after a header change.
- **The PC's instruction count is not the console's time**: memory-bound code (the depth sort)
  gains on the PC and not on the console; ARM-only costs (64-bit multiplies, division) do not show
  on the PC. Measure on the console.
- **A new shader set makes the console rebuild its shader cache** at the first start (~35 s).

## 4g. The frozen meshes' GPU buffers removed (2026-11-15) ✅

Plan 2b (`static_vbo`, run32: core 1 −0.25 ms) drew some frozen meshes from GPU buffers of their
own. On the console it gave one-frame nonsense polygons (year 2's snow and others; gone with
`static_vbo=0`, the owner's test): a buffer replaced or freed while the GPU still read it (vitaGL
does not wait for the GPU there; the PC's GL driver does, so the PC's shots never showed it).
Removed (owner): the gain was small and core 1 has had 1-2 ms more room since the check went.

**Corrected 2026-11-20: static_vbo was very likely not the cause.** The polygons went away when
static_vbo, merge_draws and vis_defer were turned off together; the bisect that was to follow was
not done, static_vbo was blamed and removed, and the flashes remained (study/wip.md, afternoon).
They were solved that evening by drawing the standing crowd natively (its 2D quads lived in the
array [MGameGL+0x12920] that the deferred lighting and the freeze also watch; « Solved », release
5228bef). The « buffer replaced while the GPU reads it » reading was a deduction, and vitaGL defers
such frees by 4 frames (buffers.c `mark_as_dirty`). vita_gpubench (§1b) reproduced static_vbo's
handling in 14 settings: 0 frames wrong in all of them.


## 4h. 56 small Game HLE routines: slower on the console (run67, 2026-11-17) ✅ / ❓

sr2_diag.vpk 0d7ab52f (6b609d9, fast diagnostics bench, champ10_1): the 56 routines of 2026-11-17
(MGameGL's device methods, MGameD3D's state methods, the exe's vector helpers, MGLBackground's sky,
the wheels' effects, the section walk, the cars' draws and their leaves) against run65 (the same
code without them). Traces equal over every step.

| ms a frame (mean) | pre | gate | draw | total | over 16.67 ms |
|---|--:|--:|--:|--:|--:|
| run65 | 0.56 | 3.63 | 7.86 | 12.05 | 5.1 % |
| run67 | 0.57 | 3.87 | 7.92 | 12.36 | 5.7 % |
| run67 / run65 | 1.016 | 1.066 | 1.008 | 1.026 | |

The gate (the game's step) took the loss: +0.24 ms a frame. ❓ which routines: the step runs the
vector helpers and the wheels' effects; a dispatched native call may cost more than a few lifted
instructions (the HLE table lookup, the registers through globals). Not yet measured apart:
platform/vita/config/hle_skip.txt holds six sets (1: all 56, a control that should give run65 back; 2:
the vector helpers; 3: wheelfx and secwalk; 4: MGameGL's methods; 5: MGameD3D's and
MGLBackground's; 6: the cars' draws), picked by options.txt `hle_skip_set=N` (copy the file to
ux0:data/sr2/port/). Owner, 2026-11-17: that bench later. Rule « Game HLE »: a routine that makes
the game slower is removed.

The PC cannot tell it (2026-11-17, traces/pb_*): champ10_1 in the bench mode (SR2H_BENCH=1), the
fast build pinned to one efficiency core each (taskset 4-7), the 58 new routines on (pb_on1, on2)
or skipped (pb_off1, off2, SR2_HLE_SKIP): totals 23.73-23.90 ms, every on/off ratio between 0.996 and
1.007, the gate 21.6 ms a frame (the lockstep pacing and software GL weigh there, not the game's
step). Only the console measures these routines.


### Why they are slower: read on the binaries (2026-11-18) ✅ / 🔶

Read on run65's and run67's bench.csv and on the Vita objects of 046d4cd
(build/vita_fast_diag_bench: exe_hle.o, mods/*/hle.o, the lift), no console run.

- **Where** ✅: gate medians by slices of 1 000 steps, run67 against run65: **+7.5 to +12.5 %
  in every race slice** (~+250-330 µs a step), **0.99 on the end screens** (steps 23 000-25 000)
  and +1.8 % between races; runs 61, 62, 65, 66 within ~1 % of each other on every slice. So the
  routines that run in the race step cost it, not a layout or clock effect. (run67's harness mean
  +3.7 % is a few outliers: its median equals run65's.)
- **How often** ✅ (the check's call counts over champ10_1, registry.toml, / 24 212 steps): the
  56 routines are entered ~2 900 times a frame: MGameGL's device methods ~2 140 (0x1000fa80 ~580,
  0x1000f1d0, f250, 3da0 ~300 each), MGameD3D's state methods and the sky ~460, the exe's vector
  helpers ~280, the cars' draws ~17, the section walk and the wheels ~5.
- **The entry costs more than the body** ✅ (disassembly): a lifted caller reaches the routine
  through its lifted entry (g_cur_func, the flags and registers out), then the module's
  dispatcher, which **saves and restores nine registers on every call** (stmdb/ldmia of r4-fp,
  lr) because its first-call set-up (getenv, strtoul for SR2_HLE_SKIP) is compiled into the same
  function; then the hash, the slot's load, an indirect jump to the routine, which for MGameGL's
  methods is two more calls (hle_fa80 → dev_entry's test → dev_fa80, another nine-register save).
  The bodies are as long as the lifted ones: dev_fa80 copies the matrix to its stack, then four
  scalar lanes, then the xmm registers and the output, ~100 instructions on its path, about what
  the lifted 0x1000fa80 runs. Nothing is saved inside; the entry (🔶 ~40-60 cycles, 90-130 ns,
  as §1's « a lookup then a pointer » 39 ns plus the saves) is added ~2 900 times: 🔶 0.25-0.35
  ms a frame, run67's loss.
- **Natives calling natives through the lifted entries** ✅: carparts.c calls its callees with
  cp_call(sub_…) (23 sites, 12 of them the vector helpers) and cp_dev/cp_icall (15 sites, the
  device's methods): each pays the lifted entry, the dispatcher, then the native. The cars'
  draws pay it on every leaf (TODO NEXT 0 (c), step 3).
- **The large shims keep the guest in memory** ✅: sw_walk (0x47bb00), 0x449db0, 0x413e30 and
  0x442b30 are instruction-for-instruction transcriptions: the guest registers in a structure
  passed by pointer (wf_regs) or in g_cpu, and guest memory through ADDR(va) = va + g_mem_base.
  A guest store goes through a may_alias type, so the compiler reloads g_mem_base and the
  registers after each store: g_mem_base is loaded again 46 times in sw_walk's code, 15 in
  0x449db0, 127 in 0x413e30, 189 in 0x442b30 (static count); ldr/str are ~45-55 % of their
  instructions. The lift keeps both in locals (PCR-23/24/42: RECOMP_LOCAL_REGS,
  RECOMP_LOCAL_MEMBASE), which the HLE files do not get (not RECOMP_GENERATED_CODE).
- **icall_fn keeps one target** ✅: wheelfx and cardraw call a car's methods (0xe0, 0x38, 0x44,
  0x14, 0x30, 0x40, 0xd4, 0xe4…) through icall_must → icall_fn, whose cache holds one address:
  alternating methods miss nearly every time and call recomp_lookup_manual then recomp_lookup out
  of line, where the lift's RECOMP_RESOLVE reads the 4 096-slot cache inline. Small (🔶 a few
  hundred calls a frame), but free to fix.
- **Not the cause** ✅: no integer division on any of their paths (the eight __aeabi_*div
  references of exe_hle.o are all in older routines' cold paths); their 64-bit work is the fild
  qword the lifted code does too.

What follows, in order (all exact, none changes what is computed): (1) the dispatchers' first-call
set-up moved out of line (cold, noinline), so the hot path saves nothing; (2) the natives call
their native callees directly (carparts, cardraw, wheelfx, secwalk: the helpers and the device's
methods), as step 3 planned; (3) RECOMP_RESOLVE's inline cache in icall_fn; (4) the large shims
with g_mem_base and the guest registers in locals, written back only around calls; (5) then the
console: the hle_skip sets on a package with (1)-(4), and an entry whose body is no shorter than
its lifted code (the tiny methods and helpers) removed as an entry if it stays slower; the natives
keep calling its native code inline (an inline helper is not counted among the 200). 🔶 NEON for
0x1000fa80's four lanes: RunFast (flush-to-zero, default NaN, nearest) is NEON's own mode, so the
fast builds' results would be the same bits; to prove by the check before use.

### The fixes a2.1-a2.4 (2026-11-18) ✅ exact / ❓ console

Read on the Vita objects after the change (build/vita_fast_diag_bench), no console run yet:
- **a2.1** the dispatchers' first-call set-up out of line (hle_dispatch.h): sr2_hle_exe now saves
  one register (push {lr}) instead of nine; every routine of every module.
- **a2.2** natives call natives without the lifted entry (exe_shim.h nat_at, call_va, call_atn):
  112 direct calls and 23 calls through vtables in the exe's routines; MGameGL's gl_method_at
  reaches every routine of the module (HLE_MOD_AT, module_glue.c's mod_pref and mod_size);
  MGameGL's calls of MGameD3D's methods reach its routines (sr2_hle_d3d_method_at). A routine
  that declines or is left out (SR2_HLE_SKIP) still runs lifted.
- **a2.3** icall_fn reads the lift's inline cache (RECOMP_RESOLVE) instead of one kept target.
- **a2.4** the memory base read by a one-instruction asm with no memory input (hle_helpers.h):
  the exe's routines load it 701 times in their code against 2 565 (0x442b30 189 → 28, 0x425170
  66 → 5, 0x454cf0 157 → 44), none more. Tried first, withdrawn: a const noinline function,
  called again on every branch (0x46b670: 6 calls where it had 3 loads; 399 calls in all).
- **The guest registers kept in g_cpu: not worth converting** (counted the same way, g_cpu loads
  in the code × calls a frame, champ10_1): the most called routines (MGameD3D 0x10005170 ~465 a
  frame, MGameGL 0x1000fa80 ~580, f1d0, f250, 3da0 ~300) load 1 to 5 registers, their arguments
  at the entry, which cannot go; the routines that reload many (0x413e30 169, 0x442b30 241,
  0x449db0 122, 0x4856a0 146) run 1 to 4 times a frame: 🔶 10-70 µs a frame at most, against the
  ~300 µs of the entries. wheelfx and secwalk got theirs in locals anyway (always_inline
  helpers, sw_walk's own copy), as they were rewritten for a2.2.

**Measured, run68** (2026-11-18, sr2_diag.vpk 24eef1b1, the code of bf2e497, champ10_1, trace equal
to run67's over every step; traces/vita_card_2026-11-18) ✅:

| ms a frame (mean) | pre | gate | draw | total | over 16.67 ms |
|---|--:|--:|--:|--:|--:|
| run65 (without the 56) | 0.56 | 3.63 | 7.86 | 12.05 | 5.2 % |
| run67 (the 56, before a2) | 0.57 | 3.87 | 7.92 | 12.36 | 5.8 % |
| run68 (the 56, a2.1-a2.4) | 0.58 | 3.77 | 7.31 | **11.66** | **4.3 %** |

−5.6 % on run67, −3.2 % on run65: the draw −0.55 ms (the cheaper entries and direct calls help
the older routines too, most of them on the draw's side). The gate is still slower than run65's
(medians +3 to +9 % on the race slices, −4 % on run67's): some of the 56 still cost in the step.
Next: the hle_skip sets on this package, to find which.

run69 (2026-11-18, the same package and options as run68: its `hle_skip=1` line was not an
option, the name is `hle_skip_set`; cut at frame 17 706) ✅: gate +0.14 %, draw +0.09 % on run68
over the same frames, slices of 2 000 steps within ±0.7 %. The step's +4 % on run65 is far above
the run-to-run noise.

**The hle_skip sets, runs 70-72** (2026-11-18, 24eef1b1, champ10_1; the sets taken in the order
run, the card keeping only the last run's log, which shows set 3; µs a frame over the races,
steps 1 000-13 000 without 5 000-6 000) ✅:

| run | left lifted | gate | draw | total |
|---|---|--:|--:|--:|
| run65 | (before the 56) | 2 901 | 7 279 | 10 179 |
| run68 | none | 3 076 | 6 741 | 9 817 |
| run70 | set 1: the 56 | 2 975 | 6 971 | 9 946 |
| run71 | set 2: the vector helpers | 3 059 | 6 757 | 9 816 |
| run72 | set 3: wheelfx, secwalk | 3 097 | 6 741 | 9 839 |

The 56 together gain 130 µs a frame (−100 in the gate, +230 in the draw). The vector helpers are
neutral; wheelfx and secwalk gain ~21 µs in the gate (kept). The gate's cost is in sets 4-6 (the
device's methods, MGameD3D's and the sky, the cars' draws: called in the step too). With the 56
lifted the gate is still 74 µs above run65's: the cars' effects (0x4855f0, 0x4856a0, added after
the sets) are in none; set 7 added for them. Next: sets 4-7.

## 4i. a3 lot 1: MGameGL's matrix methods in NEON (run73, 2026-11-18) ✅

sr2_diag.vpk 519a650a (f42a34d), champ10_1, trace equal to run68's over every step:

| run | total ms a frame | gate | draw | frames over 16.67 ms | Riviera's (no spin) | podium's |
|---|--:|--:|--:|--:|--:|--:|
| run65 (before the 56) | 12.05 | 3.63 | 7.86 | 1 251 (5.2 %) | 296 | 681 |
| run68 (a2.1-a2.4) | 11.66 | 3.77 | 7.31 | 1 036 (4.3 %) | 191 | 660 |
| run73 (+ lot 1) | **11.37** | 3.70 | 7.10 | **854 (3.5 %)** | **140** | **546** |

−0.30 ms a frame (−2.6 %), every slice's median 2-3 % lower (the end screen 1 %). Estimated
before at 40-80 µs: four times that. 🔶 why: the matrix methods are called ~1 500 times a frame
from every object's draw, and the NEON path also writes the xmm registers and the rows in four
stores instead of sixteen (less store traffic), besides the fewer instructions; the L2 traffic of
core 0's own stores may count too. Lesson: on this console a few hundred instructions saved on a
path called a thousand times a frame is worth a measure, the PC's estimates undersell it.

## 4j. The hot probe of lot 1 on champ10_1 (run75, 2026-11-19) ✅

sr2_diag.vpk 73acbea1 (`fast_hotprobe bench`, 485ce86 = f42a34d's code), 52 windows of 10 s,
trace equal to run73's; the probe costs ~+9 % (12.45 against 11.43 ms a frame), so its times are
scaled to run74's (run73 repeated without the probe: 11.43 ms, +0.5 %, the noise; trace equal).
Read with study/tools/hot_now.py; windows 36-37 = Riviera's light part (steps 16 668-17 573, 12.2 ms),
42-43 = its heaviest (19 070-19 939, 13.5 ms), 49-51 = the podium (21 977-23 177, 15.3 ms). The
probe's own slow-frame lines (SR2HP_SPIKE_REL 6 ms over the neighbours) catch only the bench's spins:
the windows and bench.csv are what to read.

- **Riviera's slow frames are twice the draws** (run74 bench.csv, steps 16 500-21 499, spins and
  diag frames out): over 16.67 ms (125 frames, 17.45 ms) 226 draws, 143 lit meshes, draw 12.8 ms;
  the fastest half 112 draws, 58 lit, draw 7.0 ms; the step 4.07 against 3.56 ms. Fit of the draw
  part: **~15 µs a draw + ~35 µs a lit mesh** (R² 0.84). **Core 1 busy 15.1 ms in those frames**
  (~31 µs a draw + 41 µs a lit mesh): the next wall once core 0 drops. The render wait stays 0.02 ms.
- **In Riviera ~72 % of core 0 is already in Game HLE routines** (their own time includes the native
  code they call, §5): heavy windows 9.6 ms HLE, **3.6 ms lifted spread over 314 functions** (the
  ten heaviest 0.73 ms, twenty 1.19, fifty 2.0). More small lifted routines as HLE can buy ~0.5 ms
  there at most. The time is in: MGameD3D 0x10005170 (the patcher's indexed draw → d3d_draw: 1.72
  ms, 142 calls, 12 µs a draw), exe 0x418b00 own 0.88 (race_frame_draw and what it calls natively),
  0x47bed0 0.88 (the scene, its native sort), MGameGL 0x1000db40 mesh_draw 0.36 own / 1.22 incl,
  0x4547b0 0.38, 0x479040 0.36, 0x45d4a0 0.35, 0x454cf0 0.29. Heavy against light windows: +1.26 ms,
  spread (0x418b00 +0.30, the others' cars 0x413e30 +0.10, mesh_draw +0.09, …): no single routine.
- **The podium is different: both cores at ~17 ms and half its core 0 lifted** (558 frames over;
  core 0 17.5 ms, core 1 busy 17.4 ms; 402 draws, 245 prelit meshes, 13.8 k vertices). Core 0: HLE
  7.4 ms, lifted 6.5 ms whose ten heaviest are 2.7 ms: MGameD3D 0x10005120 + 0x10005126 (166 calls,
  1.06 ms: the non-indexed draw's path, DrawPrimitive 0.59 ms native beside it), the patcher's code
  in MGameD3D 0x10017c94/0x10017d69/0x10017de9/0x10018700 (~130 calls each, 0.63 ms), Champagn
  0x10006e10 (the people, 0.37 own, 1.9 incl) and 0x10009760 (127 calls, 0.22), Record 0x1000e8f0,
  0x1000ef00, 0x1000ec30, 0x1000e5d0 (0.57), MGameGL 0x10003b50/0x10003b90 (200 calls, 0.22).
- **The command list grows ~2 KB a lit draw** in Riviera (list_bytes fit on frozen, unfrozen and lit
  draws, R² 0.77): **not the lights** (corrected the same day: first read as « the light arrays sent
  with each lit draw »). The job carries D3D's directional lights only for device-lit draws (FVF with
  a normal and no colour), the used ones only (lightset, d3d.c); the deferred point lights are one
  snapshot per generation; the GL backend sends each light array only when it changed (gfx_gl.c,
  memcmp against the last given). The ~1.3 KB of it in copy_bytes is the lit draws' vertices, copied
  because a lit draw is often not frozen (§4f: 27 % banned for two sizes; fz_lit_sizes tried, removed).
- **What is already NEON** (2026-11-19): MGameGL's matrix methods (lot 1, device.c), the sphere cull
  (cull.c), the freeze's compare and hash (d3d.c fz_equal, freeze.c), d3d.c's world × view × projection
  product. What core 0 still spends per draw in d3d_draw (~12 µs) is lookups, state packing, branches
  and copies (memcpy is already the right copy from ~512 B, §1): not lane arithmetic. MGameGL's whole
  share of a heavy Riviera frame is ~1.3 ms with its callees.
- **The podium's lifted MGameD3D code is sr2-patcher's wide2d** (2026-11-19, the patched MGameD3D
  against its `.bak`, and extern/sr2-patcher/asm/wide2d.asm, MIT): the patcher adds a section `.sr2`
  (0x10017000, 0x125d0 bytes) and replaces the first bytes of the six draws (quad 0x10005120, tri
  0x100050d0, list 0x10004fe0, indexed 0x10005170, strip 0x10005030, fan 0x10005080), the present
  0x10004d50, the viewport 0x10006040 and the texture create 0x1000411c with jumps there. Each 2D draw
  (FVF 0x1c4) on a buffer that is not 640x480 is copied (up to 2 048 vertices) and scaled to the
  buffer in x87 (by height and centred, or stretched across when it spans the width), the HUD
  anchored to 16:9 (`anchor`), edge tiles extended (`extend`, 0x10018700); each quad's width tallied
  in a 16-entry table (`tally` 0x10017c94, `bbox` 0x10017d69, `find` 0x10017de9) that tells the next
  frame which widths are a background's tiles. The original resumes after the replaced bytes
  (0x10005126 for the quad: the probe's second « function »). **On the console (960x544) the path
  always runs; under the oracle (640x480) it is skipped.** Cost, run75: podium **1.77 ms a frame**
  (166 quads a frame, ~10.6 µs a quad: 0x10005120 0.82, 0x10005126 0.24, find 0.19, tally 0.19,
  extend 0.17, bbox 0.08), Riviera 0.15 ms (5 strips a frame). The indexed hook 0x10005170 is already
  Game HLE (3D straight to d3d_draw). 🔶 Lever: the quad path (draw → tally/bbox/find → scale →
  anchor → extend → resume) as one Game HLE routine, exact (it must leave the copy, the width table
  and the edges as the asm does), checked by GAMEHLE=check on a scenario at a resolution that is not
  640x480 (at 640x480 the path is skipped and the check proves nothing).
- **How far over 16.67 ms the slow frames are** (run74, no probe; spins and diag frames out):
  Riviera (steps 16 500-21 499) 125 of 4 777 frames, all within +10 % (64 within +5 %), median
  +0.81 ms, worst 18.3 ms; the podium (21 977-23 499) 558 of 1 488, 513 within +10 %, median +0.69
  ms, p90 +1.58 ms; the rest 114 of 17 394 (0.7 %), mostly within +5 %, a few loading hitches. So
  ~1 ms off Riviera's dense views and ~1.6 ms off the podium would clear nearly all of them.
- **The two Riviera candidates read for NEON (2026-11-19): not NEON-able in a useful way.**
  grid_pass2 (exe 0x4547b0, 0.38 ms) places the same ~212 items that sprites_draw (0x454cf0, 0.29 ms
  on core 0) then culls (grid_items = sprite_items in every frame); its per-item work (place_fast) is
  double precision (floor, chop, a double sum rounded to float), which ARMv7 NEON has no lanes for;
  its other cost is the guest stack frames it builds for every item (0x454360's and 0x46b6f0's slots,
  overwritten by the next item: only the last item's matter), a fold like place_fast's. sprites_draw's
  core 0 part is already the native kernel sprite_cull: one 4-lane transform an item (NEON would save
  ~microseconds a frame), a double length and branchy plane tests; its vertices are on core 1.

## 4r2. The slim hot order (run92, 2026-11-20) ✅

sr2_diag.vpk 1f09cb5b (classic, bench), order.ld by `gen_order.py --slim`: 69 native functions (90 %
of our code's perf samples in a PC race replay) and 49 lifted functions and routines (90 % of the
race probes' samples, seen in 4 of 5 scenarios) first, the rest in the default order. Trace equal to
run89's. Frames over 16.67 ms on core 0 (bench.csv, spins and diag frames out):

| run | order | whole run | Riviera | podium | rest |
|---|---|--:|--:|--:|--:|
| run89 | wide (before the guard, d3d.c's fog and the new HLE order) | 9.89 ms, 135 | 11.77, 1 | 13.46, 96 | 9.09, 36 |
| run91 | wide, regenerated with every native function by name | 10.21 ms, 418 | 12.12, 61 | 13.87, 313 | 9.39, 42 |
| run92 | slim | 10.01 ms, 156 | 11.91, 16 | 13.51, 98 | 9.22, 41 |

The slim order takes back ~90 % of run91's loss (418 → 156 slow frames; run89 135). The remaining
+0.12 ms against run89 is the code added since (the guard's check, d3d.c's fog fade and scene mark)
or placement noise. Core 1 unchanged (8.07 ms, 515 frames over: its own limit, the podium's 421).
**Fewer, surely hot functions first beat a long list**: a long list spreads the hot code over more
cache sets and moves it when the list changes.

## 4r3. The adaptive detail on the console (run93, run94, 2026-11-20) ✅

champ10_1 bench, enhanced, slim order, traces equal to run89's. Frames over 16.67 ms on core 0
(core 1 busy over 16.67 ms in brackets), spins and diag frames out:

| run | build | whole run | Riviera | podium | rest |
|---|---|--:|--:|--:|--:|
| run92 | classic | 156 (515) | 16 (15) | 98 (421) | 41 (77) |
| run90 | enhanced fixed, 150/200/200/150 | 785 (922) | 173 (84) | 555 (584) | 55 (252) |
| run93 | + adaptive draw_far only, fog fade | 529 (741) | 68 (54) | 399 (464) | 60 (221) |
| run94 | + adaptive over three settings, faster drop, 130/150/150/130, game's fog | 325 (497) | 48 (32) | 235 (398) | 40 (65) |

run94: the rest of the races at classic's level (40 against 41), core 1 below classic's (497 against
515: the floor 80 % is below the game's own). **The podium keeps 235 though the pressure sits at
0.95 there (course and scenery at 80 %, cars 89 %)**: its cost is not the course's geometry nor the
scenery's distance (the people, the patcher's wide2d, Record, Champagn, core 1's draws, §4j). A lower
floor would not clear it; the podium's own code would.

## 4r4. Core 1, pistes 1 and 2 (run95, 2026-11-20) ✅

sr2_diag.vpk b68bcc2b (classic bench, adb03f2): the GPU light converted once per light generation
and its uniforms resent only on a new stamp (was to_gpu and five 1 280-byte memcmp a lit draw);
hal_vertex 32 bytes in fast builds (no fog field). Trace equal to run89's. Against run92 (same
order, before them):

| | run92 | run95 |
|---|--:|--:|
| core 1 busy, whole run | 8.07 ms | 7.97 ms |
| core 1 busy, podium | 12.43 ms | 12.28 ms |
| core 1 frames over 16.67 ms (podium) | 515 (421) | 507 (400) |
| core 1 « draw », the four heaviest prof windows | 9.74, 9.80, 8.07, 7.85 | 9.46, 9.51, 7.84, 7.71 |
| core 0, whole run (frames over) | 10.01 ms (156) | 10.09 ms (164) |

A small gain on core 1 (-0.10 ms whole run, -0.15 at the podium, -0.25 ms of « draw » in the
heaviest windows); core 0 within its noise (±0.05-0.1 ms between runs of one build). Piste 3 (the
normals and the uv verdict in the copy's pass): sr2_diag cc12e4ad, run96.

## 4s. What moves between the cores, byte by byte (PC, 2026-11-20) ✅ / 🔶

The data flow read in the code (d3d.c, freeze.c, defer_light.c, gfx_thread.c, gfx_gl.c, batch.c,
lighting_defer.c), then counted by a temporary instrumentation (`SR2_TM=1`, not committed; the patch
in build/tm2_measure.patch): fast build (FAST=1 GAMEHLE=1, build/linux_tm), arcade, arcade_v2 and
champ10_1 under run.py --target recomp (traces/tm2_*, 146 / 209 / 223 s). Means a frame over the
windows of 60 frames with more than 60 draws; max in brackets. **The PC at 640x480, classic
detail: the console draws more in its heavy views (§3), so the bytes there are higher; the shares
hold.** champ10_1's phases by frame (≈ step): race 1 2 000-7 000, Riviera 16 000-22 000, podium
22 000-24 000.

**Who carries what.** Core 0 records each draw into the frame's command list (one hand-over a frame
at Present, double list, no added latency); core 1 runs it (draw_run, the batch, vitaGL); vitaGL
copies the client arrays into its uncached pool. A frozen draw is a header alone; its vertices go
`cv` (the kept conversion) → `held_v` (gfxgl_draw's copy) → vitaGL's pool. A lit mesh's light
snapshot is copied three times: guest → light_snapshot's buffer → the list → `lcur.snap` (core 1).

| a frame | arcade | arcade_v2 | champ race 1 | Riviera | podium |
|---|--:|--:|--:|--:|--:|
| draws (3D / 2D) | 120 (109/11) | 135 (115/20) | 143 (126/18) | 122 (109/13) | 289 (153/136) |
| draws sent as a header alone | 99 | 97 | 102 | 82 | 67 |
| **list: draw headers** | **35.6 KB** [68.5] | **40.3** [164] | **42.7** [67.7] | **36.4** [62.3] | **86.0** [129] |
| list: vertices and indices | 51.9 [155] | 55.5 [151] | 70.3 [141] | 76.8 [168] | 59.6 [103] |
| list: light snapshots | 5.5 [21] | 10.1 [61] | 15.0 [37] | 23.9 [60] | 8.8 [22] |
| list: native draws' payload (gen) | 4.6 | 4.5 | 1.9 | 21.1 | 10.7 |
| list: textures / target writes | 1.2 / 0 | 1.2 / 0 | 1.3 / 0 | 1.0 / 0 | 2.7 / 0 |
| header's `lightset` (56 B) unused | 99 % (6.5 KB) | 99 % (7.3) | 99 % (7.8) | 99 % (6.6) | 100 % (15.8) |
| same as the draw before: world (3D) / state / viewport / all three | 47 / 74 / 100 / 36 % | 49 / 75 / 100 / 40 % | 57 / 75 / 100 / 47 % | 51 / 68 / 100 / 36 % | 45 / 88 / 100 / 63 % |
| light snapshots (B each, point lights) | 20 (278, 0.4) | 27 (388, 2.1) | 55 (281, 0.5) | 62 (394, 2.2) | 35 (261, 0.1) |
| … lights / per-mesh part the same as the snapshot before | 21 / 43 % | 23 / 46 % | 10 / 71 % | 22 / 69 % | 11 / 37 % |
| core 1: kept conversions drawn | 138 KB | 142 | 143 | 111 | 121 |
| **core 1: copied into held_v** | **88** [176] | **74** [187] | **80** [267] | **36** [91] | **42** [136] |
| core 1: merge copies (not in place) | 0 | 0.5 | 4.4 | 1.3 | 17.9 |
| core 1: held_draw structs sorted | 16.7 KB | 15.8 | 13.8 | 8.2 | 16.9 |
| **vitaGL's copies: vertices / indices** | **204** [417] / 28 | **210** [410] / 27 | **296** [443] / 39 | **239** [396] / 26 | **227** [445] / 26 |

What it says:
1. **The draw headers are a third to more than half of the command list** (296 B each, 312 with the
   job's own 16): 36-43 KB a race frame, 86 KB at the podium. Of them, the 56 B `lightset` header is
   unused in 99-100 % of the draws (it serves only the device-lit FVF 0x112, arcade's marshal):
   6.5-16 KB a frame for nothing. The viewport (vx..clip, tw, th: 40 B) never changed between two
   draws; the state (56 B) is the previous draw's in 68-88 %, the world (64 B) in 45-57 % of the 3D
   draws. 🔶 A record of ~40 B plus each part only when it changed would carry ~70 % fewer header
   bytes (36 → ~11 KB in Riviera, 86 → ~25 KB at the podium), exact by construction.
2. **Core 1 copies every held draw's vertices once more** (`gfxgl_draw`: `cv` → `held_v`), 36-88 KB a
   frame on average, up to 267-418 KB; the merges themselves are nearly all in place. 🔶 Held draws
   that point at their source (the kept conversion, freed only after the flush) remove it.
3. **vitaGL copies 200-300 KB of vertices a frame** (max ~525 KB), half of them the frozen meshes'
   kept conversions (111-152 KB): the L1 lever (the frozen meshes in GPU buffers, frees deferred,
   §4g's bug) is still the largest one.
4. **The light snapshots are small on the PC** (5-24 KB a frame, 0.1-2.2 point lights on): their
   lights change from one mesh to the next (the same in 10-23 %), so sending the lights only on a
   change is not a lever; writing the snapshot in place and pointing at it on core 1 saves two copies
   of ~5-24 KB. To read again on the console, where Riviera has up to 72 lights on (§4).
5. **Textures and target writes are not a lever in play**: ~1-3 KB a frame on average (the peaks are
   the loads); the target is never written in these scenarios (the native .bg).
6. Small: the sort moves 8-17 KB of 200-byte `held_draw` structs (a key array would do); both cores
   memset and fill a 160-byte hal_draw_state a draw to keep 56 B of it.

**(a) and (b) done (2026-11-20)**: the draw is sent as a 32-byte record (`draw_rec`, d3d.c) and
only the blocks that changed since the draw before (viewport, state, world when the draw reads it,
the lightset only for a draw lit by the device); the render thread keeps the last blocks and
rebuilds the draw (`r_job`). Measured the same way (traces/tm3_*, a temporary count of the
records' bytes; the job's own 16 B counted in both):

| a frame | before | after |
|---|--:|--:|
| arcade | 37.5 KB (321 B a draw), max 72.1 | 11.1 KB (95 B), max 24.0 |
| arcade_v2 | 42.4 KB, max 172.8 | 12.2 KB (92 B), max 33.2 |
| champ10_1 race 1 | 45.0 KB | 12.8 KB (91 B) |
| champ10_1 Riviera | 38.3 KB | 11.6 KB (96 B) |
| champ10_1 podium | 90.5 KB, max 135.8 | 21.1 KB (74 B), max 35.4 |

−70 to −77 % of the headers, the command list ~25-70 KB lighter a frame.

**On the console, run97** (sr2_diag 1a8d9d36, commit 1dc4882, classic bench, champ10_1) against
run96 (cc12e4ad, pistes 1-3): **trace equal over the whole run**. Spins (> 100 ms) and diag frames
out; « over » = frames over 16.67 ms:

| | run95 | run96 | run97 |
|---|--:|--:|--:|
| command list, whole run (bench `list_bytes`) | 144.1 KB | 140.9 KB | **109.3 KB** |
| … Riviera / podium | 171 / 205 KB | 171 / 198 KB | **143 / 121 KB** |
| core 0 whole run: mean, p50, over | 10.08, 9.94, 162 | 9.94, 9.79, 388 | 10.07, 9.87, 274 |
| core 0 race 1 / Riviera: mean (over) | 10.26 (13) / 11.43 (26) | 10.26 (13) / 11.59 (81) | 10.13 (11) / 11.47 (65) |
| core 0 podium: p50, p90, p99 (over) | 13.15, –, – (104) | 13.46, 16.88, 18.04 (272) | 13.57, **16.62, 17.71** (179) |
| core 1 whole run: mean, over | 7.97, 505 | 7.73, 382 | 7.75, **322** |
| core 1 podium: p50, p90 (over) | 11.26, – (426) | 10.97, 17.17 (303) | **9.98, 16.95** (254) |
| vita_bench total, over 16.67 ms (all frames) | – | 2.1 % | **1.6 %** |

The list −22 % (podium −39 %); the slow frames fewer on both cores (core 0 388 → 274, core 1 382 →
322; the podium's tail p90/p99 −0.26/−0.33 ms on core 0, its core 1 median −1 ms). The light frames
did not gain: core 0's whole-run mean +0.13 ms against run96 but equal to run95's (run96 was low;
between-run noise ±0.05-0.1 ms, §5), the podium's quarter of lightest frames slower (p25 10.87 →
12.05). On the owner's measure (slow frames, memory « optimise slow frames »): a gain. 🔶 The
records' compares (~160 B a draw on core 0) may cost the light frames; not separated.

Exact by construction:
the fast build's traces and shots equal cn_* over probe, menus, arcade, arcade_v2, replay_salu and
champ10_1 (traces/rcf_*), and with the render thread (`SR2_GFX_THREAD=1`, the Vita's path: arcade,
arcade_v2, champ10_1, traces/rct_*); the exact build matches its six baselines (traces/rce_*) and
its shots equal those of the same build without the change (traces/rcx_*). The console: to bench.

**(c) done (2026-11-20)**: the light snapshot written by MGameGL straight into the command list
(`d3d_defer_light`'s `fill`: light_snapshot_size, then light_snapshot_into), and read in place by
the render thread (lcur.snap points into the list; at the list's end, a snapshot still current is
copied once: `hal_gfx_on_list_end`, gfx_thread.c; without a render thread, `hal_gfx_job_lives` 0,
copied as before). Two of the three copies gone: ~5-24 KB a frame on the PC, each on core 0 and
core 1. Checked: fast traces and shots equal cn_* on the six scenarios without the render thread
(traces/rcf2_*) and on arcade, arcade_v2, champ10_1 with it (traces/rct2_*). Console package
sr2_diag e2658d80 (build/vita_pkg_keep/sr2_diag_recc_e2658d80.vpk), after run97.

**On the console, run98** (sr2_diag e2658d80, (a)+(b)+(c), commit cd73638) against run97 ((a)+(b)):
**trace equal over every step**. Spins and diag frames out, the podium left aside (its Game HLE is
not done yet, owner); « over » = frames over 16.67 ms:

| | run96 | run97 | run98 |
|---|--:|--:|--:|
| core 0 whole run: mean, p90, over | 9.94, 13.49, 388 | 10.07, 13.50, 274 | **9.95, 13.32, 175** |
| core 0 race 1: mean (over) | 10.26 (13) | 10.13 (11) | **9.99 (8)** |
| core 0 Riviera: mean, p90 (over) | 11.59, 14.15 (81) | 11.47, 13.96 (65) | **11.35, 13.81 (36)** |
| core 0 the rest (steps < 16 000): mean (over) | 9.12 (33) | 9.03 (30) | **8.92 (28)** |
| core 1 whole run: mean, p90, over | 7.73, 12.49, 382 | 7.75, 12.32, 322 | **7.67, 12.21, 273** |
| vita_bench total, over 16.67 ms (all frames) | 2.1 % | 1.6 % | **1.2 %** |

The command list is the same size (109.3 KB: (c) removes copies around the snapshot, not bytes in
the list). Core 0 −0.12 to −0.14 ms in every phase, core 1 −0.05 to −0.08, Riviera's slow frames
65 → 36. More than (c)'s ~5-24 KB of copies would explain alone 🔶: the code's placement moved too
(light_snapshot split, §4r: 0.1-0.2 ms), and between-run noise is ±0.05-0.1 ms (§5); but the gain
is in every phase and on both cores. Kept.

**(d) measured before writing it (2026-11-20): not worth it.** Held draws by pointer would save only
the copies of the frozen draws drawn alone: a merged run must lie contiguous, so its members would be
copied into the merge buffer instead (the same one copy), and a run holding a frozen member would
copy its other members too. A temporary count (build/tm4_measure.patch, traces/tm4_*), a frame:

| | arcade | arcade_v2 | champ10_1 | race 1 | Riviera |
|---|--:|--:|--:|--:|--:|
| held draws (copied from `cv`) | 83 (77) | 81 (69) | 64 (40) | 69 (39) | 43 (29) |
| copied bytes drawn alone (the saving) | 31.5 KB | 26.7 | 22.0 | 17.8 | 10.8 |
| copied bytes in merged runs (moved, not saved) | 54.9 | 49.1 | 72.2 | 64.1 | 27.0 |
| written bytes that would be copied too | 0.8 | 1.0 | 1.7 | 0.7 | 2.2 |
| **net** | **+30.7** | **+25.7** | **+20.3** | **+17.1** | **+8.6** (max 17.5) |

55-75 % of the bytes copied into held_v end in merged runs. The net, ~9-31 KB a frame (Riviera
8.6), is about (c)'s size, for a render-side change with a lifetime risk: dropped (owner's go-ahead
not asked). The vertex traffic left on core 1 is vitaGL's own copy (200-300 KB a frame): (e), L1.

**(e) done on the PC (2026-11-20): the frozen meshes in GPU buffers again** (platform/gl/gfx_gl/
static.c, `static_vbo=1` by default, sr2_diag dd72f873 for run99). A kept conversion's version
(`cver`) is uploaded once after 8 unchanged draws (`static_age`: a fading mesh never uploads),
drawn from its buffers (held and sorted, never merged); a mesh given up twice in a stage keeps its
client arrays (`static_ban`); no buffer is deleted while a stage is drawn (a graveyard, emptied at
the stage's end after glFinish). The size threshold measured first (PC, the render thread, a
frame): the frozen kept draws by vertices

| | < 16 | 16-31 | 32-63 | 64-127 | 128-255 | ≥ 256 | KB a frame |
|---|--:|--:|--:|--:|--:|--:|--:|
| arcade_v2, draws (KB) | 36.8 (13.4) | 19.1 (17.5) | 16.8 (32.8) | 15.7 (55.5) | 2.6 (20.5) | 1.0 (26.2) | 166 |
| champ10_1 | 18.5 (7.0) | 22.5 (22.3) | 10.1 (22.1) | 14.2 (54.9) | 4.5 (33.5) | 1.9 (43.2) | 183 |
| champ10_1 Riviera | 24.9 (10.5) | 20.6 (20.2) | 8.6 (18.5) | 15.0 (56.8) | 0.5 (4.4) | 0.5 (15.7) | 126 |

so `static_min` 64 (was 256 in 2026-11-13's plan 2b: 15-25 % of the bytes): ~16-20 draws a frame,
60-75 % of the frozen bytes (77-135 KB, ~0.27-0.47 ms of vitaGL's copies at §1b's rate 🔶), the
small meshes still merged. Checked: fast traces and shots equal cn_* on six scenarios (traces/
rw2f_*) and on three with the render thread (rw2t_*); ASan with the render thread over champ10_1:
no error, 382 276 draws from buffers, 2 024 uploads, 1 093 given up, 413 meshes banned
(traces/asanw_champ10_1).

**On the console, run99** (sr2_diag dd72f873; sr2.log: 421 384 draws from buffers, 2 216 uploads,
1 269 given up, 489 meshes banned, no `[guard]` line) against run98. Spins and diag frames out:

| | run98 | run99 |
|---|--:|--:|
| core 1 whole run: mean, p50, p90 (over 16.67 ms) | 7.67, 7.35, 12.21 (273) | **7.23, 6.73, 12.13 (175)** |
| core 1 race 1 / the rest (steps < 16 000): mean | 8.32 / 6.90 | **7.78 / 6.27** |
| core 1 Riviera: mean (over) | 8.65 (25) | 8.62 (27) |
| core 0 whole run: mean, p90 (over) | 9.95, 13.32 (175) | 9.79, 13.21 (152) |
| core 0 race 1 / Riviera / the rest: mean | 9.99 / 11.35 / 8.92 | 9.81 / 11.37 / 8.70 |
| the game's wait for core 1 (mean) | 0.040 ms | 0.044 ms |
| vita_bench total (over 16.67 ms, all frames) | 10.94 ms (1.2 %) | **10.78 ms (1.1 %)** |

**Core 1 −0.44 ms a frame (−0.6 ms in race 1 and the early stages), its slow frames 273 → 175**;
core 0 −0.16 ms through the shared L2 (−0.2 in the early stages); no GPU wait added (the swap's wait
unchanged): the ~16-20 unmerged draws cost the GPU nothing visible. Riviera unchanged (291 uploads
there: its frozen meshes are mostly under 64 vertices). **The trace differs from step 18569 (Riviera),
the RNG first**: study/questions.md #30, the fast builds' timing-dependent divergence seen before on
the PC only; core 1 being faster brought it out on the console. Riviera's figures after that step
are of a different race.

**Why Riviera did not gain** (owner's question): in run99's sr2.log, Riviera's stage drew 45 166
times from buffers (~7 a frame) and gave up 235 of its 254 uploads, 117 meshes banned. A count of why
a kept conversion is made again (PC, temporary, build/tm7_measure.patch, traces/tm7_champ10_1), a
frame, meshes of 64 vertices or more:

| | new | after a fade | another layout | same |
|---|--:|--:|--:|--:|
| race 1 | 0.11 | 0.01 | 0.02 | 0 |
| race 2 | 0.12 | 0.08 | 0.12 | 0 |
| race 3 | 0.06 | 0.01 | 0.08 | 0 |
| Riviera | 0.04 | 0.03 | **0.14** | 0 |

Riviera's meshes switch between lit by the GPU and unlit (another conversion layout) as the town's
lights come and go: rare (~0.17 a frame), but each a new version, and « banned at the second give-up »
took the meshes out for the whole stage. Now banned only when given up twice within `static_ban`
frames (60): on the PC Riviera's stage draws 66 928 times from buffers (51 183 before), 56 meshes
banned (120); traces and shots equal cn_* (traces/rw3t_champ10_1, arcade_v2, arcade with the render
thread, rw3f_champ10_1 without), ASan clean (traces/asanx_champ10_1). The buffers given up wait in
the graveyard until the stage's end (Riviera ~1 000, a few MB of VRAM). Riviera's frames are core 0's
anyway: core 1's gain reaches them only through the shared L2.

Levers in order (cost, risk): (a) the `lightset` cut from the header when the draw is not device-lit
(trivial, exact, src/dx6); (b) the header sent as a delta (state, world, viewport jobs on change;
exact, src/dx6 only); (c) the light snapshot written in place and pointed at on core 1; (d) held draws
by pointer (platform/gl: the owner's go-ahead for render-side work); (e) L1. Each to be measured on the
console (a bench against run95/run96), the PC's counts are a proxy.

## 4s2. Core 0 work that could leave it; the GPU's light limit at 32 (2026-11-20) ✅ / 🔶

**Owner's choice**: keep « graphics on core 1 »; core 0's graphics work moves to core 1 by the
existing pattern (a snapshot on core 0, `d3d_draw_gen` on core 1), no core-2 pipeline for now.
Candidates read (hot probe §4j, §4n): (1) the sprites' placement and cull (exe 0x4547b0 grid_pass2
+ 0x454cf0's sprite_cull, ~0.38 + 0.29 ms of Riviera's heavy frames, probe-scaled); (2) the cars'
trails' vertices (0x425170; its node visibility and height clamp are game state and stay: small
gain); (3) billboard_draw's chain; (4) the standing crowd's decisions.

**(1)'s first proof: MGameD3D's draw counters are not game state** ✅. A temporary diagnostic
(build/p1_diag.patch, `SR2_P1`) made the vertex total [MGameD3D+0x12764] and the draw counter
[+0x12d64] wrong at every native draw of the sprites, the grid and the crowd: arcade, arcade_v2,
champ10_1, SALU (with the render thread) traces identical to cn_* and every shot identical
(traces/p1_*). So the number of sprites kept (and the sprites' sphere test +0xf8, which only
decides it) need not be known on core 0. Still to prove before moving (1): grid_pass2's writes
(the table at 0x505218, the object's +0x22c/+0x23c, its items' slots keeping the former point
for the next frame) and its lifted callees (0x453c00, 0x454c20, 0x4544c0) — what stays on core 0.

**HAL_LIGHTS_MAX 16 → 32** (owner): Riviera's lit loops over 16 point lights were lit on core 1's
CPU (« light » 1.4-3.4 ms a frame in run99's prof windows). The arrays are now sent up to the lights
on only, when they changed (gfx_gl.c). PC (fast, the render thread): traces and shots equal cn_*
(traces/l32t_champ10_1, arcade_v2, arcade; l32f_champ10_1 without the thread); the loops still lit
on the CPU (counted at powers of two): champ10_1 ≥ 8 192 → ≥ 4 096, arcade_v2 ≥ 8 192 → ≥ 2 048
(some loops have up to 72 lights on).
**On the console, run101** (sr2_diag f3e2c1a0, b334a04) against run100 (e1fca30a): **trace equal over
every step**. Diag frames out; core 0 = pre + gate + draw less the wait for core 1 (catch-up spins in,
so the phases' means are higher than §4s's), core 1 = r_busy_ns:

| | run98 | run99 | run100 | run101 |
|---|--:|--:|--:|--:|
| vita_bench total, mean (over 16.67 ms, all frames) | 10.94 (1.2 %) | 10.78 (1.1 %) | 11.05 (1.9 %) | **10.68 (1.0 %)** |
| p99 of the frame | 16.86 | 16.79 | 17.31 | **16.68** |
| core 0 whole / < 16 000 / Riviera / podium | 10.79 / 9.33 / 13.47 / 14.02 | 10.64 / 9.10 / 13.53 / 13.80 | 10.89 / 9.33 / 13.84 / 14.11 | **10.57 / 9.04 / 13.40 / 13.84** |
| core 0 frames over 16.67 ms | 253 | 229 | 419 | **204** |
| core 1 whole / < 16 000 / Riviera / podium | 7.80 / 7.05 / 8.75 / 10.52 | 7.36 / 6.41 / 8.73 / 10.33 | 7.35 / 6.39 / 8.73 / 10.39 | 7.34 / 6.47 / **8.40** / 10.58 |
| core 1 frames over 16.67 ms (< 16 000 / Riviera / podium) | 297 (50/35/212) | 199 (47/37/115) | 250 (54/50/146) | 309 (81/51/177) |
| sr2.log: loops lit on the CPU (powers of two) | | | ≥ 8 192 (16) | ≥ 4 096 (32) |
| sr2.log: core 1 « light », mean of the prof windows | | | 1.49 ms (42) | 1.41 ms (28) |

What it says: **Riviera's core 1 −0.33 ms a frame** (the loops of 17-32 lights now on the GPU), as
sought. Core 0 −0.32 ms in every phase: run100's +0.22 against run99 (placement, 🔶) is gone, and
more; nothing in b334a04 touches core 0's work, so placement again 🔶 (§4r). Core 1's slow frames are
up (250 → 309, the early stages 54 → 81, the podium 146 → 177) with its means flat outside Riviera:
the longer uniform arrays a lit draw may send (up to 32) in the frames that change lights 🔶. Kept:
the bench's frames over 16.67 ms 1.9 → 1.0 % (run99 1.1 %), the best so far.

## 4k. What the heavy views draw more of, and what the HLE still calls lifted (2026-11-19) ✅

Read on the PC (draw counts and calls are the game's, the same in lockstep on the console:
fast build, champ10_1, traces equal to cn_*, 6/6 shots).

**Draws by origin** (the hot probe's `[hdb]` slices, platform/common/hotprobe.c sr2hp_draw_frame,
read by study/tools/hot_draws.py; traces/hd_champ10_1, build/linux_fast_hot). A function counts
each draw it is under on the shadow stack (natives called directly by natives do not show).
- **Riviera's heaviest view** (frames 19 702-19 901, 175 draws a frame) against a light one
  (17 402-17 901, 114): **+61 draws**: the scene under 0x47bed0 +36 (91 % of them from the frozen
  scenery; object_cull_draw 0x45e2f0 1.5 → 15.9, scene_batch_draw 0x46d050 +7), **the opponents'
  cars +13** (car_draw_others 0x413e30 3.6 → 16.5, 0x44aec0's car loop 13.6 → 26.5, 64 % frozen),
  the deferred lists' flush 0x46c210 +4, 0x424fd0 +3.5; street lamps and billboards +2. mesh_draw
  carries +30 of them. So the heavy view is more scenery items and more cars in sight, most of them
  already frozen: what they cost is the game's per-object chain and d3d_draw's per-draw work.
- **The podium** (22 246-23 262: 289 draws a frame against 78 before it): +211, all under
  Champagn 0x10002af0: 0x10009760 142 (38 % frozen), the people 0x10006e10 81 (none frozen, every one
  through the quad 0x10005120: sr2-patcher's wide2d), 0x10003c30 51 (MGameGL 0x1000e760), 0x10003010
  34 (92 % frozen).

**The Game HLE routines' calls into lifted code** (a probe build counting every call by caller and
callee, `scripts/build_hotprobe.py --fast --edges`, hotprobe_edges.txt, read by
study/tools/hle_lifted_callees.py; traces/ed_champ10_1): 52 of the 151 routines call something;
- **610 calls a frame into 142 lifted functions**; their own console time from those calls (run75's
  windows, scaled by each callee's share of its calls from HLE routines): **~0.75 ms a frame** in
  Riviera's heavy and light views and on the podium alike, spread: the heaviest, MGameGL 0x1000cd30
  (the cars' per-vertex loop, 0.08 ms), exe 0x47e450 (the cars, 0.07), 0x479170 (ground_contact,
  20 calls a frame, 0.05), 0x485920 (the cars' parts, 0.05), 0x45a240 (objects_step, 22 calls, 0.05),
  0x46d560 (billboard_draw, 0.05), 0x44a8f0 (wheel effects, 0.04), then ≤ 0.03 each. No single
  lifted callee is worth more than ~0.08 ms; grouped by caller, the cars' draws (0x442b30, 0x413e30,
  0x44c430) are the largest family (~0.25 ms).
- **919 calls a frame from one HLE routine to another through the lifted entry** (each ~100 ns 🔶,
  §4h: ~0.1 ms a frame), the a2.2 direct paths not taken: mesh_draw (MGameGL 0x1000db40) calls the
  device's +0x148 (MGameD3D 0x10005dd0, 48 a frame), 0x1000d440's draw (0x10005170, 48) and
  0x1000c180 (34) through RECOMP_RESOLVE / db40_call instead of d3d_method_at; 0x47bed0's tree
  reaches 0x1000fa80, 0x10003da0, 0x10005dd0, 0x10005170 (40 each), 0x45e2f0 (27), 0x456f90 (22),
  MGameD3D's state methods 0x10005580/0x100054e0/0x10005360 (10-13); billboard_draw 0x45a4e0 its five
  MGameGL methods (21 each); objects_step 0x47af90 → 0x45a310 (21); the sky's colours 0x480460 →
  color_lerp 0x491670 (55); MGInput 0x10008630 → 0x100056c0 (82).

## 4l. The probe sees the natives (2026-11-19) ✅

The hot probe used to give a native routine's time to the lifted function that entered it (§5):
every native called by another native directly was invisible. Since 2026-11-19, in probe builds
(HOTPROBE=1, `-DSR2HP_NATIVE`), each routine run through its module's dispatcher (from a lifted
entry, nat_at or a module's `*_method_at`) goes on the shadow stack as `n:<module>` while its native
code runs: hot_now.py then lists e.g. `n:MGameD3D:0x10005170` (the draw hook and src/dx6's d3d_draw)
and `n:MGameGL:0x1000db40` apart from their callers. Not seen still: natives called by a function
pointer without the dispatcher (MGameGL's dev_* methods from gl_method_at, hle_d440 from db40_call,
hle_cbe0 from 0x1000cd30). And options.txt `hp_seconds` (10 by default) sets the probe's window:
2 seconds put a course's heavy views in windows of their own (~100-250 frames). Checked on the PC:
champ10_1 trace and shots identical to cn_* (traces/hn_champ10_1, 87 windows).

## 4m. Lots 1+2 measured (run76, 2026-11-20) ✅

run76: the bench build of 53b01f6 (sr2_diag 804a5c5f: direct HLE → HLE calls, MGameGL 0x1000cd30
fused, 0x1000f610 / 0x1000f410 in NEON, exe 0x47e450), champ10_1, against run73 and run74 (the same
code without it, run twice: their draw column 7.100 / 7.097 ms, the noise sits in gate and harness).
Trace equal to run74's over every step.

| ms a frame (mean draw / total) | run73 | run74 | run76 | run76 − run74 |
|---|--:|--:|--:|--:|
| whole run | 7.10 / 11.37 | 7.10 / 11.43 | **7.03 / 11.36** | **−0.07 (−1.0 %) / −0.07** |
| Riviera, steps 16 500-21 499 | 8.24 / 14.74 | 8.23 / 14.75 | 8.13 / 14.67 | −0.11 (−1.3 %) / −0.08 |
| Riviera heavy, 19 500-20 000 | 9.64 / 14.15 | 9.64 / 14.15 | 9.52 / 14.07 | −0.12 / −0.08 |
| podium, 22 000-23 500 | 11.36 / 15.10 | 11.46 / 15.20 | 11.38 / 15.15 | ~0 (noise) |

Frames over 16.67 ms: 3.9 % → 3.7 % (p99 18.02 → 17.88 ms). The gain is a third of the PC estimate
(0.2-0.3 ms): the calls made direct cost less on the console than ~100 ns each, or the entries
skipped were already cheap (§4h). Where the time of one more object goes is the next probe's
question (§4l, sr2_diag 973d4119 with `hp_seconds=2`). Kept (rules.md « Game HLE »: not slower).

## 4n. What one more object costs, native by native (run77, 2026-11-20) ✅

run77: sr2_diag 973d4119 (c4544a8, `fast_hotprobe bench`, `hp_seconds=2`: 261 windows of 2 s, each
with its steps), champ10_1, 13.16 ms a frame (+16 % for the probe). Read against run76's frame
times (no probe) with the windows' own steps: light Riviera = windows 175-176 (steps 16 994-17 192:
10.46 ms, 102 draws), heavy = 207-209 (19 700-19 924: 16.33 ms, 217 draws). **+5.87 ms for +115
draws = 51 µs of core 0 an extra draw** (run51: ~55). Of the extra draws, 102 are frozen scenery;
the heavy view also has three more cars (wheels 1 → 4 a frame, car effect trees 2 → 8).
(The card's hotprobe.txt held every earlier run's windows: run77's part was cut to
traces/vita_card_2026-11-20/hotprobe_run77.txt, the rest kept as hotprobe_card_all.txt.)

Where the +5.87 ms goes (own time, scaled to run76):

| what | +ms | µs an extra draw | note |
|---|--:|--:|---|
| natives, exe | 1.94 | 16.9 | scene_list_draw 0x452570 +0.39, strip_build 0x425170 +0.27 (cars' trails), 0x46d240 +0.17, billboard_draw +0.14, car_wheels_draw +0.11, object_items_draw +0.09, crowd_stand_draw +0.09, 0x47bed0 +0.08, street lamps +0.08, ~40 more under 0.06 |
| natives, MGameD3D | 1.75 | 15.2 | the draw hook 0x10005170 = src/dx6's d3d_draw +1.58 (13.3 µs a call with the probe) |
| natives, MGameGL | 1.14 | 9.9 | mesh_draw 0x1000db40 +0.89 (7 µs a call own: d440, cd30 and the dev_* methods are not on the stack, §4l), 0x1000d870 +0.08 |
| lifted, all modules | 1.06 | 9.2 | ~300 functions, none over 0.09 |

d3d_draw's split without a clock, from run76's phase samples (ph_*, ~0.49 ms a sample): 0.83 ms a
light frame, 2.02 ms a heavy one = **~10 µs an extra draw**, spread over its steps: the freeze's
decision +0.28 ms, the job (header, copy) +0.28, the fades +0.20, light_of / lit source +0.17, the
record (viewport, world, lights) +0.14, states +0.05, light_still +0.04. No step dominates: a frozen
draw still pays every step's set-up before its header is sent. Core 1: r_busy 6.5 → 13.3 ms
(~59 µs an extra draw), within its frame.

Reading: no single routine to rewrite. The per-object cost is the sum of the chain: the game's
object code (exe natives ~17 µs, lifted ~9), the mesh (~10) and the draw's recording (~15 with
probe, ~10 without). Leads, cheapest first:
1. **A frozen draw's short path in d3d_draw** (the port's own code, exact by construction): a
   frozen hit decided first, the record and states reused when equal to the last draw's; up to
   ~half its 10 µs → ~0.5 ms a heavy frame.
2. **mesh_draw's inside on the probe** (dev_*, d440, cd30, cbe0 as `n:` records) before touching it.
3. **scene_list_draw 0x452570's item loop** (+0.39 ms, one call) and the cars' strip_build (+0.27).
4. **Batching the frozen scenery on core 1** (picture-only, owner's approval): relieves core 1
   most (59 µs a draw); on core 0 only the job's share.

**Seeing inside (2026-11-20, sr2_diag 07a14513, not yet run).** The natives that §4n's own times
still hid, now on the probe's shadow stack (`HLE_HP_BEGIN`/`HLE_HP_END`, src/hle/hle_dispatch.h,
probe builds only): inside mesh_draw, `n:MGameGL:0x1000d440` (the mesh's draw from db40), 0x1000c180,
0x1000cce0 / 0x1000cd30 (the vertex loops) and every MGameGL method reached through gl_method_at
(the dev_* helpers: 0x1000fa80, f1d0, f160, f250, 3970, 3990, 3da0, 3a80), which strip_build's two
device calls a node also take; inside scene_list_draw, `n:exe:0x00452af0` and the visibility batch
`n:MGameGL:0x10003e30` (e30_defer / e30_batch: the verdicts are taken from core 2 in 99 % of frames,
run76's vis_defer line, so the batch is not expected to be the +0.39 ms). Also seen in run77: three
chains of lifted callees that appear only in heavy views, ~60 calls a frame each: billboard_draw
0x45a4e0 → 0x46d560 → 0x46c140 → MGameGL 0x1000f190, crowd_stand_draw 0x456f90 → 0x4812c0
(together ~0.25 ms a heavy frame). PC check: fast traces and shots equal to cn_* (champ10_1, arcade,
SALU); the probe build's champ10_1 equal on its second run (the first hit question #30 at 18574).

## 4o. Inside mesh_draw, scene_list_draw and strip_build (run78, 2026-11-20) ✅

run78: the probe sr2_diag 07a14513 (hp_seconds=2) on champ10_1, 13.52 ms a frame (run77 13.16: the
probe's 2 533 more records a frame cost ~0.14 µs each). Riviera's light windows 181-182 (steps
16980-17176, 107 draws) against the heavy 216-218 (19705-19922, 218 draws), own times scaled to
run76's bench frame times (10.60 → 16.37 ms, the method of §4n). Records nested by gl_method_at and
a dispatcher carry the same key twice (db40's and e30's call counts double: ~175 a frame of each
come from native callers through gl_method_at).

| own, light → heavy (ms a frame) | calls a frame | what |
|---|---|---|
| 0.27 → 0.95 | 371 → 403 | n:MGameGL:0x10003e30: the scene list's verdicts (e30_defer's walk) and ~200 single sphere tests |
| 0.27 → 0.005 | 1 | n:exe:0x452570 scene_list_draw itself: the empty tail of its list |
| 0.27 → 0.60 | 170 → 369 | n:MGameGL:0x1000db40 mesh_draw's own glue (~1.6 µs a mesh) |
| 0.16 → 0.38 | 91 → 194 | 0x1000d440 the type-0xa mesh's glue and draw call (~1.9 µs) |
| 0.08 → 0.22 / 0.07 → 0.16 | 57 → 136 / 1 → 4 | 0x1000cce0 / 0x1000cd30 the vertex loops |
| 0.05 → 0.28 | 3 → 8 | n:exe:0x425170 strip_build's own (~1.8 µs a node, its device calls apart) |
| 0.10 → 0.24 | 219 → 314 | 0x10003da0 the node's sphere test (+0xf8); +0xe8 0x1000fa80 ~0.03 |

- **The scene list is a memory walk, not a computation.** Its count is 2 000 entries in both
  windows (bench vis_entries); the verdicts come from core 2 (vis_defer: 16 205 of 16 384 frames),
  so core 0's share is three walks of the list: the scan from the end for the last entry with a
  model, e30_defer's comparison of each entry with the snapshot (24 + 20 bytes read, 4 written an
  entry, ~90 KB a frame), then 0x452570's own walk of the tail after that last entry. Where the last
  entry is early (light), the tail walk holds the time; where it is late (heavy), e30_defer's
  walk does: 0.54 → 0.96 ms together. Nothing in them computes; they wait on memory.
- **mesh_draw has no dominant piece inside**: ~1.5-2 µs of glue in each of db40, d440 and the
  vertex loop a mesh, beside d3d_draw's ~14 µs (with probe). Its cost is the chain's length and
  d3d_draw (lead 1 of §4n, not taken); nothing to rewrite in it alone.
- **strip_build** (8 strips, ~95 nodes a heavy frame): ~1.8 µs a node besides its two device
  calls; its kernel is a few float operations, the rest the frames it writes and the node list it
  follows pointer by pointer.

Changes (2026-11-20, exact by construction, reads only): the scan from the end and e30_defer's walk
fetched ahead (`__builtin_prefetch`, 32 entries / 16 entries, the snapshot and the table too);
0x452570's walk of the empty tail skipped to its last turn when the count is the one scanned and the
list is clear of the stack (the last entry's test writes only the stack, the table and MGameGL's
globals; the walk writes nothing); strip_build fetches the next node while it builds one.

**Measured (run79, sr2_diag b729e58d, 2026-11-20)**, against run76 (lots 1+2), trace equal:

| | run76 | run79 | |
|---|--:|--:|--:|
| whole run, ms a frame | 11.36 | 11.00 | −0.36 |
| draw | 7.03 | 6.69 | −0.33 |
| Riviera light (16980-17176) | 10.60 | 10.26 | −0.34 |
| Riviera heavy (19705-19922) | 16.37 | 15.78 | −0.59 |
| slowest fifth of the frames | 19.37 | 18.89 | −0.48 |

The largest gain since the frame gate: memory latency, not instructions, was the cost of these
walks. The same lesson likely holds for the other per-object walks (lead for later: prefetch along
the object lists and the mesh chain).

**Next (2026-11-20): prefetch along the scene's quads and the objects' loops.** sq_loop (0x46d240)
fetches the quad 8 entries on (its four vertices); 0x47af90 and 0x47b030 the object two on in their
pointer arrays, 0x47b530 the next node of its lists (objloop.c obj_prefetch). Reads only. Three
packages against each other (spins of question #32 left out, trace equal in all):

| ms a frame | run79 (neither) | run80 (both, bc8c35b6) | run81 (quads only, b9235fa6) |
|---|--:|--:|--:|
| whole run | 10.98 | 11.01 | 11.06 |
| steps 0-16 000 | 9.53 | 9.63 | 9.65 |
| Riviera 16 000-21 999 | 13.72 | 13.64 | 13.73 |
| Riviera heavy | 15.78 | 15.55 | 15.63 |
| the end (22 000-) | 13.95 | 13.80 | 13.88 |
| frames over 16.67 ms | 393 | **245** | 327 |
| of them in Riviera | 76 | **32** | 50 |

The objects' prefetch helps everywhere (run80 against run81). The early stages run ~0.1 ms slower
in both run80 and run81 than in run79, so it comes with the quads' part or is the runs' drift (not
separated: a run with the objects' part alone would tell). Kept: both (run80), for the slow frames. The owner (2026-11-20): a loss on light frames does not matter; the slow frames are the target, so the objects-only run was not made.
Riviera's remaining slow frames (run80, spins out): 32 of 5 840, median +0.12 ms, p90 ~+1 ms;
0.5 ms more would leave 4. Riviera's > 33 ms frames are all the bench's spins (#32: 0x4287a0 read
720 000 times in a window), not the game.

## 4p. The heaviest lifted code in Riviera as Game HLE (2026-11-20) ✅

Owner: « transforme en hle le code lifté le plus lourd sur Riviera ». run78's heavy windows, the
lifted code's own time summed over each root's lifted callees (traces/ed_champ10_1's edges): spread
thin, no function over 0.17 ms. Taken: the sprites' chain (the cars' effects and the billboards,
0.23 ms heavy: exe 0x46d560 with 0x46c140 inline, MGameGL 0x1000f190, exe 0x485920 with 0x46b580,
0x46b510 and __ftol inline) and the HUD (exe 0x429d70 the frame, 0x42d5d0 the glyphs; its 67
reachable functions are four that count). Five routines, 160 of 500 (the cap raised by the owner the
same day).

| run (sr2_diag) | whole ms | Riviera | Riviera heavy | frames over 16.67 ms |
|---|--:|--:|--:|--:|
| run80 (before) | 11.00 | 13.64 | 15.56 | 243 |
| run82 (run81's package again: the noise) | 11.01 | 13.69 | 15.62 | 277 |
| run83 (the five, the dispatcher's hash at 1024 slots) | 11.13 | 13.92 | 15.68 | 384 |
| run84 (the hash back to 256) | 11.09 | 13.71 | 15.60 | 343 |
| run85 (the x87 work in locals) | 10.99 | 13.65 | 15.54 | 264 |

- **The dispatcher's hash table is on every native call's path**: 1024 slots a module (raised with
  the cap) cost ~0.2 ms in Riviera (run83 → run84). Back to 256, a module's table held under 192
  routines by a static assert (hle_dispatch.h).
- **x87 code written through the window costs what the lifted code costs**: pcrecomp keeps the x87
  stack in memory (g_st_buf, a recentring check on each push; sub_00485920 calls fp_st_recentre 44
  times). A shim that replays every fld/fstp the same way gains nothing (0x485920 native 6.4 KB
  against 6.0 KB lifted). Computed in local doubles in the same order (the same bits), the window set
  once: a push/pop sequence reaching depth m leaves st(8−m)..st7 zero and the rest as they were
  (hle_x87_clear_from(8 − m)); GAMEHLE=check compares the window and agrees.
- **Code run once a frame costs less than the probe suggests**: 0x429d70's lifted code is 12.6 KB
  (2.2 KB native), the probe gave it 0.022 → 0.091 ms light → heavy; native, no measurable gain.
- Net: run85 against run80 within the noise (±0.05 ms on the means, ±50 on the slow-frame count,
  run81/run82). Kept (not slower, owner 2026-11-06).
- Check harness trap: a routine that uses its argument slots as scratch must name them with
  hle_touch (above esp + 0x10 they are outside the check's window): 0x42d5d0's check crashed the
  lifted rerun on a float read as a pointer.

## 4q. The course map before a race: faces_light in NEON lanes (run86, 2026-11-20) ✅

The screen before each race (MSelect, steps 1335-1415 of champ10_1): core 0 bound (draw 14.2 ms
of 16.67, core 1 6.8 ms), 47 frames over 16.67 ms. Its heaviest: MGameGL 0x1000cf30 faces_light,
3.7 ms (32 calls a frame, ~40 faces lit a call: ~5 000 vertices, ~0.7 µs a vertex one at a time).
A face's four vertices share its parameters: face_light4 (MGameGL/faces.c) lights them in four NEON
lanes, each lane the scalar routine's float operations in its order (0x1000c960, 0x1000c5f0, and
0x1000c680 under 0x1000de30: the kinds the run uses; 0x1000c830 never), cvtss2si by adding and
taking 1.5 × 2^23 when every lane is under 2^22, maxps as a > b ? a : b; only where NEON's lanes
are the scalar VFP's (hle_neon_exact, RunFast) and the MXCSR rounds to nearest. The call's last lit
face runs the scalar way (it leaves the registers, xmm and frames as the lifted code). run86: the
map 16.67 → 12.88 ms, 47 → 0 frames over. GAMEHLE=check 0 differ (traces/p13c_champ10_1).

## 4r. The code's placement is a lever of its own (runs 86-89, 2026-11-20) ✅

- **1.7 KB moved alone cost 0.1-0.2 ms a frame**: run86 (the NEON kernel, which never runs in a
  race) was slower than run85 in every race (Riviera 13.39 → 13.52, frames over 16.67 ms 266 →
  418); run87, the same package again, the same; run88, run85's code with 1 736 bytes never run
  in MGameGL's hle.o (the size the kernel added), as slow as run86 (13.51, 463 over). So every build
  until now compared placements as well as code: the dispatcher hash's « 0.2 ms » (§4p), the
  HUD's and the sprites' « no gain », the early stages' « small loss » are uncertain.
- **The race's code placed first** (tools/layout/gen_order.py → platform/vita/layout/order.ld,
  linked with --section-ordering-file; every object -ffunction-sections): PC hot-probe runs of
  arcade, arcade_v2, champ10_1, replay_salu and attract (tests/oracle/scenarios/study/layout_*.txt);
  a probe window is a race's when exe 0x418b00 (the race frame's draw) runs in ≥ 90 % of its frames
  and nothing of Champagn (the podium) runs: ~86 000 race steps, menus, loading, map and podium
  out. The frame gate's running flag [0x4d6a3c] is 1 in the menus too (not usable). Order: the
  native code every frame runs (the exe's Game HLE, the gate, src/dx6, the GL backend and render
  thread, the HAL), then the 816 functions sampled in races, hottest first (lifted by sub_<VA>, a
  DLL's in its module object; a DLL's native code with its first routine), then 219 called only:
  ~2 MB from the start of .text (0x81000040-0x811fedec) instead of spread over 29.8 MB.

| run (sr2_diag) | whole | race 1 | race 2 | race 3 | Riviera | Riviera heavy | podium | over 16.67 (Riviera, podium) |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| run85 (90442bbb) | 10.99 | 10.62 | 8.66 | 8.65 | 13.39 | 15.54 | 14.09 | 266 (31, 173) |
| run86 (0b57892e, NEON map) | 11.09 | 10.78 | 8.74 | 8.79 | 13.52 | 15.77 | 14.30 | 418 (73, 324) |
| run88 (run85 + 1 736 bytes) | 11.15 | 10.75 | 8.73 | 8.78 | 13.51 | 15.72 | 14.28 | 463 (71, 306) |
| **run89 (043e6e13, run86's code + the layout)** | **10.84** | **10.49** | **8.55** | **8.53** | **13.17** | **15.31** | 14.07 | **113 (5, 93)** |

- run89 against run86 (the same code): −0.25 ms the whole run, −0.35 Riviera, −0.46 Riviera heavy;
  against run85, the best before: −0.15 in races. Core 0's gate −0.06, draw −0.1 to −0.2. The
  podium's core 1 stays ~17.7 ms (render side: not touched, owner).
- From here, a build's numbers are comparable only with the layout regenerated (or kept: the hot
  functions' order does not move with code outside them). Regenerate after a change to the hot set
  (a new routine, a removed one): the PC profile runs (build_hotprobe.py --fast, the five
  scenarios, SR2_SAMPLE_SECONDS=1), then gen_order.py with the Vita build's obj folder.

- **The release (LTO) needs the native code by name** (2026-11-20): LTO relinks the exe's and the
  host's objects as temporary ltrans objects, so `*d3d.o(...)` matched nothing (d3d_draw landed at
  +6 MB). gen_order.py now names every function of those objects, and with `--elf <release ELF>`
  every function the release's DWARF places in the per-frame native sources (src/dx6, the exe's
  Game HLE, src/game, the GL backend, the HAL: ~470, draw_body included, which LTO kept apart and
  the diagnostics build inlines). The release sr2.vpk 86308f7b: d3d_draw, draw_body, the HLE
  routines and the hot lifted code in the first 2 MB. Not benched (the release has no bench mode).

## 4t. The lit items' skip: no gain (runs 108-109, 2026-11-24) ✅

sr2_diag 4b57c640 (2f7760d, classic bench, champ10_1), options.txt `scene_skip=1`, run108 with
`scene_skip_lit=1`, run109 with `scene_skip_lit=0`; traces equal (and equal to run107). Real
times (pre + gate + draw, steps over 100; traces/vita_card_2026-11-24):

| | run108 lit skipped | run109 not |
|---|--:|--:|
| whole run | 11.240 ms, 2.17 % over 16.67 | 11.206 ms, 2.03 % |
| Riviera (18000-21000) | 16.031 ms, 6.64 % | 15.973 ms, 6.64 % |
| podium (22000-24400) | 14.564 ms, 10.35 % | 14.504 ms, 9.03 % |

Within the noise of placement (§4r: 0.1-0.2 ms), if anything slower. The PC study's 🔶 0.1-0.25 ms
(docs/game/hle/exe/scene_skip.md « The lit items ») did not show: a lit replay still makes
0x1000c180's block, the snapshot and the +0x148 call, and lit items are ~20 % of the items replayed.
`scene_skip` stays off by default; with it on, `scene_skip_lit=0` costs nothing to keep.

## 4u. The bench's 2-step frames were the harness's; the real slow frames (2026-11-24) ✅ / 🔶

**An artefact** ✅: every bench frame that ran two steps (a catch-up kept by lockstep) took
120-135 ms, all in the gate (bench.csv `gate_us`), the same 91 steps in runs 107, 108 and 109; the
hot probe's slow frames show exe 0x4287a0 (the gate's clock read) 30 814 calls. The harness's
clock moves a tick a read, so the gate's wait for one more budget was 166 666 reads (gate.md « The
lockstep spin skipped », fixed: harness `sr2_harness_clock_skip`). Not in play: the real clock.
Without those frames (run109, champ10_1):

| | as measured | 2-step frames out |
|---|--:|--:|
| whole run | 11.21 ms, 2.03 % over 16.67 | 10.66 ms, 1.64 % |
| Riviera (18000-21000) | 15.97 ms, 6.64 % | 12.63 ms, 4.05 % |
| podium (22000-24400) | 14.50 ms, 9.03 % | 14.31 ms, 8.99 % |

Every Riviera and whole-run number before this (§4m-§4t) holds those frames (the comparisons between
runs stay valid: the same frames in each).

**The real slow frames** (run109, 2-step frames out; phases by `vis_entries`):

| where | frames over 16.67 ms | what |
|---|--:|---|
| Riviera 18000-21000 | 115 (none over 40 ms) | heavy views: 226 draws against 133, lit draws ×2; core 0's draw part 12.6 ms against 8.2, core 1 busy 14.3 ms against 8.9 |
| podium / results | 195 (2 over 40) | 418 draws, draw part 14.5 ms (MGameD3D's draw path, wide2d: §4n) |
| race starts | 1-3 frames each, 250-430 ms | loading: 27-62 textures uploaded, files read |
| mid-race | 1-2 per race, 45-80 ms | a texture made (3 uploads, 393 KB) or files read: in the probe's slow frames ReadFile 11.4 ms, CreateFileA 5.6, LoadLibraryA 2.4, MGameD3D 0x10003f90 4.5, sr2-patcher's texture scan 0x10018ed0 2.1 (19 863 calls) 🔶 |
| menus, between races | loading frames up to 1.7 s | the screens' DLLs, files and textures |

## 4v. run110: the specular kinds, the clock skip and 0x10018ed0 on the console (2026-11-25) ✅

sr2_diag.vpk 4083ef11 (d4114f7: the specular lighting kinds c890/c8b0 native and deferred, the
lockstep clock skip, sr2-patcher's texture scan 0x10018ed0 native), classic bench, champ10_1,
against run109 (traces/vita_card_2026-11-25/run110; `vita_bench.py diff`). **Traces equal over
every step.** The 2-step frames (95, the same steps) now cost 28.7 ms in Riviera (gate 16.6),
was 138.3: the clock skip works; they are two steps of the game, as in play. Single-step frames
only (diag frames out):

| | run109 | run110 |
|---|--:|--:|
| whole run | 10.62 ms, 384 over 16.67 (1.61 %) | **10.36 ms, 195 (0.82 %)** |
| Riviera (16000-22000) | 12.05 ms, 122 (2.12 %) | 11.70 ms, 58 (1.01 %) |
| podium (22000-) | 14.30 ms, 205 (8.78 %) | 14.12 ms, 90 (3.86 %) |

−0.27 ms a frame (−2.5 %), the slow frames halved; the podium's left: 76 of 82 within +10 %
(median 16.98 ms, just over the line). The gain is not split between the three changes (one run).
The frames over 20 ms are the loading ones (race starts 1.6-1.9 s, a texture made mid-race
20-60 ms), unchanged.

## 4w. run111: wide2d, the texture scan, the grid's fold; what the mid-race spikes are (2026-11-25) ✅ / 🔶

sr2_diag.vpk 4c16524c (6d4d2a3, --hotprobe --fast-inaccuracy --bench, hp_mode 3; traces/vita_card_2026-11-25b:
run111, hotprobe_run111.txt cut at its last C line, hotframes.txt). Real times (the frames without the
probe): 10.98 ms, 4.79 % over 16.67 ms; not comparable with run110 (classic bench, no probe built in);
the probe's runs to compare are run107 (11.54 ms, 4.58 %) and run111. Corrected profiles
(`probe_cost.py correct --ns cold`), against run107:

| | run107 | run111 |
|---|--:|--:|
| podium (22000-24400): MGameD3D 0x10005120 incl | 4.55 ms | 3.73 ms (native 2.88, d3d_draw inside; 33 quads a frame declined, extend) |
| podium: the frame's work, probe out | 16.21 ms | 14.56 ms |
| Riviera (16000-22000): exe 0x4547b0 own | 0.396 ms | 0.284 ms (the fold) |
| Riviera: the frame's work, probe out | 15.32 ms | 13.67 ms |
| slow frames: 0x10003f90 own + 0x10018ed0 (the scan) | 4.49 + 2.14 ms | 0x10018d82 native 0.81 ms |

(The frame's work includes runs 108-110's changes too: the specular kinds, the clock skip.)

**The mid-race spikes** (bench.csv render_wait_us, run110 and run111 alike; hotframes.txt):
- **start + 2** (steps 1432, 6007, 11553, 16298): 110-150 ms, ~95 % of it the game waiting for the
  render thread, which converts and uploads the 37-62 textures the race's first two frames sent.
- **start + 180** (1612, 6187, 11733, 16478): 47-78 ms in the gate, no upload, no render wait; the only
  sampled one (11733) has 23 samples in 70 ms (MGAudio 0x10001c60 → CreateThread 3): ~45 ms with no
  lifted code running and no import named. ❓ Under the bench the sound is off (DirectSoundCreate
  fails, as the oracle); MGAudio makes a thread per command (0x10001b50/0x10001b70) and polls the
  last one (WaitForSingleObject timeout 0, or INFINITE when the call's flag 0x80000000 is set).
- **a texture made** (11075, 15897): 37-63 ms; 15897 (sampled): Surface4::Release 9 ms (MGameD3D
  0x10004410/0x10004430 → 0x1000443a, 10 ms incl). In fast builds a released texture runs fz_reset
  (src/dx6/d3d.c d3d_surface_gone): hal_gfx_sync (a wait for the render thread), the freeze's tables
  cleared, every copy freed; the next frame (11076, 15898: 19-34 ms, render wait 7-24 ms) copies
  every mesh again.

**The finish's swap kept (2026-11-25, option fz_keep_on_swap, 1 by default)**: SR2_FZ_LOG over champ10_1
(traces/fzl_champ10_1, fzl2_champ10_1): 934 texture events; at each race's finish (frames 5501, 11052,
15861, 21562) 14 releases then 3 made, the first dropping 595-1 938 frozen copies; a stage load 37-74
events a frame. fz_reset now returns when the race block's course words are those of the last reset
and the frame has had fewer than 32 texture events: the finishes keep their copies (« kept » lines);
the stage loads reset at their 32nd event. PC: the six scenarios' traces and shots = f16_* (traces/k16_*,
gate 1), and champ10_1 with shots right after each finish (scenarios/study/champ10_1_finish.txt) the
same with the option 0 and 1 (traces/fk0_*, fk1_*). The console's gain: the next bench.

## 4x. run113: wide2d, the scan, the grid's fold, the freeze kept at the finish, against run110 (2026-11-25) ✅

sr2_diag.vpk 3d8f2f13 (114f1b3, classic bench, classic graphics; traces/vita_card_2026-11-25d) against
run110 (d4114f7): traces equal over every step. Single-step frames (two.py):

| | run110 | run113 |
|---|--:|--:|
| whole run | 10.36 ms, 195 over 16.67 (0.82 %) | **10.28 ms, 155 (0.65 %)** |
| Riviera (16000-22000) | 11.70 ms, 1.01 % | 11.77 ms, 0.87 % |
| podium (22000-) | 14.12 ms, 3.86 % | **12.17 ms, 2.49 %** |

The podium −1.95 ms a frame (wide2d native: its quads); Riviera within the noise (the grid's −0.11 ms
of §4w does not show against the placement's ±0.1-0.2 ms, §4r); render wait 0.14 → 0.33 ms (core 0
now waits for core 1 at the podium). Finish frames (frame, next): race 1 58.7 / 25.6 → 43.3 / 17.0 ms,
race 2 62.0 / 34.0 → 50.5 / 10.9; race 3 36.1 / 22.2 unchanged (❓ its swap not kept: to look at with
SR2_FZ_LOG on its frames).

## 4y. run114: eeab97d against run113 (2026-11-26) ✅ / 🔶

sr2_diag.vpk d5407eb8 (eeab97d: the wide walk, the adaptive detail's reset at a load and faster way
back up, the Enhanced defaults at 500 %; none of them runs in the classic bench, draw_far 100),
classic bench champ10_1, against run113 (114f1b3); traces/vita_card_2026-11-26/run114,
sr2_run114.log. **Traces equal over every step**; the work counters equal race by race (draws 186,
129, 99, 167; vertices, frozen and lit draws the same).

| | run113 | run114 |
|---|--:|--:|
| whole run | 10.41 ms, 1.1 % over 16.67 | 10.43 ms, 1.5 % over |
| gate / draw (mean) | 3.45 / 6.41 | 3.25 / 6.62 |
| races 1-4 draw_us | 7087, 5085, 5699, 8172 | 7323, 5299, 5876, 8392 (+3-4 %) |

The same work in +0.2 ms of draw: the code's placement 🔶 (the code between the two changed size:
secwalk.c, course.c, detail.c; layout/order.ld of 2026-11-23 not regenerated; §4r: placement alone
moves times by 0.1-0.2 ms). Not a cost of the changes, which are off in this bench.

## 4z. run115: PCR-47 (the directory listings kept, read-ahead) and the walk's depth (2026-11-26) ✅ / 🔶

sr2_diag.vpk d5cd0258 (5408882 + the walk's depth and zones from draw_far as set, = 027a9b4), classic
bench champ10_1; traces/vita_card_2026-11-26/run115, sr2_run115.log. Traces equal to run114 over every
step, the work counters equal.

| | run113 | run114 | run115 |
|---|--:|--:|--:|
| whole run | 10.41 ms, 1.1 % | 10.43 ms, 1.5 % | **10.05 ms, 0.9 %** over 16.67 |
| races 1-4 draw_us | 7087, 5085, 5699, 8172 | 7323, 5299, 5876, 8392 | 7051, 5059, 5686, 8122 |

The race frames' −0.38 ms against run114 are not these changes (none runs in a classic race frame:
draw_far 100, the files read at the loads only): run114 was the slow one, placement 🔶 (§4y).
**The loads** (frames over 100 ms, the same 21 in both plus step 413's 1.1 s screen, present in
run111 and run115, under 100 ms in run114 ❓): the four 1.7 s screens 1 690 / 1 712 / 1 690 / 1 688 →
1 660 / 1 678 / 1 668 / 1 634 ms (−1 to −3 %), the race starts 425 / 323 / 270 / 330 → 415 / 349 / 272
/ 341 ms (within ±8 %). PCR-47 cut the path lookups (CreateFileA was ~4 % of a 1.7 s screen, run111);
what is left there is ReadFile (~62 %: the bytes themselves) and LoadLibraryA: the prefetch (study/wip.md
« Loading on the Vita », point 3) is what could shorten them.

## 4z2. run116: the enhanced bench at 500 % (2026-11-26) ✅ / 🔶

sr2_diag_enh 257b2720 (= 027a9b4 + PCR-47), graphics.txt all four at 500 %, the adaptive detail on;
traces/vita_card_2026-11-26/run116, sr2_run116.log, graphics_run116.txt. 11.74 ms a frame, 1.0 % over
16.67 ms, 0.65 % over 20 (run115, classic: 10.05, 0.9 %); draws a frame by race 224 / 170 / 195 / 194
against 186 / 129 / 99 / 167, draw_us +14 to +60 %. (run112 was not an enhanced measurement: its draws
are the classic's.) The adaptive detail: 14 loads reset it; its 5 s log lines at pressure 0.85 or more
in 38 of 79. 690 frames over 15.5 ms of work (2.8 %), 142 of them alone within ±8 frames; a notch up
for each, back down after 20 calm frames: a simulation on the run's frame totals (the work's proxy)
gives a mean pressure 0.44 and the scenery at 100 % or less in 13 % of the frames; with the way back
up after 8 calm frames, 5 apart (owner: faster), 0.16 and 5.4 % 🔶 (to measure: frames over 16.67 ms).

## 4z3. The special course's enhanced bench at 350 %, the sky at the draw distance (2026-11-27) ✅ / 🔶

sr2_diag_enh d149ec8a (d0baa76: the sky's Game HLE, `sky_far=2` by default, the distances' default
350 %), the bench the special course (study/special.txt, 16 cars, night), graphics.txt all four at
350 %, the adaptive detail on. Two runs, traces/vita_card_2026-11-27/sp_run2, sp_run3,
sr2_sp_run3.log; their traces equal over every step. No earlier run of this bench to compare with
(the card's run1 of 2026-11-26 is empty), nor one with `sky_far=0`: the sky's own cost is not
separated 🔶 (by construction it adds nothing to the GPU: the same 3 draws, fewer depth writes).

| | run2 | run3 |
|---|---:|---:|
| ms a frame (pre + gate + draw) | 10.36 | 10.35 |
| draw (p95) | 7.49 (12.35) | 7.55 (13.27) |
| core 1 busy, mean (p95) | 6.88 (13.43) | 6.88 (13.69) |
| frames over 16.67 ms | 1.5 % (82) | 1.5 % (81) |
| over 20 ms | 0.34 % | 0.35 % |

Of the 82 slow frames, 19 are the loads (steps 0-1000, the gate 70-540 ms); the race's ~60 are core 0
bound (draw 14-15.5 ms, the render wait 0, core 1 8-21 ms), the most at steps 5250-5750 (32: the
end of the race and the finish). The adaptive detail works hard on this course: its pressure 0.65-0.8
for most of the race (scenery 1.25-1.7, course_lod at its floor 0.8, cars 2.5-3.2 of the game's), so
350 % is reached only at the start; the sky follows it (`sky_far=2`).

**The yoyo** (owner, 2026-11-27: « too much yoyo? »): its 5 s lines swing 0.60 → 0.00 → 0.60 → 0.00
→ 0.95, the scenery held at 80-100 % at the race's end while core 0 averaged 10-11 ms. Of the race's
4 328 frames, 348 (8 %) passed 15.5 ms of work, in bursts (a median 4 frames apart), **222 of them by
core 1** whose spikes the pipeline absorbed (the render wait 0 in the slow frames; 1.5 % of frames
over 16.67 ms). Changed (owner: core 0 only, judged on a window; d3d/detail.c far_adapt): replayed on
run3's core 0 times, 483 → 89 changes, 5 s windows swinging over 0.3 13 → 2, the scenery's mean 141 →
330 %, at 125 % or less 63 → 6 % of frames 🔶 (those times were measured at the lowered detail: at
330 % core 0 works more, so the real pressure will be higher; a console run to measure).

**The window on the console** (runs 4 and 5, the special course, traces equal to run3; run4 962cb8b
core 0 and the window, run5 822a418 with the changes in 8 steps over 32 frames):

| | run3 (before) | run4 | run5 |
|---|---:|---:|---:|
| ms a frame | 10.35 | 11.04 | 10.91 |
| over 16.67 ms | 1.5 % | 5.0 % | 6.6 % |
| over 20 ms | 0.35 % | 0.81 % | 2.04 % |

Worse, and the yoyo stays (run5's 5 s lines 0.00 → 0.65 → 0.20 → 0.80 → 0.00 → 0.50 → ... → 1.00):
at 350 % the special course's core 0 is over budget; the old controller stayed low only through core
1's spikes; the window waits for two slow frames in ten and the eased lowering then spread over 0.5 s.
Next (owner, 2026-11-27): a movement every frame, the lowering 4 times faster than the way back up
(adapt_ease 32, adapt_ease_down 8), the scene list's verdicts a frame late within 2 % of the
distance (so no frame lost to vis_defer). Proposed, not done: a real slow frame (over 16.67 ms) acting
at once; the level that overloaded remembered, the way back up slower near it.

**run6** (8a4a44f: the movement every frame, the verdicts a frame late; traces equal to run3): 10.91 ms
a frame, **7.2 %** over 16.67 ms, 2.3 % over 20; vis_defer kept (3 733 of 4 096 frames deferred,
run3 3 667): the frame late costs nothing. The pressure still swings 0 <-> 0.8 several times a race.
Next (2026-11-27): a frame of core 0 over 16.67 ms lowers at once (4 frames apart at least); the
pressure an overload left remembered 10 s, coming back past it only after 120 frames with the window
under 13.5 ms.

**run7** (be89011: a late frame acting at once, the overload remembered 10 s; traces equal to run3):
9.71 ms a frame, 2.1 % over 16.67 ms, 0.73 % over 20; vis_defer 3 953 of 4 096 frames deferred; the
pressure 0.8-1.0 most of the race (the scenery at its 80 % floor). Its 81 slow race frames: 360 draws
a frame against 184 for the others, 17 450 vertices against 10 187, new frozen meshes in 19 of them;
the 5 frames after such a frame 19.4 ms (90 of 95 over). Without new meshes, by draws a frame: 150-199
9.8 ms (0.2 % over), 200-249 11.2 (2.0 %), 300-349 13.7 (3.7 %), 350-399 18.0 (64 %): ~25 µs of core 0
a draw, the console holding ~300 draws a frame on this course. The slow frames are the detail coming
back, not the freeze alone (TODO « owner requests (2026-11-27) » 4).

## 4z4. The adaptive detail's probes, the draws' brake, the freezes (2026-11-27) ✅ / 🔶

Owner, 2026-11-27 (« P1, P2, P5, M1, M4; not M3 », the per-course memory: it would need every
course measured). **P1**: bench.csv gets the controller's frame (src/hal/work.h `ad_*`: core 0's
work as it measures it, the window's 90th percentile, the pressure, the three settings, its action,
the easing's direction, the draws' budget), the draws by the scene's flow (`dr_course` exe
0x46cfc0's items, `dr_scene` the sorted items and buckets, `dr_other`; scene.c's tags, now set in
every bench build) and `fz_held`. Read by study/tools/adapt_report.py (summary, slow, cost, noise).

**P5, the noise**, on run2 and run3 (the same build d0baa76, the same bench) ✅: 72 and 70 slow race
frames (1.44 / 1.40 %), **46 in both, 50 in one only**; a frame's |A - B| median 0.34 ms, p95 4.20 ms;
21.7 % of the frames drew a different number of draws (the controller took other paths). The share
of slow frames repeats within ~0.05 point; which frames are slow is half noise: a comparison of two
builds judges the share, never single frames.

**run7 through the tool** ✅ (old columns: no ad_*): 104 slow race frames of 5 017 (frames of 30
draws or more, loads apart): 59 with 40 draws or more above the 30 before, 38 without, 6 waiting for
the render thread, 1 freezing new meshes with no more draws. The cost fit on draws alone (frame less
the render wait): 2.95 ms + 16.0 µs a draw + 411 µs a thousand vertices, R² 0.38 (the game's own work
varies; on the console with ad_core0_us and dr_* the fit is to redo).

**M1, the draws' brake** (detail.c far_adapt, `adapt_draws=1`, `adapt_room=95`): the average µs of
core 0 a draw (its whole work over its draws, 1/32 a frame) gives a budget 14.5 ms / that; it is low
far from the limit and exact at it. While a setting comes back, the draws (averaged over 4 frames)
past 95 % of the budget stop it where it is, the step undone in the pressure and kept as an overload
(the 120 calm frames before trying again); no step up while the draws are over 85.5 % of it. Aimed at
run7's slow frames (the detail coming back, 360 draws against 184) 🔶 not yet measured on the console.

**M4, the freezes**: `adapt_fz_late=1`, a late frame that froze new meshes does not lower the detail
by itself (the window still counts it); `fz_new_max` (0 by default: no quota) holds the meshes ready
to freeze past N a frame to the next frames (they stay copied meanwhile: more core 0 work, less core
1). 🔶 on core 0 a held mesh costs a copy more; the run decides.

PC check (build/linux_fast_adapt, FAST GAMEHLE ENHANCED WORK, the special course at 350 %): traces
equal between draw_adapt=0 and draw_adapt=1 with fz_new_max=2 and the bench (traces/ad_sp350_off,
ad_sp350_fz2, 5 672 lines). There the controller moved (software GL), the brake never acted (budget
~711 against ~205 draws), fz_held 1.7 a frame, 3 late frames left to the window.

Console runs to make (sr2_diag_enh, the special course's bench): the defaults twice (the noise of the
new build), then `adapt_draws=0` and `adapt_fz_late=0` (run7's controller), then `fz_new_max=4`;
`adapt_report.py summary|slow|cost` on each.

**The floor after the GO in real time** (owner, 2026-11-27, the release with log=1: « it starts at the
maximum, after the GO it stays at 80 % with room to spare») 🔶: the frame gate (src/hle/exe/gate.c)
runs up to four catch-up steps without drawing when a frame is late, only in a race (GATE_RUNNING,
GATE_CATCHUP: after the GO), between two presents. far_adapt counted them as the frame's work: one
more race step put a frame past 16.67 ms (lowered at once) and the window's 90th percentile over
15.5 ms, so the detail went to its floor and never came back. A lockstep bench never runs them,
which is why runs 2-7 did not show it. Now their time goes to d3d_idle_us like the gate's wait;
the 5 s line counts them (« catch-up steps N »). The work the detail can change is one step and the
draw: when it holds, the smooth pacing runs no catch-up step. To confirm on the console (the release's
sr2.log: the pressure and the catch-up count).

**The pressure held at 1 after the catch-up fix** (the owner's release log, traces/vita_card_2026-11-27/
sr2_release_p1.log) ✅ read / 🔶 cause: in the race no catch-up step, yet « core 0 » 14.3-16.4 ms a
frame for periods of 16.4-16.7 ms and 65-200 µs a draw, while the console's meter showed core 0 rarely
over 80 %. The wall clock less the known waits (the gate's, the render thread's) counted every other
blocked wait of the game's thread as work. far_adapt now judges core 0's CPU time (hal_thread_cpu_us)
less the gate's busy wait, the way up only under 90 % (15.0 ms, `adapt_up_pct`), the course first on
the way up. The 5 s line gives that CPU time beside the wall figure, so the gap (the blocked waits) is
measured on the next run. Not yet run on the console.

**The release's race judged on core 0's CPU time** (the owner's run, traces/vita_card_2026-11-27/
sr2_release_cpu.log, build 7af35ce, 5 s lines of the races, 100 draws or more, period under 17.5 ms) ✅:

| detail (scenery / course / cars) | core 0 CPU, ms a frame | wall less the known waits |
|---|---:|---:|
| 80 / 80-93 / 80 (the floor) | 12.65-13.94 | 13.2-14.7 |
| 80 / 106-156 / 80 | 11.5-13.8 | 12.0-15.4 |
| 99-118 / 154-214 / 80 | 11.35-11.88 | 11.9-12.4 |
| 341-350 / 270-350 / 319-350 | 10.4-11.9 (lighter places) | 11.5-15.8 |

Core 0 works 11-14 ms a frame (70-84 %, what the console's meter shows) whatever the detail: from the
floor to the full 350 % the difference is within the places' own spread, ~1-2 ms at most; the race's
cost is the game's own work (the cars, the logic), not the draws (50-130 µs a draw by the average,
~25 on the lockstep bench). The CPU time and the wall figure now differ by 0.4-0.8 ms in most lines
(3-5 ms at a race's start): the blocked waits were not most of it here. So the pressure sits at
0.85-1.0 because single frames past 16.67 ms (lowered at once) and a window's 90th percentile over
15.0 ms come from the game's own spikes, which a lower detail does not remove: picture lost for nothing.
Changed (owner: « do the correction »): a slow frame (over 16.67 ms) or window (90th percentile over
15.5 ms) lowers the detail only when its draws (the slow frames' mean, for a window) pass by
`adapt_geo` 10 % the draws of the calm frames (under 13.5 ms, averaged over ~64, reset at a load:
unknown, as before, until the first calm frame); else it is the game's own spike (act 8, counted in the
5 s line). The way up is judged on the window's mean (under 90 %, and 13.5 ms near a remembered
overload), no longer its 90th percentile; the way up's brake on 8 frames. 🔶 to run on the console.
And (owner: « make going under 100 % harder »): a lowering takes a setting under the game's own distance
only when the window holds `adapt_below` 5 frames over 16.67 ms of core 0; else it stops at 100 %.

## 4z5. The special course at 150 %, the adaptive detail off, under the hot probe (2026-11-27) ✅ / 🔶

sr2_diag_enh 2b91d168 (--hotprobe --fast-inaccuracy --enhanced --bench, hp_mode 3, 7987691's tree),
the special course's bench; traces/vita_card_2026-11-27/sp_hot8 (bench.csv, hotprobe_run8.txt: the
last run of the card's hotprobe.txt, prof_*.md: probe_cost.py correct --ns 213.7 per part). The trace
equals run7's (5 673 lines).

- The real times (probe_cost.py bench: the frames without the probe): 12.35 ms a frame, **18.6 % over
  16.67 ms**, 87 over 20 ms. Not the release's figure (no LTO, a test at every lifted entry, the probed
  frames' cache traffic next door), but where the slow frames are holds. By steps (all frames): 4-13 %
  slow before step 2000, 22-47 % from 2000 to 5500, **100 % from 5500 (the finish, 20.5 ms)**.
- **Plateaus, not spikes**: the probe's own slow frames (6 ms over the median of the 8 before) number 0
  in every race window: whole parts of the course run at 15-17 ms. adapt_report.py slow: 1 064 of 1 439
  slow frames without more draws than the 30 before, 341 with more, 29 with new frozen meshes, 5
  waiting for the render thread: core 0 bound, the freeze and core 1 not the cause.
- Where core 0's time goes (corrected own time, per probed frame; the natives hold most of it): the
  patcher's draw hook MGameD3D 0x10005170 (d3d_draw behind it) 4.2-5.0 ms for 287-332 draws (~15 µs a
  draw), the largest item; MGameGL 0x1000db40 0.7, 0x1000d440 0.5-0.7, the scene 0x47bed0 0.4-0.5,
  MGameGL 0x1000cd30 0.3; the lifted code ~3.5 ms in all.
- What grows from a light part (steps 1227-1566) to the finish (5261-5622): MGameGL's sphere test
  0x10003e30 0.16 → 1.37 ms with 147 → 178 calls (each call 1.1 → 7.7 µs: more spheres pass the near and
  far test and go on to the planes), the draws +45 a frame (+0.34 ms), the lights' reach 0x1000b520 +0.12,
  the course's collection 0x47b8b0 and the scene 0x47bed0 +0.27; about 3 ms in all.


## 4z6. The draw bench's first run: src/dx6's drawing alone on the console (2026-11-27) ✅

study/vita_drawbench (owner: « très nombreux tests avant de faire quoi que ce soit »): the special
course's race (steps 1250-5665, 4415 frames, PC capture traces/dcap_sp150 at 640x480, 150 %) replayed
by the release enhanced code (sr2_drawbench 7c3dcc31), each call into src/dx6 timed alone, nothing of
the game between them. Results traces/vita_card_2026-11-27/drawbench_run1 (the owner stopped it after
5 of 7 loops: thrash1024 and gap20 not run). **The console's jobs equal the capture's on 4415 of 4415
frames** (pass check): these are the game's own draws, made by the game's own code.
Caveat: the clock's cost was measured 0 (µs steps): each call's time holds ~0.4-0.5 µs of it, ~0.4 ms of
a frame's ~910 calls (render states, transforms, static hints are mostly that).

| a frame (mean over the race) | base (caches warm) | thrash256 (256 KB touched before each draw) |
|---|--:|--:|
| core 0 in src/dx6 | 2.04 ms (p90 3.04) | 4.08 ms (p90 6.01) |
| d3d_draw | 1.25 ms (6.6 µs a draw) | 2.93 ms (15.5 µs a draw) |
| … frozen, the header alone (154 a frame) | 6.0 µs a draw, 0.93 ms | 14.2 µs, 2.18 ms |
| … copied (18 a frame, 44 vertices) | 10.3 µs | 23.7 µs |
| … lit, copied (17 a frame, 22 vertices) | 8.2 µs | 19.1 µs |
| d3d_defer_light (68 a frame) | 4.5 µs a call, 0.31 ms | 7.4 µs, 0.50 ms |
| transforms + render states + static hints (~590 calls) | 0.40 ms | 0.51 ms |
| the finish (steps 5500+, 266 draws) | 2.84 ms | 5.59 ms |

Reading: **d3d_draw's cost in the game is its cache misses**, not its arithmetic. Warm, a frozen draw
(a 32-byte record sent) costs 6 µs; with the game's work in between (thrash256) 14 µs, and a draw 15.5
µs: the hot probe's ~15 µs a draw in the race (§4z5). The frozen draws are 82 % of the draws and 74 %
of d3d_draw's time: the lever is what a frozen draw touches (the freeze's tables, fz_tab 65 536
entries, its entry, the record's compares and blocks, the state's build), not the copies. 🔶 Not yet
split by step: next in the bench (its own loops, no game change).

## 4z7. The draw bench, run 2: what a cold draw misses (2026-11-27) ✅ / 🔶

sr2_drawbench dfd6829f on the 500-frame capture traces/dcap_mid (steps 3300-3800, 206 draws a frame);
results traces/vita_card_2026-11-27/drawbench_run2. Jobs equal to the capture's on 500 of 500 frames.
The clock's cost now measured (389 ns a read) and taken off each call. « Cold »: the draw right after
256 KB touched (one draw in 8); warm=X: after the thrash, X touched again outside the clock.

| µs a draw | warm caches | cold | cold, state warmed | cold, freeze slots warmed | cold, vertices warmed | cold, all three | thrash 64 KB | thrash 1 MB |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| frozen (header alone; 88 % of draws) | 5.5 | 13.3 | 11.6 | 11.7 | 13.3 | 10.5 | 10.5 | 19.6 |
| copied (44 vertices) | 10.8 | 23.4 | 21.6 | 22.1 | 17.9 | 15.7 | 18.8 | 31.1 |
| lit, copied (90 vertices) | 22.8 | 45.5 | 43.8 | 46.1 | 43.0 | 41.5 | 34.9 | 59.8 |

Per frame warm: core 0 in src/dx6 1.98 ms (d3d_draw 1.31, the deferred lighting's 80 calls 0.32,
transforms 0.13, render states 0.07, static hints 0.07).
Reading:
1. A frozen draw sends a 32-byte record, yet a mere 64 KB touched before it (the L1 data cache twice
   over, the L2 left mostly as it was) takes it from 5.5 to 10.5 µs: it touches on the order of a
   hundred data lines from all over (its job's static, the state's build and compares, the render
   states, the record's last blocks, the guest's viewport and texture structures, the freeze's
   entry, pages, fade slot, dirty mark, prefetch sequence, each option's own static).
2. Warming the parts named gives back 2.8 of the 7.8 µs a cold frozen draw loses (state 1.7, freeze
   slots 1.6: each alone, overlapping). The rest is what was not named: 🔶 the job's static and the
   command list's lines, the stack's state build, the option statics, and the code (L2 evicted).
3. The game sits between 256 KB and 1 MB (the hot probe's ~15 µs a draw). 🔶 Lever: a frozen draw
   whose data fits in a few lines (one compact block for its hot state, its freeze entry holding what
   it needs, no state built when it equals the last), checked in the bench by the jobs' fingerprints
   (exact by construction or refused). At ~230 frozen draws in a heavy frame, every µs saved a cold
   frozen draw is ~0.23 ms.

## 4z8. The draw bench, run 3: the prefetch and the state's memo do not pay (2026-11-27) ✅

sr2_drawbench 5db596bd, traces/dcap_mid, results traces/vita_card_2026-11-27/drawbench_run3. Jobs equal
to the capture's with both variants on (500 of 500 frames, on the console). Noise: the same pass at the
start and the end, 1 896 / 1 900 µs a frame (0.2 %).

| pass | core 0 in src/dx6 a frame | d3d_draw a draw | frozen | copied | frozen, cold (256 KB) | frozen, cold (1 MB) |
|---|--:|--:|--:|--:|--:|--:|
| as it is | 1 896 µs | 5.87 µs | 5.09 | 9.93 | 13.42 | 20.83 |
| V1 the draw's lines prefetched at its start | 2 001 (+5.5 %) | 6.32 | 5.54 | 10.39 | 13.12 | – |
| V2 the state's memo (81 % of draws) | 1 868 (−1.5 %) | 5.71 | 4.89 | 10.01 | 13.03 | – |
| both | 1 959 (+3.3 %) | 6.14 | 5.32 | 10.54 | 13.08 | 20.44 |

Reading: the prefetch costs more than it hides (about 25 PLD a draw; the Cortex-A9 overlaps few
misses: warming the same lines by hand gave back 2.8 µs in run 2, prefetching them 0.3); the state's
memo saves ~0.2 µs a draw (the state's build is not where a cold draw loses its time). Neither kept.
What a cold frozen draw loses (~8 µs) is still mostly in what was not named (run 2: ~5 µs): its job's
static, the command list, the option statics, the code. Bound: src/dx6 is 2.7-2.8 ms of a 206-draw
frame cold, ~4.5 ms at 300 draws in the game: halving d3d_draw is ~1.5-2 ms at best.

## 4z9. The draw bench, run 4: a cold draw waits on its data, not its code (2026-11-27) ✅ / 🔶

sr2_drawbench 651f835e, traces/dcap_mid, results traces/vita_card_2026-11-27/drawbench_run4. Before one
draw in 8: 256 KB of data touched (« data »), or db_icode run (« code »: 141 KB of straight Thumb code,
a 64-byte array its only data: the instruction cache and part of the L2 emptied of d3d_draw's code),
or both; « + warm »: then d3d_draw's known data touched again (warm=11: src/dx6's state, the freeze's
slots, the vertices). Noise this run: the same pass at the start and the end, 1 974 / 2 017 µs a frame (2 %).

| µs a draw, the draw right after | frozen | copied | lit |
|---|--:|--:|--:|
| nothing (warm caches) | 5.5 | 9.9 | 22.8 |
| code emptied | 7.1 | 13.4 | 24.4 |
| data emptied | 14.1 | 23.7 | 45.6 |
| both | 17.3 | 27.2 | 50.9 |
| data emptied + its known data warmed | 11.3 | 16.0 | 40.7 |
| both + its known data warmed | 15.1 | 20.7 | 44.2 |

Reading: of what a cold frozen draw loses in the game (~12 µs here with both, ~10 in the game: the
hot probe's ~15 against 5.5 warm), **~75 % is data, ~25 % code** (+1.6 µs code alone, +8.6 data
alone; together +11.8: they add). Of the data, the parts named so far (state, freeze slots) are ~2.8
µs; **~6 µs of data misses are still unnamed** (🔶 the job's static draw_job and its lightset, the
command list's lines, gfx_thread's statics, the option statics, the stack's hal_draw_state). The
code's share is the length of the path (draw_body, fz_decide, rec_put, the hal job calls): a
frozen draw runs all of it to send 32 bytes. Next: TODO.md « NEXT — the draw bench ».

## 4z20. The draw bench on race 4's heavy views: core 1 is the wall (2026-12-03) ✅ / 🔶

Capture traces/dcap_r4 (champ10_1 steps 18 400-18 600 at 150 %, 157 frames, 162 d3d_draw and 28 course
nodes a frame; format 2: the course's job and kept draws now captured, study/vita_drawbench/README.md).
Console runs: traces/vita_card_2026-12-03/drawbench_r4 (sr2_drawbench 2fb8c519) and drawbench_r4b
(2e7e2fab: paced passes, core 1 split). Jobs equal to the capture's on 137 of 157 frames (the others the
capture's first ~35, the same at every run, on the PC too).

**Core 0 in src/dx6, a frame**: 2.7 ms warm, 3.6 cold (256 KB before one draw in 8), 3.9 cold (1 MB); a
d3d_draw 10.3 / 14.5 / 16.0 µs. By kind at 1 MB: lit copied 24 a frame, 0.80 ms (33 µs each, the heaviest);
frozen 64, 0.69 ms; frozen + fade 42, 0.47 ms; copied 27, 0.48 ms; the deferred lighting 0.6 ms. The game's
draw phase there is ~13 ms (run144): src/dx6 is ~30 % of it; a short path for the draws gains ~1 ms at best.

**Core 1** (the lists less the present's swaps; run 1's figures held the swap, 5.4 ms unpaced: wrong, fixed),
frames paced at 16 667 µs: 9.6 ms a frame mean (p50 9.8, p90 12.6) with core 0 idle; **12.7 ms (p50 13.2, p90
16.1) with core 0 touching 1 MB before one draw in 8** (the shared L2: the game's own work slows core 1). Its
split (that cold paced pass): draw_run 10.3 ms for 161.7 draws (**~64 µs a draw**), course_run 1.6 ms (28
draws), light_job 0.17, clear 0.1, the swap 0.37. So a draw costs ~4 times more on core 1 than on core 0, and
core 1 is near 16.67 ms on these views before the game's extra (fades: run144's 17.7 ms at 18 440-18 570,
its swap included). The lever is core 1's per-draw cost (draw_exec: our code, vitaGL's state calls, its draw
call): not split yet (TODO 1b).
Bench clock: hal_bench_ns widened a 32-bit counter with statics two threads shared; the split's core-1 reads
made it count false wraps (+2^32 µs: the absurd means of passes split and paced_split; their medians and the
cold pass are clean). Now sceKernelGetProcessTimeWide (package dcb4f8be, built, not run).

## 4z10. course_bake on the console: slower (2026-11-28) ✅ / ❓

sr2_diag_enh 4ae52e78 (09b53a2: 0x485210 native, course_bake), the special course's enhanced bench
(150 %), options.txt `course_bake=1` (run9) then `course_bake=0` (run10); traces/vita_card_2026-11-28/
sp_bake1, sp_bake0. **Traces equal.** Steps over 100:

| | course_bake=1 | course_bake=0 |
|---|--:|--:|
| ms a frame (pre + gate + draw) | 11.82 | 11.48 |
| frames over 16.67 ms | 559 (10.07 %) | 372 (6.70 %) |
| p90 / p99 | 16.68 / 20.61 | 16.18 / 19.81 |
| draw / gate | 8.88 / 2.37 | 8.64 / 2.27 |
| core 1 busy | 9.13 | 9.03 |

The work counters are the same in both (216.6 draws a frame, 170.4 frozen, the list's bytes 111 624): the
skip's replay sends the same records. +0.34 ms a frame (+3 %), as the replay of 2026-11-16 (+2 %, run64).
Which part costs ❓: run9's sr2.log was overwritten by run10's; the next run is `run_vbo=1` alone.
🔶 The lead: scene_skip's record table (16 384 items of ~0.4 KB: ~6.5 MB) and its per-draw checks are
cold lines on the console too, as d3d_draw's were (§4z7): skipping mesh_draw and d3d_draw does not pay
when what replaces them touches as many lines.

**Why it is slower ✅ (the same day, the analysis package sr2_diag_enh 5e63e115: --hotprobe --enhanced
--bench, B, the new columns; three runs of the special course, traces equal; traces/vita_card_2026-11-28/
hp_runvbo (run11), hp_bake1 (run12), hp_base (run13); each run's part of hotprobe.txt split out,
prof_run12.txt, prof_run13.txt; probe_cost.py bench for the real times):**

| | run13: neither | run11: run_vbo | run12: scene_skip + run_vbo |
|---|--:|--:|--:|
| ms a frame (the frames without the probe) | 11.95 | 12.06 | 12.37 |
| frames over 16.67 ms | 16.2 % | 17.2 % | 21.1 % |
| core 1 busy | 9.08 | 9.17 | 9.14 |

- **run_vbo**: 6 merged runs a frame from buffers, 6.2 not (50 %; the PC's arcade_v2 74 %): the special
  course at 150 % changes its runs often (4 579 made, 13 820 given up); making them 0.04 ms a frame of core
  1. +0.10 ms, within the placement noise: no gain here; kept apart, not in course_bake.
- **scene_skip** (128 items tried a frame, 77 sent, **51 captured again every frame**), own time a frame,
  run12 less run13: d3d_draw (n:MGameD3D 0x10005170) **−0.87**, mesh_draw (0x1000db40, 0x1000d440) **−0.39**;
  0x46cfc0's own (the skip's code: the two hashed tables of ~5 and ~6 MB, the capture, the checks a draw)
  **+1.06**, i.e. 8.3 µs an item; the calls kept an item, now colder: 0x4810b0 +0.08, 0x1000b520 +0.10,
  0x10005dd0 +0.06; the lifted code under the gate +0.36 (the tables evicting the game's lines). The skip
  works; its bookkeeping costs more than it spares.

**The compact cache** (`scene_cache`, course_bake's part since then; src/hle/exe/objects.c sc_*, src/dx6/
d3d/skip.c d3d_kept_*): one ~100-byte record an item through a table of 8-byte slots; the freeze's checks
once a generation (freeze.c fz_gen, raised by the events that can make a kept draw wrong; the render
thread's marks apart); the words tested without the draw's own outputs (2, 3, 11) and, loosely, without 9,
10, 20, 21 (the item before's, varying with 0x47bed0's sort by material); an item failing three times not
captured for 64 frames. PC (traces/cw2_*): the special course at 150 % 73 % of items sent (52 % before the
loose test); `scene_cache_verify=1` (every match drawn and compared with its record) arcade_v2 524 288
matches, 0 differ. The generation first moved every frame (a refilled buffer marked mobile again at each
draw): now only on a change. The console: next.

**The compact cache on the console ✅ (sr2_diag_enh cc03270d, --diagnostics --enhanced --bench, the special
course at 150 %; options.txt scene_cache=1 (run14) then 0 (run15), run_vbo 0; traces/vita_card_2026-11-28/
sc_cache1, sc_cache0). Traces equal.** 128.4 items tried a frame, 105.3 sent from their record (82 %), 0.3
captured again, 559 checks in the whole run (the generation hardly moves).

| | scene_cache=1 | scene_cache=0 |
|---|--:|--:|
| ms a frame | **11.22** | 11.47 |
| frames over 16.67 ms | **213 (3.84 %)** | 343 (6.18 %) |
| p50 / p90 / p99 | 11.60 / 15.59 / 19.41 | 11.96 / 16.10 / 19.79 |
| steps 2000-3500 | 11.42 ms, 1.5 % slow | 11.72, 2.7 % |
| steps 3500-5500 | 12.62, 7.0 % | 13.04, 10.4 % |
| the finish (5500+) | **16.70, 18.6 %** | 17.20, 44.8 % |

−0.25 ms a frame, −0.4 to −0.5 in the dense parts, the slow frames −38 % (the finish's 44.8 → 18.6 %); the
light part (steps 100-2000) the same. course_bake now means scene_cache alone; run_vbo apart, off.
PC (build/linux_fast_cache2; traces/cl_*, clv*_*): `course_bake=1` probe, menus, arcade, arcade_v2, SALU,
champ10_1 traces and shots = cn_*, gate 1 24/24, the special course at 150 % = without; `scene_cache_verify=1`
0 differ over arcade (524 288 matches), arcade_v2, the special course, champ10_1 (the first champ10_1 run's
518 « differ » were the verify's own: it compared before the generation's check, on fades in progress).

**champ10_1 (the same package cc03270d, the bench switched to champ10_1; run118 scene_cache=1, run119 0;
traces/vita_card_2026-11-28/ch_cache1, ch_cache0). Traces equal. No gain:** 12.66 against 12.64 ms a frame,
over 16.67 ms 8.6 against 8.2 % (race 1 12.40 / 12.38, Riviera 14.35 / 14.20, the podium 13.45 / 13.48).
Why (sr2.log): 110 items tried a frame, 62 sent (56 %), and **978 944 checks for 1 048 576 sends**: the
freeze's generation moved 876 349 times, all but ~150 of them by fades (a faded mesh faded again raised
fz_gen, which every record shares), so nearly every send paid the per-draw checks again; 41 % of items not
kept (lit, or a fade handed over: fz_mode 5). Since: a faded mesh faded again no longer raises fz_gen (only a
mesh newly faded does); a kept draw of a faded mesh compares its own colour generation at the send. To
measure, with the lit items in the cache.

**champ10_1 with the cache's lit items and the fades' fix (sr2_diag_enh 57816c60; run120 scene_cache=1, run121 0;
traces/vita_card_2026-11-28/ch2_cache1, ch2_cache0). Traces equal.** Checks 978 944 → 61 102 (the generation
moved 3 708 times in the championship, 3 535 of them a mesh newly faded). 12.45 against 12.51 ms a frame, but
over 16.67 ms **8.2 against 7.6 %**: race 1 (the jungle, its light change) 9.1 against 7.2 %, race 2 4.1 / 3.6,
snow 0.5 / 0.6, Riviera 10.5 / 10.3, the podium 25.0 / 25.7. A slight loss on the slow frames, mostly where
the fades are: scene_cache stays off by default (the owner judges by the slow frames).

## 4z11. The plan's 0-2 on the console: faster (2026-11-28, night) ✅

sr2_diag_enh 7d33e7fb (58188ec), champ10_1's bench; run122 the defaults (the freeze's shortcut `fz_short`,
`vis_trust`, `grid_fast`, `defer_texgen` on), run123 the four off; traces/vita_card_2026-11-28/p012_on, p012_off.
**Traces equal.**

| | on | off |
|---|--:|--:|
| ms a frame | **12.47** | 12.66 |
| frames over 16.67 ms | **1 828 (7.58 %)** | 1 995 (8.27 %) |
| over 20 ms | 261 | 282 |
| p90 / p99 | 16.00 / 20.39 | 16.23 / 20.57 |
| core 1 busy | 10.88 | 11.09 |
| race 1 / 2 / snow / Riviera / podium, over 16.67 ms | 7.2 / 3.6 / 0.5 / 10.2 / 26.1 % | 8.5 / 3.7 / 0.8 / 11.1 / 26.8 % |

−0.20 ms a frame, the slow frames −8 %, every race better (the snow −0.44 ms a frame). Not separated
between the four (owner: fewer console runs).

## 4z12. 4a (`course_native`) on champ10_1: the mean down, the slow frames up (2026-11-28, night) ✅

sr2_diag_enh 39dc6f0b (62829f2), run124 `scene_cache=1 course_native=1`, run125 both 0; traces/vita_card_2026-11-28/
cn4a_on, cn4a_off. Traces equal; 1 525 356 nodes drawn natively, none lost. **12.14 against 12.51 ms a frame**
(every race −0.3 to −0.6 ms), but over 16.67 ms 8.2 against 7.9 % (race 1 10.0 / 8.0, race 2 4.6 / 3.6, Riviera
10.8 / 10.6; the podium 22.1 / 26.3). The 266 frames slow with it and not without: 168 items tried a frame, 0.5
sent (the light changes' fades: nothing can be kept), core 1 at 18 ms (render wait 0.26 against 0.02 ms):
the cache's bookkeeping (~0.5 ms) where it serves nothing. Since: a frame sending less than one item in 8
turns the cache off for 16 frames; a failing item is left before any hash (PC: champ10_1 2 928 frames off,
the same traces and shots, traces/cne_*). To measure again.

**With the cache's futility gate (sr2_diag_enh bed699a0, 587e5dc; run126 `scene_cache=1 course_native=1`;
traces/vita_card_2026-11-28/cn4a2_on; the owner made no B run: compared with run125, the same code when the
options are 0, another placement).** Trace equal. **12.09 ms a frame (−0.42), over 16.67 ms 1 815 (7.53 %)
against 1 908 (7.91 %)**, over 20 ms 273 / 270, p90 16.04 / 16.11; race 1 11.84 ms 8.5 % / 12.28 8.0 %, race 2
10.61 3.9 % / 11.29 3.6 %, snow 11.36 0.4 % / 11.78 0.5 %, Riviera 13.92 10.2 % / 14.18 10.6 %, the podium
13.28 21.8 % / 13.37 26.3 %. The cache off 2 768 frames (the fades). The slow frames' −5 % is of the order
of the placement's noise; the mean's −0.42 ms is not.

## 4z13. 4b + 4c (the course's job, the course's arena) on champ10_1 (2026-11-29) ✅

sr2_diag_enh fae37980 (6a9652e), run127, defaults (`scene_cache=1 course_native=1 course_vbo=1`);
traces/vita_card_2026-11-28/cn4bc_on; no B run (owner): compared with run126 (4a) and run125 (all off).
Trace equal. **11.72 ms a frame (4a 12.09, off 12.51), over 16.67 ms 1 581 = 6.56 % (4a 7.53, off 7.91)**,
over 20 ms 257 (273, 270), p90 15.72; draw 7.86 ms (8.16), core 1 busy 10.47 ms (10.92). Each race −0.25 to
−0.50 ms against 4a; Riviera's slow frames 8.1 % (10.2), the podium 18.5 % (21.8). The arena: 9 264 meshes
put (13.4 MB over the stages), **119 518 draws not put: a stage filled its 2 buffers** (`course_kb` 8192);
a larger arena is the next thing to try.

**`course_kb=16384`** (run128, the same package; traces/vita_card_2026-11-28/cn4bc_kb16): no stage full, 11.73
ms a frame, slow 6.82 % (8192: 11.72, 6.56 %): the same within the noise. The default made 16384 all the same
(owner, 2026-11-29: no stage left out).

## 4z14. Idea A, the static lit meshes' colours baked: measured, not worth it (2026-11-29) ✅

The owner asked for another way to program the lighting (lighting.md, lights.md). Where it stands: the
lights re-added every frame (0x1000b330, ~75 a Riviera frame), chosen per item (0x1000b520), each lit loop
(0x1000cce0 / cd30) copies its vertices unlit and snapshots the inputs, the GPU lights them (≤ 32 point lights)
or core 1's CPU (kinds 6, 7): core 0 ~2 % of Riviera's time (run111: b330 0.34, cce0 0.44, cd30 0.57, d870
0.56 %), core 1's « light » ~0.1 ms. ~50 lit loops a frame, ~2 800 vertices (champ10_1).
A study counter in cce0_defer (`lit_stat`, removed; PC fast, whole runs, traces/ls_*, ls3_*): a mesh's
inputs (the snapshot, the lights but their weights) equal at its next draw:

| | champ10_1 | arcade_v2 |
|---|--:|--:|
| lit loops (vertices) | 1 196 032 (68.3 M) | 622 592 (48.2 M) |
| with point lights | 343 890 | 279 073 |
| the same inputs, bit for bit | 434 001 (15.1 M vertices, 22 %) | 26 246 (1.9 M, 4 %) |
| no point light, the direction rounded to 1/4096 | 578 592 (22.1 M, 32 %) | 72 840 (8.2 M, 17 %) |
| cars' bodies (cd30), the same | 355 of 38 469 | 189 of 64 921 |

The light's direction in the mesh's space changes from draw to draw (the camera's matrix), so a baked copy
would serve ~900 vertices a champ10_1 frame, under 0.1 ms of core 0 and core 1 together: not built.
B (the lights once a frame on the GPU) and C (the lamps kept between frames) stay ≤ 0.1 ms each 🔶.

## 4z15. F1 (`fade_gpu`) + `fade_lit_step` on champ10_1 (2026-11-29) ✅

sr2_diag_enh acaefcc1 (51ef509), run129, defaults; traces/vita_card_2026-11-28/fade_f1; no B run: against
run127 (cn4bc_on). Trace equal. Whole run **11.87 ms a frame (11.72), over 16.67 ms 6.10 % (6.56), over 20 ms
219 (257), core 1 9.68 ms busy (10.47)**. Split by run127's fading frames (fades > 0):

| | F1 fading | before | F1 other | before |
|---|--:|--:|--:|--:|
| race 1 ms / slow / core 1 / vertices converted | 14.63 / 10.5 % / 12.0 / 2 056 | 14.60 / 21.0 % / 15.7 / 9 839 | 9.73 / 0.7 % / 6.9 | 9.85 / 0.7 % / 7.3 |
| race 2 | 11.82 / 4.6 % / 9.6 / 1 473 | 12.39 / 13.4 % / 13.0 / 6 964 | 9.62 / 0.2 % | 9.47 / 0.2 % |
| snow | 13.17 / 0.3 % / 12.1 | 13.06 / 0.3 % / 13.3 | 11.03 / 0.4 % | 10.74 / 0.3 % |
| Riviera | 14.99 / 22.7 % / 11.8 | 14.82 / 19.0 % / 12.6 | 13.44 / 7.2 % | 13.10 / 5.6 % |
| podium | 17.91 / 56.0 % | 17.43 / 49.2 % | 11.95 / 11.2 % | 11.49 / 6.7 % |

What it says: in the fades core 1's reconversions are gone (race 1 9 839 → 2 056 vertices a frame, core 1
15.7 → 12.0 ms) and race 1's slow frames halve (21.0 → 10.5 %); their mean stays at 14.6 ms: **core 0 now
bounds them** (the faded items out of the cache and the native path: F2). The frames without a fade are
+0.1 to +0.5 ms on snow, Riviera and the podium, which F1 does not touch on core 0: placement 🔶 (§4r, the
layout not regenerated since 4a).

## 4z16. F2 (faded course nodes native) on champ10_1 (2026-11-29) ✅

sr2_diag_enh e272d745 (c8fb320), run130, defaults; traces/vita_card_2026-11-28/fade_f2; against run129 (F1)
and run127 (before the fades' work). Trace equal; 1 737 755 nodes native (1 526 427), none lost. **11.69 ms a
frame (F1 11.87, before 11.72), over 16.67 ms 4.47 % (6.10, 6.56), over 20 ms 188 (219, 257)**. The fading
frames (run127's): race 1 13.01 ms 2.8 % (F1 14.63 10.5 %, before 14.60 21.0 %), 126 items native or cached
a frame (23); race 2 11.22 0.4 % (11.82 4.6 %, 12.39 13.4 %); snow 12.75 (13.17); Riviera 14.74 17.4 %
(14.99 22.7 %, 14.82 19.0 %); the podium 17.25 50.0 % (17.91 56.0 %). Frames without a fade as F1's.
Kept on by default.

## 4z17. The frozen meshes' boxes, the draw limit, the snow on core 2 (2026-11-30) ✅ (boxes and limit removed that night)

Owner's three points of 2026-11-30 (src/dx6/d3d/cull.c and occ.c, removed that night as slower, src/hle/exe/weather.c; the adaptive detail
of §4z3-§4z4 removed the same day).

**What was there.** The owner's PC measurements of 2026-11-29 (traces/cullstat4, occstat1): in the
frames of 200 draws or more, 50.7 of 246.7 draws entirely outside the clip volume (47.1 by a side
plane), most of them frozen (the frozen class: 13-24 % outside, mostly past the far plane); by flow
over champ10_1: the course's nodes 9.2 %, the buckets 9.4 %, outside the scene pass 12.2 % (the
podium's 42 062 of 217 728). Hidden by other geometry (GL occlusion queries): 16.1 % of the opaque 3D
draws, 3.6 % of all draws, ~0.22 ms of d3d_draw a frame.

**vis_box** (exact, every fast build): each frozen mesh's box made at its freeze, tested at every
later draw (d3d_draw, the scenery cache, the course's job) against the six planes of the render's
clip volume. PC, build/linux_cull (FAST=1 GAMEHLE=1), wx_c2=0: probe, menus, arcade, arcade_v2, SALU,
champ10_1 traces **and every shot** equal to ff2_* (traces/bx_*_nowx, bx_probe2, bx_menus2, bx_arcade,
bx_salu); gate 1 by SALU's equal trace. champ10_1: 1 956 941 frozen draws tested, **176 612 outside
(9.0 %, 7.7 a frame)**, none drawn. Console: to measure (cl_out column).

**draw_limit / draw_max** (picture only, Enhanced): the default 250 from run130 (fade_f2, champ10_1,
the draws column counted before the box test): race frames over 250 draws 43.1 %, holding 884 of the
1 050 slow frames (8.8 % slow against 1.2 % under 250); a cap of 300 would hold 61 %, 200 99 % but
cut 68 % of the frames. PC at draw_max 150 (a stress, not 100 %'s distances): 122 191 draws left out
over 22 800 frames, a cut in 19 842; s3000 differs from ff2 by 196 pixels (far scenery). The console
decides the default (TODO.md item 0).

**wx_c2** (snow and rain, RNG changed): champ10_1's trace parts at step 11 552, the RNG only (its
cars equal there); every scenario ends at the same frame; 8 192 updates, 4 waited for at a read, 0 run
on core 0. arcade and arcade_v2 part likewise (their weather). Gain on core 0 🔶: exe 0x453d20's two
kernels, ~0.08 ms own a frame in run41's probe where it snows or rains.

**The hidden draws at Enhanced 150 %** (2026-11-30, PC, build/linux_fast_occ, champ10_1 with draw_far,
course_lod, lod_far, view_far 150 and obj_view 1; traces/oc150_champ10_1, against the owner's 100 %
run traces/occstat1; occstat's draws are unmerged and count the 2D): draws wholly hidden behind other
geometry (rasterised, no fragment kept) — race frames of 200 draws or more **66.2 a frame, 27.4 %**
(100 %: 28.7, 13.1 %); 250-300 draws 83.8 a frame, 30.4 %; every race frame 43.0, 23.9 % (12.7 %);
the podium 4 %. At cullstat's ~19 us a draw, ~1.0 ms (200-250) to ~1.6 ms (250-300) of d3d_draw a
heavy frame on the console 🔶, the render thread's share on top. What a test made a frame early with a
margin would keep of it: not measured.

**The console's runs of c83f214** (2026-11-30, sr2_diag_enh 1df00b53, champ10_1, enhanced 150 %;
traces/vita_card_2026-11-30/run133-137): A all off 11.32 ms, 3.2 % over 16.67 ms; E all on 11.57, 3.7 %;
B vis_box 11.63, 4.0 % (traces equal to A: exact; 36 draws a frame left out, core 1 9.64 → 8.59 ms, core 0's
draw phase 7.56 → 7.87 ms); C wx_c2 within the noise (10.50 against 10.44 before the RNG parts, 12.29
against 12.27 after); D vis_box + draw_limit 250 11.72, 4.1 % (10 more draws out, core 1 8.31 ms). **The
box tested on core 0 cost ~1.7 us a frozen draw, more than core 1 gained**: everything moved to core 2.

**The verdicts on core 2** (PC, build/linux_cull, the study scenario champ_occ_shots: 211 shots;
traces/oq5_*): core 0 reads a table and notes the draw; core 2's job (80 x 60 depth of the opaque frozen
draws, the boxes, the limit) 0.06 ms a frame without vis_occ, 0.51 ms with it (PC, its own thread
time; 3 900 triangles a job). 100 %, vis_box: 4.4 % of the frozen draws left out (the exact test on
core 0: 8.9 %), every shot equal. Enhanced 150 %, all on: 148 590 draws hidden over the run, 4 shots
of 211 differ by 7-141 px. Wrong turns: one mesh's instances (trees) told apart by rank only took one
another's verdicts (a whole tree missing in 2 shots): the place check; the far plane's margin on z / w
kept almost nothing out (1.4 %): in linear w. One run diverged at step 21 022 (the RNG): question #30's
known flake, not the culling (its other runs equal).

## 4z18. The game's sphere tests replaced by core 2's verdicts, site 1: the scene list (2026-11-30) ✅

Owner after run141-142 (TODO item 0): the verdicts applied where the game tests its spheres, core 2
trusted, no per-object check on core 0. **Run142 A3 against E3** first: with core 0's path unchanged its
gate took +0.33 ms when core 2's job grew 1.15 → 4.71 ms a frame: core 2's memory traffic slows core 0
(shared L2 / bus 🔶). So each new core-2 job is judged by its own ms and by the gate, not only by its
verdicts.

**Site 1, the scene list** (exe 0x452570 → e30_defer: 2 000 entries on champ10_1, the cars' wheel marks):
before, core 0 walked every entry each frame (its model and x compared with the snapshot, the snapshot's
16 bytes copied for core 2's next job, the table word written: ~2 000 entries, ~90 KB of memory a frame,
0.54-0.96 ms with the tail walk in §4o). Now (`vis_direct`, MGameGL/cull.md): core 2 reads the list
itself and hands back the table's words; core 0 makes one check a frame, copies 4 x n bytes (8 KB) and
tests exactly the entries the list gained and those exe 0x4527c0 rewrote (its notice: 0.8 a frame on
champ10_1, 0.3 on arcade). Core 2's job reads the list (48 KB) where it read the snapshot (40 KB): about
the same traffic. PC checks: 0 verdicts missed over four scenarios, traces and shots equal (cull.md).
**Console** ✅ (sr2_diag_enh d261a08d, commit 11cda78, champ10_1, enhanced, everything else off as A3;
traces/vita_card_2026-11-30/run143_A4_vdx0, run144_V4_vdx1; traces equal over every step):

| run | vis_direct | pre | gate | draw | total ms | over 16.67 ms | over 20 ms | p99 |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| run143 A4 | 0 | 0.54 | 3.23 | 7.71 | 11.48 | 3.8 % | 0.71 % | 18.90 |
| run144 V4 | 1 | 0.53 | 3.23 | 7.29 | 11.04 | **2.1 %** | 0.70 % | 18.20 |

−0.43 ms a frame, all in the draw phase (where 0x452570 runs); the gate unchanged, so core 2's job
reading the list costs core 0 nothing measurable through the shared memory (it read a snapshot of the
same size before). More than the 0.2-0.4 ms expected. A4 equals A3 (11.49): the build is the same.

**Site 2 measured first (2026-11-30 night, PC): whole sections are almost never hidden** ✅. A study option
(sec_occ_study, not kept; its patch: study/patches/sec_occ_study.patch) tested each section the game's sphere test
keeps (exe 0x47b8b0, 0x47bb00) against vis_occ's published depth (80 x 60, a course draw's world x vp of the
same frame; the bounding cube, 2 texels and 6 % of w of margin). build/linux_vd, wx_c2=0, traces/so_*:

| run | sections kept a frame | across the eye | wholly hidden |
|---|--:|--:|--:|
| champ10_1 100 % | 10.5 | 5.6 | 0.02 a frame (422 of 239 007) |
| arcade 100 % | 8.7 | 3.2 | 0.03 (444 of 125 449) |
| champ10_1 Enhanced 150 % | 18.6 | 7.2 | 0.13 (2 976 of 424 089) |

(47, 13 and 227 landed off the screen by that matrix: the projection holds.) The sections are large
and the camera is in or next to half of them, and the coarse depth hides what is small and far: a hidden
test at the section level gains nothing. At the draw level vis_occ finds 2 (100 %) to 6.6 (150 %) hidden
meshes a frame on the PC, 1.6 on the console (run141).

**The « under one pixel » test, measured and dropped (2026-11-30 night, PC)** ✅. Owner: fewer draws on core 0,
no division. Of the spheres the game's tests keep (px_study, traces/pxs_*: r 320 < T z b, b the right plane's
slope, 640-wide picture): the single objects (0x10003e30) 10-11 % under 1 px (champ10_1 100 % and 150 %, arcade
150 %), the course's sections and nodes 0.03 %. Applied to the objects (px_min=10, traces/px1_*): traces
identical on the six scenarios, 6.3 % of champ10_1's object tests left out, but 7 shots of 39 differ, two of
them by ~1 000 px: a photographer on the road near the camera (arcade s11000) and the lamp posts
(arcade_v2 s18000) gone. Their callers pass a radius far smaller than the object (a point-like test, the
model drawn around it), so the sphere's size on the screen says nothing of the object's. Not kept.

## 4z19. Where the slow frames are now (run144, 2026-11-30 night) ✅

run144 (champ10_1, enhanced bench, vis_direct, the culling at d3d_draw off): 23 896 race frames, 484 over
16.67 ms (2.0 %). **Race 4 (steps 16 495-23 211) holds ~90 % of them**; races 1-3 almost none (race 1's
start, steps 2 000-2 500: 31). By what dominates the frame (bench.csv, frames without diag):

| kind | frames | mean ms | gate | draw | wait | draws | fades | where |
|---|--:|--:|--:|--:|--:|--:|--:|---|
| two game steps in one frame (gate > 8 ms) | 149 | 107.6 (a few 50-100 ms spikes) | 93 / 12 typical | 14.0 | 17 | 254 | 45 | race 4: 18 450-18 560, 20 500-21 000 |
| one heavy step (gate 4-8 ms) | 115 | 18.0 | 4.4 | 13.0 | 0.0 | 301 | 51 | race 4: 18 000, 19 500 |
| the draw (core 0) | 219 | 17.5 | 2.9 | 14.0 | 0.0 | 396 | 116 | race 4's end 22 000-22 500 (111), 19 500 (62), race 1's start 2 000 (31) |
| core 1's wait | 1 | 17.9 | | | 2.5 | | | |

The game's step costs 3.02 ms in races 1-3 (p95 3.18) and 3.45 in race 4 (p95 4.15), but ~6 ms in the
stretches above (270 sprite items, 150 fades a frame): one late frame makes the game take two steps in
the next, and the catch-up keeps it there for dozens of frames (86 frames of two steps in race 4, 1 in
the others). Core 1 is not the bound (render wait 0.03 ms in the draw-bound frames). So the slow frames
are now mostly **race 4's game step** (its sprites, fades and whatever else runs under 0x470fd0 there),
then race 4's heaviest draws (~400 draws, 116 fades). Which routines: not known from these counters;
the hot probe's bench (build_vita.py --hotprobe) on champ10_1 names them (next step).

**The hot probe in race 4 (run145, sr2_diag_enh 1f284376, af8d6f4; traces/vita_card_2026-11-30/run145_hp,
hotprobe_run145.txt = its part of hotprobe.txt; hot_report.py time --steps)** ✅: 13.2 ms a frame under the
probe. Race 4's heavy stretch (steps 18 003-18 818) against race 2 (6 474-11 405), share of the time,
inclusive: the frame's draw walk 0x63b9f5 33.5 → 44.1 %, the step 0x470fd0 17.9 → 16.7 %; routines that
run in race 4 only: the cars far to near 0x44aec0 8.5 %, the objects' loop 0x47b030 5.3 %, the car draw
0x413e30 3.5 %, 0x41bbd0 / 0x41bee0 3.3 %, 0x47e220 2.8 %, the sprites 0x454cf0 1.5 %, the grid pass 0x4547b0
1.4 %; mesh_draw 0x1000db40 8.8 → 11.8 %, d3d_draw (MGameD3D 0x10005170) 6.6 → 9.2 %.

**What the heavy frames draw for nothing (PC, Enhanced 150 %, build/linux_occf: OCCSTAT + SCENETAG, the
draw's flow now carried to occstat; traces/oq8_champ150)** ✅, a frame:

| frames | GL draws | course (none / hidden) | scene: sorted items, buckets | other (outside the scene's pass) | outside the view (cullstat): course / scene / other |
|---|--:|--:|--:|--:|--:|
| races 1-3, all (14 509) | 179 | 93 (21.7 / 32.3) | 41 (3.0 / 11.0) | 45 (8.5 / 6.6) | 5.1 / 12.3 / 3.1 |
| races 1-3, 300+ draws (496) | 320 | 189 (45.2 / 74.9) | 72 (2.7 / 13.2) | 59 (16.9 / 8.0) | 12.5 / 23.3 / 7.1 |
| race 4, all (6 717) | 191 | 73 (18.6 / 11.2) | 26 (6.3 / 2.5) | 92 (17.9 / 11.4) | 3.1 / 8.2 / 14.0 |
| **race 4, 300+ draws (706)** | **364** | 69 (20.6 / 7.3) | 17 (5.8 / 0.1) | **278 (64.1 / 14.7)** | 2.1 / 10.5 / **66.9 of 247** |

(« none »: no fragment at all: outside, clipped, under a pixel; « hidden »: every fragment lost the depth
test.) **Race 4's heavy frames are made by the « other » flow: 278 of 364 draws, a quarter of them wholly
outside the view and 23 % with no fragment.** The sprites 0x454cf0 draw a pass in one call, so these are
other draws: the weather's first set and the grid pass (0x454500, 0x4547b0, race 4 only in the probe) are
the lead 🔶, to be named per call site before anything is changed.

**Correction (2026-12-03): the « heavy frames » of race 4 above were the podium** ✅. The « other »
draws named by call chain (PC, HOTPROBE=1 SCENETAG=1 FAST=1 GAMEHLE=1 ENHANCED=1, build/linux_hoth;
hotprobe.c `sr2hp_other_note`: the 6 innermost functions of the shadow stack at each 3D draw outside
the scene's pass, cullstat's « wholly outside »; champ10_1 at 150 %, wx_c2=0). Over steps 16 495-23 211
(traces/hoc_champ150) the 83 frames of 300+ 3D draws hold 27 097 draws, ~22 800 of them Champagn's
(0x10009760 under 0x10006e10, 0x10003010, 0x10002f10, 0x10004cb0, 0x10004720; MGameGL 0x1000e760 under
0x10003c30): the podium, from step ~22 000 (§3's phases). Over Riviera alone (steps 16 495-21 999,
traces/hoc_r4): 5 417 frames, 87 3D draws a frame, **no frame at 200 3D draws**; the « other » ones ~49 a
frame, of which ~8 wholly outside the view:

| chain (innermost game function, its caller) | a frame | wholly outside |
|---|--:|--:|
| 0x459ff0 the street lamps (`gaitou`) under 0x47b030 | 12.4 | 25 % |
| 0x47e450 → 0x46d050 (cars' parts) | 7.2 | 2 % |
| 0x4580a0 → 0x457ee0 the fogless objects (fog off, frozen) | 5.3 | **68 %** |
| 0x44beb0 → 0x44bba0 (car draw) | 3.9 | 1 % |
| 0x414840 → 0x46d050 (the 3-vertex mesh) | 3.5 | 12 % |
| 0x418b00 → 0x46c210 → MGameGL +0x6c (a batch) | 3.5 | 1 % |
| 0x424270 → 0x424fd0 | 3.3 | 0 % |
| 0x46cf70 (queued car parts) | 1.2 | **74 %** |
| the rest (14 chains) | ~8 | |

At the console's ~15 µs a draw (§4z6), the ~8 outside draws are ~0.12 ms a frame: **the « other » draws are
not race 4's lever.** Race 4's slow frames are its game step (§4z19's table: 18 000-18 650 and 20 500-21 000,
gate 4.3-4.5 ms on average against 3.2 in race 1, run144). The grid's items (0x4547b0, the weather's second
set drawn by the sprites 0x454cf0) are 210-270 a frame over **all** of race 4 (run144 bench `grid_items`),
the heavy stretches included and not more there: a constant ~0.4 ms 🔶 (run145: 0x4547b0 1.4 %, 0x454cf0
1.5 % inclusive of 13.2 ms), not the cause of the stretches.

**What makes race 4's « heavy step » stretches (2026-12-03, run144's bench.csv, frame by frame)** ✅: not
the step. Its one-step frames cost the same everywhere (gate median 3.54-3.76 ms, 16 600-21 900); the
stretches are runs of **two-step frames** (18 446-18 568: 44; 20 895-21 017: 35), whose gate (~13.5 ms)
holds the two steps (~7 ms) and the wait to the two-budget deadline (the game's pacing at 30 Hz; its
phase samples are game code, not the render's wait: ph_wait 0, render_wait 21 µs). What starts them is
**the draw**: in those two windows the view makes ~297 draws a frame against ~206 around (dr_course
150-158 against 96-111, mesh_lit 156 against ~100, 15 000 vertices against ~10 000; 150 fades a frame
at 18 440-18 570, ~1 at 20 890), core 0's draw 13.2 and 11.7 ms against 8.1-8.7, **core 1 busy 17.7
and 13.9 ms** against 11.4-12.1. So 0.6 + 3.6 + 13 ms passes 16.67 and the catch-up holds the game at
two steps a frame until the view lightens. The lever there is the draw of a ~300-draw view (core 0's
per-draw cost and core 1's), not the game's step: §4z19's « game step ~6 ms » was the 30 Hz wait.

**Race 4, own time over all of it (run145, steps 16 739-22 946)** ✅: the lifted routines left are almost free
(0x427940 0.7 %, MGInput 0x10008630 0.6 %, 0x4036e0 0.5 %; 0x4287f0's 35 % is the gate's C with the bench's
harness); the native ones: d3d_draw 8.6 %, then ~1 % each (0x46cfc0 1.9, 0x45d4a0 1.5, 0x10003e30 1.3,
0x1000db40 1.3, 0x479040 1.3, 0x454cf0 1.2, 0x45a310 1.2, 0x4547b0 1.1, 0x10003da0 1.0). The lever left in
race 4 is the number of « other » draws, then d3d_draw's per-draw cost (TODO item 1).

## 4z21. Folding and the particles' strips on core 2 (2026-12-04) ✅ PC / ✅ console (A, B)

**Where the Game HLE routines still call lifted code** ✅. The edges probe
(`scripts/build_hotprobe.py --fast --edges`, traces/ed2_champ10_1, trace identical to gc0) gives
~560 calls a frame from native routines into lifted code, 0.584 ms a frame of callee time on
the console (run145's own times, windows 1-54). By caller:

| caller | ms a frame |
|---|--:|
| car_wheel_effects 0x449db0 | 0.082 |
| ground_contact 0x479040 | 0.067 |
| race_frame_draw 0x418b00 | 0.067 |
| MGInput 0x100056c0 (its declines) | 0.064 |
| scene_second_pass 0x47b610 | 0.060 |
| car_draw_lod 0x44c430 | 0.041 |
| objects_step 0x47af90 | 0.039 |

The ceiling is small. Folding saves the ~20 ns entry cost of each call (§4h), plus the lifted
body's own cost where a fold replaces it with C.

**What was folded** (docs/game/hle/exe/trivial.md):
- 22 trivial exe functions (~150 calls a frame) in `nat_at`/`call_atn`;
- the sort 0x47b810 inside 0x47b610;
- MGInput's source loop (0x10008630) and the patcher's other codes (0x100056c0), ~80 calls a
  frame that were all declined before.

**Bug found on the way**: 0x41f050 was first written as `eax = i`. It is in fact
`[ecx + 4 i + 0x280]`. The check could not see it, because its caller 0x449db0 is trace-only in
the check build. The shots of the fast build showed it: the tyre marks in the snow differed while
the trace was identical (traces/tf_champ10_1 s15000). Lesson: a fold called from a trace-only
routine is proven only by the shots.

**The effects on core 2: what they weigh** ✅ (run145, race 4, incl ms a frame):

| stretch | strip_build own | particle pass 0x424fd0 incl | car_wheel_effects incl | weather incl |
|---|--:|--:|--:|--:|
| steps 18000-18700 | 0.230 | 0.629 | 0.348 | 0.332 |
| steps 20400-21100 | 0.103 | 0.385 | 0.298 | 0.368 |
| steps 6474-11405 | 0.009 | 0.036 | 0.226 | 0.067 |

- The weather was already on core 2 (`wx_c2`).
- car_wheel_effects calls the lifted methods of the cars: it cannot move.
- particles_update weighs 0.04 ms.
- The part that moves is strip_build, as `strip_c2` (particles.md): it is heavy only in the
  particle-heavy stretches, which are the slow frames.
- `fx_rng` (the particles' own generator) is the prerequisite for moving the particles' state
  work later.

**Console** ✅ (package ef5fa207, champ10_1, traces/vita_card_2026-12-04/runA_146 and runB_147,
`study/tools/vita_bench.py diff`):

| run | options | total ms | draw ms | > 16.67 ms | > 20 ms | p99 |
|---|---|--:|--:|--:|--:|--:|
| run144 | before the folds | 11.04 | 7.29 | 2.1 % | 0.70 % | 18.20 |
| A (146) | the folds, strip_c2=0, fx_rng=0 | 10.84 | 7.07 | 1.7 % | 0.67 % | 17.87 |
| B (147) | A + strip_c2=1, fx_rng=1 | 11.16 | 7.40 | 2.1 % | 0.67 % | 17.88 |

- **The folds win 0.20 ms a frame** (pre −0.05, draw −0.22, gate +0.06 which is placement). A's
  trace equals run144's over every step. Race 4's worst slice (step 22250) goes from 40 % to 25 %
  of frames over 16.67 ms.
- **strip_c2 loses 0.32 ms** (draw +0.33). Its cost is the same away from the particle stretches
  (steps 2000-6000: +0.46 draw). The scene is the same (draws, vertices, sprites and the culling's
  entries equal in A and B). Steps 200-1600, before fx_rng parts the traces, are equal.
  Cause (deduced from the code, 🔶): core 0 posts the job at the pass's first candidate and waits
  at once for its first record. Nothing overlaps. The job can also queue behind the culling's job
  (vdx_run) on the same worker. 9340 of 27879 calls waited. A gain needs the job posted well
  before the pass, so `strip_c2` stays off until then.
- **Run C2 (148: strip_c2=0, fx_rng, wx_c2, grid_c2) against A**: total 10.84 → 10.78 ms, gate
  3.29 → 3.20, frames over 16.67 ms 1.7 % → 1.4 %, p99 17.87 → 17.73. In race 4 (steps 18000-21100)
  13.50 → 13.26 ms (gate −0.22: the snow and the grid off core 0). wx_c2's job never waited for;
  fx_rng costs nothing visible. wx_c2=1 and grid_c2=1 stay.
- **strip_c2, second version** (2026-12-04): the job posted from race_frame_draw after 0x418f30, where
  the nodes, the matrix and the planes are already the pass's (strip_probe, particles.md); the nodes'
  writes made by core 0 as it takes each call. PC: traces equal; 50-81 calls waited for of ~27 000
  (the first version: 9 340 of 27 879 on the console). Console: run D1 against D0 (package bd041884).
- **The layout regenerated** for package bd041884 (traces/lay2_*, a SALU perf profile: our code is
  ~2 % of the PC's samples, llvmpipe the rest, so the natives' order is the PC's; d3d_draw left the hot
  list). **Run D0 (149, options C2) against C2: +0.10 ms** (10.78 → 10.88, draw +0.10 to +0.18 on every
  race, gate −0.02, 1.4 % → 1.6 % over 16.67 ms, traces equal over every step). The code changed with
  strip_c2=0 is a few early returns, so the loss is the placement 🔶: order.ld went back to b2398b4's
  (2026-12-04). A layout drawn from the PC's profile (our code ~2 % of its samples) does not order the
  console's natives well; the next one needs the console's own profile (hotprobe, run145). Run E1
  (package 628121e0: old layout, strip_c2=1) against C2 measures strip_c2's second version.
- **Run E1, twice (150, 151: package 628121e0, C2's options + strip_c2=1)** against C2 (148):

  | run | total ms | draw ms | > 16.67 ms | p99 | race 4, steps 18000-21100 |
  |---|--:|--:|--:|--:|--:|
  | C2 (148) | 10.78 | 7.10 | 1.4 % | 17.73 | 13.26 |
  | E1 (150) | 10.86 | 7.18 | 1.6 % | 17.86 | |
  | E1 (151) | 10.82 | 7.16 | 1.5 % | 17.84 | 13.20 |

  - The second version works as designed: 28 048 calls taken from the job, **0 waited for**, 105 on core 0,
    8 passes given up (the matrix, at the podium). Traces equal to C2's over every step.
  - The gain stays small: −0.06 ms in race 4's particle stretch, +0.04 to +0.08 over the whole run. The two
    E1 runs differ by 0.04 ms, which is the noise.
  - The package also differs from C2's (7ab7a53's code, in a placement the order file does not fix), so
    run E0 (628121e0, strip_c2=0) is the clean A.
- **Run E0 (152: 628121e0, strip_c2=0), the A on the same package:**

  | run | total ms | > 16.67 ms | p99 | race 4, steps 18000-21100 | its frames > 16.67 ms |
  |---|--:|--:|--:|--:|--:|
  | E0 (152), strip_c2=0 | 10.88 | 1.6 % | 17.99 | 13.40 | 6.6 % |
  | E1 (150), strip_c2=1 | 10.86 | 1.6 % | 17.86 | | |
  | E1 (151), strip_c2=1 | 10.82 | 1.5 % | 17.84 | 13.20 | 5.8 % |

  - **strip_c2 wins: −0.02 to −0.06 ms over the run, −0.20 in race 4's particle stretch**, where the slow
    frames are. Traces equal. **strip_c2=1 by default since then.**
  - **Correction to D0's reading**: E0 (old layout) = D0 (regenerated layout) = 10.88 ms. The layout was
    neutral; the +0.10 against C2 comes with 7ab7a53's code, in both layouts. What it adds with strip_c2=0
    is a few calls a frame (stc_kick, the marks' early return), too little for 0.10 ms: placement of the
    code the order file does not list 🔶. order.ld stays b2398b4's (no reason to prefer either).
- **Core 1, read from the same runs** (`r_busy_ns`, the diag frames left out):

  | run | core 1 mean | frames > 16.67 ms | race 4 mean | race 4 p90 |
  |---|--:|--:|--:|--:|
  | C2 (148, ef5fa207) | 9.46 ms | 926 | 11.58 | 16.12 |
  | E0 (152, 628121e0) | 9.70 | 1 076 | 11.85 | 16.49 |
  | E1 (150 / 151) | 9.70 / 9.72 | 1 078 / 1 086 | 11.84 / 11.87 | 16.46 / 16.49 |
  | G1 (153, static_min=32) | 9.62 | 1 035 | 11.77 | 16.39 |

  - Core 1 is over 16.67 ms on 3.9-4.5 % of the frames, core 0 on 1.4-1.6 %: core 1 is the wider wall.
    Core 0 rarely waits for it (render wait 0.13 ms a frame).
  - **ef5fa207 → 628121e0 cost core 1 +0.24 ms** with no core-1 code changed (src/dx6, platform/gl
    untouched since 07fe012) and the same work counters: placement 🔶. The order file lists little of
    core 1's path (draw_run, draw_now, gfxgl_draw, draw_state): its other functions move with every change.
  - **static_min 64 → 32 (run G1)**: core 1 −0.08 to −0.10 ms (the three E runs within 0.02 of each
    other), frames over 16.67 ms on core 1 1 076-1 086 → 1 035; core 0 10.80 ms (E1 10.82-10.86); traces
    equal. **static_min=32 by default** (static.c).
- **Core 1's split in the game** (2026-12-04, package 19e09e77): the draw bench's split (gfx_gl.h SR2_DS_*)
  now also in the diagnostics bench builds (SR2_PROF + SR2_WORK), with two more parts, the swap and the
  render-thread jobs; options.txt `c1split=N` times one list in N (bench.csv r_ds_*, each region's two
  clock reads taken off); study/tools/vita_c1split.py. The diag build's [prof] core-1 line already showed,
  on race 4's heaviest windows of run153, busy 16.8-19.8 ms with swap 0.2 ms (vsync off in these builds):
  **core 1 does not wait for the GPU, its CPU work is the wall**; « draw » (hal_gfx_draw: batching, vitaGL's
  state and draw call together) 6.7-9.3 ms of it, xform 1.4-2.4, fz 0.1-1.8, light up to 3.6. Run H splits
  « draw » into ours and vitaGL's.
- **Run H (154, 19e09e77, G1's options + c1split=2)** ✅ / 🔶, traces/vita_card_2026-12-04/runH_154. Core 0
  10.83 ms (G1 10.80), traces equal. Raw per timed frame (vita_c1split.py), ms:

  | part | all | course 4 | podium | core 1 > 16.67 ms |
  |---|--:|--:|--:|--:|
  | core 1 busy (timed lines) | 12.24 | 14.33 | 15.86 | 20.63 |
  | our draw code (draw_exec) | 4.66 | 6.75 | 6.43 | 8.38 |
  | batching | 0.82 | 0.55 | 0.79 | 1.13 |
  | vitaGL state | 1.28 | 1.33 | 1.70 | 1.97 |
  | vitaGL draw, client arrays | 1.65 | 2.10 | 2.05 | 3.01 |
  | vitaGL draw, GPU buffers | 0.49 | 0.34 | 0.18 | 0.49 |
  | swap | 0.23 | 0.19 | 0.35 | 0.30 |
  | jobs (own) | 0.32 | 0.23 | 0.38 | 0.83 |
  | other | 2.79 | 2.82 | 3.97 | 4.51 |
  | vitaGL draw calls / game draws | 178 / 236 | 154 / 198 | 364 / 409 | 245 / 321 |

  - **The split costs 3.17 ms a timed frame** (timed 12.24 against untimed 9.07): a clock read costs ~1.9 µs
    in place, not the 0.77 of the calibration loop; the calibrated part (~1.3 ms) sits in « other », the
    rest in the parts by their region count. Corrected (🔶, ~2.3 µs a region more taken off), the whole
    run's 9.07 ms: **our draw code ~4.1 (45 %), vitaGL ~2.6 (state ~0.9, draw calls ~1.7: 29 %)**, batching
    ~0.3, other ~1.5 (clears, textures, the blit, the list's walk), jobs 0.3, swap 0.2.
  - **Not GPU-bound**: the swap 0.2-0.35 ms everywhere, vsync off.
  - **Our code is the largest share, more so where it is slow** (course 4 47 % raw). The [prof] buckets
    of the same run (windows over 13 ms): conversion 1.23, CPU lighting 1.50, sprite/grid vertices 0.48,
    products 0.45, frozen check 0.26: ~3.9 of it; the rest of draw_exec (states, kept conversions'
    lookups) not split.
  - **vitaGL's biggest item is the client-array draw** (it copies the vertices, §1b): 2-3 ms raw in the
    slow frames.
  - **The podium hardly merges**: 364 vitaGL calls for 409 draws (course 4: 154 for 198).
  - Next package (5578e061, run H2, c1split=4): draw_exec's own parts as regions (gfx_gl.h SR2_DS_GEN..CONV,
    d3d.c DS_*), the times raw with the regions' counts; the clock's cost measured in place by the tool.
- **Run H2 (155, 5578e061, c1split=4)** ✅ / 🔶, traces/vita_card_2026-12-04/runH2_155; core 0 10.78 ms, traces
  equal to G1's. A read costs **1 133 ns in place** (timed lines 13.63 ms, untimed 9.49); each region's two
  reads charged one to it, one to the region around it (vita_c1split.py PARENT). Corrected, ms a frame:

  | part | all | course 4 | podium | core 1 > 16.67 ms |
  |---|--:|--:|--:|--:|
  | core 1 (untimed equivalent) | 9.49 | 11.83 | 10.58 | 15.04 |
  | draw_exec, the rest | 2.08 | 1.96 | 3.07 | 2.89 |
  | CPU lighting | 0.61 | **2.23** | 0.33 | 1.49 |
  | vertex conversion | 0.53 | 0.65 | 0.70 | 0.86 |
  | generated vertices | 0.27 | 0.76 | 0.28 | 0.50 |
  | state set-up, kept conversion lookup | 0.25 | 0.23 | 0.45 | 0.36 |
  | matrix products | 0.21 | 0.22 | 0.24 | 0.34 |
  | frozen check | 0.08 | 0.14 | 0.35 | 0.24 |
  | batching | 0.76 | 0.51 | 0.61 | 1.10 |
  | vitaGL state | 1.17 | 1.24 | 1.44 | 1.71 |
  | vitaGL draw, client arrays | 1.75 | 2.22 | 2.26 | 2.83 |
  | vitaGL draw, GPU buffers | 0.55 | 0.39 | 0.20 | 0.64 |
  | swap / jobs / other | 0.22 / 0.41 / 0.60 | 0.19 / 0.33 / 0.74 | 0.32 / 0.49 / −0.14 | 0.26 / 0.77 / 1.04 |

  - **draw_exec's rest (2.1-3.1 ms) is mostly the diagnostics probe itself**: per draw, PROF_BEGIN/END of
    t_xform and t_draw (or t_cdraw) and sr2_prof_draw's two reads, ~6 clock reads × 1.13 µs ≈ 6.8 µs of the
    ~8.8 µs a draw it holds (236 draws: ~1.6 ms a frame). The release has no probe: **core 1 in the diag
    builds is ~1.6 ms heavier than in the release** 🔶, so their « core 1 over 16.67 ms » counts overstate
    the player's. To measure: the release with the bench (`--release --bench --enhanced`, no probe).
  - Where it is heavy: **course 4's CPU lighting 2.23 ms** (draws the GPU does not light: not stride 32 /
    position 0x2 / with a diffuse colour, or a light snapshot the GPU cannot take), and vitaGL's client-array
    draws 2.2-2.8 ms. The podium: vitaGL's state and draws on 363 calls.
- **Run I (156, a70000de: `--release --bench --enhanced --fast-inaccuracy`, no probe, LTO; G1's options +
  vsync=0)** ✅, traces/vita_card_2026-12-04/runI_156; traces equal to G1's. **What the player has:**

  | | G1 (153, diag) | I (156, release) |
  |---|--:|--:|
  | core 0 total | 10.80 ms | **10.36** (draw −0.43, gate −0.06, pre +0.04) |
  | core 0 over 16.67 ms | 349 (1.5 %) | 251 (1.0 %) |
  | core 1 mean | 9.62 ms | **7.46** |
  | core 1 over 16.67 ms | 1 035 (4.3 %) | **323 (1.3 %)** |
  | either over 16.67 ms | 1 124 (4.7 %) | **502 (2.1 %)** |

  By stretch (I, either core over 16.67 ms): course 1 103 (core 1 80), course 2 18, course 3 10, **course 4
  185 (core 0 143, core 1 60)**, **podium 134 (core 1 126)**, menus 52.
  - The diag builds' probe costs core 1 ~2.2 ms and core 0 ~0.4 ms: their slow-frame counts overstate the
    release's by 2-3 times. A/B runs in diag builds stay valid (both sides pay it), absolute counts do not.
  - In the release, course 4's slow frames are core 0's (143 of 185); core 1 limits the podium and, oddly,
    course 1 (80 against 39 in G1 ❓: LTO's placement?).
- **Why draws are lit on core 1's CPU** ✅ (PC, champ10_1, traces/lq_champ10_1, the `[d3d] CPU lighting` counter
  of d3d.c, 32 768 draws): texture coordinates made from the position (MGameGL 0x1000cbe0, the cars' bodies;
  to_gpu refused them) 27 273 draws, 1 038 046 vertices (84 %); kinds 6-7 (the specular, c680) 5 068 (14 %);
  over 32 point lights 427 (2 %); none for the layout.
- **`light_tg` (2026-12-04, fast builds, on by default)**: those coordinates made by the vertex shader, two
  planes on the source position (hal_light tg, tgu, tgv; u_ldir.w the flag; the uv clamp verdict skipped for
  them). PC, champ10_1 (traces/ltg_champ10_1 against lq_champ10_1, same options): **trace and events identical;
  shots RMSE 0.27-7.6 of 65 535 (≤ 1.2e-4)**, the GPU rounding once where the game rounds each operation. The
  CPU lighting left: kinds 6-7 and over 32 lights. Console: runs J (HANDOFF).
- **Runs J1-J2: core 1's order block** ✅ (console, diag enhanced bench, champ10_1, light_tg=1 both; J1 run157
  package A 53ef4468 with b2398b4's order.ld, J2 run158 package B 2d6878d9 with the core-1 block; traces equal
  over every step; traces/vita_card_2026-12-04/runJ1_157, runJ2_158):

  | | J1 (A) | J2 (B) |
  |---|--:|--:|
  | core 0 total | 10.83 ms | 10.77 |
  | core 0 over 16.67 ms | 1.6 % | 1.5 % |
  | core 1 mean | 9.67 ms | **9.47** |
  | core 1 over 16.67 ms | 1 089 | **943** |
  | race 4, core 1 mean / over 16.67 | 11.82 ms / 279 | 11.59 / 244 |

  The core-1 block stays in order.ld. J1 against G1 (light_tg alone, 9.62 → 9.67): no gain seen from the
  coordinates in the shader at the console's enhanced distances (J3, light_tg=0 on B, would say it cleanly).
- **Point 5, vitaGL's state calls (~1.2 ms)**: the backend already filters what did not change (gc for the GL
  state, set_u per uniform, tex_param per texture). Left per draw: 4-5 attribute pointers and the object's
  matrix (u_xr0-3, u_xfog), both changing; packing the matrix in one array call would save ~4 calls a draw,
  ~0.1-0.2 ms 🔶. Not taken now.
- **Core 1's memory moves, counted** ✅ (PC, champ10_1, the enhanced fast build with WORK=1, SR2H_BENCH=1:
  bench.csv r_cl_* and r_st_*, src/hal/work.h; traces/cpy4_champ10_1). KB a frame, whole run (course 3):
  vitaGL's client-array copies 168 vertices (247) + 18 indices, of which lit by the GPU (48-byte vertices)
  96 (190), pretransformed 20; joins' copies 9.6 (podium 52); held-run copies 9 + 4; frozen copies lit on the
  CPU 1.8. By source of the vertices handed to the backend: **a frozen mesh's kept conversion not in a GPU
  buffer 77 (143)**, frozen converted again 16, made on core 1 25, the game's own vertices 50. Why kept ones
  had no buffer: **under static_min (32 vertices) 57 (130), of which lit by the GPU 52 (127)**; young 6;
  banned 14 (course 4 30, Riviera's lights coming and going).
- **`static_min_lit` (2026-12-04)**: static_min exists for the merges, and a mesh lit by the GPU is never
  merged (same_state): the lit ones get their own threshold. PC, `static_min_lit=4` (and 1, the same):
  **client draws 132 → 74 a frame (course 3 157 → 50), client vertex bytes 168 → 117 KB (course 3 247 →
  121)**; trace, events and **shots identical** (the same bytes from a buffer). At ~3.5 µs a KB (§1b) ~0.18 ms
  a frame on core 1, course 3 ~0.45 ms 🔶. Default kept at 32 until the console's run (K, HANDOFF): run28-30
  saw core 1 wait at the swap with every mesh in a buffer (those were unlit ones losing their merges).
  Left: the 48-byte lit vertex's unused w (xform 1) is a sixth of the remaining ~45 KB lit, ~0.03 ms: not
  worth the layout change.
- **Runs K1-K2: `static_min_lit` on the console** ✅ (diag enhanced bench, champ10_1, package C 9c0d96be, the
  same binary both; K1 run159 static_min_lit=32, K2 run160 =4; traces equal over every step;
  traces/vita_card_2026-12-04/runK1_159, runK2_160). Core 1 (r_busy_ns), ms a frame / KB of client vertices:

  | | K1 (32) | K2 (4) |
  |---|--:|--:|
  | course 1 | 10.03 / 113 | 9.89 / 90 |
  | course 2 | 7.83 / 77 | 7.69 / 57 |
  | course 3 | 9.43 / 176 | **9.01 / 98** |
  | course 4 | 11.68 / 179 | 11.37 / 145 |
  | podium | 12.08 / 162 | 11.88 / 141 |
  | whole run | 9.65 / 134 | **9.42 / 100** |
  | core 1 over 16.67 ms | 1 017 | **911** |
  | either core over 16.67 ms | 1 107 (4.6 %) | 1 011 (4.2 %) |
  | core 0 total | 10.87 ms | 10.82 |

  No swap wait came back (core 0's render wait 0.14 ms both; c1split off, so the swap itself is not
  split). Client draws 123 → 81 a frame. **static_min_lit default 4.** ~6.7 µs of core 1 per KB not
  copied (0.23 ms for 34 KB). K1 is 0.18 ms of core 1 above J2 (package B) with the same work: package C's
  copy counters or placement 🔶.
- **`light_cull` and `light_spec`: no CPU lighting left (2026-12-04, pistes 1-2)** ✅ PC. (1) A snapshot with
  more than 32 point lights on (Riviera's draws outside the game's items: every light counted, up to 72)
  is made again for each draw with the draw's bounding sphere (its box's), the lights whose reach that
  sphere does not touch left out: exact, 0x1000c2d0 weighs a light only when d² < its reach squared
  (+0x30), so a light out of reach of every vertex adds nothing, and the clamps see no light either way
  (src/hle/MGameGL/lighting_defer.c light_to_gpu, src/dx6/d3d.c). (2) Kinds 6-7 (0x1000c890 / c8b0,
  0x1000c680's colour) in the shader as kind 3: c700's second term as the diffuse with alpha 0, a white
  specular of the parameters' alpha; a second colour that a point light reached gets alpha 0, as
  0x1000c2d0 writes its word (this also fixes kind 2's specular alpha on the GPU).

  | PC, CPU-lit draws (vertices) | before | light_cull | + light_spec |
  |---|--:|--:|--:|
  | champ10_1, over 32 lights | 8 838+ (530 k+) | **0** | 0 |
  | champ10_1, kinds 6-7 | 7 546+ (257 k+) | 8 192+ | **0** |
  | arcade_v2, over 32 lights / kinds 6-7 | 11 357+ (690 k+) / 5 027+ | 0 / 0 | |

  (« + »: the counter prints at powers of two.) All 8 192 culled draws of champ10_1 fit in 32 lights.
  Traces identical (champ10_1 traces/lc0, lc1, ls0, ls1 _champ10_1; arcade_v2 traces/pl0, pl1 _arcade_v2);
  shots: champ10_1 5/6 identical, s19000 RMSE 4e-6; arcade_v2 6/7, s18000 1.4e-5 (the GPU's lighting
  against the CPU's); kinds 6-7 alone 6/6 and 10/10 at the frames where they are drawn
  (tests/oracle/scenarios/study/champ_spec_shots.txt, traces/sp0, sp1 _champ10_1). Gate 1 met
  (traces/pl1_replay_salu). Client vertices: course 4 162 → 156 KB, litbuf 6.2 → 0. Options `light_cull=0`
  and `light_spec=0` for the console's A/B (run L). Console's figures: run H2 put course 4's CPU lighting
  at 2.2 ms of core 1 (with the probe).
- **Core 0's copies into the command list by the freeze's verdict (2026-12-04, piste 3)** ✅ PC, champ10_1
  enhanced fast WORK build, bench.csv nf_* (work.h WK_NF_*; traces/nfw2_champ10_1), KB a frame:

  | | course 1 | course 3 | course 4 | podium | whole run |
  |---|--:|--:|--:|--:|--:|
  | lit, source banned (refilled output, or the same source drawn at two lengths) | **39** | **42** | 13 | 7 | 20 |
  | not a model's own data (nostatic) | 19 | 14 | 22 | 16 | 21 |
  | native draws' payloads (d3d_draw_gen) | 9 | 20 | **47** | 18 | 21 |
  | pages the game rewrites every step | 0 | 0 | 0 | 14 | 2 |
  | probation, new, mobile, fades | 7 | 6 | 4 | 5 | 6 |
  | **copy_bytes** | 73 | 82 | 87 | 60 | 69 |

  The banned lit sources (a temporary log, traces/ban_champ10_1, races 1-3): 22 of 24 bans were the same
  source drawn at two lengths, 2 a refilled output (light_still). **`fz_src_sizes` (1, 2026-12-04)**: a lit
  source keyed by address and size (fz_src_ban bans all its sizes). PC champ10_1 (traces/szk_champ10_1 against
  nfw2), KB a frame, core 0's copy_bytes / core 1's client vertices: course 1 73 → **38** / 130 → **86**,
  course 2 45 → 41 / 70 → 65, course 3 82 → **49** / 121 → **83**, course 4 87 → 83 / 156 → 151, podium 60 →
  53 / 133 → 125, whole run **69 → 55 / 116 → 98**; frozen draws 228 → 247 a frame; none changed on
  probation. Traces and shots identical: champ10_1 6/6 (against ls1), arcade_v2 7/7 (against pl1), arcade
  5/5 (against szk0_arcade, fz_src_sizes=0); gate 1 met (traces/szk_replay_salu). The 2026-11-15 try
  (`fz_lit_sizes`, §4f) measured arcade_v2's town only, where the two-size sources are refilled buffers:
  there the gain was nil, here courses 1 and 3 hold the gain.
- **Runs L0-L1: the three pistes on the console** ✅ (diag enhanced bench, champ10_1, package E 9afca029, the
  same binary both; L0 run162 light_cull=0 light_spec=0 fz_src_sizes=0, L1 run161 all on; traces equal over
  every step; traces/vita_card_2026-12-04/runL0_162, runL1_161). Core 0 / core 1 ms a frame, frames over
  16.67 ms on core 1, on either core, core 0's copy_bytes:

  | | L0 (off) | L1 (on) |
  |---|--:|--:|
  | course 1 | 10.57 / 9.98, 32, 38, 51 KB | 10.58 / 9.69, 34, 41, 36 KB |
  | course 3 | 9.53 / 9.15, 8, 10, 61 KB | 9.51 / 8.83, 4, 6, 40 KB |
  | **course 4** | 12.44 / **11.46**, **334**, **386**, 73 KB | 12.48 / **9.30**, **151**, **241**, 70 KB |
  | podium | 12.62 / 11.72, 510, 516 | 12.64 / 11.35, 380, 387 |
  | **whole run** | 10.72 / **9.49**, 929, **1 016 (4.2 %)** | 10.72 / **8.78**, 613, **739 (3.1 %)** |

  Core 1 −0.71 ms a frame, course 4 −2.16 ms (the CPU lighting gone), its frames over 16.67 ms on core 1
  334 → 151; heavy frames on either core −27 %. Core 0 unchanged (10.72 both) though it copies 8 KB a frame
  less: its copies were not what slowed it. Course 4's heavy frames are now mostly core 0's (168 of 241).

- **`lit_wide`, tried and dropped (2026-12-04)** ✅ PC: one layout for a frozen mesh lit by the GPU in some
  frames and unlit in others (converted as hal_lit_vertex in its unlit draws too, one kept conversion and
  one buffer for both; the patch kept in study/patches/lit_wide_study.patch). PC champ10_1, KB of client vertices a
  frame (traces/cpy4, cpy_ml4, lw, lwm4, lw0m4 _champ10_1; trace and events identical in all):

  | | before | static_min_lit=4 | lit_wide | both |
  |---|--:|--:|--:|--:|
  | whole run | 168 | **117** | 175 | 118 |
  | course 3 | 247 | 121 | 246 | 113 |
  | course 4 | 201 | **162** | 231 | 176 |
  | podium | 150 | 134 | 158 | 134 |
  | shots against before | | 6/6 | 5/6 | 5/6 |

  Alone it cut course 4's give-ups (3 055 → 2 788) and bans (326 → 223) and drew 38 % more from buffers,
  but the small meshes stayed client arrays, now 48 bytes and never merged. With static_min_lit=4 it gains
  nothing (course 4 worse: banned bytes 1.5 times larger). The podium's shot s23000 differs (RMSE 6e-4):
  an unlit draw in the lit layout is drawn at once, not held with the opaque run, so it is not « the same
  picture by construction ». Course 4's remaining bans are not lit/unlit switches alone 🔶 (lead: GPU ↔ CPU
  lighting as the lights pass 32, or a fade).
- **Run M: the release with the day's gains (2026-12-04)** ✅ console. Package 547c94b1 (`--release --bench
  --enhanced --fast-inaccuracy`, a3ed5e4), run I's options (vsync=0): run163 (traces/vita_card_2026-12-04/
  runM_163) against run I = run156 (a70000de, same options). Trace equal to run I's, 24 212 frames.

  | ms a frame, core 0 / core 1 | run I | run M |
  |---|--:|--:|
  | course 1 | 10.17 / 7.48 | 10.02 / **6.55** |
  | course 2 | 8.66 / 5.90 | 8.57 / **5.36** |
  | course 3 | 9.27 / 7.39 | 9.11 / **6.11** |
  | course 4 | 12.07 / 9.70 | 11.99 / **7.04** |
  | podium | 11.90 / 8.20 | 11.81 / 7.83 |
  | whole run | 10.36 / 7.46 | 10.27 / **6.29** |
  | frames over 16.67 ms, either core (counted twice, see below) | 391 (1.6 %) | **296 (1.2 %)** |
  | of them course 4 (core 0's) | 169 (143) | 140 (131) |
  | of them podium | 107 | **47** |

  **A frame counted as heavy on core 1 may be two lists in one.** r_busy_ns is core 1's busy time inside
  core 0's frame; when core 1 finishes a list just after core 0's frame ends, that frame reads 2 × ~10 ms and
  the next 0 (runM course 3 at step 14 083: 10 10 20 0 10 …). The raw count calls such a frame heavy: run M
  reads 245 core-1 frames over 16.67 ms raw, more than run I in courses 2-3 (27 and 47 against 16 and 8)
  while their means fell by 0.5 and 1.3 ms. Counted with a frame over 16.67 split in two when a neighbour
  is under 1 ms (the line above): core 1 201 → **102**, run I and M alike. The raw count still served for the
  diag runs (J to L), where each frame's core 1 is longer and the pairs fewer, but release runs need the
  split count. What is left is core 0's: course 4, 131 of the 140.

- **Course 1's heavy frames (run M, 2026-12-05)** ✅ console, run163's bench.csv (steps 1 629-5 789, 4 161
  frames, diag frames out, core 1's double lists split): **29 frames over 16.67 ms (0.7 %), 26 core 0's**,
  core 0 10.04 / core 1 6.55 ms a frame. **24 of the 29 in one stretch, steps 2 220-2 260**: the colour fades
  start at step 2 031 (0 → ~216 a frame, the jungle's light change) and peak there: ~300 fades and 16 000
  faded vertices a frame (course mean 77 / 4 200), 460 draws (283), core 0's copies 140 KB (37), its draw
  part 14-15 ms (6.8) for a 3 ms game step: core 0's draw, not the game step (two-step frames: 3). The
  other 5 alone (steps 3 500, 5 250-5 500). Lead, not measured: the fades' cost on core 0 in that stretch.
- **`fz_lit_early`: lit meshes frozen at their 3rd draw (2026-12-05)** ✅ PC / ❓ console. The stretch's
  core 0 copies were the lit meshes' probation (each copied for its first 30 draws, src/dx6/d3d/freeze.c
  FZ_LIT_PROBATION) and new meshes. Now a lit mesh is frozen after 3 equal draws, as an unlit one, and its
  source's hash is still compared before each of its next draws until the 30th (`e->lit` 3): a change
  unfreezes it before that draw, as probation did. The scene cache does not record it while watched.
  PC fast build (ENHANCED WORK), champ10_1, traces/fld0 (off) and fld1 (on) _champ10_1, KB a frame of core
  0's copies: whole run 54.8 → **52.0**, course 1 40.2 → **35.6**, steps 2 200-2 270 62.8 → **56.8**
  (nf_prob 21.7 → 15.7); hashed bytes unchanged (3.5). Traces and shots equal off/on and to szk_*;
  arcade, arcade_v2, SALU (gate 1 met), menus equal to szk_* / rmx_* (traces/fld1_*).
  Two wrong turns, fixed before the numbers: (1) frozen at the 3rd draw, a mesh lit into the shared output
  array 0x118a0600 often fails `light_still` (the array holds another model's vertices) and its source was
  banned for good (+47 KB a frame); such an entry now goes back to the whole probation (`fz_lit_retry`,
  `e->lit` 2). (2) The watch at first tested `seen < 30` and caught meshes frozen unlit then drawn lit
  (unfrozen: +100 KB, shot s3000 RMSE 0.002): it tests the explicit state now. `fz_lit_early=0` gives the
  former behaviour.
