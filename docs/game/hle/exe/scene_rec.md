# The scenery items' record (the short-circuit's step 2)

A measure, not a routine (TODO.md NEXT 1 step (2); fast builds, option `scene_verify`, 0 by
default; src/hle/exe/scene_rec.c with the capture of src/dx6/d3d.c). It answers: what would a
replay of a scenery item's draw have to send and leave, and when is it allowed?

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
- the other 18 (MGameGL +0x113f4, +0x12910, +0x1291c, +0x129e8-129f4, +0x12c0c, +0x12c10, +0x12c18;
  MGameD3D +0x1224, +0x1238, +0x1258, +0x2764, +0x2d64-2d70): never changed by these draws.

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

## Open

- ❓ The lit draws' replay: what the deferred lighting takes (its snapshot of the lights and the
  source vertices) without mesh_draw's copy.
- ❓ Which states the 133-182 changes are (the digest would cover them whatever they are).
