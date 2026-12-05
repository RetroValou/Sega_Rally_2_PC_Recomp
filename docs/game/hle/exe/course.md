# The course drawn (exe)

What the routines compute ([how to read these pages](../README.md)). Written as Game HLE for
reading (owner, 2026-11-13: the course is a 3D model that hardly moves; once readable, its
drawing can be optimised). Read on the patched exe's lifted code, 2026-11-13. Where they sit:
[raceframe.md](raceframe.md) (0x418b00 → the tasks → 0x47c280 → 0x47bed0) and
[visibility.md](visibility.md) (0x47bed0, 0x47c050, 0x47b610).

The course's level of detail: 0x47c050 keeps a node whose level (+0x6c) is not above the
settings' `[[0x50afdc]+0x4c]`. Measured over champ10_1 (a temporary probe, 2026-11-13): that
threshold is 2 and the nodes' levels are 0, 1 and 2 only: every node is kept, the course is
drawn at its highest detail already.

## `exe:0x47b170` — `scene_distances`

**Computes** ✅ — `(ecx the scene)`, plain `ret`. z = the renderer `[0x50b110]`'s +0x564c (its
+0x5648 stored first at 0x5530e4, then overwritten by z; eax ends with z's bits, edx with
+0x5648's). Then, each an x87 product stored to float: the scene's +0x226c = z × its +0x28;
`[0x54de3c]` = `[0x553500]` × z; `[0x54e2bc]` = z × the float at 0x4956fc. Flags untouched.

**`draw_far` for the sections** (2026-11-22, owner: cliffs pop; fast builds, never in check
builds; src/hle/exe/course.c, secwalk.c, MGameGL/device.c `dev_3da0`, src/dx6/d3d/detail.c). Until
then draw_far scaled only the sphere test 0x10003e30 (the objects); the course's sections kept the
game's distances. Measured over champ10_1 at 1280x720 (a temporary print, traces/df0_champ): bucket
0's limit `[0x54de3c]` 170, the detail buckets' `[0x54e2bc]` 100, the switch to the simpler node
(+0x226c) 100, the lateral +0x22f0 30, zoom 1; the sections' sphere test (+0xf8, MGameGL
0x10003da0) against MGameGL's far [BASE+0x128e4] 160 to 240 by course; the fog's end 120.7 in most
races (86 to 288 by course and moment). So the detail buckets were dropped at 100, inside the fog's
reach. With draw_far not 100: 0x47b170 multiplies `[0x54de3c]` by draw_far's factor (0x47b170 runs
every frame; the adaptive detail moved that factor until its removal, 2026-11-30) after storing it; the walks compare every detail bucket with
`[0x54e2bc]` times that factor (course.c `course_detail_limit`, mask `COURSE_DETAIL_FAR`); the section walks 0x47b8b0 and 0x47bb00 set `d3d_sections_test` around their +0xf8, and
0x10003da0's native code then compares with MGameGL's far times the same factor (the cars' calls of
the same test keep the game's far).

**What touches the game's state** ✅ (arcade, draw_far 150, against traces/cn_arcade, 2026-11-22):
the sections' sphere test alone and bucket 0's limit alone leave the trace identical
(traces/df2_nolim, df3_only0); the detail limit on all buckets made the RNG diverge from step 1761
(traces/df1_arcade, df3_onlydet). Bucket by bucket (traces/df4_k*): 4 from step 2831, 5 from 3400,
6 from 1761; 1, 2, 3, 7, 9, 10, 11 identical. What buckets 4-6 hold that draws the RNG ❓ (animated
pieces: the crowd, flags 🔶). With the mask 0xE8E (buckets 4-6 at the game's distance) the six
scenarios' traces equal cn_* (traces/df5_*). **The owner took buckets 4-6 too** (2026-11-22, the
gap accepted as obj_view's): with draw_far not 100 the game's state differs from the game's
(arcade's RNG from step 1761, traces/df6_arcade); at 100 (every non-enhanced build) arcade and SALU
equal cn_*, gate 1 24/24 (traces/df6_off_*).
The level of detail stays `course_lod`'s. The projection's far plane already goes out with draw_far
(d3d/detail.c). The fog stays the game's.
**The sky cut the far scenery** ✅ (2026-11-27, owner at 500 and 1000 %): its domes reach only the
game's far distance (160-240 units) and were drawn over whatever lay past them; with draw_far the sky
goes to the far depth (option `sky_far`), sky.md « draw_far: the sky at the far depth ».
**The smallest draw_far that draws the whole course** ✅ (2026-11-27, owner; the sky fixed; pixels off
by more than 8 levels from the 2000 % shot, shots before the run's first state divergence only):

| draw_far | the special course (14 shots) | arcade (23-30) | champ10_1 (23, its first ~13 000 steps) |
|---:|---|---|---|
| 100 % | 2 978 px a shot, worst 10 712 | 173, worst 783 | 544, worst 965 (2 shots) |
| 200 % | 271, worst 1 456 | 18, worst 90 | 19, worst 110 |
| 300 % | 45, worst 218 | 13, worst 51 | 19, worst 59 |
| 400 % | 25, worst 56 | 10, worst 48 | 15, worst 41 |
| 500 % | 21, worst 44 | 14, worst 49 | 16, worst 47 |
| 1000 % | 9, worst 19 | 13, worst 50 | 17, worst 45 |

From 400 % the shots are within the noise of 2000 % (10-25 px a shot, the textures' filtering); 300 %
is close but for the special course's farthest pieces. The special course's traces are equal at every
%; arcade's and champ10_1's RNG part with draw_far even with buckets 4-6 at the game's distance
(build/linux_fast_sky4, COURSE_DETAIL_FAR 0xE8E: from step 5 975 to 13 276), so champ10_1's later
courses (Riviera) are not in this table (earlier: 500 % draws what 1000 % draws there). traces/sw_sp_*,
sx_arc_*, sx_champ_*. The Vita's default became 350 % (owner).

## Which of the scene's flows are frozen ✅ (2026-11-23)

Measured with the study build `SCENETAG=1` (removed 2026-12-05, its findings kept here; platform/linux/Makefile; src/dx6/d3d/scenetag.c, the
tags set in src/hle/exe/scene.c): every draw tagged by the flow that makes it, the freeze's verdict
counted (d3d/freeze.c `fz_decide_in`), `fz_check=1` on (every frozen copy compared with the game's
bytes at every draw). 29 runs, fast build at 84a849b: probe, menus, arcade, arcade_v2, SALU,
champ10_1, attract (the 12 ADV demos), the 19 CAR demos, the owner's console runs vita_run1-4
(years 2 to 5): 224 251 frames of 0x47b610. Traces and shots of the six usual scenarios identical
to cn_* (traces/stag_*). **No frozen copy changed in any run** (no « found changed at frame »).

| Flow | draws a frame | unlit frozen | lit frozen | what is not frozen |
|---|---|---|---|---|
| 0x46cfc0's items (the course's nodes, 0x47c050) | 58.3 | 98.93 % | 94.11 % | probation (3 / 30 draws a mesh), meshes on pages of known writers (`mobile`: 20.6 k unlit, 31.7 k lit draws, the town and the championship), 1.6 k lit banned |
| bucket 0, 0x47b610's sorted pieces (class 0x49db78) | 20.9 | 99.98 % | 79.37 % | lit: 625 k draws of a banned lit source (two sizes at one address), championship runs only (champ10_1, vita_run1-4) |
| buckets 3, 4, 5, 12 (classes 0x49d714; 0x49d5b0 for 4, 5, 12), 8 (0x49d664) | 1.0 together | 98.7-99.9 % | 91.7-98.2 % | probation only: never mobile, never banned, never changed |
| buckets 2 (0x49d9f8), 9 and 10 (0x49d61c) | 0.03 | 0 % | 0 % | no static hint (not a model's own data) or a banned lit source: never frozen |
| buckets 1 and 6 | 0 | — | — | their pieces (12.3 a frame in bucket 1, 0.9 in bucket 6) make no draw of their own: they feed a batch drawn later (🔶 the scene list's quads) |
| buckets 7 and 11 | — | — | — | always empty |
| the rest of 0x47bed0 (0x470ff0, 0x47b170) | 0.72 | 99.87 % | 94.14 % | probation |
| outside the scene pass (cars, sky, HUD, 2D) | 59.8 | 24.3 % | 55.6 % | 6.76 M draws with no static hint |

The buckets' lists (the pieces and their « visible » answers, hashed per frame) change in 1-3 % of
the frames where they are not empty (bucket 1: 3 387 of 99 267), with the camera. A mesh is never
drawn by two flows (`shared` 0 everywhere).

So the buckets 1 to 12 weigh about one draw a frame: the frozen scenery is the course's nodes
(0x46cfc0) and bucket 0. Every frozen draw still runs, on core 0, its item's chain (0x46cdd0,
the lamps' choice +0x20, 0x4810b0, mesh_draw) and d3d_draw (record, state, the freeze's lookup):
the short-circuit of TODO.md « A frozen course item's whole chain short-circuited ».

## `exe:0x46d050` — `scene_batch_draw`

**Computes** ✅ — `(ecx the renderer; batch)`, thiscall, `ret 4`: `[this]`'s +0x64 with the
batch (`[this]` pushed as its `this`).

## `exe:0x46cec0` — `scene_items_end`

**Computes** ✅ — `(ecx the renderer)`, plain `ret`: `push esi`; the 3D device `[this+4]`'s +0xf0
(0) and +0xe8 (0); the current material `[this+0x9a80]` = −1; `pop esi`.

## `exe:0x46cdd0` — `scene_item_states`

**Computes** ✅ — `(ecx the renderer; item)`, thiscall, `ret 4`. `push esi, edi`. The item's
material (+0xc): 0x78 or more and not −1 → −1 in the item. When it differs from the renderer's
current one (+0x214): it becomes the current one, the 3D device `[this+4]`'s +0xac (material);
then, by the material's flags `[[this+0x18] + 4·material]` (−1 or 0: none): none → the
device's +0xf0 (0) and +0xe8 (0); bit 1 → +0xf0 (1), +0xe8 (0); else bit 3 → +0xf0 (0), +0xe8
(1); else nothing. Then the mesh `[item+4]`: when its first word is not the current texture
`[this+0x9a80]`, it becomes it and `[this]`'s +0x54 (the mesh). `pop edi, esi`.
🔶 +0xf0 and +0xe8 read as the blending and the depth writes (the transparent pieces).

## `exe:0x46cef0` — `scene_item_draw`

**Computes** ✅ — `(ecx the renderer; item)`, thiscall, `ret 4`. `push esi, edi`. A material
(not −1) with bit 3 in the flags table: 0x46d8f0 (the item) and return. Else: the mesh's first
word not the current texture → `[this]`'s +0x54 (the mesh), then it becomes the current one;
the material not the current one → the device's +0xac (material), then it becomes the current
one; `[this]`'s +0x64 with the item's +0 (its draw). `pop edi, esi`.

## `exe:0x46d8f0` — `scene_item_keep_transparent`

**Computes** ✅ — `(ecx the renderer; item)`, thiscall, `ret 4`. `sub esp, 0x10`, `push esi`;
nothing more when 0x100 items are kept (`[this+0x9a84]`, signed compare). Else `push ebx, edi`:
the item's centre (+0x10, three words) copied to a local and put through the 3D device
`[this]`'s +0xe8 in place; its depth (lane 2) compared with the near plane `[this+0x5640]`
(x87 `fcomp`, `test ah, 0x41`): not beyond it, the key 0; else the device's +0x40 on that depth
(a float in st0, `fst` to the argument's slot), 1.0 when it is not below the float at 0x495314.
The entry at `this + 0x9a88 + 0x58·n`: +0 = 1, +4 = the key's low 24 bits, +8 = the mesh's
(+4) first word (its texture), +0xc = the material, +0x10.. the device's +0x8c (its current
matrix), +0x50 = `[this+0xf688]`, +0x54 = the item; `[this + 0xf288 + 4n]` = the entry; n + 1.
These are the pieces 0x47b610 draws by material after the opaque ones.

## `exe:0x47b470` — `scene_collect_reset`

**Computes** ✅ — `(ecx the scene)`, plain `ret`, at the start of each frame's scene (0x47bed0).
`push ebx, ebp, esi, edi`. Bit 1 of each section's +0x14 cleared: `[this+0x18]` sections, 0x60
bytes apart from `[this+0x20]` (a do-while: at least one). Then the 13 buckets at
`[this+0x22d8]`, 0xc bytes apart: the first node (+4), when there is one, has its chain (+8)
handed to 0x47b510 (thiscall the bucket) and cut, and is cut from the bucket; a node still at
+4 gets 0x45de70, then its deleting destructor (vtable +0, argument 1) and is cut; the second
chain (+8) is deleted from its tail, node by node, by the same destructor. `[0x5534fc]` = 0;
the registers popped. These are last frame's collected nodes, allocated again by the passes
that follow (0x47b8b0 / 0x47bdb0).

## `exe:0x47bdb0` — `scene_collect_section`

**Computes** ✅ — `(ecx the scene; section index, camera point)`, thiscall, `ret 8`; the pass
0x47bed0 takes when the scene's +0x22e4 is set and bit 4 of `[0x50b108]`'s +0x44 is clear.
Nothing for a negative index. The section `s` = `[[this+0x22dc] + 4·index]` (0x60 bytes each
from `[this+0x20]`), its first word `w`; the variant `v` = `[this+0x22e4]`, unless, by the race
block's +0x54 (`k`): `k` = 2 with its mode (+0x38) 1, 2 or 3 → the byte after `w` in the pairs at
0x4a13b0 (ended by 0xff), when `w` is there; `k` = 3 → `[0x54e244]` = 0, then the point's x below
the float at 0x49debc → `[0x54e244]` = 1 and `v` = 0x10, else its z below the float at 0x495a40
and its x below the float at 0x4a144c → `v` = 5 (x87 compares). Bit 2 of the race block's +0x44:
`v` + 6. Then 0x485210 (`k`, the point) and 0x47bb00 (the section, `v`, that result). `v` lives
in the first argument's slot. ✅ (2026-11-24) `v` is the **depth** of 0x47bb00's walk
(secwalk.md: each level walks the children with depth − 1, nothing at 0): champ10_1 gives 5 (race
block +0x54 = 2) and 10 (= 3). The earlier reading (« the course's parts per mode », 🔶) was wrong.

**The walk's depth and draw_far** ✅ (2026-11-24, owner: at 1000 % scenery missing ahead at night,
not only fogged). draw_far scaled every distance but not this count of sections. Measured on
champ10_1's Riviera (steps 18000-19700, draw_far 1000, a temporary count, traces/rivs1000*): of the
59 sections of the zone, 21-32 were reached at depth 10, some within 120 units missing (behind or
beside the camera in those frames: the shots there did not change), all 58-59 at depth 40. Since:
with draw_far not 100 the pushed depth is `ceil(v × draw_far's factor)` (the adaptive one until 2026-11-30), the
slot keeps the game's v (course.c hle_47bdb0). The fog stays the game's (the other half of what the
owner saw: what is drawn past its end is the fog's colour).

**The walk's depth and the zones are not adapted** ✅ / 🔶 (2026-11-26, owner on the console at Riviera:
after a U-turn the scenery already passed disappears; « pieces of the map far away, behind or ahead,
do not appear »; none on the PC). The card's graphics.txt had draw_adapt=1, and the adaptive factor
also scaled the walk's depth (a count of sections, not a distance: at 0.8 the walk stops at 8
sections instead of the game's 10, whole far pieces gone in every direction, back when the pressure
falls) and the zones' extra distance (under 100 % the game's zones, whole zones coming and going).
Since: the depth is `ceil(v × draw_far as set)` (detail.c `d3d_far_factor_max`) and the zones'
extra distance the game's bucket-0 limit × (draw_far as set − 1); the distances (sphere tests,
buckets) still adapt down to draw_min. With no pressure both equal the earlier values: champ10_1 at
1000 % traces and 45 shots = traces/fog_f17_1000 (traces/f19_1000), at 100 % = cn_champ10_1
(traces/f19_champ10_1). Also measured that day on the PC at 1000 % on Riviera: no pop with the render
thread (traces/wt1000) or a 128 MB guest window as the console's (build/linux_fast_win,
traces/ww1000). On the console: to see 🔶.

**What was left on the first course at 500 % (owner: « trees far away at the fog's edge pop », on the PC
too; put aside the same day, 2026-11-26)** 🔶 / ❓. Probe (traces/c1_500*, c1_d1000, build/fogc/popan_c1b.py):
course_lod 500 swaps 537 sections' models at 400-600 units (simpler ↔ detailed, the detailed carrying
the trees), none below 600 with course_lod 1000 (c1_500c), yet the owner still saw trees pop on the
PC with course_lod 1000, and with the walk's depth at 20 × the game's (a `walk_depth` option, tried,
removed). Not the sphere test 0x10003e30 (e30_force: no change, c1_500f), not 0x45d4a0's +0xf8 test
scaled (c1_500n: no change; tried, removed). The probe's pops at ~100 units straight ahead were the
opponents' cars. A frame-by-frame look at steps 2000-3190 (traces/c1shots) found camera motion only.
Next, when taken up again: record the owner's run (run.py --record) and replay it frame by frame at the
moment seen.

**What still limits the view at 1000 %: the fog, not a cut** ✅ (2026-11-26, owner: « a soft limit
at 1000 %, does 2000 % show everything? », and « is the fog's colour the PC game's? »). Measured on
champ10_1 (scenario with a shot every 500 steps, build/fog/champ_shots.txt; fast build with the
wide walk, all four distances at 100, 1000, 2000):
- **How far the scenery is drawn** (a temporary histogram of every drawn vertex's eye depth,
  world × view's z, in the render thread's draw, d3d.c; traces/fogd100, fogd1000, fogd2000): the
  fog runs from 19-75 to **118-186 units** by course; at 100 % the vertices stop at 200-500 units,
  at 1000 % at 500-1000 (a few to 1500), **at 2000 % the same** (step 3000: +2 900 vertices in
  750-1000 units, of 30 000; the other steps within 1 %). 1000 % already draws all the course
  holds; what is past the fog's end is drawn in the fog's colour, flat.
- **The shots** (traces/fog_f1000, fog_f2000; and a study build with the fog off, linux_fast_nofog,
  traces/fog_nf*): 1000 % against 2000 % 0-95 px a shot until the game's states part (step 9500:
  5 479 px, the car's shadow); with the fog off at 1000 % the far rows of trees and walls are there
  (Riviera s20000, the snow stage s15000), with the fog on they are pale shapes of the fog's
  colour on the sky. **The « soft limit » is the fog's ramp**, from its start to its end. The sky
  (2-5 draws a frame without fog) is not the fog's colour: at 100 % little is drawn past the fog's
  end, so the difference never showed; at 1000 % the fog-coloured scenery lies on the sky and shows
  it. Nothing to scale further: the fog stays the game's (owner, 2026-11-20, 2026-11-24).
- **The fog's colour is the target's**: the pixels of the oracle's (the patched game under Wine,
  traces/fog_or) most common sky or fog colour, by course, against the exact build (fog_ex), the
  fast build at 100 and 1000 % (fog_f100, fog_f1000): the same colour within 1 level (45,57,74;
  128,166,175; 248,248,255; 79,82,99 ...). The colour is the render state's (D3DRENDERSTATE_FOGCOLOR,
  d3d.c `rs[34]`), red from bits 16-23. The fast build's other differences from the oracle (50-100 k
  px a shot, ±1-2 levels) are in the textures (filtering), not in the fog or the sky. A Windows
  driver of the time may round the fog differently ❓ (no capture of the PC game on period
  hardware, docs/design.md D11).
- **A global change of the fog's colour does not bring it closer to the sky** ✅ (2026-11-26, owner:
  « could a slightly different colour, a global constant, match the scenery better? »). Pixels fully
  in the fog are the fog's colour exactly, so the test needs no build: champ10_1 at 1000 %
  (traces/fog_f17_1000 with the fog, fog_nf1000 without, same trace), on each shot the fog's colour
  F, the sky's pixels within 6 px of the fully fogged ones S (unchanged without fog), the scenery
  hidden under the fog D (build/fogc/an.py, an.txt). 25 shots where that sky is found: mean |F − S|
  5.9, 7.8, 10.1 levels (R, G, B), mean S − F +2.4, +1.3, +0.9: the game's colour is already the
  sky's beside it. Error over the three channels: F × 0.9 15.2, × 0.95 10.75, **× 1 7.92**, × 1.05
  10.39; F − 6 10.21, F − 3 8.49, **F + 0 7.92**, F + 3 9.13. What is left is per course and per
  frame (Riviera 19500-20000: F 128,166,175, the sky beside 117,148,154; the snow stage 0), the
  sky's own texture; the scenery (D 10-60 levels) is the fog's opposite, dark under a pale sky. The
  fog stays the game's.

**Riviera's far buildings popping on the console** ✅ / 🔶 (2026-11-26, owner). Measured on the PC
(champ10_1 steps 16000-22000, Riviera; a temporary probe of every 3D draw keyed by its guest
vertices, its eye-space box each frame, build/fogc/popan5.py; traces/rv100, rv200, rv500, rv1000,
ra_old, ra_new): objects of radius 5 or more appearing fully inside the view and staying (the race's
start left out):

| setting | true pops (nothing there before) | model swaps (simpler and detailed) |
|---|---|---|
| 100 % | 116 at 150-200 units, 26 at 100-150 | 184 at 100-200 |
| 200 % | 164 at 300-400 (past the fog's end) | 217 at 200-400 |
| 500 % | 8 (a buffer the game rewrites, not scenery) | 109 at 400-600 |
| 1000 % | the same 8 | none |
| 200 %, the adaptive detail at its floor (0.8) | 130 at 100-150, 60 at 150-200 | 176 at 100-150 |

So 500 % and 1000 % show the same scenery on Riviera (500 %'s swaps lie past the fog's end), and
the adaptive detail at its floor draws the scenery nearer than the game itself. The card's sr2.log
(the enhanced probe of 2026-11-25) shows how it got there: the start-up's loads and menus took the
pressure to 1.00 before the first race (« 4 changes, now pressure 1.00 (course 0.8, scenery 0.8,
cars 0.8) »), and it came back up one notch after 60 frames under 13.5 ms, which Riviera rarely
gives. Changes (src/dx6/d3d/detail.c far_adapt): a loading frame (over 200 ms) sets the pressure
back to 0, each race starting at full detail; the way back up one notch after 20 frames under
14.5 ms, 10 frames apart (owner: « faster »); the floor stays 80 % (owner: « let them go down to
80 % if necessary »; a version keeping the scenery and course_lod above the game's own was
measured, ra_new, and not kept). On the console: not measured yet 🔶.

## `exe:0x485210` — the zone's mask

**Computes** ✅ (read on the patched exe's lifted code, 2026-11-28) — `(k, point)`, stdcall,
`ret 8`. The table at 0x4d0150, 12 bytes a course k: a function, a list of circles, their count.
No function: eax = 1, ecx and edx the list and the count, the flags of `test` on 0. Else the
function is called with (point, list, count) pushed (cdecl, `add esp, 0xc` after: the flags are
that add's). Four functions are met:
- **0x484d30** (point, list, n): circles of 16 bytes (x, z, r², mask). For each, from the first,
  dx = point.x − x and dz = point.z − z (x87, from floats), dz² + dx² compared with r²: below (C0,
  so unordered too) gives that circle's mask; after the n-th, 1. A do-while: n = 0 is not handled
  (the shim declines it). ecx ends on the circle reached (or one past the last), edx on the count
  left (0 past the last), esi pushed and popped.
- **0x484d80**: in the race modes 1 and 2 (`[[0x50b108]+0x38]`) 0x484d30 on the list at 0x4a29a0
  (6 circles), else on the table's; its arguments pushed again.
- **0x484dd0**: `[0x54e2b8]` = 100.0, then 0x484d30 on the table's list.
- **0x484e00**: edi = the race block's +0x54 (the course); `[0x54e2b8]` = 50.0; when the point is
  in the circle at 0x4d0028 (x, z, r² at +0, +4, +8), the 3D device `[0x50b114]`'s +0xec (this,
  out 0x553530, in 0x4d00b8; stdcall), and when the float at 0x4952f4 is below the output's first
  float, `[0x54e2b8]` = 120.0. The mask does not depend on this test. Then, course 14: the circle
  at 0x4d0038 (inside: the word at 0x4d0044), then three boxes on x/z at 0x4d0088, 0x4d0098,
  0x4d00a8 (A < x < B and C < z < D, the four floats in that order; masks 0x80, 0x100, 0x40000);
  other courses: the circle at 0x4d0048 (inside: the word at 0x4d0054), then for course 15 the
  boxes at 0x4d0058 and 0x4d0068 (mask 8) and 0x4d0078 (0x10); else 0x484d30 on the table's
  list. Each box entered stores z's bits in the point's argument slot and in a register (edx,
  then eax, then ecx for the first, second and third box).
The x87 code goes four deep and comes back balanced.

**The shim** (src/hle/exe/course.c `hle_485210`; 2026-11-28, owner): the four functions natively,
the stack slots and registers as the lifted code leaves them, the device call of 0x484e00 made
through the game's method. Declines a return slot that is not the lift one, another function, an
empty list. draw_far's wider mask (`course_zone_mask_wide`) asked the lifted 0x485210 at 256 points
a frame on 0x484e00's courses, a device call each; it now asks the native test, which writes
nothing (the device test changes only `[0x54e2b8]`).

## `exe:0x47b8b0` — `scene_collect_course`, the course's level of detail

**Computes** ✅ — `(ecx the scene; k, the camera point)`, thiscall, `ret 8`, the pass 0x47bed0
takes unless the scene's +0x22e4 is set. `sub esp, 0x1c`, four pushes. The mask m = 0x485210 (k
= the race block's +0x54, the point). For each of the `[this+0x18]` sections (0x60 bytes from
`[this+0x20]`) with `section+0x14 & m`:
- its centre (+0x18) through the 3D device `[0x50b114]`'s +0xe8 into a local, its radius
  (+0x24) after it, the device's sphere test +0xf8 on them; outside, the next section;
- d = 0x46b7a0 (|centre|, x87) less the radius, or the float at 0x4952f4 when inside the
  radius; d stored over the point's argument slot;
- **the level of detail**: d below the scene's +0x226c (0x47b170: the zoom × the scene's
  +0x28) → the section's **detailed node** (+4); else its **simpler node** (+8), or the
  detailed one when there is none; 0x47c050 on it (the nodes collected for drawing);
- the lateral offset (lane 0) with the radius against the scene's +0x22f0 (x − r, or −(x + r)
  for a negative x): outside it, the section's own list (`[[this+0x22e0] + 4·w]`, w its first
  word, an entry of `[this+0x2270]`) appended to bucket 0 when d is not above `[0x54de3c]`, d
  recorded at `[0x54de44 + 4·[0x5534fc]]` and the count + 1; inside it, for each bucket k of 13
  the section's entry of `[this + 0x2270 + 4k]` appended to bucket k: k = 0 when d is not above
  `[0x54de3c]` (d recorded as above), k = 8 and 12 always, the others when d is not above
  `[0x54e2bc]`.
- `add esp, 0x1c`, `ret 8`.

**Option `course_lod`** (fast builds; percent of the switch distance: 100 by default, 200 in the
enhanced build; owner 2026-11-13: « max the level of detail », as `draw_far` and `lod_far`): the
detailed node is kept up to that percent of the scene's +0x226c; a huge value (10000) keeps
every section detailed. Only the shim's comparison is scaled, guest memory keeps the game's
value. More geometry: more draws for core 0 and core 1 and more triangles for the GPU, hence
the enhanced build only. Picture only, if the traces stay equal (below).

**The visibility zones** ✅ (2026-11-23, owner: « the map loads by pieces »; read on the patched
exe): 0x485210 (k, point), ret 8, reads the course k's entry of the table at 0x4d0150 (a function,
two arguments) and returns its mask, 1 without a function. 0x484d30 (the most common; 0x484d80,
0x484dd0, 0x484e00 are variants) walks the course's list of circles (x, z, r², mask; the second
argument its count): the first holding the point on x/z gives its mask, else 1. 0x47b8b0 and
0x47bdb0 keep only the sections whose +0x14 shares a bit with that mask: the other zones' pieces
are absent, whatever draw_far. With draw_far above 100 % (fast builds, never in check builds;
course.c `course_zone_mask_wide`) the mask also takes those the game's own function gives at 24
points around the camera, then (the same day, owner: spheres of missing scenery at 1000 %, small
zones fell between those points; and 0x484dd0 / 0x484e00 write [0x54e2b8], 0x484e00 the device's
output at 0x553530) exactly: every circle of the course's list within the extra distance
(`zone_list_union`; the lists of 0x484d30, 0x484dd0, 0x484d80's modes 1-2 at 0x4a29a0), 0x484e00's
courses asked at 256 points with what it writes put back. champ10_1: the frozen scenery drawn 336
(400 %, no zones) → 408 (400 %, 24 points) → 499 KB a frame (1000 %, exact; traces/y1000_champ10_1);
at 100 % traces and shots = cn_* (traces/y100_champ10_1).

**draw_far's later cuts** (2026-11-23, owner: 400 % looks like 100 % on the console): the nodes'
sphere tests in 0x47c050 (called from 0x47b8b0 and 0x47bb00) now run with `d3d_sections_test` set
(MGameGL's far times draw_far), the native quads' far depth (0x49e010, visibility.c sq_loop), the
grid pass's (gq_place, [MGameGL+0x128f4]) and the sprites' (sp_fill, [MGameGL+0x128e4]) take the
same factor (exe_shim.h `draw_far_k`). Arcade at 400 %: no shot changed by these (the game's own
distances already reach what this course shows); the frozen scenery drawn a frame +30-65 % against
100 % ([freeze] lines, traces/p400_arcade, p100_arcade), mostly past the fog's end or behind the
ground; at 100 % arcade and champ10_1 = cn_*.

**course_lod in the section walk** (2026-11-23): until then only 0x47b8b0's shim scaled the switch
distance; 0x47bb00's (secwalk.c, the path 0x47bdb0 takes, arcade's) compared with the game's, so
course_lod did nothing there (no « detailed sections » line in arcade's log). Now both. Checked:
arcade at 400 % (draw_far, course_lod, lod_far, view_far) shots differ from the same without the
fix (s2000 2 032 px), course_lod 100 arcade and champ10_1 traces and shots = cn_* (traces/c400_arcade,
cl100_*).

**The shims** (src/hle/exe/course.c): the stack moved as the lifted code moves it
(raceframe.c's `rf_push`/`rf_pop`), the methods called with its registers, the x87 window by
the runtime's push and pop.

**Check** (2026-11-13, traces/crc_*, crf_*): 0x47b170 0 differ over arcade, SALU, champ10_1; 0x46d050 differs in ecx alone (MGameD3D's draw counter counted twice by the check, as 0x1000d440); 0x46cec0 in stack words below esp only (the device's state methods take their early path on the check's second run). GAMEHLE=1 arcade, champ10_1, SALU traces and shots identical to the fast baselines. 0x46cef0 differs in ecx alone, 0x46cdd0 in ecx, edx and stack words below esp only (the device's state methods keep their current state: the check's second run takes their early path); traces/crc2_*, crf2_* traces and shots identical. 0x46d8f0 is never reached in arcade, SALU or champ10_1 (no material with bit 3): untested. 0x47b470 and 0x47bdb0, trace only in the check build (they delete and allocate the frame's nodes): GAMEHLE=1 traces and shots identical (traces/crf3_*), the check build's trace unchanged (traces/crc3_arcade).
