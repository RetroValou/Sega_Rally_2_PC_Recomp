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
  graphics; study/vita-optimisation-early.md « 3. »): exe 0x452570 (with 0x452af0), exe 0x46cfc0,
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
- **0x452af0 (visibility verdicts) → 0x63b030** (24 k) and → MGameGL's lighting.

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
  strip's height clamp (the step), 0x452570's verdicts (the draws, 0x63b030).
Already on core 1: the lighting (five kinds), the fades (0x4810b0, through mesh_color_fade), the
vertex transform, the textures' conversion, the title's .bg. Kernels: mesh_color_fade runs on core
1; strip_node_build, the terrain's and the matrix's stay on core 0 (bridge or awaited answer).

**The lever left** (D14, fast builds, the picture the same, traces equal): a native draw for the
sprite pass, the strip and the grid passes, so that their vertices are made on core 1 from a
snapshot of their items at the draw, core 0 keeping only the bridges (the strip's clamp) and the
state calls; then core 0 no longer builds or copies those vertices.

