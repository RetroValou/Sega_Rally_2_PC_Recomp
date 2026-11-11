# Does the game logic use MGameGL's sphere test 0x10003e30? (exe, MGameGL)

The owner's question (2026-11-11): the sphere test MGameGL `0x10003e30` (`sphere_cull`) serves the
drawing, yet earlier notes said the game logic reads its results, which would be strange for a
visibility test. What exactly does the logic do with it? The answer decides whether the test can
leave core 0 or be approximated.

Every claim here is ✅, measured on the patched eu-p3 build (rule 13), with the run or the read
that proves it. Addresses only; no listing of the game (rule 9).

## The answer

**The game logic does not use `0x10003e30` at all.** ✅
- No caller of `0x10003e30` runs under the simulation step: its 13 exe callers and Champagn's
  `0x10002ec0` run on the game's thread outside the step only (the hot probe's tags, below).
- Every caller uses the verdict for one thing: draw the object or not. Its render states, matrix
  push and pop and model draw are skipped when the sphere is out of view. The only write that
  depends on the verdict outside the drawing calls is `0x456f90`'s colour of its quad (+0x94),
  read by the quad's own draw (+0x70) right after.
- **Forcing every verdict to « visible »** (`e30_force`, below) leaves the game's state identical
  over arcade (16 417 steps), SALU (12 110) and champ10_1 (24 373), and gate 1 is met; only the
  picture changes (arcade: 3 of 5 shots differ, objects past the far distances now drawn).
- The « step-side reads » of its verdict table noted on 2026-11-10 (45 118 over arcade) are an
  artefact of the effects probe, not reads by the logic (below).

**The visibility that does reach the game logic is another test**: the 3D device's `+0xf8`
(MGameGL `0x10003da0`, a view-space sphere against the near and far distances, then the same side
planes, `0x10003bf0`), called by the strip `0x425170` for each of its nodes. A visible node has its
height clamped to the ground and its vertical speed zeroed or damped; the step's particle update
`0x424e90` reads those fields and draws the shared random generator. Forcing that test to
« visible » makes the game diverge (below). This is the mechanism of docs/game/runtime.md « Frame
pacing changes the state ». ✅

## 1. What 0x10003e30 computes ✅

docs/game/hle/MGameGL/cull.md (its Game HLE routine, checked call by call): the sphere's centre
through the current matrix `[MGameGL+0x12c68]`, stored with its radius at `[MGameGL+0x1292c]`;
0 when its near z is at or past the far distance given as argument, or its far z at or before the
near distance `[MGameGL+0x128e0]`; else `0x10003bf0` against the four side planes: 0 outside, 2
crossing the near distance, 1 inside. Pure: it reads the matrix, the planes and the sphere, writes
its scratch `[MGameGL+0x1292c]` and returns the verdict in eax.

## 2. Who calls it, and on which side of the step ✅

Callers from the effects probe's call edges (traces/fxall/g3_arcade/fx.txt and
g3_champ10_1/fx.txt, exact build, every trace equal to its exact baseline); side from the hot
probe's tags (traces/tg_arcade, tg_champ1, tg_champ2: calls under the step 0x470fd0 / outside it):

| caller | calls (champ10_1 run) | under the step | outside it | what it does with the verdict |
|---|--:|--:|--:|---|
| exe 0x452af0 (from 0x452570) | 31 372 250 | 0 | 34 302 178 | the scene list's verdict table → 0x46d240's quads |
| exe 0x454500 (grid pass) | 1 114 298 | 0 | 4 172 | the item's quad appended (+0x70) or not |
| exe 0x45e2f0 (via 0x47b610) | 647 046 | 0 | 771 316 | model drawn (0x46cef0) or not |
| exe 0x456f90 (via 0x47b610) | 538 257 | 0 | 758 258 | quad colour set and drawn (+0x70) or not |
| exe 0x45a4e0 (via 0x47b030) | 500 908 | 0 | 478 301 | model drawn (method +0x48) or not |
| exe 0x459ff0 (via 0x47b030) | 490 752 | 0 | 469 224 | model drawn (+0x64) or not |
| exe 0x457ee0 (via 0x4580a0) | 319 065 | 0 | 525 087 | model drawn (+0x64) or not |
| exe 0x414840 | 55 391 | 0 | 42 480 | model drawn (0x46d050) or not |
| exe 0x457120, 0x459720, 0x459640, 0x458cd0, 0x456ab0, 0x456500, 0x455b60 | ≤ 46 463 each | 0 | all | the same pattern |
| Champagn 0x10002ec0 | 27 898 | 0 | 9 282 | the podium's models |

The callers were read (Ghidra, read-only, 2026-11-11): each is « if the sphere test passes: set
the render states, push the matrix, translate, draw the model, pop ». ✅

## 3. The « step-side reads » were an artefact ✅

The effects probe (platform/common/hotprobe.c, SR2FX) gives each 4-byte guest word its last
writer and counts a read of it by another function as an « escape ». It sees only the lifted
code's accesses: memory the host writes (a file read by ReadFile, a DLL image mapped, a heap block
cleared) keeps its former last writer. So when the memory of a freed verdict table is used again
for data the host loads, every read of that data is counted as a read of `0x452af0`'s verdicts.

The readers it named on the step side (arcade's A lines, writer `0x452af0`), read one by one:

| reader | reads | blocks | what it is |
|---|--:|---|---|
| exe 0x63b030 | 24 000 | 0x11b20010-0x11b61f50 | sr2-patcher's `.bg` row copy: the rows of a background picture loaded from its file |
| exe 0x475570 | 2 982 | the same range | a texture's 16-bit pixels converted in place (a texture loaded from its file) |
| MSelect 0x10023f20 | 695 | 0x12b00010-0x12b00ff0 | the MODE SELECT screen's code, after the race, in memory used again |
| exe 0x46af60, 0x474e80, 0x46b2a0, 0x475cb0, 0x4752b0, 0x47e120 | 2-76 each | 0x12b00xxx | a stage's loading: a scene tree's offsets made pointers, its nodes' vertices pre-transformed, its colours scaled, a file parsed |

None reads a verdict; all read data the host had just put where a verdict table used to be.

## 4. Proof by behaviour ✅

`e30_force` (src/hle/MGameGL/cull.c, a diagnostic of the fast builds, `SR2_OPT_E30_FORCE=1` on
Linux; never in check builds): every call of `0x10003e30` answers 1, « visible »; the batched
paths decline so that each test goes through it. Fast build of 2026-11-11 (after 39fa11f):

| run | trace against the fast baseline | shots | gate 1 |
|---|---|---|---|
| arcade (traces/vf_arcade) | identical, 16 417 steps | 2 of 5 identical | |
| SALU (traces/vf_replay_salu) | identical, 12 110 steps | 5 of 5 | met, 24/24 |
| champ10_1 (traces/vf_champ10_1) | identical, 24 373 steps | 6 of 6 | |

The control, `f8_force` (src/hle/exe/particles.c, `SR2_OPT_F8_FORCE=1`): the strip's `+0xf8` test
(`0x10003da0`) answers « visible » for every node. arcade (traces/vg_arcade): the random
generator differs from step 2157, the player's car from 2158; champ10_1 (traces/vg_champ10_1):
the generator from 2564, the player's car from 2572, then the opponents. The environment
variable alone does not do that: the `e30_force` runs had one too and stayed identical.

## 5. What it allows

For `0x10003e30` (fast builds only, rules.md « Graphics that give up authenticity »: the picture
may change, the state may not; the runs above show it does not):
- **its verdicts can come from somewhere else than core 0's exact test.** The callers still need
  an answer at the moment they draw, so moving it means either verdicts computed a frame early
  on another core from a snapshot (the scene list's spheres, the matrix and planes; a frame late,
  an object entering the view may appear one frame late at the screen's edge: inflate the radius
  by what one frame of camera motion can move), or the drawing that follows moved with it;
- **it can be approximated**: any test that never answers « out » for a sphere the exact test
  finds in view keeps the picture (an object drawn too many is clipped by the GPU, at the cost of
  a draw); answering « out » for one in view removes it from the picture;
- **culling less is not free**: a sphere wrongly kept costs a draw on core 0 (src/dx6's front
  end, the draw path), more than the test saves. The test itself is already cheap where it is
  hottest (exe 0x452570's batch, four lanes at a time on NEON: 1.13 ms a frame on the console in
  champ10_1's first race, run17, with the 2 000 entries' bookkeeping).

For `0x10003da0` in the strip: it must stay exact on core 0 (with the node's clamp), as
src/hle/README.md already says. Its other callers (the sprite pass 0x454cf0, the scene's nodes
0x47c050) are not proven either way here ❓.
