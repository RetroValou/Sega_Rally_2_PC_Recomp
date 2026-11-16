# The Game HLE routines: what they compute

One page per subsystem, as `src/hle/` and (later) `src/game/` are split
(src/hle/README.md « Files »). Each page is the written specification a
readable kernel is written from (rules.md « Readable layer » 5): what the
routine computes, its inputs and outputs, the contract its shim keeps, the
checks that prove the description, its measured weight. The list of the
routines, their cores and short lines: `analysis/hle/registry.toml` and the
table generated from it in src/hle/README.md.

How to read a page: written from our analysis (addresses, offsets, the
computation in words; no instruction or listing of the target). ✅ on a
« Computes » means the shim written from that description gives the lifted
code's registers, flags, memory and x87 window call by call (`GAMEHLE=check`)
over the runs its « Check » names. « Calls » is how often it runs (🔶 an
estimate); measured weight and gain are in the registry.

| module | pages |
|---|---|
| exe | [terrain](exe/terrain.md), [matrix](exe/matrix.md), [visibility](exe/visibility.md), [crt](exe/crt.md), [grid](exe/grid.md), [objects](exe/objects.md), [fade](exe/fade.md), [sprites](exe/sprites.md), [collide](exe/collide.md) |
| MGameGL | [lighting](MGameGL/lighting.md), [lights](MGameGL/lights.md), [cull](MGameGL/cull.md), [mesh](MGameGL/mesh.md), [widescreen](MGameGL/widescreen.md) (sr2-patcher) |
| MGameD3D | [draw](MGameD3D/draw.md) (sr2-patcher) |
| MGInput | [pad](MGInput/pad.md) |
| Title | [bgrow](Title/bgrow.md) (sr2-patcher) |

## Role in the game (owner, 2026-11-09: « say how sure you are »)

What each routine is *for* in the game, beyond what it computes. ✅ follows from a verified
fact (the checked computation, the module it lives in, the call it ends in, sr2-patcher's code
in its section); 🔶 deduced (its callers, where and when it runs, what the draws show), not
proved by an intervention (docs/readable-layer.md §4a); ❓ open, with the lead. A role moves to
✅ only with its proof written here; open ones belong in study/questions.md as well.

| entry | name | role in the game | sure? | basis |
|---|---|---|---|---|
| `exe:0x452570` | `scene_list_draw` | draws the stage's scenery models that are in view, once a frame | 🔶 | ✅ it ends in the draw path and runs once a frame; « the stage's fixed scenery »: 0x1000d440 names its meshes as a model's own data and the freeze finds them unchanged |
| `exe:0x452af0` | `scene_entry_cull` | visibility test of one scenery entry against the camera's view | ✅ | the view matrix and the four side planes (0x10003e30/0x10003bf0's checked computation) |
| `exe:0x45e2f0` | `object_cull_draw` | an object's visibility test, then its draw | ✅ / ❓ | the test and the draw ✅; which objects (far 10 000: large or distant ones?) ❓ |
| `exe:0x479040`, `0x4784b0`, `0x477830`, `0x478390`, `0x4785a0` | `ground_*` | find the ground triangle under a point and its contact data: the road surface under a wheel or an object | 🔶 | ✅ a triangle mesh on the x/z plane with y up (structs point3, the height along +4); « a wheel or an object »: the lead from what it computes and its weight in a race, not traced to its callers |
| `exe:0x477700` | `ground_triangle_normal` | the slope (unit normal) and the height above the road at a point | 🔶 | ✅ normal and height over the plane; « the road »: as above |
| `exe:0x479990`, `0x4797b0`, `0x479850`, `0x4798f0` | `matrix_*` | the game's own 3D maths: points placed through the current matrix, its rotations | ✅ / ❓ | the arithmetic ✅; which objects it places (car parts, the camera?) ❓ |
| `exe:0x488a77` | `crt_floor` | the C library's floor() | ✅ | analysis/exe/library.txt (the MSVC run-time's signature) |
| `exe:0x454500`, `0x4547b0`, `0x454360` | `grid_pass`, `grid_pass2`, `grid_snap_point` | many small items placed on an 8-unit grid and drawn in one batch | ❓ | runs only on some courses (arcade's and champ10_1's second ones); lead: roadside billboards, the crowd, trees |
| `exe:0x45d4a0` | `near_models_draw` | the models of the 128 slots near a point drawn | ❓ | lead: roadside objects near the car or the camera |
| `exe:0x46cfc0` | `object_items_draw` | draws an object's parts (its items), each with its colour fade | 🔶 | ✅ each item to its draw path and 0x4810b0; « parts »: the items are meshes |
| `exe:0x4810b0` | `object_color_fade` | fades a mesh's vertex colours between two colour sets by a factor | ❓ | the computation ✅; the effect on screen ❓ (lead: light and shade along champ10_1's first course, steps 2000-3749, where it fades ~6 000 vertices a frame) |
| `exe:0x491670` | `color_lerp` | blends two colours by a factor | ✅ | the checked computation |
| `exe:0x454cf0` | `sprites_draw` | flat screen-space sprites (three-vertex) projected and drawn by the 2D device | 🔶 | ✅ projected and drawn as XYZRHW; what they show ❓ (lead: spray, dust or flares; runs on champ10_1's second course) |
| `MGameGL:0x1000c5f0`, `0x1000c850`, `0x1000c870`, `0x1000c2d0`, `0x1000c700` | `light_*` | the vertex lighting of lit models: the sun (one direction), point lights, a second colour term | ✅ / 🔶 | ✅ normal · light direction, the point lights' weights; which models are lit (cars, objects) 🔶; the point lights appear on champ10_1's first course only 🔶 |
| `MGameGL:0x1000b330`, `0x1000b520`, `0x1000b690`, `0x1000b6b0`, `0x1000b6e0` | — | the light manager: lights added, chosen per bounding sphere, all lit, cleared | ✅ | the point lights 0x1000c2d0 reads are the ones these write (the globals at 0x10012958-64) |
| `MGameGL:0x10003e30`, `0x10003bf0` | `sphere_cull`, `sphere_planes_test` | frustum culling: is a bounding sphere in the camera's view | ✅ | the checked computation (view matrix, near/far, four planes) |
| `MGameGL:0x1000cce0`, `0x1000d440`, `0x1000db40` | `vertex_loop_light`, `mesh_draw_type_a`, `mesh_draw` | a model's mesh drawn (copied, lit, sent to Direct3D) | ✅ | they end in DrawIndexedPrimitive (src/dx6 receives the draws) |
| `MGameGL:0x10003a80` | `patcher_widescreen_project` | sr2-patcher's widescreen: the projection widened | ✅ | its code is in sr2-patcher's section, the widescreen patch (manifest/raw-comparison.toml) |
| `MGameD3D:0x10005170` | `patcher_draw_indexed_hook` | sr2-patcher's hook: the 3D draws straight to DrawIndexedPrimitive | ✅ | sr2-patcher's section and patch |
| `MGInput:0x10008630` | `input_action_update` | the controls: one input action (a button or an axis) updated each frame, dead zone and presses | ✅ / ❓ | ✅ MGInput's action update with the pad (`pad_curve` acts on it); which action ❓ |
| `Title:0x10131000` | `patcher_bg_row_copy` | the title screen's background picture copied to the screen | ✅ | sr2-patcher's .bg patch; seen on the title screen |

## Checks over several routines

Check of the MGameGL pair (2026-11-03, with `sse_cvt_i32` first): probe more than
1 048 576 calls, arcade more than 20 971 520, SALU more than 17 825 792: 0 differ.

All five with `hle_cvt_i32` (2026-11-03, `GAMEHLE=check`; the log's counts are per
routine): arcade 42 991 616 calls, SALU 97 517 568 (`0x10003e30` 20.7 M and 76.8 M,
`0x1000c850` 14.5 M and 18.4 M, `0x10003bf0` 1.0 M and 2.1 M, `0x1000c5f0` alone
6.7 M and 0.2 M; `0x478390` as above): 0 declined, 0 differ. With `GAMEHLE=1`: the
traces of arcade, SALU and menus equal to the exact build's and every shot equal
(5/5, 5/5, 9/9).

The round of 2026-11-06 (exe 0x4810b0's fast loop, 0x4547b0, 0x45d4a0, 0x454cf0's
helpers inline): check champ10_1 0x4547b0 5 941, 0x45d4a0 95 502, 0x4810b0 1 026 580
calls, 0 differ (0x454cf0 and 0x46cfc0 only their known check artefacts); arcade
3.1 M and SALU 2.1 M checked calls, 0 differ; GAMEHLE=1 (build/linux_fast, FAST=1):
probe, menus, arcade, SALU traces equal to gc_* and shots 7/7, 9/9, 5/5, 5/5 equal to
h4_*, gate 1 24/24; champ10_1 trace equal to h4 and 6/6 shots (traces/f5_*, fc5_*,
f4_champ10_1).
