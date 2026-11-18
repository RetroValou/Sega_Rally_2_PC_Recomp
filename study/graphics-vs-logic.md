# Which of the game's routines serve the picture, and which the game's logic

Owner, 2026-11-09: « analyse every routine of the game that could serve the graphics and not the
game's logic ». The aim: what can leave core 0, be simplified for the picture (rules.md « Graphics
that give up authenticity », fast builds only) or be rewritten without touching the simulation.
✅ measured, 🔶 deduced, ❓ open (rule 13).

## Pass 1: under the step or not (2026-11-09) ✅

The hot probe counts each lifted function's calls under the simulation step (exe 0x470fd0 called
by the frame gate 0x4287f0, rules.md #21) and on the game's thread outside it (`SR2HP_TAG`,
platform/common/hotprobe.c; `study/tools/frame_split.py`). Exact build (no HLE: every function of
the game, those the HLE replaces too), build/linux_hot; runs arcade steps 1500-16000, champ10_1
1450-5700 (race 1) and 16000-22900 (race 2): traces/tg_arcade, tg_champ1, tg_champ2, each trace
equal to its exact baseline (rg_*). Weights: the console's own ms a frame (run11's hot probe, fast
build, windows 5-60). Table: `frame_split.py traces/tg_*/hotprobe_tag.txt --hot
traces/vita_probe_2026-11-09/run11_hotprobe.txt --windows 5-60` (traces/tg_split.md).

| class | functions | console own ms a frame | by module |
|---|--:|--:|---|
| under the step only (logic) | 1 444 | 2.45 | exe 966 (2.10 ms), MSelect, Champagn, MGLBackground 37, MGameD3D 21, MGameGL 14 |
| outside the step only | 353 | 14.73 | exe 206 (12.27, of which the bench harness's gate 7.35 and clock spin 0.39), MGameGL 39 (1.45), MGameD3D 18 (0.65), MGInput 19 (0.33) |
| both | 214 | 2.63 | exe 95 (1.41: the vector helpers, __ftol, the terrain), MGameGL 54 (0.92), MGameD3D 30, MGInput 13 |

What it says:
- On the console the frame's side costs ~3× the step's (≈ 7 ms against 2.5, the harness apart).
- **Outside the step is not « graphics only »**: exe 0x47bed0, the scene walk (outside only),
  writes what three step-only functions read (0x453fb0, 0x47b530, 0x47ad20 at 97 %; the effects
  probe and a drop run of 2026-11-02: dropped, arcade differs at step 1483). The input
  (MGInput 0x10008630 and 19 others) is read outside the step too, and feeds it.
- **Some drawing runs inside the step**: MGameGL's lighting (0x1000c2d0 62 485 calls, 0x1000c680),
  0x1000fa80 176 185, 0x1000f250/f1d0, MGameD3D 0x10005d90 (22 389): drawing-module code called
  from the simulation ❓ (models prepared or drawn from an object's update?).
- Shown graphics-only by a drop run (2026-11-02, arcade and SALU traces equal, readers all
  graphics; study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « 3. »): exe 0x452570 (with 0x452af0), exe 0x46cfc0,
  MGameGL 0x1000db40 (in the race).

The frame side's heaviest roots (console, incl ms): the main loop 0x427940 22.5 → the draw walk
0x63b9f5 → 0x418b00 12.6 → 0x471080 9.2 → 0x47bed0 3.1 → 0x46cfc0 1.5; MGameGL 0x1000db40 2.6
(mesh_draw); MGameD3D 0x10005170 2.0; exe 0x452570 1.4; 0x47b610 0.8; 0x454cf0 0.8; 0x45e2f0 0.5.

## Pass 2: who reads the frame side's writes (2026-11-09, night) ✅

The effects probe (build/linux_fx, exact build; SR2FX_ROOTS = the frame side's heaviest roots plus
two controls, the step 0x470fd0 and the particle update 0x424e90) over arcade, all 16 417 frames
(traces/fxm_arcade: fx.txt, roots.txt; trace equal to its exact baseline). The probe now also notes
each escape's 16-byte block (A lines). `study/tools/mixed.py traces/fxm_arcade/fx.txt
traces/tg_*/hotprobe_tag.txt` (traces/fxm_arcade/mixed.md) classes each escape by its reader's
side (pass 1's tags).

| root | escapes | read by step-only code | by code of both sides | by the frame side | |
|---|--:|--:|--:|--:|---|
| 0x63b9f5 the draw walk | 2.04 M | 1.43 M | 0.60 M | 16 k | mixed |
| 0x47bed0 the scene walk | 2.54 M | 0.30 M | 2.03 M | 0.21 M | mixed |
| 0x46cfc0 object items | 1.83 M | 0 | 1.72 M | 0.11 M | mixed (both-side MGameGL lighting reads) |
| 0x452570 scenery list | 0.37 M | 28 k | 0.17 M | 0.17 M | mixed |
| 0x4036e0, 0x449db0, 0x453d20, 0x47af90, 0x4547b0 | | | | | **step-side, not frame-side** (see below) |
| 0x425170 | 4.55 M | 90 k | 0.17 M | 4.29 M | mixed: the particles |
| 0x47c050, MGameGL 0x1000db40, MGameD3D 0x10005170 | | 0 | 0 | all | frame only |
| 0x4810b0 (fades), 0x45d4a0 | 0 | | | | no escape |

The bridges, writer → step-side reader (where; reads over the race):
- **0x418f30 → 0x457c50**, one 16-byte block at **0x4d6dd0** (533 k): a global the drawing writes
  and the step reads ❓ (a frame counter, the camera, a « drawn » flag? docs/game/runtime.md: pacing
  is state).
- **0x47b470 → 0x47ad20, 0x453fb0, 0x47b530**, a heap object (~315 k): the scene walk's known bridge.
- **0x44c430 → 0x449db0** (a heap object, 119 k); 0x449db0 itself draws the RNG.
- **0x425170 → 0x424e90**, the particles' block (90 k): what the frame side writes into the
  particles is read by their update, which draws the RNG: the pacing dependency of
  docs/game/runtime.md « Frame pacing changes the state », located.
- ~~**0x452af0 (visibility verdicts) → 0x63b030** (24 k)~~ and → MGameGL's lighting. **Corrected 2026-11-11:**
  not a bridge: the probe does not see the host's writes, and 0x63b030 (sr2-patcher's `.bg` row copy)
  read a picture the host had loaded where a verdict table used to be; forcing every verdict to
  « visible » leaves the traces identical (analysis/exe/visibility_logic.md).

### The bridges read (2026-11-09, night)

1. **0x4d6dd0 is the field +0x88 of the object at [0x50afdc]** (the object at 0x4d6d48) ✅
   (0x418f30's `fstp [edx + 0x88]` at 0x41909f, edx = [0x50afdc]). The draw side sets it every
   frame to [[0x50b110] + 0x564c] times a constant of the exe; the step's 0x457c50 (a virtual
   method, slot 2 of the vtables at 0x49d858 and 0x49dec0) measures the distance from an
   object's position (+0x30) to a point and, when it is below that field, sets a bit
   ([0x4a1728]) in the object's flags (+0x2c) and returns 1 ✅. So: **a distance threshold**
   (🔶 the view or detail distance) set by the drawing and used by the logic to switch objects.
   Splitting it off costs one store: 0x418f30's last instructions stay on core 0.
2. **0x425170 → 0x424e90, the particles** ✅ (0x425170 read): it draws one particle (the
   device's +0xe8 projection, +0xf8 visibility) and, **when the particle is visible (or
   [0x4d6498] is set), changes the particle itself**: its height (+0x10) clamped to the ground
   (+0x2c + +0x44) with its vertical speed (+0x20) set to 0, or that speed damped (× a constant).
   The particle update (step side, 0x424e90) reads them and draws the shared RNG. This is the
   cause of docs/game/runtime.md « Frame pacing changes the state »: a ground clamp made only for
   drawn particles. To move the particles' drawing, the clamp (a few operations a particle) stays
   on core 0.

3. **0x44c430 → 0x449db0** (a class's draw method → its update in the step, which draws the RNG):
   the draw method writes its object's +0x174 (2: far or hidden, its draw skipped) and +0x220
   (a level 0 to 4 chosen by the distance to the camera against the same view distance
   [[0x50b110] + 0x564c], then ±1 by the object's state) ✅ written (read at 0x44c541..0x44c6b0);
   🔶 a detail level and a visibility state chosen when drawing, read by the logic (which of
   the two fields 0x449db0 reads: the A blocks at 0x10664870/0x10664850 of arcade's heap, to
   map to offsets ❓).
4. **0x47b470, the scene walk's per-frame reset** ✅ (read): it clears bit 1 of the +0x14 field of
   every item of an array ([this+0x20], [this+0x18] items of 0x60 bytes: the grid and sprite
   passes' item format), destroys the nodes of 13 linked lists at [this+0x22d8] (virtual
   destructor calls: frees on the game's heap) and zeroes [0x5534fc]. The step's 0x47ad20,
   0x453fb0 and 0x47b530 read those items (the A blocks at 0x12827870..0x128279f0, arcade).
   🔶 bit 1 is a « seen or drawn this frame » mark the drawing sets and the logic reads.
**Correction (2026-11-10):** the roots of this pass were picked from pass 1's first, wrong
tagging (a nested 0x470fd0 call reset the step's depth). With the corrected tags five of them run
under the step only: 0x4036e0, 0x449db0, 0x453d20, 0x47af90 and 0x4547b0 (the second grid pass: a
drawing pass run inside the step ❓). Their « escapes read by the step » are logic read by logic.
The four bridges above stand: their writers (0x418f30, 0x425170, 0x44c430, 0x47b470) are frame-side.
- **0x4036e0 is the car's dynamics** ✅ (read): its only caller 0x4142b0, the per-step update of a
  car (~4 calls a step in these runs), calls it on car + 0x24c (the wheels' block of
  docs/game/runtime.md), then copies car + 0x2e4 (= + 0x24c + 0x98, which 0x4036e0 writes) to car +
  0x24, the car's position, and car + 0x2f4 to car + 0xf8. It queries the ground (0x479be0, the
  terrain routines), integrates the suspension and speeds (x87; 0x403490, 0x46b560) and writes the
  new position: game logic, the heart of the physics.

Next: the other bridges (0x47b470's heap object, 0x4036e0) read the same way, then decide per root (what the block is), then decide per
root: graphics only after the bridge is split off (the bridge kept on core 0, the rest moved), or
logic. Pure graphics already: 0x47c050, MGameGL 0x1000db40, MGameD3D 0x10005170, 0x4810b0, 0x45d4a0.

## Pass 2 complete: every frame-side function (2026-11-10) ✅

Every function that ran on the game's thread outside the step only (pass 1, corrected tags: 349
after leaving out the main loop's chain), as a root of the effects probe, in 6 groups, over arcade
and champ10_1 (12 runs: traces/fxall/g*_{arcade,champ10_1}/fx.txt, roots*.txt; every trace equal
to its exact baseline). `study/tools/mixed_all.py` sums each root's escapes by its readers' side;
reads by the screen DLLs (the menus and results after a race, which run under the step) are memory
of the heap used again, not bridges, and are kept apart (without that filter the fades' 0x4810b0
came out « hybrid »: ReplayGallery, Record and MSelect read bytes it had written into blocks they
were later given). champ10_1's address table overflowed (the A lines lost; the counts complete).
Table: traces/fxall/verdicts.md.

| verdict | roots (race code) |
|---|--:|
| hybrid (a write read by code that runs under the step only) | 69 |
| likely graphics (read only by code both sides call) | 96 |
| graphics (read by the frame side only) | 51 |
| no escape | 65 |

Of the 69 hybrids, 19 have fewer than 1 000 such reads over the run (memory used again, most
likely) and many are ancestors of others (the draw walk 0x63b9f5, 0x470ff0, 0x471080, 0x418b00,
0x4187b0, 0x47c280, 0x45f1a0, 0x41b290 contain the scene walk 0x47bed0). The bridges proper:
the four read above, 0x46cfc0's (MGameGL's lighting under the step), MGInput's three (the input,
outside the step, fed to it), the scene walk's marks and lists (0x47bb00/0x47bdb0, 0x47b8b0).

## Toward the drawing on core 1: a proposal (2026-11-10) 🔶

For the owner's decision (docs/design.md would take it as a decision; rules.md « Game HLE off
core 0 », « Readable layer » 7). What the passes give:

- **Movable as they are (graphics only, no bridge):** exe 0x47c050, MGameGL 0x1000db40's draw
  path and MGameD3D 0x10005170 (already Game HLE: their work is src/dx6's copy), exe 0x4810b0
  (done: its fades on core 1), 0x45d4a0.
- **Movable once its bridge stays on core 0:** the particles' drawing (0x425170: the ground clamp
  of the drawn particles stays), the draw side's view distance (0x418f30: one store stays), a
  class's draw method (0x44c430: its detail level and visibility choice stays, its vertex work
  moves), the scene walk (0x47bed0: its per-frame reset and the items' « seen » marks stay).
- **The way to move them:** not the lifted code (it cannot run off core 0: one guest machine);
  readable kernels written from their spec, as 0x4810b0's, each fed by a snapshot of what it reads
  taken on core 0 (the objects' positions, the matrices, the items), the bridge's part computed on
  core 0 first, the rest at the draw on core 1. Each kernel proved as the fades were: traces and
  shots identical, check clean, and the snapshot's size measured against the work it removes.
- **Order by weight on the console** (run11/run12 incl, race frames): the scene walk's object
  draws (0x47bed0 → 0x46cfc0, ~3 ms incl), the scenery list (0x452570, ~1.4 ms), the sprites
  (0x454cf0, course 2), the particles. Each one first read (static) and measured (effects probe)
  as the four bridges above were.

## Every Game HLE routine and kernel: which core (2026-11-10)

The 37 routines crossed with pass 1's sides and the complete pass 2 (registry `core_why`, the
table « Which core » of src/hle/README.md generated from it). None more can leave core 0 as it is
without a frame more of latency:
- **answers read at once** (core 2 included): the terrain, the matrix, crt_floor, the grid's snap,
  the widescreen projection, the sphere tests, the pad's action update, color_lerp;
- **calls lifted code** (one guest machine: core 0): 0x452570, 0x452af0, 0x45e2f0, 0x46cfc0,
  0x45d4a0, 0x454500, 0x454cf0, MGameGL 0x1000d440 and 0x1000db40;
- **their writes read on core 0**: the sprites', grids' and strip's vertices (a lifted draw), the
  strip's height clamp (the step), 0x452570's verdicts (the draws only: analysis/exe/visibility_logic.md).
Already on core 1: the lighting (five kinds), the fades (0x4810b0, through mesh_color_fade), the
vertex transform, the textures' conversion, the title's .bg. Kernels: mesh_color_fade runs on core
1; strip_node_build, the terrain's and the matrix's stay on core 0 (bridge or awaited answer).

**The lever left** (D14, fast builds, the picture the same, traces equal): a native draw for the
sprite pass, the strip and the grid passes, so that their vertices are made on core 1 from a
snapshot of their items at the draw, core 0 keeping only the bridges (the strip's clamp) and the
state calls; then core 0 no longer builds or copies those vertices.

## The pure graphics functions: calls a frame (2026-11-10) ✅

Owner's question. The 51 roots of the « graphics » verdict (the complete pass 2), their calls a
frame on the game's thread: the mean from pass 1's tags (exact build: arcade steps 1500-15999,
champ10_1 race 1 steps 1450-5699, race 2 steps 16000-22899; calls outside the step over the
frames), the most in one frame from the per-frame call counts of the fast build (traces/cw9_arcade,
cs9_champ10_1 race 1: there a Game HLE routine calls some functions without their lifted entry,
so 0x1000d440's and 0x1000cce0's show 0), and the console's own and inclusive time (run13, race
windows; 0 where the hot probe did not sample them).

| function | name | arcade | champ10_1 race 1 | race 2 | max a frame, fast build (arcade / race 1) | console own / incl ms |
|---|---|--:|--:|--:|--:|--:|
| MGameD3D:0x1000517a |  | 106.2 | 150.0 | 117.0 | 7 / 7 | 0.02 / 0.11 |
| MGameD3D:0x10005170 | patcher_draw_indexed_hook | 106.2 | 150.0 | 117.0 | 229 / 279 | 0.28 / 3.54 |
| MGameGL:0x1000db40 | mesh_draw | 99.6 | 143.2 | 108.3 | 223 / 271 | 0.44 / 4.14 |
| MGameGL:0x1000d440 | mesh_draw_type_a | 99.6 | 143.2 | 107.9 | 0 / 0 | 0.00 / 0.00 |
| MGameGL:0x1000cce0 | vertex_loop_light | 19.4 | 67.8 | 58.7 | 0 / 2 | 0.01 / 0.04 |
| MGameGL:0x1000e710 |  | 57.7 | 9.4 | 43.7 | 208 / 32 | 0.05 / 0.23 |
| MGameGL:0x1000e000 |  | 57.6 | 9.4 | 48.8 | 208 / 32 | 0.01 / 0.01 |
| exe:0x00456f90 |  | 27.5 | 13.0 | 44.1 | 109 / 38 | 0.02 / 0.09 |
| exe:0x0046cef0 |  | 20.8 | 30.2 | 9.8 | 75 / 62 | 0.04 / 0.82 |
| exe:0x0047c050 |  | 8.6 | 13.9 | 11.7 | 22 / 23 | 0.10 / 0.21 |
| exe:0x0046d050 |  | 10.1 | 8.7 | 10.3 | 24 / 58 | 0.02 / 0.41 |
| MGameD3D:0x10005126 |  | 0.5 | 0.0 | 8.0 | 24 / 1 | 0.01 / 0.02 |
| MGameD3D:0x10005120 |  | 0.5 | 0.0 | 8.0 | 24 / 1 | 0.02 / 0.08 |
| MGameGL:0x1000e6c0 |  | 2.9 | 3.1 | 6.0 | 8 / 7 | 0.00 / 0.08 |
| MGameD3D:0x1000503a |  | 1.7 | 5.0 | 4.2 | 5 / 5 | 0.01 / 0.08 |
| MGameD3D:0x10005030 |  | 1.7 | 5.0 | 4.2 | 5 / 5 | 0.05 / 0.13 |
| MGInput:0x10018f39 |  | 3.0 | 3.0 | 3.0 | 1284 / 3 | 0.00 / 0.00 |
| exe:0x00459720 |  | 2.4 | 1.8 | 1.5 | 40 / 23 | 0.00 / 0.00 |
| exe:0x00456710 |  | 1.7 | 2.0 | 2.2 | 5 / 3 | 0.00 / 0.03 |
| exe:0x0044c3f0 |  | 2.1 | 1.0 | 1.5 | 7 / 3 | 0.00 / 0.09 |
| exe:0x0046cf70 |  | 0.5 | 0.4 | 1.3 | 4 / 2 | 0.00 / 0.04 |
| exe:0x0063b9f0 |  | 0.9 | 1.0 | 1.0 | 1 / 1 | 0.00 / 0.00 |
| exe:0x00480d00 |  | 0.9 | 1.0 | 1.0 | 1 / 1 | 0.00 / 0.03 |
| exe:0x0047b810 |  | 0.9 | 1.0 | 1.0 | 1 / 1 | 0.01 / 0.01 |
| exe:0x0047b170 |  | 0.9 | 1.0 | 1.0 | 1 / 1 | 0.00 / 0.00 |
| exe:0x0042dba0 |  | 0.9 | 0.9 | 0.7 | 1 / 1 | 0.00 / 0.05 |
| exe:0x0042c320 |  | 0.9 | 0.9 | 0.7 | 1 / 1 | 0.00 / 0.02 |
| exe:0x0042c2b0 |  | 0.9 | 0.9 | 0.7 | 1 / 1 | 0.00 / 0.02 |
| exe:0x0042b3c0 |  | 0.9 | 0.9 | 0.7 | 1 / 1 | 0.00 / 0.00 |
| exe:0x0042afd0 |  | 0.9 | 0.9 | 0.7 | 1 / 1 | 0.00 / 0.01 |
| exe:0x0042af50 |  | 0.9 | 0.9 | 0.7 | 1 / 1 | 0.00 / 0.00 |
| exe:0x0046bd40 |  | 0.0 | 0.0 | 0.8 | 0 / 0 | 0.00 / 0.00 |
| MGameD3D:0x10004fea |  | 0.0 | 0.0 | 0.8 | 0 / 0 | 0.00 / 0.01 |
| MGameD3D:0x10004fe0 |  | 0.0 | 0.0 | 0.8 | 0 / 0 | 0.02 / 0.03 |
| exe:0x00428c70 |  | 0.3 | 0.3 | 0.6 | 7 / 7 | 0.00 / 0.00 |
| MGameGL:0x1000d290 |  | 0.0 | 0.0 | 0.4 | 0 / 0 | 0.00 / 0.21 |
| MGameGL:0x1000cf30 |  | 0.0 | 0.0 | 0.4 | 0 / 0 | 0.05 / 0.20 |
| exe:0x00459640 |  | 0.1 | 0.1 | 0.1 | 1 / 1 | 0.00 / 0.01 |
| exe:0x00456640 |  | 0.1 | 0.0 | 0.0 | 7 / 0 | 0.00 / 0.00 |
| exe:0x00447a60 |  | 0.0 | 0.0 | 0.1 | 1 / 1 | 0.00 / 0.00 |
| exe:0x00447670 |  | 0.1 | 0.0 | 0.1 | 1 / 1 | 0.00 / 0.00 |
| exe:0x00426b80 |  | 0.1 | 0.1 | 0.1 | 3 / 3 | 0.00 / 0.00 |
| exe:0x00459610 |  | 0.1 | 0.0 | 0.0 | 6 / 0 | 0.00 / 0.00 |
| exe:0x00447950 |  | 0.0 | 0.0 | 0.1 | 1 / 1 | 0.00 / 0.00 |
| exe:0x00447580 |  | 0.0 | 0.0 | 0.1 | 1 / 1 | 0.00 / 0.00 |
| exe:0x004474e0 |  | 0.1 | 0.0 | 0.1 | 1 / 1 | 0.00 / 0.00 |
| exe:0x004472d0 |  | 0.0 | 0.0 | 0.1 | 1 / 1 | 0.00 / 0.00 |
| exe:0x0042bb90 |  | 0.0 | 0.1 | 0.0 | 1 / 1 | 0.00 / 0.00 |
| exe:0x00447330 |  | 0.0 | 0.0 | 0.0 | 1 / 0 | 0.00 / 0.00 |
| exe:0x0042b4a0 |  | 0.0 | 0.0 | 0.0 | 1 / 0 | 0.00 / 0.00 |
| exe:0x0042b130 |  | 0.0 | 0.0 | 0.0 | 1 / 0 | 0.00 / 0.00 |

Reading: four functions carry the drawing, one call a mesh drawn (~100-150 a frame): MGameD3D
0x10005170 (and its inner label 0x1000517a), MGameGL 0x1000db40 and 0x1000d440 (all Game HLE);
0x1000cce0 (Game HLE) the lit meshes (19 a frame in arcade, 68 in champ10_1's race 1); MGameGL
0x1000e710/0x1000e000 a draw kind of arcade and champ10_1's race 2 (~45-58 a frame, up to 208);
exe 0x456f90, 0x46cef0, 0x47c050, 0x46d050 a few tens. The other 35 run once a frame or less: the
frame's set-up (0x42afd0..0x42dba0, 0x47b170, 0x47b810, 0x480d00, 0x63b9f0) and the screens' rare
drawing. Only the first group is worth anything on core 0, and it is already native.

### Their time on core 0 (2026-11-10, orders of magnitude) 🔶

Owner: « the mean time on the core, or the most it can take when called a lot; estimates are
fine ». The console's hot probe of run13 (champ10_1, fast diag build, the 56 race windows of ~10 s:
traces/vita_probe_2026-11-10/run13_hotprobe.txt; one sample a millisecond, so a window's figure is
an average): each function's own and inclusive ms a frame over the race and in its busiest window,
its inclusive µs a call, the most calls it made in one frame (fast build's per-frame counts), and
a worst frame estimated as µs a call × those calls. Inclusive times nest: 0x1000db40's holds
0x10005170's and src/dx6's copy below it, so they do not add up. Where the fast build calls a
function without its lifted entry (0x1000d290, 0x1000cf30, 0x10004fe0: « max calls » 0) the busiest
window stands for the worst.

run13: 56 race windows, 18212 frames

| function | name | own ms a frame (mean / busiest window) | incl ms a frame (mean / busiest window) | µs a call (incl) | max calls a frame | worst frame, est. ms |
|---|---|--:|--:|--:|--:|--:|
| MGameGL:0x1000db40 | mesh_draw | 0.44 / 0.79 | 4.14 / 12.73 | 33.6 | 271 | 9.10 |
| MGameD3D:0x10005170 | patcher_draw_indexed_hook | 0.28 / 0.43 | 3.54 / 11.94 | 27.0 | 279 | 7.53 |
| exe:0x0046cef0 |  | 0.04 / 0.15 | 0.82 / 3.87 | 35.7 | 75 | 2.68 |
| exe:0x0046d050 |  | 0.02 / 0.05 | 0.41 / 1.05 | 39.3 | 58 | 2.28 |
| MGameGL:0x1000e710 |  | 0.05 / 0.16 | 0.23 / 0.74 | 3.4 | 208 | 0.70 |
| exe:0x0047c050 |  | 0.10 / 0.22 | 0.21 / 0.50 | 16.7 | 23 | 0.38 |
| MGameGL:0x1000d290 |  | 0.00 / 0.02 | 0.21 / 6.14 | 385.4 | 0 | 0.00 |
| MGameGL:0x1000cf30 |  | 0.05 / 1.44 | 0.20 / 5.89 | 360.5 | 0 | 0.00 |
| MGameD3D:0x10005030 |  | 0.05 / 0.09 | 0.13 / 0.36 | 36.6 | 5 | 0.18 |
| MGameD3D:0x1000517a |  | 0.02 / 0.04 | 0.11 / 0.28 | 23.6 | 7 | 0.17 |
| exe:0x0044c3f0 |  | 0.00 / 0.01 | 0.09 / 0.36 | 50.4 | 7 | 0.35 |
| exe:0x00456f90 |  | 0.02 / 0.09 | 0.09 / 0.29 | 4.3 | 109 | 0.47 |
| MGameD3D:0x10005120 |  | 0.02 / 0.53 | 0.08 / 2.02 | 16.2 | 24 | 0.39 |
| MGameGL:0x1000e6c0 |  | 0.00 / 0.02 | 0.08 / 0.31 | 18.3 | 8 | 0.15 |
| MGameD3D:0x1000503a |  | 0.01 / 0.02 | 0.08 / 0.29 | 21.5 | 5 | 0.11 |
| exe:0x0042dba0 |  | 0.00 / 0.02 | 0.05 / 0.14 | 59.5 | 1 | 0.06 |
| exe:0x0046cf70 |  | 0.00 / 0.01 | 0.04 / 0.31 | 58.4 | 4 | 0.23 |
| MGameGL:0x1000cce0 | vertex_loop_light | 0.01 / 0.08 | 0.04 / 0.21 | 94.6 | 2 | 0.19 |
| exe:0x00456710 |  | 0.00 / 0.01 | 0.03 / 0.10 | 18.6 | 5 | 0.09 |
| exe:0x00480d00 |  | 0.00 / 0.02 | 0.03 / 0.23 | 80.8 | 1 | 0.08 |
| MGameD3D:0x10004fe0 |  | 0.02 / 0.21 | 0.03 / 0.25 | 171.6 | 0 | 0.00 |
| MGameD3D:0x10005126 |  | 0.01 / 0.19 | 0.02 / 0.71 | 5.0 | 24 | 0.12 |
| exe:0x0042c2b0 |  | 0.00 / 0.01 | 0.02 / 0.04 | 25.8 | 1 | 0.03 |
| exe:0x0042c320 |  | 0.00 / 0.01 | 0.02 / 0.04 | 19.0 | 1 | 0.02 |
| exe:0x0042afd0 |  | 0.00 / 0.02 | 0.01 / 0.03 | 14.3 | 1 | 0.01 |
| MGameD3D:0x10004fea |  | 0.00 / 0.01 | 0.01 / 0.11 | 62.0 | 0 | 0.00 |
| exe:0x0047b810 |  | 0.01 / 0.03 | 0.01 / 0.03 | 11.3 | 1 | 0.01 |
| exe:0x00459640 |  | 0.00 / 0.01 | 0.01 / 0.09 | 44.5 | 1 | 0.04 |
| MGameGL:0x1000e000 |  | 0.01 / 0.03 | 0.01 / 0.02 | 0.1 | 208 | 0.02 |
| exe:0x0042b3c0 |  | 0.00 / 0.01 | 0.00 / 0.02 | 6.5 | 1 | 0.01 |
| exe:0x0042af50 |  | 0.00 / 0.01 | 0.00 / 0.02 | 5.4 | 1 | 0.01 |
| exe:0x00459720 |  | 0.00 / 0.02 | 0.00 / 0.06 | 2.1 | 40 | 0.08 |
| exe:0x00447950 |  | 0.00 / 0.01 | 0.00 / 0.04 | 52.0 | 1 | 0.05 |
| exe:0x00447580 |  | 0.00 / 0.00 | 0.00 / 0.04 | 49.6 | 1 | 0.05 |
| exe:0x0042bb90 |  | 0.00 / 0.02 | 0.00 / 0.04 | 40.1 | 1 | 0.04 |
| exe:0x004472d0 |  | 0.00 / 0.00 | 0.00 / 0.04 | 45.8 | 1 | 0.05 |
| exe:0x00447a60 |  | 0.00 / 0.00 | 0.00 / 0.03 | 39.6 | 1 | 0.04 |
| exe:0x0046bd40 |  | 0.00 / 0.00 | 0.00 / 0.02 | 7.9 | 0 | 0.00 |
| exe:0x00447670 |  | 0.00 / 0.01 | 0.00 / 0.03 | 32.2 | 1 | 0.03 |
| exe:0x0047b170 |  | 0.00 / 0.01 | 0.00 / 0.01 | 5.3 | 1 | 0.01 |
| exe:0x0063b9f0 |  | 0.00 / 0.01 | 0.00 / 0.01 | 3.0 | 1 | 0.00 |
| exe:0x00428c70 |  | 0.00 / 0.01 | 0.00 / 0.02 | 3.5 | 7 | 0.02 |
| exe:0x004474e0 |  | 0.00 / 0.01 | 0.00 / 0.01 | 17.3 | 1 | 0.02 |
| MGInput:0x10018f39 |  | 0.00 / 0.00 | 0.00 / 0.00 | 1.1 | 1284 | 1.37 |
| exe:0x00426b80 |  | 0.00 / 0.00 | 0.00 / 0.01 | 36.1 | 3 | 0.11 |
| exe:0x00459610 |  | 0.00 / 0.00 | 0.00 / 0.00 | 0.0 | 6 | 0.00 |
| exe:0x00456640 |  | 0.00 / 0.00 | 0.00 / 0.00 | 0.0 | 7 | 0.00 |

4 others: not sampled on the console and at most one call a frame.

In short: the drawing of meshes costs core 0 ~4 ms a frame on average and up to ~12 ms in the busiest
section (MGameGL 0x1000db40 down to src/dx6: ~30 µs a mesh); exe 0x46cef0 and 0x46d050 (the scene
walk's object draws) ~1 ms on average, up to 2-4 ms; MGameGL 0x1000d290/0x1000cf30 rare (0.4 calls
a frame) but ~0.4 ms each, so up to ~6 ms in the window where they run (the result screen's
models). Everything else is under ~0.5 ms even at its worst.


## The game's sorts for drawing (2026-11-10) ✅ / 🔶

Owner's question: with fast builds, is there a sort for drawing in the game that the depth buffer
makes useless? Searched statically on the patched exe, MGameGL, MGameD3D (sr2-patcher's section
included) and SR2.dll: every function decompiled (generated/study/sortscan, ignored), scanned for
swap loops and for sorted inserts into a linked list (scratch scripts), each hit read.

| where | what it sorts | by | why it is there | console cost |
|---|---|---|---|---|
| exe 0x418b00 (the race frame's draw) | the cars, at most 8 (slots 0x4d64bc) | depth of the camera minus the car (3D device +0x40, 0x10003990), bubble sort, farthest first | then each car's +0x80 (0x44aec0: the scene's +0x24 `near_models_draw` 0x45d4a0 around the car, then the car's +0x28): back to front, for what is blended over another car 🔶 | under 0.01 ms: ≤ 28 compares and 8 depth calls a frame |
| exe 0x47b610 → 0x47b810 | a pass's groups, gathered in 0x5530fc | a key at [[group+0xc]+0xc], descending | 0x47b610 sets the state (group +0x14, +0x20) and flushes (0x47b7a0) only when the key changes: a state sort, not a depth sort | 0.01 ms own a frame, 11 µs a call (run13, the table above) |
| exe 0x448370 | the players (≤ 4) by race time | time, 0 as 0x7fffffff | the result's ranking: game logic, not drawing | — |

The other hits are the C library's (number to text): exe 0x489c61, MGameGL 0x10005833, MGameD3D
0x10008767, 0x100098b7, SR2.dll xtoa and 0x10009910. Nothing sorts polygons or meshes by depth: the
meshes go to the device in the scene walk's order and the depth buffer orders the opaque ones.

Verdict: nothing to remove under `--fast-inaccuracy`. The car sort is a painter's order the depth
buffer does not replace (a blended part drawn before what is behind it hides it, or blends over
the wrong colour) and costs microseconds; the state sort lowers the state changes the GPU sees
(removing it adds binds) and costs 0.01 ms. D14 asks a measured gain: neither has one to give. The
draw order the fast build already changes is src/dx6's own (platform/gl/gfx_gl/batch.c: opaque
draws by texture). Not measured: shots with the car sort removed (it would show where it matters).

## Read only by code that never runs (owner, 2026-11-11) ✅

Owner: « other graphics parts like the draw counters: a seeming use by the logic that is only
debug ». Two ways a frame-side write can look read by the logic:
- **a reader that runs**: the effects probe sees it (pass 2's four bridges). Debug code never
  runs in retail, so it is never one of these; the probe's false readers come from its blind spot
  instead (host writes into recycled memory: analysis/exe/visibility_logic.md §3);
- **a reader in the code that never runs**: only a reading of the code shows it.
`study/tools/dead_readers.py` lists every global written by code that ran (traces/fxall/*) whose
readers all never ran. Of 74 hits (MGameD3D 13, MGameGL 13, exe 48), checked against
analysis/<module>/functions.txt:
- **debug only, graphics data**: MGameD3D's draw statistics (+0x12764, +0x12d58-0x12d7c), read by
  the stats method 0x10007880 for the debug overlay 0x428140, which needs `DebugDLL.DLL`
  (docs/game/hle/exe/visibility.md « Who reads the draw counters »). The only family found.
- **debug only, not graphics**: `NagaSp`'s pointer [0x4e64b4] (0x426df0, 0x428200) and the debug
  pause [0x5a2660] (docs/game/runtime.md « Other facts »).
- **graphics read by graphics** (MGameGL): readers of the drawing paths the runs did not take,
  e.g. 0x1000d090 (the faces' other path, faces.md), 0x1000c8e0; the rest are the lift's split
  chunks (no function starts there).
- **exe, not graphics**: screens and network code the scenarios do not visit (the network
  objects [0x4eac10]/[0x4eac14], the frame's setup globals 0x5b22xx read by 0x42c1c0-0x42f8d0 ❓).
So no other graphics write is held on core 0 by a debug reader. What holds the frame side
there are pass 2's bridges, real readers that run: 0x425170 → 0x424e90 (proven: f8_force
diverges) and 0x47b470 → the step (proven: a drop diverges); 0x418f30's view distance (+0x88, one
store) and 0x44c430's level and hidden state (+0x220, +0x174) read by 0x449db0 🔶, not yet tested
by a forced run as 0x10003e30 was.

**Bridges 1 and 3 measured (2026-11-11)** ✅: the cars' level +0x220 scaled at the draw (0x44c430
as Game HLE, `lod_far` 300 % written into +0x220): arcade's opponents diverge from step 2921;
the threshold [[0x50afdc]+0x88] scaled (200 %): the RNG and every car from step 1419. Both are
read by the logic. The enhancements now leave them as the game computes them
(docs/game/hle/exe/cardraw.md).
