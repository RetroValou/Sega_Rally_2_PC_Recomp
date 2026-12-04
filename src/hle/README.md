# src/hle — the target's hot routines as C (fast-inaccuracy builds only)

The Game HLE shims: rules.md « Game HLE » and « Readable layer », design D13
and D15. At most 500 routines (sr2-patcher's code counted), each checked call by
call against its lifted code, kept unless it makes the console slower. Written
from what each routine computes; nothing of the game is copied. The list is
`analysis/hle/registry.toml`; what each computes, `docs/game/hle/`.

- `game_hle.h`, forced into each module's lift: pcrecomp's entry hook sends an
  address of the module's list (`SR2_HLE_HAS`) to the module's dispatcher, which
  runs the routine (the lifted function returns at once) or declines (the
  lifted code runs).
- `<stem>_hle.c`: a module's table and dispatcher, including its `<stem>/*`;
  a DLL's is linked into that DLL (`BASE_<stem>`, `-DSR2_HLE_MODULE_<stem>`).
- The check (`SR2_GAME_HLE_CHECK`, `hle_dispatch.h`): each call runs natively,
  the machine is put back, the lifted code runs and everything is compared; the
  lifted result is kept. Log: `[hle] <stem> check: N calls, D declined, B
  differ`, per routine `calls/differ` and `(ecx only N)` (0x1000d440 and
  0x1000db40 draw and count twice under the check). A routine of the same
  module reached while another runs natively under the check runs natively,
  unchecked, and logs its writes in the outer routine's log (2026-11-17: checked
  on its own it restarted that log); its calls are counted all the same.

- **What an entry costs, and the calls between routines** (2026-11-18,
  platform/vita/docs/performance-facts.md §4h). A routine reached from lifted code pays
  the lifted entry and the dispatcher: a hash, a tail jump (its first-call set-up is out of
  line). Native code calling a routine skips the lifted entry: `nat_at`, `call_va` and
  `call_atn` (exe/exe_shim.h) go to the exe's dispatcher, or through what MGameGL
  (`sr2_hle_gl_method_at`) and MGameD3D (`sr2_hle_d3d_method_at`) publish (`HLE_MOD_AT`,
  hle_dispatch.h: an address where the module is now, translated to its lift's own); a
  routine that declines or is left out (`SR2_HLE_SKIP`) runs lifted. Guest memory is read
  through `ADDR`, whose base `hle_helpers.h` reads once per function. A routine whose body
  is a few instructions gains nothing over its lifted code but this: the gain comes from
  doing less work, or from being inlined in the routine that calls it (TODO.md NEXT 0 (a3)).

Builds: Linux `make -C platform/linux OUT=../../build/linux_hle GAMEHLE=1`
(`GAMEHLE=check` for the check); the Vita `scripts/build_vita.py
--fast-inaccuracy`; with the hot probe `--hotprobe --fast-inaccuracy`.

## Files

One folder per module, one file per subsystem, named as its kernels in
`src/game/` (`exe/matrix.c` here, `matrix.c` there). The files are included by
their module's `<stem>_hle.c` and never compiled alone.

| file | what |
|---|---|
| `hle_common.h` | includes the two below and game_hle.h |
| `hle_helpers.h` | guest-machine helpers: guest floats, x87 window, flags, cvtss2si |
| `hle_dispatch.h` | the dispatcher `HLE_DISPATCH` (a hash of the table made at load) and the check (`SR2_GAME_HLE_CHECK`, `hle_touch`) |
| `gfx_native.h` | what the HLE and src/dx6 share (D14 paths, direct calls) |
| `exe/exe_shim.h` | guest calls, kept indirect-call targets, flags, the inlined vector helpers |
| `exe/terrain.c` | the ground under a point: 0x478390, 0x4785a0, 0x477700 |
| `exe/matrix.c` | the matrix at [0x54de20]: 0x479990, 0x4797b0, 0x479850, 0x4798f0 |
| `exe/visibility.c` | the scene list's and an object's sphere tests and draws: 0x452570, 0x452af0, 0x45e2f0, 0x46d240 |
| `exe/scene.c` | the scene walk 0x47bed0 (its sort natively), 0x47b610 and its nodes 0x47c050 |
| `exe/textentry.c` | **not a Game HLE routine**: exe 0x47ecd0 asked, a text field is open (the PS Vita's keyboard), it declines (docs/game/hle/exe/textentry.md) |
| `exe/bg.c` | sr2-patcher's bgrow by the native `.bg` picture (D14, not counted) |
| `exe/crt.c` | the library's floor 0x488a77; __ftol and floor calls |
| `exe/grid.c` | the 8-unit grid passes: 0x454360, 0x454500, 0x4547b0 |
| `exe/objects.c` | per-object scene work: 0x45d4a0, 0x46cfc0 |
| `exe/fade.c` | vertex colours: 0x491670, 0x4810b0 |
| `exe/sprites.c` | screen-space sprites: 0x454cf0 |
| `exe/collide.c` | a point against outlines' edges: 0x477600 (0x4770b0 inlined) |
| `exe/objview.c` | an object's view check: 0x45a310 |
| `exe/weather.c` | the falling particles' step (two RNG draws an item): 0x453d20 |
| `exe/vector.c` | the small vector helpers as entries: 0x46b4f0, 0x46b580, 0x46b5a0, 0x46b660, 0x46b670, 0x46b6f0, 0x46b730, 0x46b770, 0x46b7a0, 0x46b820, 0x46b880 |
| `exe/particles.c` | a strip of vertices along a list of nodes: 0x425170, 0x424e90 |
| `exe/depthsort.c` | the deferred list's depth sort 0x46c510 |
| `exe/view.c` | a view's setup before its draw 0x418f30 |
| `exe/raceframe.c` | the race frame's drawing and its relays down to the scene: 0x418b00, 0x41b290, 0x45f1a0, 0x47c280 |
| `exe/course.c` | the course's drawing, written for reading: the collection 0x47b470, 0x47b8b0, 0x47bdb0, 0x47b170; the items 0x46cdd0, 0x46cec0, 0x46cef0, 0x46d050, 0x46d8f0 |
| `exe/secwalk.c` | the course's section tree walked for the draw 0x47bb00 |
| `exe/objloop.c` | the course objects' loops and draws: 0x47af90, 0x47b530, 0x47b030, 0x459ff0, 0x45a4e0, 0x458780, 0x457200, 0x458db0 |
| `exe/crowd.c` | the standing crowd's batch: 0x4562a0, 0x456f90, 0x456710 |
| `exe/cardraw.c` | a car's draw and its level of detail 0x44c430; the body by level 0x44beb0, 0x44ba10, 0x44bab0, 0x44bba0; the parts 0x44c3f0, 0x4436b0 |
| `exe/carparts.c` | under the cars' draws: the parts 0x44c320, 0x443720, 0x46ce90, 0x46cf70 |
| `exe/cardraws.c` | the cars' draws 0x413e30, 0x442b30 |
| `exe/careffects.c` | the cars' effects 0x4855f0, 0x4856a0, 0x485920 |
| `exe/wheelfx.c` | a car's wheel effects in the step 0x449db0 (trace-only) |
| `exe/writers.c` | writers of model vertices told to the freeze (they always decline): 0x482080, 0x414840, 0x484a50, 0x459610, 0x4579d0 |
| `exe/gate.c` | **not a Game HLE routine**: the frame gate 0x4287f0, its own translation unit in every build (`SR2_GATE`, rules.md « Frame gate in C »), the game's pacing and the smooth one (docs/game/hle/exe/gate.md) |
| `MGameGL/gl_shim.h` | the SSE helpers |
| `MGameGL/lighting.c` | vertex lighting: 0x1000c5f0, c850, c870, c700, c2d0 (and c810, c830, c840 reached from the vertex loop) |
| `MGameGL/cull.c` | a sphere's visibility: 0x10003e30, 0x10003bf0, the batch |
| `MGameGL/lighting_defer.c` | the vertex loop's lighting on the render thread (D14) |
| `MGameGL/mesh.c` | meshes: 0x1000cce0, 0x1000d440, 0x1000db40 |
| `MGameGL/widescreen.c` | sr2-patcher's projection 0x10003a80 |
| `MGameGL/faces.c` | a model of four-vertex faces lit vertex by vertex 0x1000cf30 |
| `MGameGL/device.c` | the 3D device's small methods: the matrix stack 0x1000f1d0, f250, f160, f190, fa80, f280, f370, f4f0, f580, f610, f410; 0x10003da0; gl_method_at for other modules' native code |
| `MGameGL/device2.c` | the projection 0x10002980, 0x100039c0; 0x100042d0; the material and lighting 0x1000d6f0, d870, e000, cbe0, c180; the background's vertices e500, e710 |
| `MGameGL/lights.c` | the light manager's methods: 0x1000b330, b520, b690, b6b0, b6e0 |
| `MGameGL/writers.c` | the composed mesh's writer 0x10003fb0 (a freeze notice) |
| `MGameD3D/draw.c` | sr2-patcher's indexed-draw hook 0x10005170 and strip draw 0x10005030; the world matrix 0x10005dd0 |
| `MGameD3D/state.c` | the state methods each object's draw calls: the texture, render states and projection: 0x10004f00, 5360, 5490, 54e0, 5530, 5580, 5760, 5a40, 5d90 |
| `MGLBackground/sky.c` | the background's vertices moved each frame: 0x10003360, 0x10002f80 |
| `MGInput/pad.c` | an input action's update 0x10008630 |
| `MGInput/action.c` | an action's state read from the device's bindings 0x100078b0 |
| `MGInput/xinput.c` | sr2-patcher's XInput query 0x100056c0 |
| `Title/bgrow.c` | sr2-patcher's `.bg` row copy 0x10131000 |
| `Champagn/writers.c` | the podium's writers of model vertices 0x10004720, 0x10006f20 (freeze notices) |

A new routine goes in its subsystem's file (a new file for a new subsystem,
included by `<stem>_hle.c`), its entry in the module's `hle_table` and in the
registry.

## The routines

<!-- BEGIN routines: generated by tools/hle/gen_registry.py from analysis/hle/registry.toml, do not edit -->

Routines: **170 of 500** (the game's 162, sr2-patcher's 8). One line each; the rest of each entry (what it declines, its check, weight and gain) is in `analysis/hle/registry.toml`, what it computes in `docs/game/hle/`, its role in the game and how sure that is in [docs/game/hle/README.md « Role in the game »](../../docs/game/hle/README.md).

| entry | name | what it computes | shim | spec | kernel | core |
|---|---|---|---|---|---|---|
| `exe:0x4436b0` | — | a car's lit parts drawn with their states: colour key off, alpha blend on, the light, their material, then their tree (0x443720) and the renderer's state back | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44ba10` | — | a car's body at level 0: its meshes' textures, materials and draws, no light | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44bab0` | — | a car's body at level 1: its meshes drawn, the projection's two values, alpha blend around the last mesh | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44bba0` | — | a car's body at level 2: its meshes drawn, the projection's two values, the colour copied into the paint's material, alpha blend around the last meshes | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44beb0` | — | a car's body drawn (the car class's +0x64): its colour's texture, the projection's two values, the light, then the level of detail's draw from the table at 0x4bc398 | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44c3f0` | — | a car's parts tree drawn: each node's mesh through 0x46d050, its child tree after it | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44c430` | `car_draw_lod` | a car's draw (slot +0x8c of six vehicle classes): its distance to the camera over the camera's zoom against the view's threshold (hidden), its sphere against the view, the level of detail 0-3 from two distances, the mode and the settings, then its model of that level and its effects drawn | [exe/cardraw.c](exe/cardraw.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x413e30` | `car_draw_others` | the opponents' class's draw (vtable +0x8c): the fog and colour by the car's level, its matrix, the body's model by level, the effects (0x4855f0) and parts (0x44c320 / 0x44c380), the body (+0x64), its shadow's effect, the states put back | [exe/cardraws.c](exe/cardraws.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x442b30` | `car_draw_player` | the player's class's draw (vtable +0x8c): as 0x413e30, plus the replay's +0xec, the player's own light colours in mode 3, the lit parts (0x4436b0), the body's sphere and lights (+0xe8, the light manager's +0x20) and its level raised by 2 with +0x194 | [exe/cardraws.c](exe/cardraws.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x4855f0` | `car_effect` | a car's effect (exhaust, lamps) drawn: its direction (0, 0, 1) turned by its own angles and the camera's, the matrix pushed, its tree walked (0x4856a0), popped | [exe/careffects.c](exe/careffects.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x4856a0` | `car_effect_tree` | an effect's node list: the view direction and the facing dot, the distance by the zoom; facing nodes' sprites set (MGameGL's +0xa8) and drawn (0x485920), children walked | [exe/careffects.c](exe/careffects.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x485920` | `effect_sprite` | a car effect's node sprite: its model's vertices from the node's template (kind 2 scaled by a size from the distance, others by a constant), the sprite's rectangle, colour slot and alpha, its depth through the device's +0xe8, handed to 0x46d560 | [exe/careffects.c](exe/careffects.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x443720` | `car_parts_alpha` | a car's parts drawn with one alpha: each mesh's vertex colours kept in a new buffer, their alpha byte set, the mesh drawn, the colours put back, the buffer freed; children and the list walked | [exe/carparts.c](exe/carparts.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x44c320` | `car_parts_tree` | a car's parts: the node's texture, no light, its material, the parts tree 0x44c3f0, the states back (0x46cec0) | [exe/carparts.c](exe/carparts.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x46ce90` | `node_states` | the renderer's node states: 0x46cdd0 (node), then alpha blend on (the device's +0xe8) when the second argument's +8 is -0x7f | [exe/carparts.c](exe/carparts.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x46cf70` | `node_draw` | a node drawn by the renderer: queued (0x46d8f0) when its material has bit 3 in the renderer's flags, else its states (0x46ce90) and its mesh (MGameGL's +0x64) | [exe/carparts.c](exe/carparts.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x477600` | — | a point and its radius against a list of outlines' edges (0x4770b0 each, x87): the deepest crossing's distance and normal kept | [exe/collide.c](exe/collide.c) | [exe/collide.md](../../docs/game/hle/exe/collide.md) | — | 0 |
| `exe:0x46cdd0` | `scene_item_states` | an item states before its draw: its material (clamped to -1 at 0x78 and up) to the device when it changes, the blend and depth states by the material flags, its mesh texture when it changes | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x46cec0` | `scene_items_end` | after the scene items: the device +0xf0 (0), +0xe8 (0), the current material reset | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x46cef0` | `scene_item_draw` | an item drawn: through 0x46d8f0 when its material has bit 3, else its texture and material when they change, then the renderer +0x64 (its draw) | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x46d050` | `scene_batch_draw` | the renderer batch drawn by its +0x64 | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x46d8f0` | `scene_item_keep_transparent` | a transparent item kept for later: its depth key (0 in front of the near plane, else the device distance capped at 1.0), texture, material, the current matrix and the item into the renderer list of 256 | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x47b170` | `scene_distances` | the scene distances from the camera zoom: this+0x226c, [0x54de3c], [0x54e2bc] | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x47b470` | `scene_collect_reset` | the scene collection reset at each frame: bit 1 of each section cleared, the 13 buckets last frame nodes handed to 0x47b510 or deleted | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x47b8b0` | `scene_collect_course` | the course collected section by section: the mode mask, each section centre through the view and its sphere test, its distance less its radius, the detailed node near (under the scene switch distance) or the simpler one far, 0x47c050 on it, then the section extra lists into the 13 buckets by its lateral offset and two distance thresholds; option course_lod (fast builds) for the detailed nodes always | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x47bdb0` | `scene_collect_section` | one course section collected: its variant chosen by the race mode (a table of pairs, or the camera point against three thresholds), +6 with bit 2 of the race flags, then 0x485210 and 0x47bb00 | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x485210` | — | the mask of the course's zone a point is in: the course's test from the table at 0x4d0150 (0x484d30 its circles, 0x484d80 the race modes' list, 0x484dd0, 0x484e00 its circles and boxes and the device test that sets [0x54e2b8]), 1 without one | [exe/course.c](exe/course.c) | [exe/course.md](../../docs/game/hle/exe/course.md) | — | 0 |
| `exe:0x4562a0` | `objects_batch_open` | a category's batch opened: the 3D device's +0x68 (MGameGL 0x1000e640); natively, the crowd's kept quads reset | [exe/crowd.c](exe/crowd.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 0 |
| `exe:0x456710` | `objects_batch_draw` | a category's batch drawn: the 3D device's +0x6c (MGameGL 0x1000e6c0); natively, the crowd's quads made on the render thread | [exe/crowd.c](exe/crowd.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 1 |
| `exe:0x456f90` | `crowd_stand_draw` | a standing person: the sphere test (far 150), the night colour, its billboard quad into MGameGL's batch (+0x70) | [exe/crowd.c](exe/crowd.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 1 |
| `exe:0x488a77` | `crt_floor` | the library's floor: st0 = floor of the double argument, the control word put back | [exe/crt.c](exe/crt.c) | [exe/crt.md](../../docs/game/hle/exe/crt.md) | — | 0 |
| `exe:0x46c510` | `deferred_depth_sort` | a quicksort of the deferred list's 0x54-byte items by the float at +0x4c, largest first (the scene's transparents, back to front) | [exe/depthsort.c](exe/depthsort.c) | [exe/depthsort.md](../../docs/game/hle/exe/depthsort.md) | — | 0 |
| `exe:0x4810b0` | `object_color_fade` | an object's vertex colours faded between two colour sets by [this+0xd4] | [exe/fade.c](exe/fade.c) | [exe/fade.md](../../docs/game/hle/exe/fade.md) | `src/game/color.c:mesh_color_fade` | 1 |
| `exe:0x491670` | `color_lerp` | two packed colours blended by t, per RGB field | [exe/fade.c](exe/fade.c) | [exe/fade.md](../../docs/game/hle/exe/fade.md) | `src/game/color.c:color_lerp_steps` | 0 |
| `exe:0x454360` | `grid_snap_point` | a point of the grid pass put on the 8-unit grid | [exe/grid.c](exe/grid.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 0 |
| `exe:0x454500` | `grid_pass` | the grid pass: ~220 items put on the 8-unit grid, sphere-tested, appended into one batch | [exe/grid.c](exe/grid.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 1 |
| `exe:0x4547b0` | `grid_pass2` | the second grid pass (0x454500's sibling): up to 0x12b items of 0x60 bytes | [exe/grid.c](exe/grid.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 0 |
| `exe:0x429d70` | `hud_draw` | the race HUD's frame: the state device's states saved and set, the buckets emptied, the elements' callbacks (0x4010d0), the three buckets drawn by texture (__ftol of 1.5 × the count for the indices), the black quad in modes 4 and 5, the states restored | [exe/hud.c](exe/hud.c) | [exe/hud.md](../../docs/game/hle/exe/hud.md) | — | 0 |
| `exe:0x42d5d0` | `hud_glyphs` | n HUD glyph quads written at out (four 32-byte vertices each): corners from (x, y) and the item's offsets, fixed z and rhw, the item's colours, u and v from the glyph table at 0x5aa820 | [exe/hud.c](exe/hud.c) | [exe/hud.md](../../docs/game/hle/exe/hud.md) | — | 0 |
| `exe:0x4797b0` | `matrix_rotate_x` | the matrix at [0x54de20] turned by the negated angle: columns +4/+8 of each row | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | `src/game/matrix.c:matrix_rotate_x` | 0 |
| `exe:0x479850` | `matrix_rotate_y` | the matrix at [0x54de20] turned by the negated angle: columns +0/+8 of each row | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | `src/game/matrix.c:matrix_rotate_y` | 0 |
| `exe:0x4798f0` | `matrix_rotate_z` | the matrix at [0x54de20] turned by the negated angle: columns +0/+4 of each row | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | `src/game/matrix.c:matrix_rotate_z` | 0 |
| `exe:0x479990` | `matrix_transform_point` | a point through the matrix at [0x54de20] (3x3 then translation), outputs as floats | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | `src/game/matrix.c:matrix_transform_point` | 0 |
| `exe:0x45d4a0` | `near_models_draw` | the models of the 128 slots near a point (x/z) drawn | [exe/objects.c](exe/objects.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x46cfc0` | `object_items_draw` | an object's item list: each item through its draw path and 0x4810b0, then 0x46cec0 | [exe/objects.c](exe/objects.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x457200` | `crowd_move_walk` | a person of the moving crowd: its body's node chain drawn (push, translate, a turn for its frame, the part's model, the children, pop) | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x458780` | `crowd_escape_walk` | a person jumping out of the car's way: its body's node chain drawn (push, translate and turns for its frame, the part's model, the children, pop) | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x458db0` | `starter_walk` | the starter's node chain drawn (texture states, push, translate, turns, model, children, pop) | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x459ff0` | `street_lamp_draw` | a street lamp (gaitou) drawn: sphere test, texture and states, its model at its place | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x45a4e0` | `billboard_draw` | a textured billboard (plTex) drawn: its place, sphere test, its quad handed to the renderer (0x45a580 inline: the origin's depth, 0x46d560) | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x46d560` | `item_queue` | an item handed to the renderer: queued (0x46c140 inline: the current matrix through the 3D device's +0x8c, the model, the item, the sort key) when its pass is marked deferred, else drawn at once (declined) | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x47af90` | `objects_step` | the step's loop over the placed course objects: each object's « active » test, then its wake or sleep checks and their follow-ups; then 0x47b530 | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x47b030` | `objects_draw` | the draw loop over the placed course objects: each active one's draw method | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x47b530` | `objects_step_lists` | the step's loop over the 12 category lists of course objects, each object as in 0x47af90 | [exe/objloop.c](exe/objloop.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x47e450` | `car_wheels_draw` | a car's four wheels: texture, states, material, then each wheel's push, translate, three turns, scale, light, mesh draw (0x46d050), pop; the device's methods called natively | [exe/objloop.c](exe/objloop.c) | [exe/cardraw.md](../../docs/game/hle/exe/cardraw.md) | — | 0 |
| `exe:0x45a310` | — | an object's view check (a method, class 0x49dae8): its +0x74 from the normalized direction to a point against another vector, and its distance to that point against a limit sets a flag bit | [exe/objview.c](exe/objview.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x424e90` | `particles_update` | the particles' step: 20 blocks of 40 nodes (0x54 bytes); a live node moved, its height shaken by the RNG, its velocity damped and its fall added, its size shrunk to a floor, its alpha from the size, its life counted down; a block with no live node let go | [exe/particles.c](exe/particles.c) | [exe/particles.md](../../docs/game/hle/exe/particles.md) | `src/game/particles.c:particles_update` | 0 |
| `exe:0x425170` | `strip_build` | a strip's vertices along a list of nodes (their height clamped or f_20 damped), 3 or 5 a node, then an extrapolated slice; the counts at [this+0x2c] | [exe/particles.c](exe/particles.c) | [exe/particles.md](../../docs/game/hle/exe/particles.md) | `src/game/strip.c:strip_node_build` | 0 |
| `exe:0x418b00` | `race_frame_draw` | a race frame drawn: the cars marked visible, the tasks (the scene under them), the cars sorted far to near and drawn, the sky, the scene list, the end state | [exe/raceframe.c](exe/raceframe.c) | [exe/raceframe.md](../../docs/game/hle/exe/raceframe.md) | — | 0 |
| `exe:0x41b290` | `task_draw_callback` | a task draw callback (+0x14) called with its +0x1c when set | [exe/raceframe.c](exe/raceframe.c) | [exe/raceframe.md](../../docs/game/hle/exe/raceframe.md) | — | 0 |
| `exe:0x45f1a0` | `scene_relay` | ecx = [0x505404], a jump to its vtable slot +8 | [exe/raceframe.c](exe/raceframe.c) | [exe/raceframe.md](../../docs/game/hle/exe/raceframe.md) | — | 0 |
| `exe:0x47c280` | `scene_view_draw` | the scene drawn between the device begin (+0x90) and end (+0x98), through the view and the owner +0x40 (0x47bed0) | [exe/raceframe.c](exe/raceframe.c) | [exe/raceframe.md](../../docs/game/hle/exe/raceframe.md) | — | 0 |
| `exe:0x47b610` | `scene_second_pass` | the scene's second pass (after 0x46cfc0): the sorted items by material, then the 12 buckets of node chains, each piece asked +4 and drawn by +0x18; the methods called as the lifted code calls them, the lists walked natively | [exe/scene.c](exe/scene.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x47bed0` | — | the scene drawn: its passes called as the lifted code calls them, the collected entries sorted by their object's +0xc natively (the same exchange, the same order) | [exe/scene.c](exe/scene.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x47c050` | — | the scene's tree of nodes collected into the draw list: each node's centre through the device's +0xe8 and its sphere tested by +0xf8 (MGameGL 0x1000fa80, 0x10003da0 natively), the visible ones listed, children recursively | [exe/scene.c](exe/scene.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x47bb00` | `section_walk` | the course's section tree walked for the frame: each section's sphere through the view (+0xe8) and tested (+0xf8), its level of detail (0x47c050), its entries queued in the 13 draw buckets by distance, its children walked (recursive) | [exe/secwalk.c](exe/secwalk.c) | [exe/secwalk.md](../../docs/game/hle/exe/secwalk.md) | — | 0 |
| `exe:0x462f50` | `sky_task_draw` | the course's sky drawn when the race block asks for it: the fog off, the dome placed at the camera and scaled by its far distance, the light's flash, the three layers (0x4811e0), the fog and states back | [exe/sky.c](exe/sky.c) | [exe/sky.md](../../docs/game/hle/exe/sky.md) | — | 0 |
| `exe:0x4804c0` | `sky_dome_draw` | the sky's dome: its colours blended (0x480460), its material, its draw, the next layer's scale | [exe/sky.c](exe/sky.c) | [exe/sky.md](../../docs/game/hle/exe/sky.md) | — | 0 |
| `exe:0x4807b0` | `sky_clouds_draw` | the sky's clouds: material and states, colours and alpha from the time of day (color_lerp, cvtss2si), drawn once or twice (the light's flash), the next layer's scale | [exe/sky.c](exe/sky.c) | [exe/sky.md](../../docs/game/hle/exe/sky.md) | — | 0 |
| `exe:0x480d00` | `sky_band_draw` | the sky's band at the horizon: its colours blended (0x480c60), the scale, its material and states, its draw | [exe/sky.c](exe/sky.c) | [exe/sky.md](../../docs/game/hle/exe/sky.md) | — | 0 |
| `exe:0x4811e0` | `sky_layers_draw` | the sky's three layers in order (0x4804c0 the dome, 0x4807b0 the clouds, 0x480d00 the band at the horizon), each marked for src/dx6 (d3d_sky_layer) | [exe/sky.c](exe/sky.c) | [exe/sky.md](../../docs/game/hle/exe/sky.md) | — | 0 |
| `exe:0x454cf0` | `sprites_draw` | a pass's screen-space sprites (three XYZRHW vertices each): projected, tested, drawn by the 2D device | [exe/sprites.c](exe/sprites.c) | [exe/sprites.md](../../docs/game/hle/exe/sprites.md) | `src/game/sprites.c:sprite_vertices` | 1 |
| `exe:0x477700` | `ground_triangle_normal` | a triangle's unit normal (turned upwards) and a point's height over its plane | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | `src/game/terrain.c:ground_triangle_normal` | 0 |
| `exe:0x477830` | `ground_contact_from_triangle` | out for a triangle: the triangle, the normal and height (0x477700), the surface bits, then 0x4778e0 when the node asks | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | — | 0 |
| `exe:0x478390` | `ground_find_triangle` | the node's first triangle holding a point on the x/z plane, or 0 | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | `src/game/terrain.c:ground_find_triangle` | 0 |
| `exe:0x4784b0` | `ground_locate_triangle` | the triangle under a point: the node in *slot, its neighbours, then the ground's node groups by their circle; the node found into *slot | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | — | 0 |
| `exe:0x4785a0` | `ground_walk_triangle` | the triangle holding a point, by a walk of at most 16 triangles from the object's current one, or 0 | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | `src/game/terrain.c:ground_walk_triangle` | 0 |
| `exe:0x479040` | `ground_contact` | what lies under a point coming from another: the triangle by the walk or the search, out filled; 1 when out's height is above zero | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | — | 0 |
| `exe:0x46b4f0` | — | a float of the angle table at 0x5ba000 (16-bit index) on the x87 | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b580` | — | a float's square root (sqrtss), stored at 0x5085c4 and loaded on the x87 | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b5a0` | — | a float's reciprocal estimate (rcpss), stored at 0x5085cc and loaded on the x87 | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b660` | — | a float converted to an integer (cvtss2si, the MXCSR's rounding) | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b670` | — | a three-float dot product on the x87 | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b6f0` | — | a three-float vector sum, out = a + b | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b730` | — | a three-float vector difference, out = a - b | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b770` | — | a 4-lane vector normalized in place by rsqrtps | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b7a0` | — | a three-float vector's length on the x87 (fsqrt) | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b820` | — | a vector turned about x by the angle table's sine and cosine | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x46b880` | — | a vector turned about y by the angle table's sine and cosine | [exe/vector.c](exe/vector.c) | [exe/vector.md](../../docs/game/hle/exe/vector.md) | — | 0 |
| `exe:0x418f30` | `view_setup` | a view's setup before its draw: the 3D device's +0x84, the viewport by mode (split screen from the table at 0x4b12f0, a replay's rectangle aligned and moved by the shake), the camera's +0x24, the distance threshold [[0x50afdc]+0x88] = the zoom [[0x50b110]+0x564c] times the exe's constant, the camera's +0xc, the device's +0xec and +0x1c | [exe/view.c](exe/view.c) | [exe/view.md](../../docs/game/hle/exe/view.md) | — | 0 |
| `exe:0x452570` | `scene_list_draw` | the scene list's entries sphere-tested (0x452af0, in one batch), the visible ones drawn, once a frame | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x452af0` | `scene_entry_cull` | an entry's sphere tested by the 3D device's +0x100 (far 75.0), the verdict into the table at [0x4d6a40]+8 | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x45e2f0` | `object_cull_draw` | an object's sphere test (far 10000.0) and, visible, its draw | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x46d240` | — | the scene list's quads, once a frame from 0x452570: each through the device's +0xe8 (MGameGL 0x1000fa80 natively), kept between two depths, colours copied, drawn in batches of 4 000 vertices | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x453d20` | — | the falling particles' step: each view's camera copied (0x4540c0 lifted), a set of 0x20-byte items drifted by two RNG draws each, moved and wrapped under the floor (the 3D device locked around it), a set of 0x60-byte items moved and wrapped, their trails reset | [exe/weather.c](exe/weather.c) | [exe/weather.md](../../docs/game/hle/exe/weather.md) | `src/game/weather.c:weather_drift` | 0 |
| `exe:0x449db0` | `car_wheel_effects` | a car's wheel effects in the step: how it faces the camera (two vectors turned and a dot product, to its +0xe0), its four wheels' positions (0x4794a0), each wheel's surface and the puffs along its way (the car's +0xd4, +0xe4, +0xdc, +0xd8) | [exe/wheelfx.c](exe/wheelfx.c) | [exe/wheelfx.md](../../docs/game/hle/exe/wheelfx.md) | — | 0 |
| `exe:0x414840` | `tri_mesh_step` | a 3-vertex mesh rewritten (state word, x, y, colours) natively and drawn through the device's methods; marked never frozen first | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_triangle_corners` | 0 |
| `exe:0x4579d0` | `object_light_cap` | a course object's mesh colours capped by the course's light after its two calls (0x483930, 0x482690), natively; told to the freeze when the light changes | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_cap_colours` | 0 |
| `exe:0x459610` | `mesh_uv_set` | a mesh's texture coordinates set from pairs (the animated objects), natively; marked never frozen first | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_set_texture_coordinates` | 0 |
| `exe:0x480460` | `sky_colours_480460` | the sky's or the sea's mesh recoloured by the blend of two sets, opaque, natively; told to the freeze as a fade | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_blend_colours` | 0 |
| `exe:0x480790` | `sky_colours_480790` | the sky's or the sea's mesh set to one colour, natively; told to the freeze as a fade (stays frozen) | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_set_colour` | 0 |
| `exe:0x480c60` | `sky_colours_480c60` | the sky's or the sea's mesh recoloured by the blend of two sets, its alpha from a time, natively; told to the freeze as a fade | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_blend_colours` | 0 |
| `exe:0x482080` | `gate_uv_set` | a gate's mesh gets the texture coordinates of a state's set, natively; its vertices told to the freeze as new first | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_set_texture_coordinates` | 0 |
| `exe:0x484a50` | `morph_blend` | a key-framed mesh's positions blended between two frames, natively (0x46b730 and 0x46b7e0 inlined); marked never frozen first | [exe/writers.c](exe/writers.c) | [exe/writers.md](../../docs/game/hle/exe/writers.md) | `src/game/mesh.c:mesh_morph_positions` | 0 |
| `MGameGL:0x10003bf0` | `sphere_planes_test` | a view-space sphere against the four side planes: 0 outside, 2 crossing the near distance, else 1 | [MGameGL/cull.c](MGameGL/cull.c) | [MGameGL/cull.md](../../docs/game/hle/MGameGL/cull.md) | — | 0 |
| `MGameGL:0x10003e30` | `sphere_cull` | a sphere through the view matrix, against the near and far distances, then 0x10003bf0 | [MGameGL/cull.c](MGameGL/cull.c) | [MGameGL/cull.md](../../docs/game/hle/MGameGL/cull.md) | — | 0 |
| `MGameGL:0x10003da0` | — | a view-space sphere against the near and far distances, then the four side planes (device +0xf8) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f160` | — | a matrix (64 bytes) loaded into the stack's top (device +0x88) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f190` | — | the stack's top (64 bytes) copied out (device +0x8c) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f1d0` | — | the matrix stack pushed: the top's 64 bytes copied above it, the top pointer raised (device +0x90) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f250` | — | the matrix stack popped: the top pointer lowered by 64 (device +0x98) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f280` | — | the matrix stack's top multiplied by a 4x4 matrix (device +0xa0: a car's matrix) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f370` | — | the matrix stack's top translated by (x, y, z) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f410` | — | the device's +0xb8: the top's rows 0-2 scaled by x, y, z (NEON lanes in RunFast) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f4f0` | — | the matrix stack's top turned about x by a 16-bit angle, its sine and cosine from the module's table (device +0xcc) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f580` | — | the matrix stack's top turned about y by a 16-bit angle, its sine and cosine from the module's table (device +0xd4) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000f610` | — | the device's +0xdc: the top turned on rows 0 and 1 by the table's sine and cosine (NEON lanes in RunFast) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000fa80` | — | a point through the current matrix (four lanes), or the matrix's translation (device +0xe8) | [MGameGL/device.c](MGameGL/device.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x10002980` | — | the projection matrix made from near, far and the focal values (x87) and set through MGameD3D's +0x140 | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x100039c0` | — | the projection's x set, then 0x10002980 (device +0x3c) | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x100042d0` | — | a 3-vector (16 bytes) normalized in place by rsqrtps | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000c180` | — | a material's colours made ready for the lighting: its two packed colours as floats scaled, its factors | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000cbe0` | — | a vertex's texture coordinates from its position through the matrix's first two columns (an environment map kind, esi/edi) | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000d6f0` | — | the light set up for the current matrix (direction through its rows, its columns kept, the half vector made, rsqrtps) (device +0x50) | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000d870` | — | a material made current: its flags kept, the draw and lighting routines chosen by them and the lights, the vertex format and the cull set through MGameD3D (device +0x54) | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000e000` | — | a point through the current matrix, four lanes, stored at out | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000e500` | — | a 2D batch item placed (as it is or through the matrix) and refused past the far or before the near, else its quad built (0x1000e040, e1e0, e370, e430) | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000e710` | — | a 2D batch item (device +0x70): 0x1000e500, and when kept the batch's cursors moved on a quad | [MGameGL/device2.c](MGameGL/device2.c) | [MGameGL/methods.md](../../docs/game/hle/MGameGL/methods.md) | — | 0 |
| `MGameGL:0x1000cf30` | `faces_light` | a model of four-vertex faces: each face's vertices copied to the output array and lit vertex by vertex (0x1000de00 or 0x1000de30, their lighting routines natively) | [MGameGL/faces.c](MGameGL/faces.c) | [MGameGL/faces.md](../../docs/game/hle/MGameGL/faces.md) | — | 0 |
| `MGameGL:0x1000c2d0` | `light_points` | the point lights' weights, their colours added to a vertex's two colours, clamped | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000c5f0` | `light_directional` | a vertex's packed colour from its normal and the light direction | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 0 |
| `MGameGL:0x1000c700` | `light_kind_directional2` | a vertex's colour (0x1000c5f0) at out+0x10 and its second term at out+0x14 | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000c850` | `light_kind_directional` | 0x1000c5f0's colour at edi+0x10, 0 at edi+0x14 | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000c870` | `light_kind_directional_points` | 0x1000c5f0's colour at edi+0x10, 0 at +0x14, then the point lights (0x1000c2d0) | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000b330` | — | a light added to the manager's list: its point or direction through the current matrix, its reach, colour as floats, 1 / reach squared; kept only if the device sees its sphere (0x10003da0) | [MGameGL/lights.c](MGameGL/lights.c) | [MGameGL/lights.md](../../docs/game/hle/MGameGL/lights.md) | — | 0 |
| `MGameGL:0x1000b520` | — | each light on or off for a sphere: in reach when its squared distance is not above the square of the radii's sum (0x10003f40 inlined); the count lit | [MGameGL/lights.c](MGameGL/lights.c) | [MGameGL/lights.md](../../docs/game/hle/MGameGL/lights.md) | — | 0 |
| `MGameGL:0x1000b690` | — | the lit count set to the light count, the result 0 | [MGameGL/lights.c](MGameGL/lights.c) | [MGameGL/lights.md](../../docs/game/hle/MGameGL/lights.md) | — | 0 |
| `MGameGL:0x1000b6b0` | — | the lit count set to the light count or 0 | [MGameGL/lights.c](MGameGL/lights.c) | [MGameGL/lights.md](../../docs/game/hle/MGameGL/lights.md) | — | 0 |
| `MGameGL:0x1000b6e0` | — | no light: the counts and the normal flag 0 | [MGameGL/lights.c](MGameGL/lights.c) | [MGameGL/lights.md](../../docs/game/hle/MGameGL/lights.md) | — | 0 |
| `MGameGL:0x1000cce0` | `vertex_loop_light` | the vertex loop: each vertex copied to the output array and lit by the module's lighting kind | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 1 |
| `MGameGL:0x1000cd30` | `vertex_loop_texcoord` | the vertex loop of the texture-coordinate materials (the cars' bodies): each vertex's 16 bytes copied, lit by the lighting kind, its uv by 0x1000cbe0, in one native loop | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 0 |
| `MGameGL:0x1000d440` | `mesh_draw_type_a` | a type-0xa mesh's draw, its pre-lit and lit branches | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 0 |
| `MGameGL:0x1000db40` | `mesh_draw` | a mesh drawn by its type (0xa, 0xb, 1, else), after the device's +0x148 | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 0 |
| `MGameGL:0x10003a80` (sr2-patcher) | `patcher_widescreen_project` | sr2-patcher's widescreen projection: the original projection, then out moved to the wider screen | [MGameGL/widescreen.c](MGameGL/widescreen.c) | [MGameGL/widescreen.md](../../docs/game/hle/MGameGL/widescreen.md) | — | 0 |
| `MGameGL:0x10003fb0` | `mesh_compose` | mesh_compose: n mesh vertices made from an array's through the current matrix (0x10003b50 position, 0x10003b90 normal inlined, NEON), or their UVs / colours copied; the pages told never frozen first | [MGameGL/writers.c](MGameGL/writers.c) | [MGameGL/writers.md](../../docs/game/hle/MGameGL/writers.md) | — | 0 |
| `MGameD3D:0x10005030` (sr2-patcher) | — | sr2-patcher's strip draw hook: DrawPrimitive of a triangle strip (src/dx6's d3d_draw when its own), the index total and the draw count | [MGameD3D/draw.c](MGameD3D/draw.c) | [MGameD3D/draw.md](../../docs/game/hle/MGameD3D/draw.md) | — | 0 |
| `MGameD3D:0x10005170` (sr2-patcher) | `patcher_draw_indexed_hook` | sr2-patcher's indexed-draw hook: the 3D draws straight to DrawIndexedPrimitive | [MGameD3D/draw.c](MGameD3D/draw.c) | [MGameD3D/draw.md](../../docs/game/hle/MGameD3D/draw.md) | — | 1 |
| `MGameD3D:0x10005dd0` | — | the world matrix set: the device's SetTransform(WORLD, m), m null the identity; src/dx6's own device called without the import's shim | [MGameD3D/draw.c](MGameD3D/draw.c) | [MGameD3D/draw.md](../../docs/game/hle/MGameD3D/draw.md) | — | 0 |
| `MGameD3D:0x10004f00` | — | the vertex format and draw flags kept for the indexed draw (device +0x94) | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005360` | — | the texture set through the Direct3D device when it changes (a table index, or none), the texture count | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005490` | — | render state 0x1d set when it changes, the state count | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x100054e0` | — | render state 0x1b (alpha blend) set when it changes, the state count | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005530` | — | render states 0x13 and 0x14 (the blend factors) set, the state count + 2 | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005580` | — | render state 0x29 (colour key) set when it changes, the state count (device +0xf0) | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005760` | — | render state 0x1c (fog enable) set when it changes, the state count | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005a40` | — | render state 0x16 (cull mode: 1, 3, or 2 for 0x64) set when it changes, the state count | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10005d90` | — | the projection matrix set (SetTransform 3) | [MGameD3D/state.c](MGameD3D/state.c) | [MGameD3D/state.md](../../docs/game/hle/MGameD3D/state.md) | — | 0 |
| `MGameD3D:0x10018d82` (sr2-patcher) | — | sr2-patcher's texture scan: a new texture's kind (opaque picture, mostly dark, or neither) from its pixels, then the texture create's rest (BASE+0x4129) as the lift's tail | [MGameD3D/texscan.c](MGameD3D/texscan.c) | [MGameD3D/texscan.md](../../docs/game/hle/MGameD3D/texscan.md) | — | 0 |
| `MGameD3D:0x10018ed0` (sr2-patcher) | — | a 16-bit pixel's channels (1555, or 4444 widened to 5 bits), CF when not taken: sr2-patcher's texture scan | [MGameD3D/texscan.c](MGameD3D/texscan.c) | [MGameD3D/texscan.md](../../docs/game/hle/MGameD3D/texscan.md) | — | 0 |
| `MGameD3D:0x10005120` (sr2-patcher) | — | the quad draw with sr2-patcher's wide2d in front: the 2D quad's width tallied, the quad copied and scaled to the buffer (centred, or stretched across), then DrawPrimitive | [MGameD3D/wide2d.c](MGameD3D/wide2d.c) | [MGameD3D/wide2d.md](../../docs/game/hle/MGameD3D/wide2d.md) | — | 0 |
| `MGInput:0x100078b0` | `input_action_read` | an action's state read from the device's bindings: the largest in magnitude, or the first that answers | [MGInput/action.c](MGInput/action.c) | [MGInput/action.md](../../docs/game/hle/MGInput/action.md) | — | 0 |
| `MGInput:0x10008630` | `input_action_update` | an input action's update: without a source, value scaled, dead zone, press counter and events; with one, its sources polled (+0x58) into +0x12c, +0x130, +0x134 | [MGInput/pad.c](MGInput/pad.c) | [MGInput/pad.md](../../docs/game/hle/MGInput/pad.md) | — | 0 |
| `MGInput:0x100056c0` (sr2-patcher) | `patcher_xinput_query` | sr2-patcher's XInput query: a pressed pad button or a stick value below 10 000 answered from the pad's cached state | [MGInput/xinput.c](MGInput/xinput.c) | [MGInput/xinput.md](../../docs/game/hle/MGInput/xinput.md) | — | 0 |
| `Title:0x10131000` (sr2-patcher) | `patcher_bg_row_copy` | sr2-patcher's .bg row copy: the title picture's 640x480 rows into the locked back buffer | [Title/bgrow.c](Title/bgrow.c) | [Title/bgrow.md](../../docs/game/hle/Title/bgrow.md) | — | 1 |
| `Champagn:0x10006e10` | `podium_people` | the podium's people (~200): each one's frame texture (0x10006f20), the device's push, translate, turn, origin and sphere test, visible ones drawn (0x10009760), pop | [Champagn/people.c](Champagn/people.c) | [Champagn/people.md](../../docs/game/hle/Champagn/people.md) | — | 0 |
| `Champagn:0x10004720` | `podium_banner_step` | the podium's banner: four times the key-framed blend (0x1000e3d0), the 16 texture coordinates natively, the draw through the device; never frozen | [Champagn/writers.c](Champagn/writers.c) | [Champagn/writers.md](../../docs/game/hle/Champagn/writers.md) | `src/game/mesh.c:mesh_set_texture_coordinates` | 0 |
| `Champagn:0x10004cb0` | `spray_drop_draw` | one champagne drop: the device's transform calls, the scale, the shared quad's alpha natively, its draw; told to the freeze as a fade | [Champagn/writers.c](Champagn/writers.c) | [Champagn/writers.md](../../docs/game/hle/Champagn/writers.md) | `src/game/mesh.c:mesh_set_colour` | 0 |
| `Champagn:0x10006f20` | `podium_quad_uv` | a podium figure's 4 vertices get a frame's texture coordinates, natively; marked never frozen first | [Champagn/writers.c](Champagn/writers.c) | [Champagn/writers.md](../../docs/game/hle/Champagn/writers.md) | `src/game/mesh.c:mesh_set_texture_coordinates` | 0 |
| `MGLBackground:0x10002f80` | — | the background's vertices turned about a point made in perspective (x87 factor, an object's +0x7c), their texture coordinates written | [MGLBackground/sky.c](MGLBackground/sky.c) | [MGLBackground/sky.md](../../docs/game/hle/MGLBackground/sky.md) | — | 0 |
| `MGLBackground:0x10003360` | — | the background's vertices moved by its flags: texture coordinates or positions scrolled, positions turned, or 0x10002f80 | [MGLBackground/sky.c](MGLBackground/sky.c) | [MGLBackground/sky.md](../../docs/game/hle/MGLBackground/sky.md) | — | 0 |

<!-- END routines: generated by tools/hle/gen_registry.py from analysis/hle/registry.toml, do not edit -->

What each routine computes, its contract, its checks and their history: the
spec pages of `docs/game/hle/` (one per subsystem; the checks over several
routines: `docs/game/hle/README.md`). A new routine: its spec, its
`[[routine]]` in the registry, its shim in its subsystem's file and its
`hle_table` entry, then `python3 tools/hle/gen_registry.py`.

## Which core (rules.md « Game HLE off core 0 », owner 2026-11-06)

The routines run where their lifted function is called: the game's thread,
core 0 on the Vita. Work moves to the render thread (core 1, graphics) or a
thread on core 2 only when the game does not wait for it. The pass of
2026-11-06 over the entries of `game_hle.h` (read from the code and its
callers), kept in the registry's `core` and `core_why`:

<!-- BEGIN cores: generated by tools/hle/gen_registry.py from analysis/hle/registry.toml, do not edit -->

| entry | core | why |
|---|---|---|
| `exe:0x413e30` | 0 (game thread) | calls lifted code (the car's methods, the devices, the effects); writes the car's +0x1e8 and +0x220 the logic reads |
| `exe:0x414840` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x418b00` | 0 (game thread) | a relay: every call under it is the game code on its thread |
| `exe:0x418f30` | 0 (game thread) | calls lifted code (the camera's and the device's methods); its threshold +0x88 is read by the logic (0x457c50) and by the cars' draw (0x44c430) |
| `exe:0x41b290` | 0 (game thread) | a relay: every call under it is the game code on its thread |
| `exe:0x424e90` | 0 (game thread) | draws the RNG once per live node: in fast builds (fx_rng, 2026-12-04) from the particles' own generator, so the game's at 0x4cdc20 no longer depends on them; stays on core 0 (the cars' effect methods, lifted, write the nodes in the step) |
| `exe:0x425170` | 0 (game thread) | the shim on core 0, the pass's strips on core 2 by default (strip_c2=1 since 2026-12-04, runs E0/E1: race 4's particle stretch -0.14 to -0.20 ms). Second version (fast builds, 2026-12-04; the first, posted at the pass, was 0.32 ms slower on the console, run147): the pass of 0x424fd0 posted to the auxiliary worker from 0x418b00 after 0x418f30, where the nodes, matrix and planes are final (strip_probe); core 0 takes each call's result in order and writes the nodes' clamp and damping then; any difference (head, flag, matrix, planes) gives the job up and the pass runs on core 0; 0x424e90 joins. Traces and shots equal (traces/vh_*). Console: 0 of 28 048 calls waited for (run151). |
| `exe:0x429d70` | 0 (game thread) | calls the state device's methods and the elements' callbacks (lifted, core 0); the draws read the buckets the callbacks fill |
| `exe:0x42d5d0` | 0 (game thread) | writes the HUD's buckets, drawn by 0x429d70 on core 0 the same frame; its caller reads eax at once |
| `exe:0x442b30` | 0 (game thread) | calls lifted code (the car's methods, the devices, the effects); writes the car's +0x1e8 and +0x220 the logic reads |
| `exe:0x4436b0` | 0 (game thread) | calls lifted code (0x443720's draws) and the draws read their state at once |
| `exe:0x443720` | 0 (game thread) | calls lifted code (operator new and delete, the device): the heap is the game's |
| `exe:0x449db0` | 0 (game thread) | game logic in the step: the methods it calls draw the RNG and write the particles |
| `exe:0x44ba10` | 0 (game thread) | a sequence of device calls whose state the draws read at once, on core 0 |
| `exe:0x44bab0` | 0 (game thread) | a sequence of device calls whose state the draws read at once, on core 0 |
| `exe:0x44bba0` | 0 (game thread) | a sequence of device calls whose state the draws read at once, on core 0 |
| `exe:0x44beb0` | 0 (game thread) | a sequence of device calls whose state the draws read at once, on core 0 |
| `exe:0x44c320` | 0 (game thread) | calls lifted code (the devices, the renderer) |
| `exe:0x44c3f0` | 0 (game thread) | calls lifted code (0x46d050's draws) and the draws read their state at once |
| `exe:0x44c430` | 0 (game thread) | calls lifted code (the car's methods, the 3D device's); its +0x174 and +0x220 may be read by the car's update 0x449db0 (study/graphics-vs-logic.md, bridge 3) |
| `exe:0x452570` | 0 (game thread) | calls lifted code (the device's +0x28, 0x46d240); its verdicts are read at once by the draws on core 0 (0x46d240); the logic does not read them (analysis/exe/visibility_logic.md: the « step-side reads » were the effects probe's artefact, e30_force leaves the traces identical); in fast builds its verdicts are made a frame early on core 2 (vis_defer, D14, not Game HLE: docs/game/hle/MGameGL/cull.md « The deferred verdicts »), the shim staying on core 0 |
| `exe:0x452af0` | 0 (game thread) | its verdict (eax, the table) read at once by the draw; never by the logic (analysis/exe/visibility_logic.md) |
| `exe:0x453d20` | 0 (game thread) | draws the RNG twice an item (state 0x4cdc20, shared with the game's logic) and calls lifted code: stays on the game's thread |
| `exe:0x454360` | 0 (game thread) | its output (the grid point) read by the caller at once |
| `exe:0x4547b0` | 0 (game thread) | calls lifted code (the devices' methods); with wx_c2 its items but the last are placed in the weather's job on core 2 (grid_c2, grid.md « On core 2 ») |
| `exe:0x4562a0` | 0 (game thread) | calls MGameGL's open (lifted): device state on core 0 |
| `exe:0x457200` | 0 (game thread) | calls the model draws (lifted) per body part |
| `exe:0x4579d0` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x458780` | 0 (game thread) | calls the model draws (lifted) per body part |
| `exe:0x458db0` | 0 (game thread) | calls the model draws (lifted) per part |
| `exe:0x459610` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x459ff0` | 0 (game thread) | calls the devices' methods (lifted) and the model's draw |
| `exe:0x45a310` | 0 (game thread) | under the step: eax read by its caller, the object's +0x2c and +0x74 read by game logic |
| `exe:0x45a4e0` | 0 (game thread) | calls the devices' methods and the renderer (lifted) |
| `exe:0x45d4a0` | 0 (game thread) | calls the device's methods (lifted) for each model; nothing it writes is read by the step (2026-11-10), but the draws it calls run on core 0 |
| `exe:0x45e2f0` | 0 (game thread) | calls the lifted draw path; its writes read on core 0 (8 294 step-side reads, 2026-11-10) |
| `exe:0x45f1a0` | 0 (game thread) | a relay: every call under it is the game code on its thread |
| `exe:0x462f50` | 0 (game thread) | a relay: every call under it is the game code on its thread (draws, states, the matrix stack) |
| `exe:0x46b4f0` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b580` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b5a0` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b660` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b670` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b6f0` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b730` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b770` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b7a0` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b820` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46b880` | 0 (game thread) | its caller reads the result at once |
| `exe:0x46c510` | 0 (game thread) | its caller 0x46c210 draws the sorted list at once, through the device's methods (lifted) |
| `exe:0x46cdd0` | 0 (game thread) | the device state methods and the draws are game code |
| `exe:0x46ce90` | 0 (game thread) | calls lifted code (0x46cdd0, the device) whose state the next draw reads at once |
| `exe:0x46cec0` | 0 (game thread) | the device state methods are game code |
| `exe:0x46cef0` | 0 (game thread) | the device state methods and the draws are game code |
| `exe:0x46cf70` | 0 (game thread) | calls lifted code (the queue, the device) |
| `exe:0x46cfc0` | 0 (game thread) | calls each item's lifted draw path and 0x4810b0 (its fades on core 1 already); its writes read by MGameGL's lighting (both sides) |
| `exe:0x46d050` | 0 (game thread) | its method draws through the game code |
| `exe:0x46d240` | 0 (game thread) | calls the devices' state methods and the batch's draw (lifted, core 0); the batch's vertices read by that draw. In fast builds the vertices are made on core 1 (native_quads, D14, not Game HLE: docs/game/hle/exe/visibility.md « The native draw »), the depth tests and the state calls staying on core 0 |
| `exe:0x46d560` | 0 (game thread) | writes the renderer's deferred list, read by its flush (0x46c210) on core 0 the same frame; calls the device's +0x8c |
| `exe:0x46d8f0` | 0 (game thread) | the device methods are game code; 0x47b610 reads the list in the same frame |
| `exe:0x477600` | 0 (game thread) | game logic under the step: its results read by its caller at once |
| `exe:0x477700` | 0 (game thread) | its outputs (normal and height) read by the caller at once |
| `exe:0x477830` | 0 (game thread) | out read by the caller at once |
| `exe:0x478390` | 0 (game thread) | eax the triangle found, read by the caller at once |
| `exe:0x4784b0` | 0 (game thread) | eax the triangle found, read by the caller at once |
| `exe:0x4785a0` | 0 (game thread) | eax the triangle found, read by the caller at once |
| `exe:0x479040` | 0 (game thread) | eax and out read by the caller at once |
| `exe:0x4797b0` | 0 (game thread) | the matrix, read by the next 0x479990 call |
| `exe:0x479850` | 0 (game thread) | the matrix, read by the next 0x479990 call |
| `exe:0x4798f0` | 0 (game thread) | the matrix, read by the next 0x479990 call |
| `exe:0x479990` | 0 (game thread) | its outputs (the point) read by the caller at once |
| `exe:0x47af90` | 0 (game thread) | under the step: its callees change the objects' state and draw the RNG |
| `exe:0x47b030` | 0 (game thread) | calls the objects' draws (lifted code) |
| `exe:0x47b170` | 0 (game thread) | read by the scene passes right after it |
| `exe:0x47b470` | 0 (game thread) | it deletes game objects (operator delete) on the game thread |
| `exe:0x47b530` | 0 (game thread) | under the step: its callees change the objects' state |
| `exe:0x47b610` | 0 (game thread) | every piece is drawn through the game's own methods (lifted code): nothing to move |
| `exe:0x47b8b0` | 0 (game thread) | the device methods and 0x47c050 run on the game thread; the buckets are read by the draw in the same frame |
| `exe:0x47bb00` | 0 (game thread) | the buckets it fills are drawn right after on core 0; it calls lifted code (the device, 0x47c050) |
| `exe:0x47bdb0` | 0 (game thread) | its callees allocate the frame nodes on the game thread |
| `exe:0x47bed0` | 0 (game thread) | calls the scene's lifted passes and 0x46cfc0; the sorted entries read at once by 0x46cfc0 |
| `exe:0x47c050` | 0 (game thread) | its list read at once by 0x47bed0's sort and 0x46cfc0's draws on core 0 |
| `exe:0x47c280` | 0 (game thread) | a relay: every call under it is the game code on its thread |
| `exe:0x47e450` | 0 (game thread) | calls lifted code (the device's methods and 0x46d050) and reads their results |
| `exe:0x480460` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x4804c0` | 0 (game thread) | a relay: every call under it is the game code on its thread (draws, states, the matrix stack) |
| `exe:0x480790` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x4807b0` | 0 (game thread) | a relay: every call under it is the game code on its thread (draws, states, the matrix stack) |
| `exe:0x480c60` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x480d00` | 0 (game thread) | a relay: every call under it is the game code on its thread (draws, states, the matrix stack) |
| `exe:0x4811e0` | 0 (game thread) | a relay: every call under it is the game code on its thread (draws, states, the matrix stack) |
| `exe:0x482080` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x484a50` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `exe:0x485210` | 0 (game thread) | its mask read at once by the section passes 0x47b8b0 / 0x47bdb0 |
| `exe:0x4855f0` | 0 (game thread) | calls lifted code (the vector helpers, the device, 0x485920) |
| `exe:0x4856a0` | 0 (game thread) | calls lifted code (the vector helpers, the device, 0x485920) |
| `exe:0x485920` | 0 (game thread) | x87 window and frame slots read by its caller; calls the effect's +4 method, the device's +0xe8 and 0x46d560 (the renderer's list, core 0) |
| `exe:0x488a77` | 0 (game thread) | st0 is the result |
| `exe:0x491670` | 0 (game thread) | eax is the result |
| `MGameGL:0x10002980` | 0 (game thread) | src/dx6's projection is read by the next draw, on core 0 |
| `MGameGL:0x100039c0` | 0 (game thread) | src/dx6's projection is read by the next draw, on core 0 |
| `MGameGL:0x10003a80` | 0 (game thread) | the projected point, read at once |
| `MGameGL:0x10003bf0` | 0 (game thread) | the verdict, read at once |
| `MGameGL:0x10003da0` | 0 (game thread) | its caller reads its result or the state it leaves at once (the matrix stack, the verdict, st0) |
| `MGameGL:0x10003e30` | 0 (game thread) | the verdict, read at once |
| `MGameGL:0x10003fb0` | 0 (game thread) | writes the mesh vertices the draws that follow read on core 0 |
| `MGameGL:0x100042d0` | 0 (game thread) | the light's vectors are read by the next lit draw on core 0 |
| `MGameGL:0x1000b330` | 0 (game thread) | the manager's state is read on core 0 right after it, by the mesh draws (0x1000d290, 0x1000d440) and the point lights (0x1000c2d0) |
| `MGameGL:0x1000b520` | 0 (game thread) | the manager's state is read on core 0 right after it, by the mesh draws (0x1000d290, 0x1000d440) and the point lights (0x1000c2d0) |
| `MGameGL:0x1000b690` | 0 (game thread) | the manager's state is read on core 0 right after it, by the mesh draws (0x1000d290, 0x1000d440) and the point lights (0x1000c2d0) |
| `MGameGL:0x1000b6b0` | 0 (game thread) | the manager's state is read on core 0 right after it, by the mesh draws (0x1000d290, 0x1000d440) and the point lights (0x1000c2d0) |
| `MGameGL:0x1000b6e0` | 0 (game thread) | the manager's state is read on core 0 right after it, by the mesh draws (0x1000d290, 0x1000d440) and the point lights (0x1000c2d0) |
| `MGameGL:0x1000c180` | 0 (game thread) | the lighting that follows reads them on core 0 |
| `MGameGL:0x1000c5f0` | 0 (game thread) | called alone, its caller reads the colour; from the vertex loop it is lit on core 1 (defer_light) |
| `MGameGL:0x1000cbe0` | 0 (game thread) | its caller reads the result at once |
| `MGameGL:0x1000cd30` | 0 (game thread) | its caller draws the output array at once |
| `MGameGL:0x1000cf30` | 0 (game thread) | its output (vertices with their colours) read by 0x1000d290's draw right after on core 0; the colours depend on the face (normal, parameters), not on the vertex alone, so defer_light's per-vertex hand-over does not fit as it is |
| `MGameGL:0x1000d440` | 0 (game thread) | called by lifted code (0x1000db40) and calls the lifted 0x1000cce0/0x1000d290 paths; its work for core 1 (the copy, the freeze, the lighting) is already src/dx6's |
| `MGameGL:0x1000d6f0` | 0 (game thread) | the light's vectors are read by the next lit draw on core 0 |
| `MGameGL:0x1000d870` | 0 (game thread) | the routines it picks are called by the next draw on core 0 |
| `MGameGL:0x1000db40` | 0 (game thread) | called by lifted code; returns to it; its draws already handed to src/dx6 (the copy is the snapshot core 1 draws from) |
| `MGameGL:0x1000e000` | 0 (game thread) | its caller reads the result at once |
| `MGameGL:0x1000e500` | 0 (game thread) | the batch's draw reads its cursors and vertices on core 0 |
| `MGameGL:0x1000e710` | 0 (game thread) | the batch's draw reads its cursors and vertices on core 0 |
| `MGameGL:0x1000f160` | 0 (game thread) | its caller reads its result or the state it leaves at once (the matrix stack, the verdict, st0) |
| `MGameGL:0x1000f190` | 0 (game thread) | its caller reads its result or the state it leaves at once (the matrix stack, the verdict, st0) |
| `MGameGL:0x1000f1d0` | 0 (game thread) | its caller reads its result or the state it leaves at once (the matrix stack, the verdict, st0) |
| `MGameGL:0x1000f250` | 0 (game thread) | its caller reads its result or the state it leaves at once (the matrix stack, the verdict, st0) |
| `MGameGL:0x1000f280` | 0 (game thread) | the matrix stack's top is read by the next draw on core 0 |
| `MGameGL:0x1000f370` | 0 (game thread) | the matrix stack's top is read by the next draw on core 0 |
| `MGameGL:0x1000f410` | 0 (game thread) | its caller reads the matrix at once |
| `MGameGL:0x1000f4f0` | 0 (game thread) | the matrix stack's top is read by the next draw on core 0 |
| `MGameGL:0x1000f580` | 0 (game thread) | the matrix stack's top is read by the next draw on core 0 |
| `MGameGL:0x1000f610` | 0 (game thread) | its caller reads the matrix at once |
| `MGameGL:0x1000fa80` | 0 (game thread) | its caller reads its result or the state it leaves at once (the matrix stack, the verdict, st0) |
| `MGameD3D:0x10004f00` | 0 (game thread) | read by the next draw on core 0 |
| `MGameD3D:0x10005030` | 0 (game thread) | src/dx6's draw recording on core 0, as 0x10005170 |
| `MGameD3D:0x10005120` | 0 (game thread) | the draw itself is called from it, and its callers read the draw's counters |
| `MGameD3D:0x10005360` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005490` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x100054e0` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005530` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005580` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005760` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005a40` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005d90` | 0 (game thread) | src/dx6's state is read by the next draw, on core 0 |
| `MGameD3D:0x10005dd0` | 0 (game thread) | the device's matrix state is src/dx6's on the game's thread; the draws that read it copy it into their job |
| `MGameD3D:0x10018d82` | 0 (game thread) | the create's rest runs right after it, on the game's thread |
| `MGameD3D:0x10018ed0` | 0 (game thread) | its caller (0x10018d82, lifted) reads the channels and CF at once |
| `MGInput:0x100056c0` | 0 (game thread) | its answer is read at once by its caller (the game's input) |
| `MGInput:0x100078b0` | 0 (game thread) | its answer is read at once by its caller (the game's input) |
| `MGInput:0x10008630` | 0 (game thread) | the pad action, read by the game logic |
| `Champagn:0x10004720` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `Champagn:0x10004cb0` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `Champagn:0x10006e10` | 0 (game thread) | calls the 3D device's methods and the lifted model draw (core 0); the matrix stack is read at once |
| `Champagn:0x10006f20` | 0 (game thread) | game thread: the lifted code reads what it writes in the same step (draws, the freeze told before) |
| `MGLBackground:0x10002f80` | 0 (game thread) | the vertices are read by the background's draw right after, on core 0 |
| `MGLBackground:0x10003360` | 0 (game thread) | the vertices are read by the background's draw right after, on core 0 |
| `exe:0x454500` | 1 (render thread) | the native draw (D14, option native_grid, fast builds): each item's depth test and the batch's counters on core 0, its quad made on the render thread from a snapshot (d3d_draw_gen_indexed), MGameD3D's draw path left as its routine leaves memory; the state calls and the sphere tests stay on core 0. grid_verify: 0 batches differ over 557 833 quads (arcade) and 642 369 (champ10_1) |
| `exe:0x454cf0` | 1 (render thread) | the native draw (D14, option native_sprites): the items culled on core 0 with a snapshot of their inputs; their vertices and sr2-patcher's 2D placement made on the render thread (d3d_draw_gen), the 2D device's draw replaced; the state calls stay on core 0 |
| `exe:0x456710` | 1 (render thread) | with only native crowd quads in the batch: MGameD3D's draw path left as its routine leaves memory, d3d_draw_gen_indexed; else the kept quads written into their slots and the lifted draw |
| `exe:0x456f90` | 1 (render thread) | the native batch (D14, option native_crowd, fast builds): each quad's depth decision and the counters on core 0, a snapshot kept, the quad made on the render thread (d3d_draw_gen_indexed); nothing written in MGameGL's shared vertex array |
| `exe:0x4810b0` | 1 (render thread) | fast builds: its colours handed to src/dx6 (d3d_fade_defer) and made by the render thread in a frozen mesh's copy (62 % of champ10_1's fades); made on core 0 first for any reader there (a draw not frozen, MGameGL's lit path and lifted draw paths: d3d_fade_flush). docs/game/hle/exe/fade.md « On core 1 » |
| `MGameGL:0x1000c2d0` | 1 (render thread) | from the vertex loop: defer_light; called alone it stays on core 0 (the caller reads the colour) |
| `MGameGL:0x1000c700` | 1 (render thread) | kinds 0x1000c830/0x1000c840 of the vertex loop deferred to the draw |
| `MGameGL:0x1000c850` | 1 (render thread) | from the vertex loop: defer_light, lit where the draw runs |
| `MGameGL:0x1000c870` | 1 (render thread) | from the vertex loop: defer_light, lit where the draw runs |
| `MGameGL:0x1000cce0` | 1 (render thread) | defer_light: core 0 copies the vertices and snapshots the lights, lit where the draw runs |
| `MGameD3D:0x10005170` | 1 (render thread) | its DrawIndexedPrimitive is src/dx6's, whose job the render thread carries out; core 0 keeps the vertices' copy |
| `Title:0x10131000` | 1 (render thread) | fast builds take the native .bg path (D14), composed by a render-thread job; the routine runs only in check builds |

<!-- END cores: generated by tools/hle/gen_registry.py from analysis/hle/registry.toml, do not edit -->

Core 2: no routine qualifies today; every non-graphics routine's result is
read at once by the game. Since 2026-11-11 core 2 has a job queue,
`hal_aux_post` (platform/common/aux_worker.c, one job at a time, a kernel
semaphore on the Vita; it shares core 2 with the sound, the sampler and
vitaGL's GC): its first job is the scene list's verdicts a frame early
(D14, not Game HLE: `docs/game/hle/MGameGL/cull.md` « The deferred verdicts »).

exe 0x4810b0, the vertex-colour fade, is the candidate for core 1: what it
would take and what was measured, `docs/game/hle/exe/fade.md`.

## Not Game HLE: the native `.bg` pictures (D14)

`gfx_native.h`, with `exe/bg.c`'s `bg_63b030` and `Title/bgrow.c`'s native branch
of `hle_10131000`: sr2-patcher's bgrow (both builds) skipped in the
fast-inaccuracy builds (never in `GAMEHLE=check`). The first row hands the
picture to `src/dx6` (`d3d_native_bg`), which composes it once per picture and
screen size by the patcher's own description (the picture, side areas of its
blurred and dimmed sliver in Title, of its corner pixel in the exe, bands of its
first and last rows) into a texture, drawn as one quad stretched over the
target at the lock's Unlock; the lock's memory is not written or uploaded.
Rules.md « Graphics that give up authenticity »; it does not count among the 100.

Proof (2026-11-04): traces equal; shots 0 px different at 640x480; the title
RMSE 0.19 % / 0.38 % at 1280x720 / 1024x768 (the GPU's filtering), others 0 px.

## Not Game HLE: MGameGL's lighting on the render thread (D14)

`MGameGL/lighting_defer.c` with `SR2_DEFER_LIGHT` (gfx_native.h): `hle_cce0` copies the
list's 32-byte source vertices whole into the output array (unlit) and hands a
snapshot of what 0x1000c5f0 / 0x1000c2d0 read (the light direction, the
parameters at [BASE+0x129ac], MXCSR, the point lights' table, matrix, bounds)
to `d3d_defer_light`. The draw (MGameD3D's strip method, FVF 0x1e2) whose
vertices lie in that array and still equal their source (memcmp on core 0) is
lit in its own copy by `light_vertex`, where the draw runs (the render
thread: core 1 on the Vita), with the routines' single-precision operations in
their order: the same bits. Not written any more: the lights' weights (+0x38),
the turned normal at [BASE+0x12960], the vertex pointers at BASE+0x129a0.
Switch: `defer_light` (options.txt / SR2_OPT_DEFER_LIGHT=0).

Proof (2026-11-04): arcade (with and without the render thread), SALU, probe,
menus: traces equal and shots 0 px different, with the switch on and off.
