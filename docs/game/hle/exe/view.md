# A view's setup before its draw (exe)

Read on the patched exe's lift (2026-11-11). The owner's request: rewritten so that the view's
distance can later be changed (an enhancement, off by default). What this distance is: a
threshold, the camera's zoom times a constant, not the draw distance of the scenery (that is
each caller's far argument of MGameGL 0x10003e30: docs/game/hle/MGameGL/cull.md « Far
distances »).

## `exe:0x418f30` — `view_setup`

**Computes** ✅ (read; the check below) — `(ecx this)`, thiscall, plain `ret`, a frame of 0x2c
bytes and two pushes (this kept at its +8):
- the 3D device's ([0x50b114]) +0x84;
- the viewport, by the race block's mode ([[0x50b108]+0x38]):
  - 5 (split screen) with [[0x4e67e4]+0x28] zero: 0x46bfd0 (thiscall [0x50b110]) on the 16-byte
    rectangle of the table at 0x4b12f0 that this screen's entry ([this+0xe8] indexed by
    [0x4d6920]) names, and 0; then the camera's +0x24;
  - 4 with the race block's +0x44 bit 5 (a replay's view): the rectangle at 0x4d3b00 (left, top,
    right, bottom), its left and top rounded down to 32, its right and bottom up to 32 and
    clipped to the screen (640 x 480, or 800 x 600 when the settings' [[0x50afdc]+0x50] is 1),
    its left and top less the two shake offsets (the float at 0x4d3afc times the floats at
    0x49ae48 and 0x49ae44, each through __ftol 0x488630); 0x46bfd0 on it; the camera's +0x24;
  - else the camera's +0x24 when +0x44 has bit 2 or the mode is 6;
- **the threshold**: [[0x50afdc]+0x88] = the draw object's [[0x50b110]+0x564c] (the zoom: 1.0
  but when the camera zooms, 0x479fb0 copying the camera's +0x34; also written at 0x4013c0,
  0x451d80, 0x46b9a0) times the float at 0x49ae40 (x87, stored as a float). Read by the logic's
  0x457c50 (an object nearer than it gets a flag bit) and by the cars' draw 0x44c430 (a car
  farther than it is not drawn);
- the camera's ([this+0x60]) +0xc; the device's +0xec (a local 16 bytes at this frame's +0x24,
  the race block) and +0x1c (that local).

**No enhancement here**: the threshold is read by the logic (scaled to 200 %, arcade's RNG and
cars diverged from step 1419, traces/vfar_arcade, deleted), so it stays the game's. The cars
drawn farther are 0x44c430's `view_far` (docs/game/hle/exe/cardraw.md), picture only.

**Calls**: once a drawn view a frame ❓ (two in split screen).

**Check**: see analysis/hle/registry.toml (exe_418f30).

## `draw_far` for the course's objects (2026-11-23)

The owner saw the crowd and the animals of arcade's first course appear late at 400 %. The
threshold 0x418f30 stores at `[[0x50afdc]+0x88]` (the renderer's +0x564c times the float at
0x49ae40, every race frame) is what the course's objects wake, sleep and draw by: its readers ✅
(a byte scan of the patched exe for `[0x50afdc]` then `+0x88`): the moving crowd 0x457c50 and
0x457d54, the billboards 0x45a2b6 and 0x45a47c, the batches 0x455dc2, 0x4562f9, 0x456784, 0x456bc5
(squared distances kept at 0x505288..), the cars 0x44c533 (cardraw.c), and 0x47e2b9. draw_far did
not reach it. Now (fast builds, never in check builds, when draw_far is not 100 %) the shim stores
it times draw_far's factor (the adaptive one), and the cars keep the game's value (cardraw.c
`cd_view_threshold`; view_far is theirs). The near models (0x45d4a0, objects.c `nm_limit`) take
their x/z distance (the float at 0x4956fc) times the same factor (picture only). **The objects woken
farther change the game's state** (arcade at 400 %: the RNG from step 5975, car0 from 6156, against
the same settings before, traces/c400_arcade, o400_arcade; shots s8000 11 119 px, s14000 13 279 px);
at 100 % arcade and SALU traces and shots = cn_* (traces/o100_*).
