# TODO — what remains, in order

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change. Every speed figure below is 🔶 until a console bench says it.

## NEXT — from 2026-11-15 (the order to follow)

**Latest (2026-11-25, run113, classic, performance-facts.md §4x):** 10.28 ms a frame, **0.65 % over
16.67 ms**; the podium 12.17 ms (2.49 % over), Riviera unchanged.
**Where it stood (2026-11-20, run98-100, performance-facts.md §4s):** vita_bench champ10_1 10.8-10.9 ms
a frame, **1.1-1.2 % of frames over 16.67 ms** (run68 4.3 %); core 0 ~9.8-10.0 ms (Riviera ~11.35, its
slow frames 36), core 1 ~7.2-7.7 ms (static.c's GPU buffers: run99 −0.44 ms). The podium is left
aside (its Game HLE not finished, both cores ~17 ms). run100 core 0 +0.22 ms on run99 (placement 🔶).
run101 (HAL_LIGHTS_MAX 32): 10.68 ms, 1.0 % over (§4s2).
**Next, in order:** (2) the podium's lifted heads as Game
HLE: ~~sr2-patcher's wide2d quad path~~ done 2026-11-25 (MGameD3D 0x10005120 with its callees inlined,
wide2d.c; check 0 differ at 640x480 and 1280x720; run113 podium 14.12 → 12.17 ms), then Champagn 0x10009760, Record 0x1000e8f0..., MGameGL 0x10003b50/b90
(owner 2026-11-20: game side only at the podium, no d3d_draw or batching); (3) core 1 (NEXT owner
requests 4); question #30 now seen on the console.

**2026-11-19, the draws' origins and the HLE's lifted calls (performance-facts.md §4k):** Riviera's
heavy view = +36 scenery draws (91 % frozen) and +13 for the opponents' cars in sight; the podium
= Champagn's +211 (the people 81, all through wide2d's quads). The HLE routines still make 610
lifted calls a frame (~0.75 ms of the console, spread over 142 functions, the cars' draws the
largest family ~0.25 ms) and 919 HLE → HLE calls through the lifted entry (~0.1 ms: mesh_draw's
three D3D calls, 0x47bed0's tree, billboard_draw, the sky's color_lerp, MGInput). Next for them:
the direct paths (d3d_method_at / nat_at) where the entry is taken, then the cars' lifted callees.

**The goal (owner, 2026-11-18): no frame over 16.67 ms.** run68 (champ10_1, 24eef1b1): 1 036 frames
over (4.3 %): the end screen and podium ~660 (steps 22 000-23 999, up to 45 %), **Riviera ~285**
(steps 16 000-21 999; 92 of them the bench's catch-up spins, question #32, not in real play), the
jungle ~57, the rest ~25. Riviera's 191 real slow frames: 17.9 ms (p90 18.3), core 0 bound (the
wait 0.1 ms): the draw 12.7 against 8.0 ms in its normal frames, 222 draws against 130, ~51 µs of
core 0 a draw more; core 1 busy 14.7 ms there (no room to move work to it). Needed: ~1.5-2 ms less
on core 0 in those frames (~30 % of the cost a draw). Next for it: a console hot probe of the
current code (build_vita.py --hotprobe --fast-inaccuracy --bench), read with hot_spikes.py on
Riviera's slow frames, then those functions as Game HLE (a3.2, NEON) in that order.
**And the L2 (2026-11-18, performance-facts.md §0):** our pipeline streams ~0.6 MB a frame through the
2 MB shared L2 (command list ~150 KB, core 1's converted vertices held_v ~290 KB written then read by
vitaGL's copy, the frozen meshes' kept vertices ~170 KB copied again). Measured proxy: run55 took
~270-540 KB of core 1 reads away and core 0 gained 0.17-0.45 ms (Riviera 0.29) with its own work
unchanged. Levers by risk: (L1) the frozen meshes in GPU buffers again (static_vbo, core 1 −0.25 ms
on 2026-11-15) with every free or replacement deferred past the frames the GPU may still read
(the bug it was removed for, 4g); (L2) the converted vertices written straight into GPU memory
(vglVertexAttribPointerMapped, no held_v nor vitaGL copy): the scratch=1 path given up 2026-11-12
on a GPU_TA_LOCKUP whose cause was not found; (L3) a smaller command list.
**No added latency (owner, 2026-11-18):** no third display buffer, no picture a frame late; (L1)'s
deferred frees are allowed (memory only); (L2) must work with 2 display buffers (its 2026-11-12 test
with buffers=3 is not an option); work moved off core 0 must end within its frame.

0. ~~The small hot functions as Game HLE~~ **done** (2026-11-16 to 2026-11-20: steps (1)-(2), a2.1-a2.4,
   a3 lots 1-2, the direct native calls, mesh_draw's inside, scene_list_draw and strip_build: run68
   11.66 → run79 11.00 ms a frame). Detail: study/findings.md « Finished TODO items (2026-11-20) ».
   Its leftovers moved to 2 (the podium) and 3d (the race).
1. **The scenery's chain short-circuited on core 0** — **where it stopped (2026-11-15 night,
   e131d0b; owner: stop, credits)**: done (a) the town's call-graph profile (0x46cfc0 ≤ ~7.5 % of core
   0 there); (b) the item chain's write set measured (WSET=1 study build, platform/linux/wset.c):
   ~42 words of « last item » state and counters, no RNG (study/wip.md); (c) 0x1000b520 read: the
   light manager's choice of lamps for a sphere. **Done 2026-11-16:** the manager's methods as Game
   HLE (0x1000b330, b520, b690, b6b0, b6e0; docs/game/hle/MGameGL/lights.md) and step (1) measured
   (LIGHTPROOF build): the lit count is never read across items, the off bits are (draws outside
   the scenery pass), so **the skip keeps each item's 0x1000b520 call** and does not cache it.
   **Step (2) done 2026-11-16** (docs/game/hle/exe/scene_rec.md, `scene_verify`): the replay = the
   recorded headers with the current world, epoch, draw state (fog) and, lit, a new deferred
   lighting; three MGameGL words set; wrong skips 0.06-0.28 % to catch (a recorded id no longer
   frozen, a state the draw sets back). **Step (3) done for the unlit items 2026-11-16**
   (`scene_skip=1`, off by default; scene_rec.md « The replay »): d3d_draw's recorded arguments
   called again after mesh_draw's world-matrix call, the words set; replayed 56-86 % of items;
   verify 0 differ over arcade, arcade_v2, champ10_1, attract, vita_run3; skip traces and shots
   identical, gate 1. **Next:** (3b) a console bench, `scene_skip=1` against run60 (the gain is
   not measured; estimate 🔶 a few tenths of a ms in the town, d3d_draw's cost stays); (3c) the lit
   items (their vertices are mesh_draw's lit output: most of the town at night); then the
   default. Earlier plan, for the record: (3) the skip in 0x46cfc0
   (mesh_draw replaced; 0x46cdd0, 0x1000b520 and 0x4810b0 kept) when the material and texture are the record's, every recorded frozen id is still valid (entry,
   pages' generations, no pending fade, not banned or found changed) and a running digest of the
   device's states equals the record's; first the unlit items, then the lit ones (their deferred
   lighting made again); `scene_verify` then compares the skip's output with the draw it
   replaced; (4) traces, shots, then a console bench against the baseline below.
   **Removed 2026-11-16 (owner):** the console bench (run64, the skip on, the static hint fixed)
   was +2 % against run61/62, traces equal: an unlit item's mesh_draw is already native, the
   replay still pays d3d_draw. The code is gone (docs/game/hle/exe/scene_rec.md keeps what was
   learnt); the bench of the package without it (sr2_diag.vpk, below « on the console ») tells the
   code's own weight. **Next: NEXT 2a, d3d_draw's per-draw cost** (the frozen draws' header made
   from the previous frame's, the freeze's entry cached by site), which the replay showed to be the
   cost that matters. (2026-11-20: the draw records' header as a delta, (a)+(b), cut its bytes −70 to
   −77 %; its frozen short path was proposed after run77 and not taken by the owner.) **Baseline bench on the card**
   (2026-11-15): sr2_bench_champ.vpk ae2615d0 (diagnostics bench, e131d0b, champ10_1 in
   port/bench): **run59 read** (traces/vita_card_2026-11-15b/champ_run59): 12.36 ms a frame against
   run58's 12.01 (+2.9 %: gate +3.9 %, draw +2.5 %), over 16.67 ms 5.4 % against 4.9 %; the traces
   part at step 2546 — expected, the game's thread now computes in IEEE mode (FPSCR was RunFast,
   d80f007), so the floats differ from there. **run60** (`ieee_fp=0`, RunFast): 12.18 ms, −1.5 % on
   run59, its trace equal to run58's over every step: RunFast is now the fast builds' default
   (owner). Left against run58: +1.4 % (the NaN draw check, PCR-45's range tests, the crowd batch:
   not separated).
   **The lit items too (owner, 2026-11-15): skip everything but the light.** ~80 % of the town's
   items at night are lit, so most of the gain is theirs (estimate 🔶: ~0.8-1 ms a town frame,
   frames over 16.67 ms ~5 % → 2-3 %, against ~0.3 ms for the unlit ones alone). For a frozen lit
   item: replay its draws' headers (mesh_draw and d3d_draw skipped) and keep the light: its choice of
   lamps (0x1000b520, run every frame: step (1), its choice can change by rounding) and the
   lighting snapshot sent with the replayed draw.
   **Owner's order: the lighting as Game HLE first** — done for the manager (2026-11-16); left
   of it: who calls 0x1000b330 and how often a frame (which lights move: headlights? ❓), and
   0x1000b600 (one vertex lit): never called in the four check scenarios (2026-11-21): dropped.
2. **The podium's figures as Game HLE (owner, 2026-11-16)**: the bench's slowest slices (champ10_1
   steps ~22 250-23 000, 87-91 % of frames over 16.67 ms in run61) are the end screen, where
   Champagn draws ~200 figures (6.4 ms of core 0 in the arcade's podium, performance-facts §3).
   Candidates by the console's hot probe of 11-15 (incl, 1 % ≈ 0.3 ms a frame there): 0x10009760 (a
   figure's mesh between two +0x3c states, 8.0 %, 4 286 calls/s), 0x10006e10 (the figures' loop,
   7.9 %), 0x1000fb10 (own 0.9 %, 2 835 calls/s), 0x10003c30 (3.2 %), 0x10003010 (4.6 %, 615
   calls/s). Already HLE in Champagn: 0x10004cb0 (a writer notice). First: the steps of the scenario's
   screens confirmed, a new hot probe of the current code, the static look (rules « Look before you
   measure »), docs/game/hle/Champagn/writers.md's notes. Done since: 0x10006e10 (the people,
   Champagn/people.c, 1fec748), the wide2d path (2026-11-25). Left: 0x10009760, 0x1000fb10,
   0x10003c30, 0x10003010; 167 of 500 slots used (2026-11-26).
3. **Speed without changing the picture (owner, 2026-11-15), after 1:**
   a. **d3d_draw's cost per draw** — re-read 2026-11-16: ~1.2 ms of ~11 ms on the console (run43;
      the hot probe's 26 % and 13 % were the probe's own weight); two attempts gave nothing (the
      state cache, run43; the lookup by place, run57). Left in it: the copy 0.38, light_of 0.19,
      the fade 0.10 ms: at most ~0.2-0.3 ms. Not first. What weighs is the game's drawing code,
      ~55 µs of core 0 per extra draw in Riviera's heavy frames (run51): Game HLE ground.
   b. ~~MGInput's actions natively~~: already done (owner was right): 0x100056c0 (sr2-patcher's
      XInput query), 0x100078b0 (an action read) and 0x10008630 (an action's update) are Game HLE
      (analysis/hle/registry.toml); 0x10007106 left lifted on purpose (a loop of device method calls:
      its cost is its calls, HANDOFF.md). The run16 figure predates them.
   c. **Course 2's step, +1.3 ms a frame** against the others, unexplained: a hot-probe bench of
      champ10_1's second race (the step's own functions) to find the routine, then its HLE.
   d. **Game HLE candidates in the race** (study/vita-optimisation.md « Game HLE candidates »; most
      of that list is done: MGameGL's matrix stack, 0x449db0, the sky, 0x1000cd30, 0x1000c180,
      0x45d4a0). Left: MGameGL 0x10003b50 / 0x10003b90 (a vertex's position / normal through the
      matrix) for their other callers (inlined in mesh_compose, NEON, already); the lifted callers of the small routines by HLESTAT (0x457ee0, 0x46c140, 0x45a240);
      the car's dynamics 0x4036e0 only after a study (logic, RNG, exactness). A new hot probe of the
      current code before choosing.
4. **The lamps' off bits left by the last scenery item, as a correction** (owner, 2026-11-16:
   after the short-circuit; `--corrected`, picture only). Measured (docs/game/hle/MGameGL/lights.md,
   traces/lp_*): draws outside the scenery pass lit after 0x1000b6b0(1) read the off bits the last
   item's 0x1000b520 left (champ10_1 30 883 of 158 877 lit mesh draws), so a lamp near such a model
   can be skipped depending on what scenery was drawn before. Fix: 0x1000b6b0(1) / 0x1000b690 also
   clear every light's bit 31 (the per-vertex reach test does the rest). Before deciding: (a) which
   models read the inherited bits (the probe can name the mesh); (b) a CORRECTED=1 build with the
   fix, shots against CORRECTED=0 (RMSE, where it shows); (c) the cost on the console (more lamps
   per draw); then docs/issues.md « Corrections ». Traces unchanged (lighting is picture only).
5. ~~The fog's reach~~ solved (owner, 2026-11-20 on the console): study/findings.md
   « Finished TODO items (2026-11-20) ».
6. The rest of « Ideas »: the clocks per load, the frozen copies' raw bytes freed (the keyboard and
   the classic / enhanced choice: done, below).

## NEXT — the colour fades on the GPU (owner, 2026-11-29; first)

Why (run127, champ10_1, performance-facts §4z13's run): race 1's fading frames (2 157 of 5 878, 37 %)
14.60 ms a frame, 21.0 % over 16.67 ms, core 1 15.7 ms busy, 9 839 vertices converted again a frame;
its other frames 9.85 ms, 0.7 %, core 1 7.3 ms. Race 2 12.4 against 9.5, Riviera 14.8 against 13.1.
A fade (exe 0x4810b0, docs/game/hle/exe/fade.md) moves every visible mesh's colours from a set A to a
set B by one t a frame: each faded frozen mesh is coloured again in its copy on core 1 (fz_mode 5), its
conversion made again, nothing stays in GPU buffers, and on core 0 its item leaves the compact cache and
the native path.
The way (fast builds, an option `fade_gpu`): each vertex carries both colours (A where the diffuse is, B
in the specular's place when the draw does not use it, else another attribute), the draw's state carries
t, the shader makes mix(A, B, t). The mesh no longer changes while it fades: converted once, kept in the
arena or its buffer; t alone changes. Picture: the game rounds each channel to an integer after the
blend, the GPU in float: at most 1 level of 255 a channel, during a fade only.
Steps:
- F1. ✅ built 2026-11-29 (`fade_gpu`, 1 by default; d3d.c draw_exec, freeze.c gf_*, the shader's FADE case).
  PC: traces equal on probe, menus, SALU (gate 1 met), arcade, arcade_v2, champ10_1; shots equal but
  champ10_1 s3000 (in race 1's fade): 851 pixels, each 1 level (traces/fg_*). champ10_1: 2/3 of the
  faded frozen draws by the GPU, the rest lit (MGameGL's lit path reads those words as the normal's y
  and z: not a colour blend, kept on core 1). Console: to measure.
  Lit faded copies (the third left): `fade_lit_step` (1), their fade made again in the copy only when t
  moved by 1/16 or reached 0 or 1, their kept conversion drawn meanwhile. PC: traces equal; s3000 134 469
  pixels apart from F1, 128 581 by 1 level and 5 888 by 2 (the road, the buildings: their lighting
  follows t smoothly, not saturated as first guessed) (traces/fl_*). A GPU version (both normals in the
  vertex) left aside: little more to gain.
  Frozen unlit draws faded by the GPU (the conversion keyed without t, the state's t); after the
  fade the mesh drawn with its last t (its copy no longer holds the blended colours: freeze.c). Lit
  faded meshes (MGameGL's lit path reads the colours) stay as now.
- F2. ✅ built 2026-11-29: a fade on, cn_take runs 0x4810b0 for the node itself (after its lamps) and the
  course's job sends a faded draw as d3d_draw would (fz_mode 5, the fade's parameters: then F1's GPU
  blend); faded draws are captured too. PC: traces and shots equal to fl_* on champ10_1, arcade,
  arcade_v2, probe, menus, SALU (gate 1 met); champ10_1 469 925 nodes native (434 535), the cache off 656
  frames (2 928), 0 lost (traces/ff2_*). Console: to measure.
  The course's faded nodes kept in the compact cache and the native path (the state's t).
Proof each step: PC traces equal, shots within 1 level (compare's fuzz), then champ10_1 on the console.
Gain 🔶: race 1 ~11.6 → ~10.5 ms, slow frames ~8 → 2-3 %.

## NEXT — the plan of 2026-11-28 evening (owner: this order; fast builds only, Classic unchanged)

Gains 🔶 (ms a frame of core 0, dense parts). Each step: an option, the PC (traces equal or the RNG's
divergence noted and accepted on the « RNG » lines; pixels measured), then two champ10_1 runs on the
console (owner: champ10_1 only on the Vita). Not done (owner): fades by steps, AI, physics, inputs, the
far objects' animation every other frame, the records' and code's small savings.

| # | what | RNG | gain 🔶 |
|---|---|:-:|--:|
| 0 | ~~the freeze's shortcut (checks skipped while fz_gen stays), vis_trust with x~~ done, PC exact | no | 0.1-0.2 |
| 1 | the grid pass 0x454500 natively in float, four at a time (NEON), without the x87's emulation | no | 0.2-0.3 |
| 2 | the cars' bodies' lighting (MGameGL 0x1000cd30) by the GPU | no | 0.2 |
| 3 | the scene list's quads 0x46d240 transformed and clipped by the GPU | no | 0.15 |
| 4 | the course drawn natively (sections prepared, one command each; walk, nodes, item loop replaced) | yes | 0.5-1 |

**4, the design (2026-11-28, started)** — measured first (the special course at 150 %, run13, own/incl a
frame): the scene pass 0x47bed0 5.37 ms incl = the items 0x46cfc0 2.86 (draws included), the buckets'
pieces 0x47b610 1.44, the walk 0x47b8b0 0.56 + the nodes 0x47c050 0.34 + 0x47bed0's own 0.25. The walk's
sphere tests are native already: the lever is the items. A node of the course is an item of 0x46cfc0
(0x47c050 appends the node itself), static in a stage. Steps, each an option (`course_native`, fast
builds, 0 until measured), checked on the PC (shots; the RNG may part) then on champ10_1:
- 4a. ✅ **built 2026-11-28** (`course_native`, with `scene_cache=1`; PC: traces equal on arcade, arcade_v2,
  champ10_1, the special course; shots 31 of 32 equal, the last 726 px of ground under the car: coplanar
  opaque draws in another order; traces/cnc_*). Two traps met: the fog's range (only it changes frame to
  frame, set by the items' own draws: the queue is sent after the loop) and the lamps' choice (its off bits
  light the tunnel's walls: made at the take; lamps in reach send the node the game's way). Console: not yet.
  **Nodes taken out of the item loop**: a node whose draws are a valid compact-cache record (unlit,
  frozen, no fade) is not appended by 0x47c050 (its sphere test still made, the game's): marked visible
  in its section's bake instead. The game sees fewer items (its current material and texture stay those
  of what it drew: consistent); the lamps' choice for those nodes skipped (picture only). The record keeps
  each draw's whole state (s_core), the pass's fog, viewport and transform taken at the send.
- 4b. ✅ built 2026-11-28 (src/dx6/d3d/skip.c « the course's job »): **one command a pass**, not a
  section: the pass's native nodes as one render-thread job (viewport, world, the distinct states, then
  small entries: frozen id, vertices, indices, state index), drawn on core 1 through draw_exec. PC:
  pixel-identical to 4a on four scenarios (traces/cnf_*).
- 4c. built 2026-11-28 (platform/gl/gfx_gl/static.c « the course's arena », `course_vbo`): **one arena,
  not a buffer a section** (a buffer a section splits the merged runs, more draw calls: §4z10's lesson):
  the nodes' converted vertices appended once into buffers of 65 535 vertices (glMapBufferRange in the
  unwritten room, vitaGL maps in place), a merged run of one buffer drawn with rebased indices alone.
- 4d. The lit nodes (the snapshot per section).
Invalidation: the freeze's generation (fz_gen, plus texture releases and makes), as the cache.
| 5 | the visual effects' own RNG (particles, rain, snow, wheels, trails), then on core 2 | yes | 0.3-0.6 |
| 6 | the screen sprites 0x454cf0 projected in NEON | no | 0.1 |
| 7 | billboards and the crowd's people (0x45a4e0, 0x456f90) in NEON batches | no | 0.1 |
| 8 | the trails 0x425170: the nodes' test in NEON | yes | 0.1-0.2 |

## NEXT — the draw chain seen from a distance (owner, 2026-11-28; study/draw-chain-review.md)

A study, no code yet; the rendering parts wait for the owner's yes. In order:
1. ~~The batches counted~~ done 2026-11-28 (study/draw-chain-review.md §7: ~15 draw states for the
   frozen unlit scenery of a heavy frame; the scene_skip measure not made, owner).
2. ~~The loading spikes~~ C1 measured: the race's 75 first textures are new at the start (the game makes
   them then): left, their core-1 cost to time on the console; C2 was already fz_keep_on_swap.
3. **A: `course_bake` = the compact cache** (scene_cache; study/draw-chain-review.md §8): the console's
   special course 11.47 → 11.22 ms, slow frames 6.2 → 3.8 %. The first form (scene_skip + run_vbo) was
   +3 %: scene_skip stays apart, run_vbo apart and off. **Next: champ10_1's bench** (on the card, run 1
   scene_cache=1, run 2 0), then the owner's default.
4. **B built** (`draw_far_scan`, 1 by default in fast builds, draw_far not 100 % only): the game's walk at
   its depth and zones, then a scan of the sections it left (secwalk.md « B »). PC: 100 % = cn_*, 1000 %
   the same shots as the wide walk until the RNG parts (accepted). Next: the console (its cost against
   `draw_far_scan=0`, Enhanced at 150 %+ on arcade's path).
5. **Owner's question (2026-11-28): « geler la carte par défaut »** — the whole item loop skipped for
   the frozen unlit scenery (one command a frame), then the walk itself: proposed after the console's
   course_bake bench (study/draw-chain-review.md §7).

## NEXT — the draw bench (owner, 2026-11-27 night: d3d_draw reopened, « de très nombreux tests avant de faire quoi que ce soit »)

The bench: study/vita_drawbench/README.md (a PC capture of src/dx6's drawing replayed on the console
by the release code, `build_vita.py --drawbench`, app SRCH90011). Findings so far:
performance-facts.md §4z6-§4z9. In short: d3d_draw costs ~6 µs a draw warm, ~15 in the game; the
difference is cache misses, **~75 % data, ~25 % code**; frozen draws are 82-88 % of the draws and
three quarters of its time; the prefetch (+5.5 %) and the state's memo (−1.5 %) do not pay. Bound:
src/dx6 is ~4.5 ms of a 300-draw game frame; halving d3d_draw is ~1.5-2 ms at best.
Rules for every step below: a variant lives in d3d.c behind `DB_VAR` (compiled out of every other
build), is checked by a `hash=1` pass on the console (jobs equal to the capture's on every frame:
else refused), and timed warm and cold (`thrash_kb=256 thrash_every=8`, `icode=1`) with a noise pass
at the start and the end. Nothing goes into the game without the owner's yes, with the bench's numbers.

1. **Name the ~6 µs of unnamed data misses** (§4z9): more `warm=` groups in drawcap.c's db_warm:
   16 the job's static (draw_body's `hdr`, moved to file scope; its lightset), 32 the command list's
   next lines (a hal hook giving gfx_thread.c's write pointer), 64 gfx_thread's and hal's statics
   (use_thread, ready, the list's own state), 128 the option statics a draw reads (freeze_on,
   sky_mode, fade_defer_on, freeze_lit_on...). One console run (~6 min, traces/dcap_mid).
2. **Then a frozen draw's short path, as a DB_VAR variant**: what the groups of point 1 and the
   code's 25 % point at. 🔶 Leads: the hot per-draw state in one compact block (a few lines, the
   options read once into it); the frozen decision taken from the mesh's entry before any state is
   built; the record written straight into the list without the job static. Target: a cold frozen
   draw from ~14 to ~8 µs, ~1-1.5 ms a heavy frame (230 frozen draws).
3. **d3d_defer_light** (80 calls a frame, 4 µs warm, 5.1 cold, 0.32-0.41 ms): its snapshot's fill
   into the list; measure it as point 1 does once the draws are done.
4. **A release check of the winner** in the game itself (the special course's bench and the hot
   probe at 150 %): the bench's gain must show in the game's slow frames (memory « optimise slow
   frames »), or it is not kept.
5. If points 1-2 give little: **fewer calls instead of cheaper ones** (the frozen scenery's draws
   not made one by one; the scene skip's +2 % of 2026-11-23 is the warning: measure in the bench first).
Bench upkeep: the capture runs at 640x480 (at 960x544 the PC's race starts 11 steps late, another
race: study/questions.md if it matters); the PC build `build/linux_drawcap` (DRAWCAP=1, the 128 MB
window, SR2_ENH_DIST=150); on the card port/drawbench/cap.bin is traces/dcap_mid, the whole race
kept as cap_full.bin; the bench ignores options.txt and graphics.txt.

## NEXT — owner requests (2026-11-27)

1. ~~Far scenery cut by the sky in Enhanced~~ **done** (2026-11-27; owner on the PC at 1000 %: « c'est
   parfait »): the sky's five routines as Game HLE (exe/sky.c), its layers at the far depth when
   draw_far is not 100 % (`sky_far`); detail in study/findings.md « Finished TODO items (2026-11-27) »
   and docs/game/hle/exe/sky.md. Left: the Vita's cost and look (one flag test a draw), and the
   owner's question of the clouds (kept with the sky, recommended; a per-layer option if wanted).
2. ~~The smallest draw_far that shows the whole course~~ **measured** (2026-11-27, course.md): 400 %
   within the noise of 2000 % on the special course, arcade, champ10_1's first courses; 300 % close.
   The Vita's default 350 % (owner). Left: champ10_1's later courses (the RNG parts there).
3. **How many pops the sky hides** (owner, 2026-11-27, noted, not to do yet): a study build logging,
   for each object or section drawn for the first time, its eye distance against the sky's
   (`sky_far=2`: the dome's radius × draw_far's factor now) and its angle below the horizon (the dome
   stops ~5° under it, 15.24 units under the eye for 180): which pops the sky hides, which stay seen
   (objects whose own distance, 75-200 units × the %, is shorter than the dome's; scenery seen below
   the dome's lower ring). Then decide whether the dome's ring should go lower, or the short-distance
   objects be scaled further.
4. **The adaptive detail on the special course** (owner, 2026-11-27: noted, stopped there). Runs
   (traces/vita_card_2026-11-27/sp_run3..7, performance-facts §4z3): the old controller (core 0 and 1,
   frame by frame) 1.5 % over 16.67 ms with a yoyo; core 0 + a window 5.0 %; + eased in 8 steps 6.6 %;
   + a movement every frame, the verdicts a frame late 7.2 % (vis_defer kept); + a late frame acting at
   once and the overload remembered 10 s (be89011, on the card) 2.1 %, 9.71 ms a frame, but the scenery
   at its 80 % floor most of the race. run7's slow frames are the detail coming back: 360 draws against
   184, and only 19 of 81 are new frozen meshes; without any, 350-399 draws a frame are 64 % over
   16.67 ms (~25 µs of core 0 a draw; the console holds ~300 draws a frame there). Proposed, not done:
   (a) the overloaded level remembered to the race's end (reset at a load), coming back past it in
   steps of 0.025 after 4 s calm; (b) a slow frame that freezes new meshes not lowering on its own (at
   most part of the 19); (c) the floor `draw_min` 80 → 100 (owner's choice); (d) the real lever: the
   cost a draw on core 0 (Game HLE, d3d_draw), to hold 350 % there.
   **2026-11-27 afternoon (owner: P1, P2, P5, M1, M4; not M3, a memory per course):** done in code,
   to measure on the console (performance-facts §4z4): bench.csv's ad_*/dr_* columns and
   study/tools/adapt_report.py; (b) as `adapt_fz_late`; the draws' brake on the way up
   (`adapt_draws`, `adapt_room`); `fz_new_max`. Next: the console runs §4z4 lists (defaults twice,
   then adapt_draws=0 adapt_fz_late=0, then fz_new_max=4), `adapt_report.py cost` for the µs a draw
   of each kind (P2), then decide the defaults. P4 (a slow frame's functions) after.

## NEXT — owner requests (2026-11-26)

1. **Night special course over-lit in Enhanced** (found 2026-11-26, the owner's recording
   tests/oracle/scenarios/study/special.txt, complete save): the cars the game hides keep their lamps
   (cardraw.c `cd_lamps` under obj_view, and the view_far path), and on that night course with 16 cars
   they over-light the player's car and the ground. PC shots: obj_view alone changes 13 of 14 shots,
   view_far alone 1 (traces/sp_enh, sp_enh_nolamps, sp_objview, sp_viewfar); classic = the night as the
   game. Proposed: no lamps for the hidden cars (obj_view's other parts and view_far's bodies kept).
   Also: the exact cause of the over-brightness (lamps added twice? at full reach?) not read yet.
   **Done (owner: keep the lamps, only not on that course)**: course 16 (mode 3) leaves them out
   (cardraw.c `cd_hidden_lamps_ok`, option `hidden_lamps_off`, 16 by default, -1 none): the 14 shots
   at Enhanced equal the run without them (traces/sp_enh_fix). Other night courses not checked.
2. **Popping left at 500 %** (put aside, course.md « What was left on the first course »): course_lod's
   swaps at 400-600 units; trees the owner saw at ~37 s on the first course; next a recorded run replayed.
3. **The adaptive detail**: run116 enhanced, a notch per 8 calm frames since 32ee505; a bench of it
   (frames over 16.67 ms and the scenery's mean factor); the « 3 of 8 frames » rule simulated, not built.
4. **The loads**: point 3 of study/wip.md « Loading on the Vita » (the prefetch on core 2); PCR-47 gave
   −1 to −3 % (run115): ReadFile's bytes and LoadLibraryA are what is left.
5. **Enhanced hotprobe** (build/vita_pkg_keep/sr2_diag_enh_hotprobe_32ee505.vpk, not yet on the card):
   Riviera's slow frames (core 0 draw 12 ms, core 1 14.4 ms busy, lit meshes ×2); the lit meshes'
   freeze: why each is not frozen (the SCENETAG study build, platform/linux/Makefile).
6. **The podium's remaining routines as Game HLE** (paused, study/wip.md « Podium's remaining routines »).
7. **The championship's left/right sign** that keeps appearing: the owner's description awaited;
   the sign's timing read (exe 0x4310c0 ff.: a voice queue, the next sign at the next voice's start).

## NEXT — owner requests (2026-11-20 evening)

1. ~~The « online » menu entry~~ **done** (2026-11-21): MODE SELECT's MULTI-PLAYER built the lobby (screen
   10, factory 0x450c80) whose first call hit an import the port lacks (SystemParametersInfoA): the
   game stopped. A guard in every build (src/hle/exe/gate.c sr2_no_lobby) runs MODE SELECT's factory
   (screen 4, 0x450700) instead: back to the menu, its cursor on ARCADE (the menu is reloaded).
   Fast traces and shots = cn_* (probe, menus, arcade, SALU: traces/nlf_*).
2. **The release crash** (HANDOFF.md « 2026-11-20 evening »): finish the window-mode PC search.
3. ~~**Classic / Enhanced A/B** on the console, then the start screen~~ **done** (2026-11-20/21:
   runs 90-94, the release start screen Classic / Enhanced / Enhanced options, the adaptive detail;
   HANDOFF.md, platform/vita/README.md).
4. **Core 1 (owner, 2026-11-20: « faudra optimiser le core 1, on s'est beaucoup concentré sur le
   core 0 »)**: the podium's limit (~17.7 ms busy) and the enhanced mode's (run90: 944 frames of core 1
   over 16.67 ms). First a profile of the render thread on the console at the podium and in Riviera
   (the diagnostics' core 1 split: transform, lighting, draw, conversion, texture uploads, swap, the
   GPU's wait): CPU work (NEON, fewer copies) or GPU-bound (msaa, pixels, geometry). Then the known
   levers (« The PS Vita's speed » 6, the L2 notes: frozen meshes in GPU buffers with deferred frees,
   converted vertices straight to GPU memory, a smaller command list). Render-side work: with the
   owner's go-ahead (memory: no rendering changes without approval).
   **The data between the cores counted (2026-11-20, performance-facts.md §4s)**, levers in order:
   ~~(a) the header's unused lightset; (b) the draw header as a delta~~ done 2026-11-20 (−70 to −77 %
   of the headers, PC; console bench to do); ~~(c) the light snapshot in place~~ done 2026-11-20
   (run98: core 0 −0.12 ms, 1.2 % over); ~~(d) held draws by pointer~~ measured, dropped (most of the
   copy is merged runs': net 9-31 KB a frame, performance-facts §4s); ~~(e) L1~~ done on the PC
   2026-11-20 (static.c, static_min 64; run99: core 1 −0.44 ms, core 0 −0.16). **Question #30 now on
   the console** (run99's trace off from step 18569, the RNG first): the fast builds' dependence on
   the render thread's timing, to find (study/questions.md #30's leads).
   **2026-11-20 night (performance-facts §4s2)**: HAL_LIGHTS_MAX 32 (run101: Riviera core 1 −0.33 ms, 1.0 % over; core 1's slow frames up 250 → 309, to look at); core 0's sprite
   placement and cull to core 1 (owner: core 1, not core 2): MGameD3D's counters proven unread;
   grid_pass2's own writes still to prove.

## NEXT — on the console (the owner)

What is on the card: HANDOFF.md « On the card ». Done on 2026-11-15: the cars' colours, the
autosave, the smooth catch-up (study/findings.md « Finished TODO items »). Left:
0. Done 2026-11-16: run65 (the skip removed) 12.05 ms = run61; run66 (memcmp of 64 bytes or less in
   place) 12.06: no gain, removed. Next on the console: the cars' draw once it is Game HLE.
1. A release bench of champ10_1: only the diagnostics app has been measured.
2. The freeze's prefetch: a bench with `fz_pf=0` against run60 (keep 256 if it helps, else 0).

## The PS Vita's speed: core 0 binds in the bench, core 1 in parts of the release

run23 (champ10_1, the diagnostics app in lockstep): 15.04 ms a frame, core 0's wait for core 1
p95 0.49 ms. **But in the release, core 1 binds in some phases of the courses** (owner,
2026-11-12, in play): the bench does not show what the release does (vsync, no lockstep,
LTO, the release's options). So core 1's levers (item 6) count as much as core 0's; first, which phases: a release bench of champ10_1 (« NEXT — on the console » 4).
Ranked; none started.
1. **Core 0, the race's big frames** (more draws): the scene list's snapshot comparison (exe 0x452570,
   MGameGL/cull.c): still scalar, but its memory wait is treated by the prefetch (2026-11-20, run79);
   NEON measured only if a hot probe still shows the loop; ~~MGInput's actions natively~~ (done: Game HLE, 0x10007106 left lifted on purpose);
   0x45d4a0 (race 2) for the readable layer. NEON on the
   game's own x87 math is fast-inaccuracy only (no f64 lanes on the Cortex-A9).
2. **vis_defer's own share**: a champ10_1 run with `vis_defer=0`, the rest as run18 (the hot
   probe gave ~0.2 ms race 1, ~0.7 ms race 2). Kept idea: the comparison with the snapshot on
   core 2 as well (`vis_defer_c2`: core 2 makes the whole verdict table, core 0 copies ~6 KB;
   an entry changed after core 2's read keeps a verdict a frame old, picture only).
3. **pcrecomp, step 3's rest**: the registers a direct call writes and reads limited to the
   callee's (a lifter analysis, leaves first; PCR-42 did the first part).
4. **The freeze's store recycled**: frozen copies not drawn for N frames given back, a mesh
   refused for room tried again later; the lit sources' ban by mesh rather than by address.
   Before race 1's start: why 0x1000cf30's four-vertex faces are never frozen (243 draws,
   240 KB copied a frame); its colours on core 1 (they depend on the face).
5. **Graphics functions moved off core 0** (owner): from study/graphics-vs-logic.md's frame-side
   list, those proven graphics only, as Game HLE on core 1 or 2. The native draws done: the
   sprite pass, the grid pass, the scene list's quads; left the strip 0x425170 (~0.05 ms).
6. **Core 1** (the limit in parts of the release). The owner's plan (2026-11-12), in order:
   (1) ~~name core 1's 6-9 ms~~ (laps `gen`, `fade`, `fz`, `prod`, `flush`, `texgl`: a bench
   of the diagnostics package reads them); (2a) frozen meshes kept as converted hal_vertex,
   not converted again each frame; (3) GPU-lit draws held and grouped, their uniforms set only
   when the light changes; (2b) frozen meshes in GPU buffers (glBufferData once: vitaGL's copy
   gone); (4) copy_all and the fades in NEON; (5) the sprites' per-pass divisions hoisted;
   (6) fewer draws (merging lit draws of one light). Done: (1), (2a), (3), the compare in NEON.
   Kept for later (owner, 2026-11-12: other optimisations first): **fz's compare on core 2**
   (run25: still 3.69 ms of core 1 in the busiest windows). Core 1 draws its copy whatever the
   compare says; only core 0 reads the result (fz_dirty, the next frame), so core 2 can make it.
   Cost: a changed frozen mesh drawn one frame longer with its old copy (2-3 frames instead of
   1-2; ~32 changes a championship on the console, picture only). Risks are the hand-over: core 2
   only reads and raises a flag; each copy versioned, freed by core 1 only after the compare in
   flight, a stale result ignored; `fz_c2=0` to undo; a Linux check counting the changes caught
   later than today; played on the console before any bench (the core-2 preparation of 11-11 was
   reverted for synchronisation problems in play). Earlier notes: GPU-lit draws held and sorted like the others, their
   light uniforms set only when the light changes; frozen draws in GPU memory once (70-80 % of
   a race's draws); copy_all in NEON; laps naming core 1's unexplained 6-9 ms (run22).
   **fz, the other ways to lighten it** (study/vita-optimisation.md « Core 1 when 3D models
   appear or change »), after 6's bench: the indices left out of the check when proven never
   written (5 096 « changed » lines, all « indices same »: a proof to write, not assumed); a mesh
   drawn several times a frame checked once (count first ❓); behind the fast-inaccuracy flag
   with the owner's consent: a long-unchanged mesh checked one frame in K, or a 64-bit checksum
   of the game's bytes (one stream read instead of two).
7. Smaller: MGameGL +0x70 (0x1000e710 and its builders) for its other callers (exe 0x456f90,
   0x46c210); `gl_method_at`'s cost per call; course 2's step, +1.3 ms a frame ❓ (which
   function). Lever 4 stage B (the sprite pass's items) put off: only if the console shows it.
8. ~~The frame pacing (catch-up) rewrite~~ (done 2026-11-13: the gate in C, `catchup=2` smooth
   by default; docs/game/hle/exe/gate.md). Left: the owner's eye in play on the console
   (`catchup=2` against `1`); the steps' own cost (each catch-up step is one: ~3.4 ms on the
   console, flat; study/vita-optimisation.md « Core 0 and the catch-up steps »). The RNG users as
   Game HLE (owner): 0x453d20 and 0x424e90 done; next 0x404120 (1 047 instructions, 37 µs own),
   0x4247a0 (15 µs), 0x417bd0's own part. Fewer far objects
   drawn (a picture change, the owner's call).
9. **Idea, to evaluate (owner, 2026-11-13): the light change by steps** (study/heavy-stages.md
   « The light change is a timed colour fade »). The jungle's (race 1) light change is exe
   0x4810b0's fade, t 0 → 1 over ~1 750 frames: every faded mesh recoloured every frame
   (90-113 meshes, 4.5-7 k vertices). Fast-inaccuracy (D14, picture only): the frozen copies on
   core 1 coloured with t rounded to a step (`fade_step`, e.g. 32 or 64) and made again only when
   that step changes; the game's fields (+0x70, +0x74, the cap counter) and every core-0 reader's
   colours stay exact, so the traces stay equal. Gain bounded by the fades' cost, ~0.3-0.5 ms a
   frame during a transition only 🔶 (the jungle's village is heavier mostly for its draws). To
   evaluate first: the console's real cost of the fades in that window, the picture (jungle shots
   against exact, RMSE, a visible « pop » at 1/16), the steps' count.

## vitaGL: how we use it (owner, 2026-11-13)

Kept: vitaGL e1473ff (run33: core 1 −0.1 to −0.2 ms), HAVE_CUSTOM_HEAP (run36: −0.3 to −0.6 ms,
the swap's GC wait 0.6 → 0.14 ms), static_vbo with static_min=256 (run32: −0.25 ms; removed 2026-11-15 for one-frame nonsense polygons, wrongly blamed: cleared by vita_gpubench and back
since 2026-11-20 as static.c, static_min 64, run99).
Tried and removed (study/vita-optimisation.md runs 30, 35, 37; HANDOFF « What not to re-propose »):
the frozen meshes' buffers in RAM (static_mem), vertices unfolded into vitaGL's data pool
(vscratch: slower, the pool is uncached), a ring of our own (ring: no core-1 gain, core 0 4 %
slower through the shared L2). Not taken: SINGLE_THREADED_GC (core 2 is idle, the GC belongs
there), HAVE_ACCURATE_MSAA (the race is drawn on the display: no gain in a race).
Not now (owner, 2026-11-13): CIRCULAR_POOL_SPEEDHACK (one ring wrapping with no GPU sync: too
strong an impact); low-precision shaders (vglUseLowPrecision, vitaShaRK's unsafe optimisation)
only after the GPU's load has been measured.

**Order of work (owner, 2026-11-13)**: optimise first, nothing moved to another core for now
(the moves, e.g. fz_raw's comparison or the course's collection to core 2, later, with their
impacts weighed: the shared L2, run37). Next: the course's drawing as Game HLE then optimised
(exe/course.c), game logic still lifted (0x476dd0, 0x476e90, 0x4036e0), d3d_draw's cost for a
frozen draw whose state did not change, fewer draws reaching vitaGL.

## Crashes still open on the console: the scratch path, abandoned (owner, 2026-11-12)

`scratch=1` (vertices written straight into vitaGL's scratch pool, drawn through a buffer
object, no copy by vitaGL) is **given up and its code removed** (gfx_gl.c, batch.c,
`gl_host_scratch`; the commit after 0bc6d6a: `git show` it to bring the path back). The Vita
draws every vertex as client arrays (vitaGL copies them). What was still wrong when it was
dropped, causes not found, for whoever reopens it:
1. **GPU TA lockup** near a race's start (GPU stuck in vertex processing, no BIF fault, no
   partial render): dumps/vita/psp2core-1794508249-GPUCRASH (87011b1, `buffers=2`); the owner
   saw it with `buffers=3` too (its dump not read: the card was away).
2. **Unlit polygons garbled** with `scratch=1`, `buffers=2` or 3. Fine with `scratch=1` before
   2026-11-12 (owner); the commits since that touch the path: 83e981f, e276436, bde45e9,
   0f117b7, 8f4db21, 87011b1. Linux with the scratch path emulated (SR2_GL_SCRATCH=1, a host
   ring) was pixel-identical (traces/sc1_arcade): a Vita-side cause.
3. Fixed before it was dropped: the index fetch's BIF fault (ordinary-memory indices handed
   through an element buffer, 8f4db21) and the lit normals packed after the vertices (87011b1).
Ruled out: the merged draws' bounds, the race's texture uploads, vitaGL's vertex layout cache
(invalidated on a pointer or buffer change), vglBufferData (only sets the pointer), the slices'
life alone (`buffers=3` neither cured the polygons nor the crash).
Tool: extern/psp2-gpucrash-parse (platform/vita/README.md « A crash on the console »).

## The readable layer (D15, docs/readable-layer.md §5)

Kernels so far (src/game/): the matrix, the terrain (0x477700, 0x478390, 0x4785a0, their caller
0x479040 native), the colour fade (0x491670, 0x4810b0's loop), the strip (0x425170), the sprites.
1. Next kernels when a hot routine needs them, leaves first (rules.md « Readable layer » 6); for
   speed: callers calling kernels without their shims; unread frame slots not written (fast
   builds, once proved unread); batches / NEON for loops over one kernel.
2. The trace-relation tool of readable-layer.md §4a, when the first field needs it.
3. The car and the scene list's structs, when a kernel needs them.

## Enhancements (fast builds, off by default, picture only)

`draw_far` (the scenery's far distances), `lod_far`, `lod_bias`, `view_far` (the cars, exe 0x44c430).
The far plane follows draw_far (src/dx6/d3d/detail.c far_k); the fog's end stays the game's (owner,
2026-11-20 and 2026-11-24: not to re-propose; 2026-11-26 a global fog colour measured, no gain:
docs/game/hle/exe/course.md). Left: a shot that shows the cars' options. Idea: a
more detailed car model farther (`lod_force`, the table 0x4bc398 read by 0x44bba0, 🔶 from the
patcher's notes: traces and gate 1 first, the car code being near the physics). On the Vita they
cost draws.

## Ideas (owner, 2026-11-14; not started)

- ~~**The PS Vita's on-screen keyboard where the game asks for text**~~ (done 2026-11-20, works on the
  console, owner 2026-11-21: docs/game/hle/exe/textentry.md); Device Settings with the pad works too (owner, 2026-11-15): the
  replay save's name (and any other name entry) cannot be typed on the console, so a replay saved
  there takes the default name and overwrote SALU.SR2. The system's IME dialog
  (sceImeDialog) opened when the game's text entry starts, its result fed as key presses.
- **The frozen copies' raw bytes freed once converted** (memory only, no speed): since the per-frame
  check is off (2026-11-15) the raw copy serves only to convert again when a fade or the sky
  recolours a mesh, and to rebuild a dropped GPU buffer; kept for the recoloured meshes only it
  would save ~3-5 MB of RAM a course (champ10_1 on the PC: up to 1 513 frozen, 4.9 MB kept). Not
  needed today (the console's log: ~60 of 97 MB RAM free); for when RAM runs short.
- **A frozen course item's whole chain short-circuited** (core 0's largest lever, ~1-1.5 ms a dense
  frame 🔶; after the call path). The scene pass (0x47bed0, 0x46cfc0, 0x47b610: Game HLE) makes about
  half the draws, ~80 % of them frozen, yet the game's code still runs each item's device methods,
  mesh_draw and d3d_draw every frame (~55 µs of core 0 a drawn object in Riviera's dense views, ~19 of
  it in d3d_draw). When an item's draws were all frozen and nothing changed (model, level of detail,
  states, texture), its method calls skipped and its frozen headers sent with the new matrix; the
  game's visibility and level of detail still decide. To solve: the render states the skipped
  methods set (kept in our state), MGameGL's globals they write (fast-inaccuracy only, the traces
  equal), a cheap « nothing changed ». Not the whole game (cars, sky, sprites, crowd, podium each
  their own path: too much).

- **The Vita's clocks per load.** The CPU is set to 444 MHz, the GPU to 222 (platform/vita/system/main.c).
  Estimated from av2_run3 (diagnostics build, probes on): at 333 MHz the desert, mountain and snow
  medians 12-14 ms, the town 17.4-18.5 ms (over the frame), so a fixed 333 is out for now. Idea: an
  automatic governor, each race started at 333 and raised to 444 for the rest of the race when the
  frames come near 16.67 ms, back to 333 at the next load (the switch made during a load); the same
  for the GPU at 166 if it has room (core 1's swap wait ~0.1 ms says it finishes in time, not by how
  much). First a measuring package without probes, options `arm_mhz` and `gpu_mhz`, the arcade_v2
  bench at 444/222, 333/222, 444/166. Gain: heat and battery, not speed.
- ~~**Classic or enhanced chosen at start, one build**~~ **done** (2026-11-21, platform/vita/screens/
  graphics.c; Enhanced options and the adaptive detail too, src/dx6/d3d/detail.c). As asked
  (owner, 2026-11-20, replaces the in-game row):
  At the application's start, before the game, a black screen offers the graphics choice:
  « Enhanced » first and selected by default, then « Classic ». Classic: no visual enhancement,
  only the game's bug fixes (`--corrected`), and the application's own graphics settings as they
  are. Enhanced: overrides some of the application's settings: the ones at « max » or « high »
  raised further for the detail and the draw distance (the SR2_ENH defaults today: msaa, mipmaps,
  mip_bias, aniso, draw_far, lod_far, view_far, course_lod; which values: to propose). Our own
  screen, not the game's (no change to the game's menus or state), drawn with ImGui (already used
  for the shaders' compile bar). Owner, 2026-11-20: the choice is remembered (one press at the next
  start goes straight on); default values now, to be reviewed later; chosen with the pad.
  Owner, 2026-11-20 (later): beside the choice, an « Enhanced options » entry on that screen sets
  the enhanced values one by one (the objects' draw distance, the antialiasing amount, mipmaps on
  or off, the rest of the SR2_ENH list: aniso, mip_bias, lod_far, view_far, course_lod, the fog's
  fade), each with its default (the current enhanced values), remembered with the choice.
  Owner, 2026-11-20: an **adaptive draw distance** among the Enhanced options, on by default: the
  scenery's distance (draw_far, with the fog's fade tied to it) moved frame to frame toward 60 fps
  steady from the last frames' core 0 and core 1 times, slowly (1-2 % a frame), between draw_far
  (the most) and a minimum that may go below the game's own (default 80 %, settable 50-100 %;
  below 100 the fog comes closer than the original's in the heavy views only). Picture only (traces
  equal). Measure: an enhanced bench against run90 (enhanced fixed) and run91 (classic).
## M6 — other platforms

- [ ] **Test on other platforms and compare.** Everything so far is
      measured on one PC, Intel Core i7-1355U (13th gen). The SSE estimates (`rcpss`/`rsqrtps`)
      make the game's state depend on the CPU, so: rerun the oracle and
      the recompiled build on an AMD CPU, on ARM, on another Intel
      generation; compare traces and the SALU gate with this PC's
      baselines (docs/issues.md § State depends on the CPU).
- [ ] The portable mode (D10, 2026-10-26): our own reproducible
      `rcpss`/`rsqrtss` estimates and transcendentals; its gap to the
      oracle measured (`replay_metrics.py`), not closed. Lead for the
      estimates: R. O'Callahan, "Emulating AMD approximate arithmetic
      instructions on Intel" (2021).
- [ ] **The PS Vita, besides its speed** (platform/vita, study/wip.md « PS Vita »):
  - [ ] The owner's eye: no flickering with `freeze_lit=1`, the mipmaps' blur with `mip_bias`
        -1.0 (tune if asked), the textures' edges (`uv_clamp`, `ckey_fix`).
  - [ ] The menu logo's lines: not explained; a START+SELECT screenshot
        (ux0:data/sr2/port/screenshots/) is needed.
  - [ ] SELECT GAME / SELECT CAR / SELECT YEAR titles cut at the top at 720x540 (owner); not
        reproduced on Linux started at 720x540. The owner's screenshot of 2026-11-15 (SELECT YEAR,
        cut straight across the text at y≈45 of 544) came after a switch 960x544 → 720x540 in
        OPTIONS during the run; still cut after a restart at 720x540 (owner). Not the scissor: the
        clamp of a viewport past the picture (5228bef) never ran in the owner's 720x540 session
        (sr2.log, no « viewport past the picture » line) — that guess was wrong; the clamp stays
        (harmless, exact in GL). Next: dump the title draw's state on the console (its viewport,
        vertices, texture) at 720x540 against the PC's.
  - [ ] Each options.txt switch's gain on the console (`defer_light`,
        `shader_variants`, `sema`, one at a time): a switch that gains nothing is a
        candidate for removal.
  - [ ] ❓ The card's SR2.CFG ends with two more [Display] sections (`Resolution=1280x800`,
        `Resolution=640x480`, lower-case x: not the game's writing); who wrote them.

## M7 — network (after M6; owner, 2026-10-25)

- [ ] GDI text (moved from M3, 2026-10-31): only the exe's lobby draws
      text through GDI (`TextOutA` and `CreateFontIndirectA` callers all in
      `0x435000`–`0x440400`, the lobby; no DLL imports a text function; no
      census run called one). win32hle draws it with SDL2_ttf, left out of
      the SDL3 build (PCR-18): SDL3_ttf then.
- [ ] LAN and online play: `MUSASHI/MGNetWk.dll`, the exe's Winsock imports
      (`WSOCK32.dll`), the network and lobby screens. Not worked on before
      M6 is done (rules.md #14); until then "no network" natively.

## Final polish (owner, 2026-11-01: the last phase)

- [ ] Question #21's residue: 2D sprites one row higher natively (logo,
      CAR PROFILES: 15 000-34 000 px), race shots at RMSE 0.013-0.032 for
      a 0.01 tolerance (arcade 3/5, champ10_1 3/6).
- [ ] Question #26: the attract ranking screen's mirrored logo (the same
      at 640x480: compare with the oracle).
- [ ] Widescreen details: the race HUD's 16:9 frame, menus at every size.
- [ ] **Dithered fade-in at the draw distance** (owner, 2026-11-22; to do after draw_far's course
  limits, below; studied 2026-11-22, not started): the fragment shader trams a draw's pixels in a band before its limit L (4x4 Bayer,
  discard), L one value a draw: the sphere test's far for the objects (75 for the whole scene list),
  the bucket's limit for the course's sections ([0x54de3c] bucket 0, [0x54e2bc] the detail buckets),
  0 for no fade (2D, sky). Enhanced option, several steps (band 0/10/20/30 %). Not the LOD
  cross-fade. Open: the shader's depth in L's units, the frozen meshes' state, the pattern at
  960x544; alpha to coverage with MSAA 4x ❓ (study/log/2026-11-22.md).
- [x] **draw_far for the course's sections** (2026-11-22): bucket 0, the detail buckets and the
  sections' sphere test scaled (docs/game/hle/exe/course.md « draw_far »). Console look: done (owner,
  2026-11-25: pieces popping at 1000 %, fixed 2026-11-26 by the wide walk, docs/game/hle/exe/secwalk.md).
- [ ] `obj_view` (2026-11-22): measure on the Vita (run105: frames over 16.67 ms with it on/off),
  look at a night stage (the lamps, now kept for the cars out of view: cardraw.c `cd_lamps`).
  `view_far` adds a far car's lamps but never its body (+0xcc is the lamps; 0x442b30 skips a car
  marked 2: docs/game/hle/exe/cardraw.md): make it draw the body (not hidden for the logic, as
  obj_view) or rename it to what it does.

## Open questions

[study/questions.md](study/questions.md) (#30: one champ10_1 run in nine with the render thread
on diverged at step 21018, not explained).
