# The draw chain and the course's « loading by parts », seen from a distance (2026-11-28)

Owner's request (2026-11-28): look at the whole chain that puts the game on screen, ask whether
something simpler or different could give a picture very close to it; look at the course's
« loading by parts », which the owner takes for the cause of the slow frames, and whether another
code could load by parts too, faster, with the same picture or better. **A study, no code changed.**
Every gain below is 🔶 until a console bench says it (TODO.md's rule). The facts it rests on are
cited where they were measured; nothing new was measured in this session.

## 1. The chain as it is, and what each link costs

A scenery item, from the game's walk to the GPU (heavy frames, the console):

| link | where | what it does each frame | cost |
|---|---|---|---|
| 1. the walk | exe 0x47b470 → 0x485210 → 0x47b8b0 / 0x47bdb0 → 0x47bb00 → 0x47c050 (course.md, secwalk.md) | frees last frame's nodes, asks the zones' mask, walks the sections (sphere test, level of detail), allocates the nodes again, fills 13 buckets | grows with the view: 0x47b8b0 + 0x47bed0 +0.27 ms, MGameGL 0x10003e30 0.16 → 1.37 ms light → heavy (perf-facts §4z5) |
| 2. the scene | 0x47bed0, 0x47b610 (sorts), 0x46cfc0's items: 0x46cdd0, the lamps 0x1000b520, 0x4810b0 | per item: material, texture, lamps, fade, then mesh_draw | ~0.4-0.5 ms + the item chain |
| 3. the mesh | MGameGL 0x1000db40 / 0x1000d440, vertex loops | glue, world matrix (+0x148), the draw call | ~10 µs an extra draw (§4n), 1.5-2 µs of glue in each of three levels (§4o) |
| 4. the patcher's hook | MGameD3D 0x10005170 → DrawPrimitive | the indexed draw through Direct3D 6 | (in 5) |
| 5. d3d_draw | src/dx6 d3d.c, d3d/freeze.c | states, matrices, lights, fades, the freeze's decision, the record into the list | 5.5 µs a frozen draw warm, ~14 cold, ~15 in the game (§4z6-§4z9) |
| 6. the render thread | platform/gl (gfx_thread, batch.c, static.c), vitaGL | the frozen copy compared, vertices converted, opaque draws held and sorted by texture, merged, vitaGL's client-array copy (~3.5 µs a KB) | ~59 µs an extra draw on core 1 (§4n) |
| 7. the GPU | | the matrix, per-vertex light, texture, fog | waits ~0.03 ms a frame (run44) |

**What one more object costs: ~51 µs of core 0** (exe natives ~17, MGameD3D/d3d_draw ~15,
MGameGL ~10, lifted ~9; §4n) **and ~59 µs of core 1.** A heavy view is heavy for its number of
draws: Riviera's heavy frames have +115 draws against the light ones, **102 of them frozen
scenery** (§4n). In the special course at 150 % the finish runs at 287-332 draws a frame, 100 % of
its frames over 16.67 ms (§4z5).

**What the experiments say, read together:**
- The cost is memory latency spread over ~100 data lines a draw, not arithmetic: a frozen draw
  sends 32 bytes and touches lines all over (§4z7); ~75 % of a cold draw's loss is data, ~25 %
  code (§4z9). Warming two named groups gave back 2.8 µs of ~8 (§4z7).
- Making a link cheaper gives tenths of a ms at most: the prefetch +5.5 %, the state's memo −1.5 %
  (§4z8), the 56 small HLE routines slower (§4h), the freeze lookup by place, PCR-43 (no gain).
- **Removing one link per item gave nothing measurable either**: the replay of 2026-11-16 +2 %
  (run64), the lit skip of 2026-11-24 ±0 (§4t). Each still did, per item, checks that touch the same
  cold lines (the freeze's entry, id, epoch, mark, pages, generations, the state digest, the matrix
  call). 🔶 The unlit `scene_skip` of 2026-11-23 (d3d_draw not run) was never benched against
  `scene_skip=0` in the same package: run107 is another package, runs 108-109 compare lit on/off.
- What paid were changes of the memory's shape: the scene list's walks fetched ahead (run79 −0.59
  ms in Riviera's heavy frames, the largest gain since the gate), the objects' prefetch (run80:
  Riviera's slow frames 76 → 32), the light snapshot in place, the draw headers as a delta.

So **the unit of work is wrong, not its code**: the course is a model made at the stage's load
(its items' matrices included: course.md, study/wip.md « the scenery's chain »), yet each frame it
is found again and sent item by item through five layers, each item checked twice for change
(core 0's freeze decision, core 1's compare). Any per-item path pays ~10-15 µs of misses whatever
it skips.

## 2. The « loading by parts »: what it is ✅, and why the slow frames follow it 🔶

- **Nothing is read from the disk in a race** ✅: ReadFile / CreateFileA only at the stage changes
  (study/vita-optimisation.md, run of the [prof] windows); no file opened in races 1-3 on the PC
  (traces/fl_champ10_1). The course is loaded whole before the race.
- **What goes « by parts » is visibility** ✅ (course.md « The visibility zones », secwalk.md): each
  frame 0x47b470 deletes the collected nodes; 0x485210 gives the mask of the zone the camera is in
  (circles on x/z); 0x47b8b0 (or 0x47bdb0 → 0x47bb00, a walk of the section graph to a depth of 5
  or 10) keeps the sections of that mask that pass the sphere test, chooses the detailed or simpler
  node by distance, allocates the nodes again and fills the buckets. With draw_far the fast builds
  widen it: the walk's depth × draw_far, the zones within the extra distance, the distances × the
  factor.
- **The owner's reading is half right** 🔶: the slow frames are not the moments a part appears
  (§4z5: plateaus, 0 probe spikes in the race windows; 29 of 1 439 slow frames with new frozen
  meshes, 5 waiting for core 1); they are **the parts of the course where the visible set is
  large** (the dense places at 58-82 % slow frames, study/vita-optimisation.md; the finish). The
  walk itself costs ~1-2 ms there (0x10003e30's sphere tests, the collection, the scene); the
  rest is the ~51 + 59 µs of each draw it lets through.
- Real loading spikes remain, apart from the plateaus (§4u, §4w, study/wip.md « The mid-race slow
  frames »): the race's start (27-62 textures uploaded on core 1, 110-430 ms), a texture made
  mid-race (fz_reset clears the whole freeze: the next frame copies everything again; the finish
  case done by fz_keep_on_swap), start + 180 (~45 ms, ❓, MGAudio's CreateThread there), the 1.7 s
  loads between races (ReadFile, LoadLibraryA: PCR-47 gave −1 to −3 %).
- 🔶 One cost to measure: on courses 13-15 with draw_far above 100 %, course_zone_mask_wide asks
  the lifted 0x485210 256 times a frame (8 rings of 32, course.c); not on the special course.
  The nodes' free and allocation every frame (0x47b470 and the passes) is not measured either.

## 3. Something else: a native retained course (proposal A, the main one)

D14 allows it (picture only, in `--fast-inaccuracy` builds, the target's code kept in exact
builds); the memory « no rendering without approval » asks the owner's yes before any code.

**Idea.** The scenery the game re-discovers every frame is drawn instead from **sections baked
once**: for each section of the course, its frozen unlit items (0x46cfc0's nodes and bucket 0) put
together in one GPU buffer, grouped by texture and material in the game's own order. Each frame:
- core 0 keeps the game's walk (link 1: it feeds buckets that draw the RNG, 4-6, course.md) but,
  at the items' pass, a baked section's items are not run through links 2-5: their section is
  marked visible and **one command a section** goes into the list (or one list of section ids for
  the frame);
- what the items' chain leaves in memory is written once, as the last item would leave it (the
  write set is known and small: ~42 words, the renderer's current material and texture, MGameGL's
  draw state, MGameD3D's counters and index total, no RNG; study/wip.md « The chain's write set,
  measured »);
- the lamps' choice 0x1000b520 stays per item (its off bits are read by later draws: HANDOFF « What
  not to re-propose »), but as one native loop over the section's spheres in a compact array (no
  item chain, no mesh, no d3d_draw);
- core 1 draws each visible section from its buffers: a few draws a section, no compare, no
  conversion, no client-array copy. This also takes the small meshes that static.c must leave as
  client arrays today (under 64 vertices, because many small buffered draws made core 1 wait at the
  swap, runs 28-30): concatenated in one buffer they become one draw.

**Why it is different from what failed.** The replay and the skip worked per item and checked
per item. Here the unit is the section: the checks are per section (a version number of the bake,
moved by the writers already known to the freeze: « only the writers (A) take a mesh out of the
freeze, all told to it », scene_skip.md), and core 0 touches one compact record a section instead
of ~100 lines an item.

**What stays as the game draws it:** lit items (first phase; they are 12-20 % of the items,
most of the town at night), faded meshes (the fades write colours: a section with a fade in
progress is drawn as today), transparent pieces (material bit 3, 0x46d8f0's kept list, drawn
after the opaque), the cars, the sky, the HUD and 2D, the objects of the buckets 1-12 (~1 draw a
frame). Phase 2 could take the lit items with the GPU lighting already there (light_shader=1:
the lights as uniforms, the normals in the bake), the per-item lamps' choice kept.

**The picture.** The same triangles, textures, matrices and fog. The order of opaque draws
changes, which batch.c already accepts in fast builds (held and sorted by texture, their own
order within a texture). Coplanar layers (the trackside banners: background then text, HANDOFF «
What not to re-propose », the material sort) must keep their order: the bake keeps the game's
order within a section and texture; a banner drawn across sections would show it (to check by
shots, as the sort was).

**What it could give** 🔶 (from §4n, §4z5, §4z6; to measure before any code): in a heavy frame
~150 of ~300 draws are frozen unlit scenery; at ~15 µs of d3d_draw, ~3.5 of mesh_draw and ~2 of
the item chain each, **~2.5-3 ms of core 0** less the new work (the sections' records, the lamps'
loop, the write set: a few tenths), so **~2-2.5 ms net on the frames that are slow today**, which
run at 15-17 ms (§4z5 plateaus). Core 1: the compares, conversions and copies of those draws gone
(a large part of its ~59 µs a draw). Light frames gain less (fewer scenery draws).

**Cost and risks.** Large: a bake on core 1 at the stage's start (or as each section is first
frozen whole, like the freeze's probation), a section ↔ item map read from the course's tables
(sections 0x60 bytes from the scene's +0x20, their nodes +4 / +8, the buckets' lists: course.md),
the invalidation by the writers, VRAM (the course's frozen bytes: 336-499 KB drawn a frame at
400-1000 %, course.md; the whole course a few MB 🔶). Risks: a writer missed (the freeze's
fz_check=1 and the audit build find it as today), the banners' order, the lamps' off bits.

**How to test it before writing it** (the owner's rule for d3d_draw: the draw bench first):
1. In the PC capture (traces/dcap_mid), tag each frozen draw by its section (scenetag.c tags by flow
   already) and count, frame by frame, sections visible, draws a section, textures a section: the
   batches' real count.
2. A DB_VAR variant in the bench: those draws replaced by per-section commands of buffers made
   once; time core 0 in src/dx6 and core 1; the jobs cannot be equal, so the check is the PC's
   picture (shots of the same capture, RMSE) instead of `hash=1`.
3. Only then the game side (links 2-4 skipped per section) behind an option, traces equal, shots
   within the stated tolerance, the console's special-course bench and the hot probe.
4. Before all of it, one cheap run: `scene_skip=0` against `scene_skip=1` (unlit) in the same
   package, which was never done: it says how much links 3-5 weigh on the console for the items
   it already takes.

## 4. A different « loading by parts » (proposal B)

The game's visibility is a frame-by-frame search (free, walk, test, allocate). A track is a line:
the camera is always near it, so what is visible from a section can be known in advance.
- **A visible set by section, made once** (at the stage's start, or on the PC and kept as our own
  data read at run time from the game's tables, never the game's bytes in the tree): for each
  section where the camera can be, the sections the game's walk can reach from it within draw_far
  as set (the union over a few camera points along it), with their zones. Each frame: look up the
  camera's section, test those sections' spheres in one compact array (NEON, four at a time) for
  the view's planes, choose the node by distance, emit the baked sections of A.
- It replaces, for the picture only, links 1's walk, zones and sphere tests (~1-2 ms in the dense
  parts, more at high draw_far, and the 256 lifted calls of courses 13-15). It cannot replace the
  game's own walk where the walk feeds the state: buckets 4-6 draw the RNG (course.md), so the
  game's collection keeps running for them at the game's distances (in Classic, every bucket as
  today: traces equal).
- « Better on screen »: with a visible set computed for draw_far as set, the scenery no longer
  depends on the walk's depth or the zones' circles (the gaps of 2026-11-23 to 11-26: spheres of
  missing scenery, a section's gap moving along the far side, pieces gone after a U-turn); it
  pops only at the fog or the far plane, never by the walk.
- B pays only with A (it saves the search, A saves what the search lets through); A works alone.

## 5. The real loading spikes (proposal C, small and exact)

Picture and timing only, nothing of the game's state (rules « Enhancements »):
1. **Textures uploaded before the race**: today core 1 uploads the race's textures at its first
   frames (start + 2, 110-150 ms). Uploading each texture at its Unlock while the game is on a
   loading frame (> 200 ms, as detail.c already detects) moves that wait into the loading screen.
2. **A texture released mid-race**: fz_reset clears the whole freeze; clear only the frozen copies
   drawn with that texture (study/wip.md « The mid-race slow frames », next).
3. **start + 180**: a timer around the guest threads' creation and MGAudio's commands on the Vita
   to name the ~45 ms (❓).
4. **The loads between races**: point 3 of study/wip.md « Loading on the Vita » (the next stage's
   files read ahead on core 2 into RAM from a list recorded on the PC; the game reads the same
   bytes, from memory).

## 6. Recommended order

1. The cheap measurement of §3.4 (scene_skip 0 / 1, same package) and §3.1's counts in the
   capture: they say whether A's numbers hold, for one console run and a PC script.
2. C1 and C2 (exact, small, the visible spikes at the start and mid-race).
3. A in the draw bench (§3.2), then in the game (§3.3), with the owner's yes for the rendering.
4. B after A, if the walk still shows in the hot probe.
5. TODO.md « NEXT — the draw bench » points 1-2 (naming the misses, the frozen draw's short path)
   stay useful for the draws A does not take (cars, lit, faded), whose count A does not change.

## 7. What the plan gave (2026-11-28, same day; owner: « exécute ton plan », A then B, A and B in fast builds only)

**Step 1, the batches a baked course would draw** ✅ (study build SCENETAG=1, src/dx6/d3d/scenetag.c « [stag]
batches »: each item of 0x46cfc0 carries the tree root 0x47c050 collected it from, scene.c / objects.c;
per frame the frozen unlit draws, their sections, section × state pairs and states; traces/sb_*):

| a frame (the heaviest tenth) | items frozen unlit | sections | section × state | states | bucket 0 frozen unlit (states) | lit or not frozen | other draws |
|---|--:|--:|--:|--:|--:|--:|--:|
| the special course 150 % | 174.8 | 36.3 | 48.5 | 15.5 | 0 | 102.2 | 39.4 |
| the special course 100 % | 95.1 | 23.9 | 33.3 | 13.0 | 0 | 60.3 | 47.3 |
| champ10_1 | 62.8 | 15.1 | 25.1 | 14.8 | 0 | 47.1 | 111.3 |
| arcade_v2 | 54.9 | 13.0 | 21.2 | 12.7 | 33.6 (1.2) | 9.0 | 137.8 |

So the frozen unlit scenery of a heavy frame is ~15 draw states whatever its count: in Enhanced it is
most of the draws, in Classic a third (the cars, the crowd, the town's objects are the rest).
(The `scene_skip` measure of §3.4 was not made: owner.)

**C1, the textures at the race's start** ✅ (SR2_TEX_LOG, src/dx6/d3d/surfaces.c; arcade, traces/tx_arcade):
the race's first two presents send 75 textures, all **new** (25 written and drawn in the same frame, 50
sent at the present after their first write); none was written in the 100 frames before. The game makes
them at the race's start: they cannot be sent during the loading screen. What is left is their cost on
core 1 (the 16-bit to RGBA conversion, the upload): to time on the console before moving the conversion.
**C2** was already done: `fz_keep_on_swap` (2026-11-25) keeps the freeze when a texture comes or goes
in the same course.

**A, built** (option `course_bake`, 0 by default, fast builds only): two parts, both exact by construction.
1. `scene_skip` (2026-11-23, exact on the PC): an unlit or lit frozen item's mesh_draw and d3d_draw not
   run, its kept draws sent from its record.
2. `run_vbo` (new, platform/gl/gfx_gl/static.c `run_cached`): on the render thread, a merged run of
   small frozen meshes (under static_min, drawn as client arrays until now) whose list of (id, version)
   came 3 frames in a row is kept in two GPU buffers and drawn from them: no index rebasing, no
   vitaGL copy of the client arrays (~3.5 µs a KB on core 1). Given up after 120 frames unused; 16 MB at
   most. The same triangles in the same order with the same state.
The per-section version proposed in §3 was not built: the skip's checks touch ~5 lines a draw against
d3d_draw's ~100, and the render thread's sort by texture already merges the sections' draws by state
(the ~15 states above), which is what one command a section would have given.
Checked ✅: `course_bake=1` probe, menus, arcade, arcade_v2, SALU, champ10_1 traces and shots = cn_*,
gate 1 24/24, the special course at 150 % = the build without it (traces/cb_*, cbb_sp150); `run_vbo=1`
alone arcade, arcade_v2, champ10_1 = cn_* (traces/rv_*). Runs drawn from buffers (PC): arcade_v2 86 982
of 117 873 merged runs (74 %), 5 907 made, 2.5 MB at most alive; the special course at 150 % 24 576
drawn, 3 388 made, 8 581 given up, 4.6 MB (more churn: the camera crosses more sections).
**Not measured on the console**: the bench to run is the special course's enhanced bench with
options.txt `course_bake=1` against `course_bake=0` (traces equal expected), then the hot probe.

## 8. The compact cache (2026-11-28, evening)

The console said `course_bake` (scene_skip + run_vbo) was +3 % a frame (performance-facts §4z10); the
analysis package named why: the skip spares d3d_draw and mesh_draw (−1.26 ms a frame) but its bookkeeping
in 0x46cfc0 (two hashed tables of ~5 and ~6 MB, 51 items captured again every frame, the freeze's checks at
every draw) costs +1.06 ms, and its tables slow the rest (+0.6). The owner's idea, « a small table per
section, read directly », met one fact: 0x47bed0 sorts the items by material before 0x46cfc0 draws them,
so a section's items are not drawn together. What was kept of it: small records read directly, checked
as a group, not per draw:
- one ~100-byte record an item (src/hle/exe/objects.c sc_*), found through a table of 8-byte slots;
- the freeze's checks once a generation (src/dx6/d3d/freeze.c fz_gen: raised only by what can make a kept
  draw wrong; first it moved every frame, a refilled buffer marked mobile again at each draw);
- the words tested without the draw's own outputs and the item before's (the sort makes it vary):
  `scene_cache_verify=1` redraws every match and compares, 0 differ on four scenarios;
- an item failing three times not captured for 64 frames.
Console (the special course at 150 %, traces equal): **11.22 against 11.47 ms a frame, the frames over
16.67 ms 3.8 against 6.2 %, the finish 18.6 against 44.8 %** (§4z10). `course_bake` is now this cache alone.

## 9. The data the draw path touches, and what could be smaller (2026-11-28, owner: « peut-on diminuer des parties ou des tailles de données pour que le cache profite »)

Sizes from the PC build's debug information (gdb ptype/o, nm -S; the Vita's pointers are 4 bytes, so a
few structures are 4-8 bytes smaller there). What costs, from §4z7-§4z9 and §4z10: a draw touches ~100
distinct cache lines; an L1 miss that hits the L2 ~50 ns, one that goes to memory ~140 ns (64 KB against
1 MB thrash in run 2). **A table's size matters little; the number of distinct lines a draw touches
does**: a draw reads one line of fz_tab whether the table is 1 or 3 MB, and a frame's ~200 draws touch
~200 lines of it either way.

| what | size | touched | what could change | gain 🔶 |
|---|---|---|---|---|
| render thread `held` (batch.c), one held draw | 216 B (hal_draw_state 168 inside), 2 048 of them, 442 KB | every opaque draw copied in, then **qsort moves the whole structs** by texture | sort an array of 8-byte keys (texture, order) and draw through it: the same order, exact | core 1 ~0.1-0.3 ms; less L2 traffic for core 0 |
| scene_cache's record (objects.c sc_rec) | ~316 B: the study's `w[23]` (92 B) and 4 inline draws of 40 B | ~105 items a frame | the study words out of the record; the draws' check-only fields (vb, ib, entry) apart; one draw inline: ~64-80 B | ~3 lines an item, ~0.03-0.05 ms |
| fz_decide per frozen draw not cached | fz_tab 48 B entry, fz_seq, fz_mobile bitmap, fz_pg (2-4 lines), fz_fade, fz_dirty | ~95 draws a frame (lit, cars, pieces) | a stamp in the entry: when fz_gen and the render thread's marks have not moved since its last decision, skip the mobile, pages and fade lookups (the cache's own idea, inside fz_decide) | ~5 lines a draw, ~0.04-0.08 ms |
| fz_tab entry | 48 B (`h` 8 B is the lit probation hash, `last`, `seen`, `pg`) | 1 line a draw | 32 B (h and seen apart): two entries a line | little (one line a draw either way) |
| draw_job (the job's static header) | 1 832 B, of it the lightset 1 592 | the same static every draw: warm | nothing to gain: it stays in L1 | — |
| converted vertex (hal_vertex) | 32 B (x y z w, diffuse, specular, u v) | core 1 copies each frozen mesh's into `held_v`, vitaGL copies it again | a 24-byte form without w and specular for the 3D unlit draws (a second attribute layout) | core 1's copies −25 % (~67 KB a frame) |

**The larger levers are still whole chains skipped, not smaller records**: the compact cache's −0.25
ms a frame (−0.5 in the dense parts) came from not running mesh_draw and d3d_draw at all. What is left
on the special course (run13's own times, a frame): d3d_draw 2.86 ms for ~200 draws (~95 of them not in
the cache: lit items, cars, the buckets' pieces), MGameGL's sphere tests 0x10003e30 0.57, the scene list
0x452570 0.45 (1.13 with its calls), mesh_draw 0.9, 0x47bed0 0.25, 0x47b8b0 0.15 (0.56 with its calls).
In order of size: (1) **the lit items in the compact cache** (102 draws a heavy frame at night are lit
or not frozen; the lit replay of 2026-11-24 was exact on the PC: lit_prep and the snapshot made again);
(2) **the sections' exact pre-test** in 0x47b8b0 and B's scan; (3) the held sort by keys; (4) the
records and fz_decide's stamp.

## 10. The checks of the fast builds, and what removing each would risk (2026-11-28, owner: « des éléments de vérification du même style que la sphère, pour potentiellement les retirer »)

The study checks (`*_verify`, `fz_check`, `draw_guard`, `scene_lit_stat`, `crowd_verify`, `grid_verify`,
`quads_verify`, `sprites_verify`, `vis_defer_verify`, `scene_cache_verify`) are off by default: they cost
nothing. What runs in a fast release, a draw or a frame:

| check | where | what it guards | cost 🔶 unless said | if removed |
|---|---|---|---|---|
| a mesh's pages generation (fz_pages: 2-4 lines a draw) | freeze.c fz_decide | memory freed and reused by another mesh at the same address: the old copy drawn | ~0.02-0.05 ms a frame | wrong geometry for a frame after a free; better: skipped while fz_gen has not moved (exact) |
| the mobile pages (fz_is_mobile), the fade generation, the dirty mark | fz_decide | a mesh the game rewrites every step, a recoloured mesh, one core 1 found changed | ~0.02-0.04 ms | the same: skippable exactly under fz_gen |
| `light_still`: a lit draw's job copy against its source | d3d.c (lit draws not frozen) | another writer refilling the lighting's output array | +0.04 ms in a heavy frame (run76) | a lit object drawn with another's vertices for a frame; small gain |
| the lit probation hash (fz_hash, 30 draws) | fz_decide | a lit source the game refills (crowd, flickering models when it was off, 2026-11-05) | transient (until frozen) | the flicker seen in 2026-11-05: keep |
| the freeze's probation (3 draws) | fz_decide | a mesh written in its first frames | transient | keep |
| scene_cache's material, texture, digest, word hash a item | objects.c sc_before | the item's draw state not the record's (sorted by material: the item before varies) | a few hot words an item | stale states (blend, depth) on the scenery: visible; keep |
| scene_cache's send checks (fades handed this frame, the lit output, a faded mesh's own generation) | skip.c d3d_kept_sendable | colours of a fade in progress | ~2 hot lines a draw | wrong colours during light changes; keep |
| vis_defer's motion bound and same view | MGameGL cull.c | the camera moved more than the grown radius | per frame, tiny | objects missing a frame at a camera cut: keep |
| the NaN / infinite position test (copy_fields) | d3d.c | a screen-wide triangle the Vita's GPU draws differently | branchless, ~0 | visible garbage: keep |
| PCR-45's range tests (fistp, rcpss/rsqrtss edges) | the lifted code | the same result on the PC and the console for out-of-range values | ~1 % of the game thread? not separated (TODO: +1.4 % with two other things) | none reached in our scenarios; a host-dependent result on an extreme value (state); a candidate behind --fast-inaccuracy, to measure first |
| RECOMP_RETADDR at every return, the indirect calls' lookup | the lift's protocol | returns into the patcher's code, calls through pointers | part of every call | not removable: the lift's own contract |
| MGameGL's sphere tests of the other callers (~125 a frame) | 0x10003e30 | what is drawn (objects, sprites, trails) | ~0.3 ms with their calls | a looser or a frame-old verdict (as vis_trust): picture only for those callers |

What is not a check but looks like one: the render thread's same-state compares (they make the merges), the
light uniforms' compares (they spare GL calls), the record's delta (it shrinks the list).
