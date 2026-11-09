# src/hle — the target's hot routines as C (fast-inaccuracy builds only)

rules.md « Game HLE » and « Readable layer », docs/design.md D13 and D15 (owner,
2026-11-03, on the model of daytona-arcade-recomp's coprocessor HLE; the cap 20,
then 30 and 50 on 2026-11-05, **80** since 2026-11-09, sr2-patcher's code in the
target counted like the game's): compiled only into the fast-inaccuracy builds;
each checked call by call against its lifted code before it ships, and kept
unless the console measures it slower (owner, 2026-11-06: a small or
unmeasurable gain is enough). Written from what each routine computes; no
instruction of the game is copied here. The list is `analysis/hle/registry.toml`.

- `game_hle.h`: forced into each module's lift (`-include`) with `SR2_GAME_HLE`.
  It defines pcrecomp's entry hook `RECOMP_ENTER_EXTRA(va)`: for an address of
  the module's list (`SR2_HLE_HAS`) the machine goes to the module's dispatcher
  (`sr2_hle_exe()`, `sr2_hle_MGameGL()`, ...), which runs the routine and
  returns 1 (the lifted function returns at once), or declines (0) and the
  lifted code runs. `va` is a constant in every lifted function, so the test
  folds away in all the others.
- `<stem>_hle.c`: a module's table and dispatcher; it includes the module's
  files `<stem>/*` (« Files » below): **one translation unit per module**
  (owner, 2026-11-09). A DLL's file is linked into that DLL's own object (its
  `BASE_<stem>`), and only a DLL with such a file gets the header (the build's
  `-DSR2_HLE_MODULE_<stem>` keeps the modules' addresses apart: every DLL's are
  `0x1000xxxx`).
- `hle_common.h` (`hle_helpers.h`, `hle_dispatch.h`): the helpers and the dispatcher `HLE_DISPATCH`. With
  `SR2_GAME_HLE_CHECK` each call runs the routine, puts the machine back, runs
  the lifted code and compares registers, flags, MXCSR, the x87 window, the xmm
  registers and the frames' memory; the lifted result is kept;
  `[hle] <stem> check: N calls, D declined, B differ` in the log (at powers of
  two and every 2^20 calls: the game ends in `_exit`), per routine `calls/differ`
  and, when some differ in ecx alone, `(ecx only N)` (the draw counter of a
  routine whose device call the check runs twice, 0x1000d440 / 0x1000db40).

Routines: 32 of 50. Each is provisional until the console measures its gain
(TODO.md « NEXT SESSION »); one is removed only when it makes the game slower
(rules.md « Game HLE », owner 2026-11-06).

Builds: Linux `make -C platform/linux OUT=../../build/linux_hle GAMEHLE=1`
(`GAMEHLE=check` for the check); the Vita's `FAST=1`
(`scripts/build_vita.py --fast-inaccuracy`). The hot probe builds with them
(`--hotprobe --fast-inaccuracy`: `SR2_HLE_AFTER_PROBE`, the probe's entry first).

## Files

One folder per module, one file per subsystem, named as the readable kernels
of `src/game/` will be (D15: `exe/terrain.c` here, `terrain.c` in `src/game/`
once its first kernel exists).
The subsystem files are included by their module's `<stem>_hle.c` in the order
of their dependencies and never compiled alone: everything stays `static`, the
compiler sees what it saw before the split (2026-11-09: every object of the
nine Linux and Vita configurations identical function by function, code and
data, to the single-file build's).

| file | what |
|---|---|
| `hle_common.h` | includes the two below and game_hle.h |
| `hle_helpers.h` | guest-machine helpers: guest floats, x87 window, flags, cvtss2si |
| `hle_dispatch.h` | the dispatcher `HLE_DISPATCH` and the check (`SR2_GAME_HLE_CHECK`, `hle_touch`) |
| `gfx_native.h` | what the HLE and src/dx6 share (D14 paths, direct calls) |
| `exe/exe_shim.h` | guest calls, kept indirect-call targets, flags, the inlined vector helpers |
| `exe/terrain.c` | the ground under a point: 0x478390, 0x4785a0, 0x477700 |
| `exe/matrix.c` | the matrix at [0x54de20]: 0x479990, 0x4797b0, 0x479850, 0x4798f0 |
| `exe/visibility.c` | the scene list's and an object's sphere tests and draws: 0x452570, 0x452af0, 0x45e2f0 |
| `exe/bg.c` | sr2-patcher's bgrow by the native `.bg` picture (D14, not counted) |
| `exe/crt.c` | the library's floor 0x488a77; __ftol and floor calls |
| `exe/grid.c` | the 8-unit grid passes: 0x454360, 0x454500, 0x4547b0 |
| `exe/objects.c` | per-object scene work: 0x45d4a0, 0x46cfc0 |
| `exe/fade.c` | vertex colours: 0x491670, 0x4810b0 |
| `exe/sprites.c` | screen-space sprites: 0x454cf0 |
| `MGameGL/gl_shim.h` | the SSE helpers |
| `MGameGL/lighting.c` | vertex lighting: 0x1000c5f0, c850, c870, c700, c2d0 (and c810, c830, c840 reached from the vertex loop) |
| `MGameGL/cull.c` | a sphere's visibility: 0x10003e30, 0x10003bf0, the batch |
| `MGameGL/lighting_defer.c` | the vertex loop's lighting on the render thread (D14) |
| `MGameGL/mesh.c` | meshes: 0x1000cce0, 0x1000d440, 0x1000db40 |
| `MGameGL/widescreen.c` | sr2-patcher's projection 0x10003a80 |
| `MGameD3D/draw.c` | sr2-patcher's indexed-draw hook 0x10005170 |
| `MGInput/pad.c` | an input action's update 0x10008630 |
| `Title/bgrow.c` | sr2-patcher's `.bg` row copy 0x10131000 |

A new routine goes in its subsystem's file (a new file for a new subsystem,
included by `<stem>_hle.c`), its entry in the module's `hle_table` and in the
registry.

## The routines

<!-- BEGIN routines: generated by tools/hle/gen_registry.py from analysis/hle/registry.toml, do not edit -->

Routines: **33 of 80** (the game's 30, sr2-patcher's 3). One line each; the rest of each entry (what it declines, its check, weight and gain) is in `analysis/hle/registry.toml`, what it computes in `docs/game/hle/`.

| entry | name | what it computes | shim | spec | kernel | core |
|---|---|---|---|---|---|---|
| `exe:0x488a77` | `crt_floor` | the library's floor: st0 = floor of the double argument, the control word put back | [exe/crt.c](exe/crt.c) | [exe/crt.md](../../docs/game/hle/exe/crt.md) | — | 0 |
| `exe:0x4810b0` | `object_color_fade` | an object's vertex colours faded between two colour sets by [this+0xd4] | [exe/fade.c](exe/fade.c) | [exe/fade.md](../../docs/game/hle/exe/fade.md) | — | 0 |
| `exe:0x491670` | `color_lerp` | two packed colours blended by t, per RGB field | [exe/fade.c](exe/fade.c) | [exe/fade.md](../../docs/game/hle/exe/fade.md) | — | 0 |
| `exe:0x454360` | `grid_snap_point` | a point of the grid pass put on the 8-unit grid | [exe/grid.c](exe/grid.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 0 |
| `exe:0x454500` | `grid_pass` | the grid pass: ~220 items put on the 8-unit grid, sphere-tested, appended into one batch | [exe/grid.c](exe/grid.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 0 |
| `exe:0x4547b0` | `grid_pass2` | the second grid pass (0x454500's sibling): up to 0x12b items of 0x60 bytes | [exe/grid.c](exe/grid.c) | [exe/grid.md](../../docs/game/hle/exe/grid.md) | — | 0 |
| `exe:0x4797b0` | `matrix_rotate_x` | the matrix at [0x54de20] turned by the negated angle: columns +4/+8 of each row | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | — | 0 |
| `exe:0x479850` | `matrix_rotate_y` | the matrix at [0x54de20] turned by the negated angle: columns +0/+8 of each row | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | — | 0 |
| `exe:0x4798f0` | `matrix_rotate_z` | the matrix at [0x54de20] turned by the negated angle: columns +0/+4 of each row | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | — | 0 |
| `exe:0x479990` | `matrix_transform_point` | a point through the matrix at [0x54de20] (3x3 then translation), outputs as floats | [exe/matrix.c](exe/matrix.c) | [exe/matrix.md](../../docs/game/hle/exe/matrix.md) | — | 0 |
| `exe:0x45d4a0` | `near_models_draw` | the models of the 128 slots near a point (x/z) drawn | [exe/objects.c](exe/objects.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x46cfc0` | `object_items_draw` | an object's item list: each item through its draw path and 0x4810b0, then 0x46cec0 | [exe/objects.c](exe/objects.c) | [exe/objects.md](../../docs/game/hle/exe/objects.md) | — | 0 |
| `exe:0x454cf0` | `sprites_draw` | a pass's screen-space sprites (three XYZRHW vertices each): projected, tested, drawn by the 2D device | [exe/sprites.c](exe/sprites.c) | [exe/sprites.md](../../docs/game/hle/exe/sprites.md) | — | 0 |
| `exe:0x477700` | `ground_triangle_normal` | a triangle's unit normal (turned upwards) and a point's height over its plane | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | — | 0 |
| `exe:0x478390` | `ground_find_triangle` | the node's first triangle holding a point on the x/z plane, or 0 | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | — | 0 |
| `exe:0x4785a0` | `ground_walk_triangle` | the triangle holding a point, by a walk of at most 16 triangles from the object's current one, or 0 | [exe/terrain.c](exe/terrain.c) | [exe/terrain.md](../../docs/game/hle/exe/terrain.md) | — | 0 |
| `exe:0x452570` | `scene_list_draw` | the scene list's entries sphere-tested (0x452af0, in one batch), the visible ones drawn, once a frame | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x452af0` | `scene_entry_cull` | an entry's sphere tested by the 3D device's +0x100 (far 75.0), the verdict into the table at [0x4d6a40]+8 | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `exe:0x45e2f0` | `object_cull_draw` | an object's sphere test (far 10000.0) and, visible, its draw | [exe/visibility.c](exe/visibility.c) | [exe/visibility.md](../../docs/game/hle/exe/visibility.md) | — | 0 |
| `MGameGL:0x10003bf0` | `sphere_planes_test` | a view-space sphere against the four side planes: 0 outside, 2 crossing the near distance, else 1 | [MGameGL/cull.c](MGameGL/cull.c) | [MGameGL/cull.md](../../docs/game/hle/MGameGL/cull.md) | — | 0 |
| `MGameGL:0x10003e30` | `sphere_cull` | a sphere through the view matrix, against the near and far distances, then 0x10003bf0 | [MGameGL/cull.c](MGameGL/cull.c) | [MGameGL/cull.md](../../docs/game/hle/MGameGL/cull.md) | — | 0 |
| `MGameGL:0x1000c2d0` | `light_points` | the point lights' weights, their colours added to a vertex's two colours, clamped | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000c5f0` | `light_directional` | a vertex's packed colour from its normal and the light direction | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 0 |
| `MGameGL:0x1000c700` | `light_kind_directional2` | a vertex's colour (0x1000c5f0) at out+0x10 and its second term at out+0x14 | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000c850` | `light_kind_directional` | 0x1000c5f0's colour at edi+0x10, 0 at edi+0x14 | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000c870` | `light_kind_directional_points` | 0x1000c5f0's colour at edi+0x10, 0 at +0x14, then the point lights (0x1000c2d0) | [MGameGL/lighting.c](MGameGL/lighting.c) | [MGameGL/lighting.md](../../docs/game/hle/MGameGL/lighting.md) | — | 1 |
| `MGameGL:0x1000cce0` | `vertex_loop_light` | the vertex loop: each vertex copied to the output array and lit by the module's lighting kind | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 1 |
| `MGameGL:0x1000d440` | `mesh_draw_type_a` | a type-0xa mesh's draw, its pre-lit and lit branches | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 0 |
| `MGameGL:0x1000db40` | `mesh_draw` | a mesh drawn by its type (0xa, 0xb, 1, else), after the device's +0x148 | [MGameGL/mesh.c](MGameGL/mesh.c) | [MGameGL/mesh.md](../../docs/game/hle/MGameGL/mesh.md) | — | 0 |
| `MGameGL:0x10003a80` (sr2-patcher) | `patcher_widescreen_project` | sr2-patcher's widescreen projection: the original projection, then out moved to the wider screen | [MGameGL/widescreen.c](MGameGL/widescreen.c) | [MGameGL/widescreen.md](../../docs/game/hle/MGameGL/widescreen.md) | — | 0 |
| `MGameD3D:0x10005170` (sr2-patcher) | `patcher_draw_indexed_hook` | sr2-patcher's indexed-draw hook: the 3D draws straight to DrawIndexedPrimitive | [MGameD3D/draw.c](MGameD3D/draw.c) | [MGameD3D/draw.md](../../docs/game/hle/MGameD3D/draw.md) | — | 1 |
| `MGInput:0x10008630` | `input_action_update` | an input action's update without a source: value scaled, dead zone, press counter and events | [MGInput/pad.c](MGInput/pad.c) | [MGInput/pad.md](../../docs/game/hle/MGInput/pad.md) | — | 0 |
| `Title:0x10131000` (sr2-patcher) | `patcher_bg_row_copy` | sr2-patcher's .bg row copy: the title picture's 640x480 rows into the locked back buffer | [Title/bgrow.c](Title/bgrow.c) | [Title/bgrow.md](../../docs/game/hle/Title/bgrow.md) | — | 1 |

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
| `exe:0x452570` | 0 (game thread) | calls lifted code (the devices' methods, 0x46d240) |
| `exe:0x452af0` | 0 (game thread) | the verdict into the table, read by 0x452570's draw call on core 0 |
| `exe:0x454360` | 0 (game thread) | its output (the grid point) read by the caller at once |
| `exe:0x454500` | 0 (game thread) | calls lifted code (the devices' methods, MGameGL 0x1000e710) |
| `exe:0x4547b0` | 0 (game thread) | calls lifted code (the devices' methods) |
| `exe:0x454cf0` | 0 (game thread) | calls lifted code (the devices' methods) |
| `exe:0x45d4a0` | 0 (game thread) | calls lifted code (the devices' methods) |
| `exe:0x45e2f0` | 0 (game thread) | calls lifted code (the devices' methods, 0x46cef0) |
| `exe:0x46cfc0` | 0 (game thread) | calls lifted code (game methods, the devices' methods) |
| `exe:0x477700` | 0 (game thread) | its outputs (normal and height) read by the caller at once |
| `exe:0x478390` | 0 (game thread) | eax the triangle found, read by the caller at once |
| `exe:0x4785a0` | 0 (game thread) | eax the triangle found, read by the caller at once |
| `exe:0x4797b0` | 0 (game thread) | the matrix, read by the next 0x479990 call |
| `exe:0x479850` | 0 (game thread) | the matrix, read by the next 0x479990 call |
| `exe:0x4798f0` | 0 (game thread) | the matrix, read by the next 0x479990 call |
| `exe:0x479990` | 0 (game thread) | its outputs (the point) read by the caller at once |
| `exe:0x4810b0` | 0 (game thread) | candidate for core 1 (pre-lit draws only); core 0 readers: 0x1000cce0 and 0x1000d290 (docs/game/hle/exe/fade.md) |
| `exe:0x488a77` | 0 (game thread) | st0 is the result |
| `exe:0x491670` | 0 (game thread) | eax is the result |
| `MGameGL:0x10003a80` | 0 (game thread) | the projected point, read at once |
| `MGameGL:0x10003bf0` | 0 (game thread) | the verdict, read at once |
| `MGameGL:0x10003e30` | 0 (game thread) | the verdict, read at once |
| `MGameGL:0x1000c5f0` | 0 (game thread) | called alone, its caller reads the colour; from the vertex loop it is lit on core 1 (defer_light) |
| `MGameGL:0x1000d440` | 0 (game thread) | calls lifted code (MGameGL's lifted draws) |
| `MGameGL:0x1000db40` | 0 (game thread) | calls lifted code (MGameGL's lifted draws) |
| `MGInput:0x10008630` | 0 (game thread) | the pad action, read by the game logic |
| `MGameGL:0x1000c2d0` | 1 (render thread) | from the vertex loop: defer_light; called alone it stays on core 0 (the caller reads the colour) |
| `MGameGL:0x1000c700` | 1 (render thread) | kinds 0x1000c830/0x1000c840 of the vertex loop deferred to the draw |
| `MGameGL:0x1000c850` | 1 (render thread) | from the vertex loop: defer_light, lit where the draw runs |
| `MGameGL:0x1000c870` | 1 (render thread) | from the vertex loop: defer_light, lit where the draw runs |
| `MGameGL:0x1000cce0` | 1 (render thread) | defer_light: core 0 copies the vertices and snapshots the lights, lit where the draw runs |
| `MGameD3D:0x10005170` | 1 (render thread) | its DrawIndexedPrimitive is src/dx6's, whose job the render thread carries out; core 0 keeps the vertices' copy |
| `Title:0x10131000` | 1 (render thread) | fast builds take the native .bg path (D14), composed by a render-thread job; the routine runs only in check builds |

<!-- END cores: generated by tools/hle/gen_registry.py from analysis/hle/registry.toml, do not edit -->

Core 2: no routine qualifies today; every non-graphics routine's result is
read at once by the game. Core 2 has no job queue for this (it holds the
sound, the sampler, vitaGL's GC); the first routine that qualifies brings one.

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
Rules.md « Graphics that give up authenticity »; it does not count among the 80.

Proof (Linux, build/linux vs build/linux_hle, 2026-11-04): menus, probe, arcade
at 640x480: traces equal and every shot 0 px different from traces/gc_*; menus
at 1280x720 and 1024x768 (SR2.CFG put by a test scenario) with a title shot:
traces equal, the title RMSE 0.19 % / 0.38 % (368 / 1 388 pixels over 3 %, the
GPU's filtering against the CPU Blt's), the other shots 0 px.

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

Proof (Linux, build/linux_hle, 2026-11-04): arcade (with and without
SR2_GFX_THREAD=1), SALU, probe, menus: traces equal to traces/gc_* and every
shot 0 px different; the same with SR2_OPT_DEFER_LIGHT=0.
