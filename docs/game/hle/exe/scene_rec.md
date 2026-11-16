# The scenery items' draw recorded and replayed (the short-circuit, steps 2 and 3)

**Removed 2026-11-16 (owner), after the console bench.** The code (src/hle/exe/scene_rec.c, the
capture and state digest of src/dx6/d3d.c, the hook in 0x46cfc0) is gone: run64 with the skip on
was 12.29 ms a frame against run61/run62's 12.05/12.02 (+2 %), traces equal. An unlit item's
mesh_draw is already native (Game HLE), so skipping it saves little, while d3d_draw, the real
per-draw cost, is paid by the replay all the same. What follows is the record of what was
measured and learnt; the package without the code is benched again to tell the code's own
weight from the skip's.


Not a Game HLE routine: a replay of src/dx6 calls inside exe 0x46cfc0's shim (TODO.md NEXT 1;
fast builds; src/hle/exe/scene_rec.c with the capture and the state digest of src/dx6/d3d.c).
Options, 0 by default: `scene_verify` (the draw runs and is compared with what the replay would
have done), `scene_skip` (the replay instead of the draw). Step 2 (below, « The measure ») asked
what a replay must send and leave; step 3 (« The replay ») does it.

## What the chain does per item ✅ (capstone, course.md, objects.md)

exe 0x46cfc0 runs, for each item of the frame's scene list: 0x46cdd0 (the item's material and
texture: device calls only when one differs from the renderer's current one, `[this+0x214]`,
`[this+0x9a80]`), the light manager's 0x1000b520 (kept by any skip:
[MGameGL/lights.md](../MGameGL/lights.md)), 0x4810b0 (the colour fade), then `[this]`'s +0x64,
MGameGL 0x1000db40 (mesh_draw: the mesh's draws through src/dx6). No matrix is set per item: the
scenery is drawn with the pass's transform. The part a skip replaces is mesh_draw.

## The measure

Around mesh_draw: src/dx6 captures the headers of the draws it sends as a frozen header alone
(`fz_mode` 2) and counts every other draw and every state, transform, texture or viewport change;
scene_rec.c reads 21 words of MGameGL and MGameD3D (the chain's write set, study/wip.md) before and
after. A draw is **replayable** when all its draws were frozen headers alone and nothing changed
state. When an item comes again with the same current material and texture and its record is a
replayable draw, the new draw is compared with the record.

## Results ✅ (2026-11-16, build/linux_fast; a run of the measure before the wrong-skip count was
added, its traces overwritten by the run below, which gives 523 966 / 522 809 compared and
490 678 / 412 916 equal but the camera: the same picture)

| | arcade_v2 | champ10_1 |
|---|---|---|
| items drawn | 546 110 | 728 062 |
| compared (a record, the same material and texture, replayable again) | 524 288 | 524 288 |
| equal but the camera's fields | 490 842 | 413 844 |
| headers differing first at `light` (the deferred lighting's generation: lit draws) | 26 598 | 85 381 |
| at `fd_from` (a fade's field, not used by a frozen header) | 0 | 24 595 |
| at `s_core` + 0x18 / + 0x1c (`fog_start`, `fog_end`) | 6 848 | 468 |
| world matrix = the transform current before the draw | all | all |
| frozen headers carrying lights inline | 0 | 0 |

The words, each rule counted on its own (no word ever fits neither):
- MGameGL +0x12914, +0x12918, +0x12c14: always the recorded final value (the draw sets them);
- MGameGL +0x113f4, +0x12910, +0x1291c, +0x129e8-129f4, +0x12c0c, +0x12c10, +0x12c18: never
  changed by these draws.
- **Wrong, corrected in step 3:** the MGameD3D words were read at BASE+0x1224.., +0x2764,
  +0x2d64.. (study/wip.md's write-set list gives MGameD3D's offsets less 0x10000), where nothing
  changes. The draw path 0x10005170 writes BASE+0x11fc4 (its result), +0x12764 (the indices'
  total) and +0x12d64 (the draw count) at every draw: see « The replay ».

So a replay sends the recorded headers with the current world matrix, the current stage's
epoch, the draw state made from the current states (the fog's distances change from frame to
frame), the fade fields ignored, and for a lit draw a new deferred lighting (its `light`
generation: « skip everything but the light »); then sets the three words.

## When a skip would have been wrong ✅ (the same runs, measured again with the count)

An item with a record and the same material and texture whose new draw was not replayable: a
skip there would have sent a stale header or missed a state.

| | arcade_v2 | champ10_1 |
|---|---|---|
| compared | 523 966 | 522 809 |
| a draw no longer a frozen header alone | 140 | 1 346 |
| a state change in the draw | 182 | 133 |

0.06 % and 0.28 %: rare, but each must be caught before skipping. So the skip's conditions
(step 3): every recorded frozen id still valid (the freeze's entry, its pages' generations, no
pending fade, not banned, not found changed by the check), and the device's state at the item's
start equal to the record's (mesh_draw sets states back that an earlier item changed: a running
digest of the states, updated at each change, compared).

## The replay (step 3) ✅

The record keeps d3d_draw's **arguments** (prim, format, vertices, count, indices, count), not
its headers. The replay first makes mesh_draw's first call itself: MGameGL's device +0x148 (the
device, MGameGL's current matrix `[BASE+0x12c68]`), MGameD3D 0x10005dd0, which sets the world
matrix and writes nothing but the stack; then it calls d3d_draw again with the recorded arguments, so src/dx6 makes each header from the
current transform, viewport, fog and freeze exactly as for mesh_draw's own call (the camera's
fields of step 2 need nothing more). Then the words: MGameGL +0x12914, +0x12918, +0x12c14 and
MGameD3D +0x11fc4 take the recorded final value, MGameD3D +0x12764 and +0x12d64 get the recorded
change added, the others are left (a word found changed without a rule gets « change added » and
a log line).

An item is replayed when all of these hold:
- its record is of a draw with no state, texture, viewport or view/projection call that changed
  anything, at most one transform call (the world matrix, made again by the replay), no lit draw (its vertices would be MGameGL's lit output,
  which mesh_draw makes), at most 8 draws, every call reaching d3d_draw;
- the renderer's current material and texture are the record's (0x46cdd0 did nothing);
- src/dx6's state digest (an XOR of a mixed word per render state, the texture and the viewport,
  updated at each change; not the world matrix, which follows the camera) is the record's;
- MGameGL's words before the draw (+0x12958 among them: the lights 0x1000b520 just found in
  reach, which send mesh_draw down its lit path) are the record's, the counters apart.

Found on the way: with the world matrix in the digest about 1 % of items were replayable; without
MGameGL's words, 11-79 draws a run changed a state or went lit; one item of arcade and arcade_v2
(0x12619400) set the world matrix back after an earlier item changed it: mesh_draw sets it at every
call (+0x148), so the replay makes that call too. Tried first, wrong: « no transform call at all »
left no item replayable (every mesh_draw sets the world matrix; the traces were identical only
because nothing was skipped: the `[scene] items` line is the check that something was).

Final (2026-11-16, build/linux_fast; traces/sfv_* verify, sfk_* skip, sfo_* the options off;
the last report of each run):

| | items | replayed or replayable | verify: calls, words, states, lit differ |
|---|---|---|---|
| arcade_v2 | 809 763 | 524 288 | 0, 0, 0, 0 |
| arcade | 303 671 | 262 144 | 0, 0, 0, 0 |
| champ10_1 | 908 011 | 524 288 | 0, 0, 0, 0 |
| attract | 1 313 103 | 1 048 576 | 0, 0, 0, 0 |
| vita_run3 (the owner's year 4) | 784 350 | 524 288 | 0, 0, 0, 0 |

`scene_skip=1`: probe, menus, arcade, arcade_v2, SALU, champ10_1 traces and shots identical to
cn_*, gate 1 24/24; attract and vita_run3 identical to their verify runs. Options off: arcade_v2,
champ10_1 identical to cn_*.

## On the console

- run61 / run62 (sr2_bench_skip.vpk, the skip not compiled in on the Vita: exe_hle.o lacked
  SR2_FAST_INACCURACY): 12.05 / 12.02 ms a frame, the bench's noise.
- run63 (sr2_bench_skip2.vpk, `scene_skip=1`): 524 288 items replayed, traces equal to run61 over
  every step, but **12.92 ms (+7.2 %)**, frames over 16.67 ms 5.1 → 8.2 %: the work counters show
  frozen draws down (168 → 124 a frame) and copied bytes x2-x4. The replay called d3d_draw without
  the static hint MGameGL's draw (hle_d440) gives the freeze around each draw, so the replayed
  scenery was copied every frame. The PC showed it too ([freeze] lines: copied 49 → 153 KB a
  frame in arcade_v2) but only traces and shots were compared. Fixed: the record keeps each
  draw's hint and the replay sets it (the PC's [freeze] lines now equal the run without the skip).
- run64 (the hint fixed, the skip on): 12.29 ms (+2 %), traces equal; run65 (the code removed,
  sr2_diag.vpk 92a3e575): 12.05 ms, as run61: the 2 % was the skip itself, not the binary's layout.

## Open

- ❓ The lit draws' replay: their vertices are MGameGL's lit output (mesh_draw's copy and the
  deferred lighting's snapshot): most of the town's items at night.
- ❓ The gain: not measured; a console bench with `scene_skip=1` against run60.
