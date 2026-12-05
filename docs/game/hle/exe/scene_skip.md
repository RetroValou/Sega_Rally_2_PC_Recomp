# What unfreezes the scenery, or forbids skipping its draw (2026-11-23)

The owner's plan (2026-11-23): a scenery item of exe 0x46cfc0 whose draws are all frozen and
for which nothing changed is no longer sent through mesh_draw and src/dx6's d3d_draw on core 0;
its frozen draws go to the command list straight from a record. Before that, the list of
everything that can make such a record wrong. Each line: what it is, where it is seen, what it
means for the skip. ✅ read in our code or measured; the numbers are the measurements cited.

Measurements: SCENETAG (course.md « Which of the scene's flows are frozen », 29 runs, traces/stag_*),
scene_rec's verify mode (scene_rec.md, arcade_v2 and champ10_1, 2026-11-16), the fades' counter
(fd_stat, the [freeze] lines of traces/stag_champ10_1: 228 612 fades handed over).

## A. The mesh's bytes change: the frozen copy is no longer the game's

| What | Who | Freeze today ✅ | Skip |
|---|---|---|---|
| Texture coordinates of a gate (a gate passed, a lap) | exe 0x482080 (writers.md) | d3d_vertices_written: the pages' generation raised, the mesh taken as new (sent whole, frozen again three draws later) | refuse: the record's ids are stale (generation check) |
| Vertices rewritten every step: a 3-vertex mesh, key-framed meshes (flags, banners), texture animation, MGameGL's composed figure, the podium's banner and people | exe 0x414840, 0x484a50, 0x459610; MGameGL 0x10003fb0; Champagn 0x10004720, 0x10006f20 | d3d_vertices_mobile: never frozen (`mobile`: 20.6 k unlit and 31.7 k lit draws of 0x46cfc0's items over the 29 runs) | never recorded: an item with one draw not frozen is never skipped |
| Memory freed and reused for another mesh (a heap block, a DLL unloaded, VirtualFree) | pcrecomp PCR-44 hle_memory_freed | the pages' generation: a new mesh at the same place | refuse when a generation changed (one global count of frees, then the pages) |
| A stage left: a texture made or released | d3d_surface_gone, texture creation → fz_reset | every copy forgotten, a new epoch | every record forgotten (the epoch) |
| A lit mesh's source is a buffer the game refills (two sizes at one address), or its bytes changed during its probation | fz_src_banned, the lit probation hash | never frozen (`banned`, `litchg`) | never recorded |
| A writer not known yet | — | none: no frozen copy changed in the 29 runs with fz_check=1 nor in the owner's audit of years 2-5 | the same risk as today: a mesh kept in its old shape (picture only, fast builds) |

## B. The colours change, the mesh stays frozen

| What | Who | Freeze today ✅ | Skip |
|---|---|---|---|
| The object colour fades (time of day, lights on and off) | exe 0x4810b0 (fade.md), every item, in 0x46cfc0's chain | d3d_fade_defer: the fade's parameters sent with the frozen header (fz_mode 5), the colours made on core 1; 228 612 fades over champ10_1, 0 in arcade | **carry, do not refuse**: 0x4810b0 still runs in the chain; the skipped draw's header takes its fade fields (fd_from, fd_to, fd_t) or its new colours (fz_mode 4) as d3d_draw would. In champ10_1 4.7 % of compared items had fade fields (24 595 of 524 288, scene_rec) |
| The sky's and the sea's colours | exe 0x480460, 0x480790, 0x480c60 | d3d_fade_hint: a new colour generation, its colours sent with its next draw (fz_mode 4) | the same: carry the colours when the generation moved (the sky is not drawn by 0x46cfc0 today: 0 in SCENETAG's flows) |
| A course object's colours capped by the course's light | exe 0x4579d0 | d3d_fade_hint when the light changes | carry (fz_mode 4) |
| The podium's champagne drops' alpha | Champagn 0x10004cb0 | d3d_fade_hint | not in 0x46cfc0: unaffected |

## C. The draw changes, not the mesh

| What | Where | Measured | Skip |
|---|---|---|---|
| The camera: the world matrix | mesh_draw's first call +0x148 (MGameD3D 0x10005dd0) sets it from MGameGL's current matrix [B+0x12c68] | every frame, every item (scene_rec) | carry: the matrix taken current (the call +0x148 made, or its matrix read) |
| The fog's distances in the draw state | src/dx6's draw state (time of day, weather) | 6 848 items in arcade_v2, 468 in champ10_1 differed from their record only there (scene_rec) | carry: the draw state made from the current states (src/dx6's state at the item) |
| A render state, the texture, the viewport changed before the item | 0x46cdd0 (material, texture), the device's state methods | 182 items (arcade_v2), 133 (champ10_1) of 523 966 / 522 809 compared (scene_rec) | refuse: a running digest of the states equal to the record's at the item's start, and the renderer's current material and texture the item's |
| The lamps near the item: the item becomes lit | the light manager's 0x1000b520 (lights.md), in the chain before mesh_draw; MGameGL +0x12958 | lit draws: 14 % of 0x46cfc0's draws (SCENETAG); a lit item's deferred lighting generation changes (26 598 / 85 381 headers, scene_rec) | 0x1000b520 always runs (its choice is read by later draws); first version: unlit items only, refuse when the item's light count is not the record's |
| The level of detail, the visibility, draw_far / course_lod / obj_view | 0x47b8b0, 0x47bb00, 0x47c050 | the lists change in 1-3 % of frames (SCENETAG) | nothing to do: another node is another item (the record's key) |
| An item's draw no longer frozen (its probation, a mobile page, a ban) | fz_decide | 140 / 1 346 items (scene_rec) | refuse: every recorded id still valid (entry, epoch, generations, not mobile) |
| Transparent items (a material with flag bit 3) | 0x46d8f0, drawn later by 0x47b610 | not reached in arcade, SALU, champ10_1 | not skipped (another path) |

## D. What mesh_draw writes that the game could read

MGameGL +0x12914, +0x12918, +0x12c14: the recorded final value; MGameD3D +0x11fc4 (the draw's result:
the recorded value), +0x12764 (the index total) and +0x12d64 (the draw count): their read only by the
debug overlay that never runs (visibility.md « Who reads the draw counters »), kept anyway by adding
the recorded change (scene_rec.md « The replay »). The 18 other words of the chain's write set never
change (study/wip.md, measured).

## So

Nothing but A forces a mesh out of the freeze, and A is told to the freeze by its writers. The
fade (B) never unfreezes: a skipped draw must carry its colours or its fade's parameters, as
d3d_draw does. C asks for a check per item (states, light count, ids) and the current camera and fog.

## The skip (2026-11-23, option `scene_skip`, 0 by default; fast builds, never in check builds)

src/hle/exe/objects.c (`sk_before`, `sk_after` around 0x46cfc0's call of [this]'s +0x64) and
src/dx6/d3d/skip.c. An item's mesh_draw is captured (d3d_capture_begin / end): kept when every
call reaching src/dx6 was a frozen header alone (fz_mode 2, unlit, no fade to apply, no generated
vertices), at most 8, no state, texture, viewport or transform changed but the world matrix. Next
time, with the renderer's same material and texture, the same state digest and MGameGL's same words
(+0x12958 the lamps among them), the shim makes mesh_draw's first call +0x148 (the world matrix)
and d3d_replay sends the kept draws: each checked against the freeze first (A of the table above:
entry, id, epoch, mark, mobile pages, the pages' generations when anything was freed since, B: no
colour generation moved, no handed-over fade over it, C: not in the lit path's output); one fails,
nothing is sent and the item is drawn as before. Sent: the current viewport, world matrix and draw
state (the fog), fz_mode 2 with its id; then the words mesh_draw writes (D). Not run: mesh_draw,
MGameD3D's draw path, d3d_draw's lit lookups, device lights, the freeze's hash probe, the fade's work.
Not handled yet (refused, drawn as before): an item whose colours changed (fades, sky, light cap) —
B's « carry » is the next step. Lit items: below, « The lit skip ».

**Checked** ✅ (PC, fast build, 2026-11-23): `scene_skip=1` probe, menus, arcade, arcade_v2, SALU,
champ10_1 traces and shots identical to cn_*, gate 1 24/24 (traces/sk1_*); off, the same
(traces/sk0_*). Items sent from their record (the last [skip] line): arcade 262 144 of 308 692,
arcade_v2 524 288 of 845 290, SALU 262 144 of 369 646, champ10_1 262 144 of 510 272 (the lines are
printed at powers of two: the shares, 85 %, 62 %, 71 %, 51 %, hold). Core 1 receives the same
records: its work is unchanged. The console's gain: to bench.

## The lit items: worth skipping? ✅ (2026-11-23, owner's question; option `scene_lit_stat`, a study, removed 2026-12-05)

Each item of 0x46cfc0 captured as the skip does and classed: A unlit and kept (what the skip takes),
B lit with every draw sent frozen and nothing changed (a lit skip's candidates), C the rest; its
mesh_draw timed, and in it d3d_draw and the light's snapshot (d3d_defer_light). PC, fast build,
traces and shots = cn_*:

| a item, core 0 | arcade_v2 | champ10_1 |
|---|--:|--:|
| share B of the items | 3.4 % | 12.8 % |
| A, render thread on | 0.63 µs | 0.70 µs |
| B, render thread on | 1.05 µs (d3d_draw 0.57, snapshot 0.13, the rest 0.36) | 0.87 µs (0.50, 0.10, 0.26) |
| B, no render thread (the tests' default) | 32.3 µs (d3d_draw 31.4) | 26.6 µs (25.8) |

Without the render thread the lighting and the software GL run inside d3d_draw: the 26-31 µs are
core 1's work on the console, already off core 0. With it (as on the console), a lit frozen item
costs core 0 ~0.3 µs more than an unlit one, and a lit skip would save ~0.8 µs an item on the PC
(the snapshot staying): 🔶 0.1-0.25 ms a frame at most in Riviera on the console. Not done: the
lever is d3d_draw's cost for every draw (run107: MGameD3D's draw path 2.14 ms for ~130 draws a
Riviera frame), to be read from the scene_skip bench first (traces/ls3_*).

## The lit skip (2026-11-24, owner: « oui fait le »; option `scene_skip_lit`, 1 by default under `scene_skip=1`)

Done although the study above put its gain at 🔶 0.1-0.25 ms a frame on the console: the owner's
choice, to be measured there. A lit item's mesh_draw (type 0xa, MGameGL 0x1000d440's lit branches,
0x1000cce0 its vertex loop, the lighting deferred) does two things the unlit skip had not to make:
the words 0x1000d440 writes before its draw, and the lighting's snapshot of the lights of now
(d3d_defer_light). The lights move with the car and the lamps; the snapshot is never recorded, it is
taken again at each replay.

- **Capture** (src/dx6/d3d/skip.c): an item is kept lit when every draw of it was lit by the one
  d3d_defer_light made during its mesh_draw (its generation), sent frozen as a header alone (fz_mode
  2, no fade to apply, colours in the vertices: no device light), and nothing else changed. Its
  record keeps the lighting's range (output array, its source, lit_direct) and, for each draw, the
  freeze's key (the source) and the output address it read. An unlit item is kept now only when no
  lighting call came during it (before, a call there would have been skipped with it: none seen).
- **Replay** (objects.c sk_before → d3d_replay with MGameGL/mesh.c `lit_prep`): the same checks as an
  unlit item's on the source (entry, id, epoch, mark, mobile, pages, colour generation), and what
  fz_decide checks for a lit mesh (`freeze_lit`, the source not banned, no fade over part of the
  source); then lit_prep writes what 0x1000d440 writes (+0x12c14, +0x129ac or +0x129e0 or 0x1000c180's
  block then +0x129ac, +0x12918, +0x12914) and hands the lighting over as 0x1000cce0's routine does
  (cce0_defer, the snapshot of now); the lighting's range must come out as the record's and every
  draw inside it, or nothing is sent (the item's mesh_draw then runs and writes the same again). Sent:
  each draw's header with this lighting's generation, as d3d_draw sends a lit frozen draw.
- Not run for such an item: mesh_draw's call chain, MGameD3D's draw path, d3d_draw (its lookups, the
  freeze's probe, the fade's work). Still run: the world matrix (+0x148), 0x1000c180, the snapshot.

**Checked** ✅ (PC, fast build `FAST=1 GAMEHLE=1`, `scene_skip=1`, 2026-11-24, traces/lsk_*): probe,
menus, arcade, arcade_v2, SALU, champ10_1 traces and shots identical to cn_*, gate 1 24/24. Lit items
among those sent from their record (the last [skip] line): arcade 269 of 262 144, arcade_v2 64 846 of
524 288 (12.4 %), SALU 247 of 262 144, champ10_1 108 915 of 524 288 (20.8 %); refused: arcade_v2 5
(lit source banned), champ10_1 598 (colours). `scene_skip=0` not run again: the lighting's code
(cce0_defer) runs in every non-skipped item of these runs. The console: no gain, runs 108-109
(11.24 ms lit skipped, 11.21 not; platform/vita/docs/performance-facts.md §4t).
