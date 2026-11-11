# A car's draw and its level of detail (exe)

The draw method of the vehicles (slot +0x8c of the six vtables 0x49593c, 0x49b2ac, 0x49b51c,
0x49b8b8, 0x49bae0 and, with the update 0x449db0 at +0x7c, 0x49ad44's family; analysis/exe/
vtables.txt) 🔶 cars: the object's +0x170 indexes the race's car tables ([0x4e67e4]+0x14, +0x20).
Read on the patched exe's lift (2026-11-11). The owner's request: rewritten so that the level of
detail can later be changed (an enhancement, off by default).

## `exe:0x44c430` — `car_draw_lod`

**Computes** ✅ (read; the check below) — `(ecx this, cam, arg2)`, thiscall `ret 8`, a frame of
0x28 bytes and four pushes:
- **Already hidden** (+0x174 is 2 on entry): in mode 3 ([[0x50b108]+0x38]) the method +0x14 first
  (0: nothing drawn); then the 3D device's +0x90, +0xa0 (this+0x128, the car's matrix), the
  model of the level kept (below), its first part of kind 1 drawn by the method +0xcc, the
  device's +0x98.
- **Else, the distance**: d = (1 / zoom, rcpss as 0x46b5a0) × |(x − cam.x, 0, z − cam.z)| (x87,
  0x46b7a0's root), zoom the draw object's [[0x50b110]+0x564c] (1.0 unless the camera zooms,
  0x479fb0 copies the camera's +0x34). Past [[0x50afdc]+0x88] (that zoom × an exe constant,
  written by 0x418f30): +0x174 = 2, nothing drawn.
- **Not the player's** (the method +0x14 returns 0): its sphere (the position +0x24 through the
  device's +0xe8, the radius the +0x1c of the model the object's +0x10 method 0 returns for 2)
  against the view (the device's +0xf8, MGameGL 0x10003da0); out of view, or its depth below the
  float at 0x4bc3b4: +0x174 = 2, nothing drawn.
- **The level** (+0x220): 0 when d is past the float at 0x49bac4, 1 past the one at 0x49bac8,
  else 2 (each test x87, `ah & 0x41`: below, equal or unordered goes on); +0x174 = 0. Then: at
  most 1 when the race block's +0x44 has neither bit 1 nor 2 and the settings' +0x4c ([0x50afdc])
  is 0; at most 1 in mode 5 (split screen) with the settings' +0x4c below 2; one more when +0x44
  has a bit of 0x16, one less again for the player's car in mode 5 when its tables say 3 and 1;
  3 in mode 0 or with +0x44's bit 5.
- **The draw**: mode 3 asks the method +0x14 again (0: nothing drawn); the device's +0x90,
  +0xa0; the model: the model set [[this+0x18]+0xc]'s +0x24 + 4 × level (a level outside 0-3:
  2), its +0x2c when that slot is empty; its parts (a list through +0x64) drawn when 0x46b3c0
  says so or the method +0x44's low nibble is 8 or 9: the first of kind 1 (+0x68) by +0xcc;
  then, when [this+0x218] has an effect ([[+0x218]+0xc]+0x6c), 0x485e30 (cam, arg2) and +0x248
  set to 1 for the player's (if 0), else +0x248 = 0; the device's +0x3c (0) unless +0x44's bit 2;
  the device's +0x98.

**The enhancements** (src/hle/exe/cardraw.c, fast builds, never in check builds), **picture
only**: the logic reads the values this routine writes. Measured first with the knobs applied
to them (2026-11-11): the distances scaled into +0x220 (`lod_far` 300 %) made arcade's
opponents diverge from step 2921 (traces/lod_arcade, since deleted: car3, then car2, car1);
[[0x50afdc]+0x88] scaled (200 %) made the RNG and every car diverge from step 1419
(traces/vfar_arcade, deleted). So bridge 3 of study/graphics-vs-logic.md is a real one ✅: the
cars' level and hidden state feed their update. Now the game's own +0x220, +0x174 and +0x88
are written as the game computes them, and only the model drawn changes:
- `lod_far` (percent, 100: none) and `lod_bias` (0: none): the model of the game's level plus
  (the level the scaled distances give less the game's) plus the bias, within 0-3;
- `view_far` (percent, 100: none): a car the game hides for being past the threshold but
  within view_far of it is drawn as the « already hidden » path draws (its model at the level
  its distance gives, no effect), +0x174 left at 2.
Measured: lod_far 300, view_far 200, lod_bias 1, each alone on arcade: traces identical to the
default's (traces/lod2_arcade, vfar2_arcade, lodb_arcade); both at 300: 8 192+ cars drawn at
another level, 16 384+ hidden cars drawn, traces identical (traces/enh_arcade). arcade's five
shots show none of them (no such car in the frame at those steps) ❓ a shot where one is.

**Calls**: ❓ per frame (the cars on screen).

**Check**: see analysis/hle/registry.toml (exe_44c430).
