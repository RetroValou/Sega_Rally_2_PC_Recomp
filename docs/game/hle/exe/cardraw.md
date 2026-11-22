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
- `obj_view` (0 or 1, 2026-11-22): the depth test against 0x4bc3b4 skipped, the car not hidden
  for the logic either (changes the game's state when on; visibility.md « obj_view »); a car out of
  the view (the sphere test) keeps its lamps (`cd_lamps`, below), still hidden.

**The method +0xcc is the car's lamps, not its body** ✅ (2026-11-22: 0x44bf80 at +0xcc of the six
vtables, 0x49593c + 0xcc = 0x495a08 holds it; its listing): unless 0x46b3c0 and the method +0x44's
nibble say otherwise and the lights are off (0x4812c0 / 0x4812e0 on `[0x50afd8]`), the 3D device's
+0x90, then for `[0x4bc3b0]` lamp nodes (1 in the exe's data) along +0x60: the device's +0xa8 at the
node's +0x20..+0x28, the node's description `[node]` +0xc = 1, the light manager `[0x50b124]`'s +0x1c
(MGameGL 0x1000b330, which keeps a lamp only when its sphere, the reach as radius, meets the view);
the device's +0x98. So the « already hidden » path adds the car's lamps and draws no body, and
`view_far` (`cd_draw_far`, the same calls) adds the lamps of a far car, not its body. The body is
drawn by 0x442b30 / 0x413e30, which skip a car marked 2.
Measured: lod_far 300, view_far 200, lod_bias 1, each alone on arcade: traces identical to the
default's (traces/lod2_arcade, vfar2_arcade, lodb_arcade); both at 300: 8 192+ cars drawn at
another level, 16 384+ hidden cars drawn, traces identical (traces/enh_arcade). arcade's five
shots show none of them (no such car in the frame at those steps) ❓ a shot where one is.

**Calls**: ❓ per frame (the cars on screen).

## `exe:0x44c3f0` — a car's parts tree

**Computes** ✅ (listing, 2026-11-16) — `(ecx this; node, arg)` thiscall `ret 8`: for each node of
the list (+0x64 the next), 0x46d050 (ecx `[0x50b110]`, the node's mesh +0) and, when it has a child
(+0x60), 0x44c3f0 (this; the child, arg). esi, edi, ebx saved; the flags of the last link test.
Called by 0x44c320 (a car's material, texture and parts) from the cars' draws (0x442b30, 0x413e30).

## `exe:0x4436b0` — a car's lit parts

**Computes** ✅ (listing, 2026-11-16) — `(ecx this; parts, a, b)` thiscall `ret 0xc`: MGameD3D's
device `[0x50b118]` +0xf0 (0) and +0xe8 (1), MGameGL's `[0x50b114]` +0x50 (0) and +0x54 (parts +4),
then 0x443720 (this; parts, a, b), then 0x46cec0 (ecx `[0x50b110]`). esi and edi saved.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0x44c3f0 differs in ecx alone (the draw counter counted twice by the check, as 0x46d050); 0x4436b0 in every call, in the flags (xmm1's lane 3 in a few): what its last callee 0x46cec0 leaves, whose device state methods keep a cache the check does not put back (their second run takes the early path, as 0x46cdd0).

**Check**: see analysis/hle/registry.toml (exe_44c430).

## The body by its level of detail ✅ (listings, 2026-11-16)

- **`exe:0x44beb0`** (ecx car; model, x) thiscall ret 8, the car class's +0x64 (the player's class
  and the others'): model +0xc = car +0x17c when +0x188 is set, else +0x184; the projection's two
  values `[0x4efecc]`, `[0x4efec8]` from car +0x244 (× the floats at 0x49bbe0 or 0x4953b0, x87 53
  bits, stored as float; the race block's +0x44 & 0x94 picks; then `[0x4efec8]` = `[0x4efecc]`
  unless the car's slot (race block + 0x100 + 0x30 × car +0x170) holds 2 and +0x44 has no bit 4);
  MGameGL's +0x50 (0); then `[0x4bc398 + 4 × car +0x220]` (model, `[0x4bc1c0]`, car + 0x200), cdecl.
- **The table**: levels 0, 1, 2 are 0x44ba10, 0x44bab0, 0x44bba0 (3-5: 0x44bd10, 0x44b650,
  0x44b800, not seen in the races measured). Each draws the model's meshes (a mesh: texture +0xc
  through MGameD3D's +0xac, material +4 through MGameGL's +0x54, the mesh +0 through MGameGL's
  +0x64 mesh_draw) along the links +0x60 and +0x64, switches the lights off (the renderer
  `[0x50b110]`: +0xf688 = 0, its light manager +8's +0x18 with 0), sets the projection's x
  (MGameGL's +0x3c with `[0x4efecc]`, `[0x4efec8]`), alpha blend (MGameD3D's +0xe8) around the
  glass, the texture argument; level 2 copies the colour (16 bytes) into the paint's material +8.
  Weights (console hot probe 2026-11-15, Riviera, incl): 0x44beb0 1.88 %, 0x44bba0 1.41 %.

**The shims** (src/hle/exe/cardraw.c `cd_call`, `cd_mesh`): the same calls in the same order, the
registers set as the lifted code sets them before each (the vtable in ecx or edx, the argument in
the other), so that a callee that leaves a register untouched leaves the lifted code's value. Their
callees are Game HLE routines themselves (MGameGL/methods.md, MGameD3D/state.md): the next step
calls them without the lifted entry.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): the three levels 0 differ; 0x44beb0 differs in ecx alone in most calls (the draw counter, as 0x46d050), in xmm4's upper lanes in the rest (the device methods' cached state, as 0x46cdd0 🔶).

## The parts (exe 0x44c320, 0x443720, 0x46ce90, 0x46cf70; 0x44c380 read only)

What they compute ✅ (capstone listing of the patched exe, 2026-11-17); the shims in
src/hle/exe/carparts.c, cardraws.c and careffects.c make the same calls in the same order with the registers and the stack as
the lifted code sets them.

- **`exe:0x46ce90`** (ecx the renderer; node, m) thiscall `ret 8`: 0x46cdd0 (this; node), the
  node's states; then, when m is set and m+8 is -0x7f, the 3D device `[this+4]`'s +0xe8 (1, alpha
  blend on). esi saved; the flags of the last test or the device's.
- **`exe:0x46cf70`** (ecx the renderer; node, m) thiscall `ret 8`: when the node's material
  (+0xc, -1 none) has bit 3 in the renderer's material flags (`[this+0x18]`, a byte per material),
  the node is queued (0x46d8f0, this; node); else 0x46ce90 (this; node, m) and MGameGL's device
  `[this]`'s +0x64 with the node's +0. esi, edi saved.
- **`exe:0x44c320`** (ecx the car; node, arg) thiscall `ret 8`: MGameD3D's +0xac (the node's +0xc,
  its texture), MGameGL's +0x50 (0: no light for the matrix) and +0x54 (the node's +4, its
  material), the parts tree 0x44c3f0 (this; node, arg), then 0x46cec0 (ecx `[0x50b110]`).
- **`exe:0x44c380`** (ecx unused; node, arg) thiscall `ret 8`: the same three device calls, then the
  renderer `[0x50b110]`'s 0x46cf70 (node, arg), 0x46ce90 (c, arg) and 0x46cf70 (c, arg), c the
  node's +0x60. Not reached over arcade, arcade_v2, SALU and champ10_1 (0x442b30 calls it for a
  car whose slot holds 0xf or 0x14): not written as Game HLE, its check impossible there.
- **`exe:0x443720`** (ecx the car; parts, a, b) thiscall `ret 0xc`, frame 8 bytes (this at its
  +4, the buffer at +0) and four registers saved: for each part of the list (+0x64 the next, the
  `parts` argument slot rewritten with it): M = `[part]`, n = M+0x14 vertices at M+8 (0x20 bytes
  each, the colour at +0); a buffer of 4n bytes (operator new 0x4881f0, cdecl); each colour kept in
  it and its alpha byte set to b (`colour & 0xffffff | b << 24`); M drawn (MGameGL's +0x64); the
  colours put back; the buffer freed (0x4881fe); the part's child (+0x60), when set, drawn the
  same (0x443720, this; child, a, b). `a` is only passed on.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/cpc_*): 0x46cf70, 0x44c320, 0x443720 0 differ; 0x46ce90 differs in two stack words below esp in ~1 % of its calls (its callee 0x46cdd0's early path on the check's second run, as 0x46cdd0). `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/cpf_*).

## The cars' draws (exe 0x413e30, 0x442b30)

What they compute ✅ (capstone listing of the patched exe, 2026-11-17). Both are the +0x8c of
the car classes (`(ecx car; a, b)` thiscall `ret 8`): 0x442b30 the player's class, 0x413e30 the
opponents'. The race block is `rb = [0x50b108]`.

1. **Nothing drawn** when rb+0x44 has a bit of 0x90 or the car is hidden (+0x174 is 2). 0x413e30
   also skips the car when rb+0x38 is 1, rb+0x54 is 3 and 0x44af30 (this) says so; 0x442b30, in
   mode 6 (rb+0x38), first calls the car's +0xec (a, b) when its +0x14 () is true.
2. **Fog and colour** (a flag F at the frame's +0x10): with rb+0x44 bit 2, F = 1 and, in mode 5
   with a level (+0x220) below 3, MGameD3D's +0xe4 (0); without it, outside mode 5 F = 1, in mode
   5 the levels 1 and 2 set MGameD3D's +0x170 (0xa) and F = 1, then +0xe4 (0) always. When F is
   set (or not reached by the mode-5 test), MGameGL's +0x24 gets rb+0x10's colour with each of its
   three bytes scaled by the car's +0x18c (fild, x87 product stored as float, 0x46b660 back to an
   integer); rb+0x10 and +0x14 are kept in the frame for step 7.
3. 0x442b30 only: in mode 3 for car +0x170 = 1, MGameGL's +0x24 and +0x28 get the constants at
   0x4b5f04 and 0x4b5f08 (rb+0x10, +0x14 kept), the light manager `[0x50b124]`'s +0x18 (0); a flag
   G = 1 that skips step 5.
4. **The matrix**: +0x1e8 = +0x228, +0x1ec = +0x22c; MGameGL's +0x90 (push), +0xa0 (the car's
   matrix +0x128), +0x3c (+0x244) and the light manager's +0x18 (0) in either order, the car's
   +0x68 (&+0x228, level), MGameGL's +0x90; the body's model = the car's +0x10's method 0 (level).
   The car's slot s = rb+0x100 + 0x30 × car+0x170.
5. **The effects and parts** (when +0x218 is set; for 0x442b30 when G is 0): the effect +8 when
   its +4 () is true: 0x442b30 first draws the lit parts +0x1c (projection × the float at
   0x4956c0, MGameD3D's +0x108 (0) then rb+0x30, 0x4436b0 with the effect's +4 () as alpha);
   then 0x4855f0 (a, b, 0). The effect +0 when live: 0x4855f0 (a, b, s), then the parts +0x14
   (0x442b30: projection 0xbca41d16; 0x413e30: × the float at 0x495a3c). Else for slots 0xf and
   0x14 with rb+0x44 & 6: the parts +0x24 (× the float at 0x495a38). The parts go to 0x44c320,
   or 0x44c380 for slots 0xf and 0x14. The effect +0x18: 0x4855f0 (a, b, s). Then the parts +0x10
   (× the float at 0x495a34), by slot.
6. **The body**: 0x442b30 first sends the model's sphere (+0x10, radius +0x1c) through
   MGameGL's +0xe8 and the light manager's +0x20 picks its lights (+0x18 (0) after, with G).
   MGameGL's +0x3c (+0x244), then the car's +0x64 (model, &+0x228); 0x442b30 raises +0x220 by 2
   for that call when the level is 2 or more and +0x194 is set. **The shadow**: when the level's
   model (the model set's +0x24 + 4 × level, 2 outside 0-3, else its +0x2c) has a next mesh not
   whole (+0x68 not 1) and the effect +4 is live: (0x442b30: its lit parts +0x20 as in step 5,
   × the float at 0x49b464), the matrix flags +0x228 |= 0x10000, 0x4855f0 (a, b, 0) on the
   effect +4. 0x413e30 then calls the car's +0xa4 (b) in mode 6.
7. **Back**: MGameGL's +0x98 twice (pop); with F (or G) the kept rb+0x10 and +0x14 back through
   +0x24 and +0x28; the light manager's +0x24 and +0x18 (1); MGameGL's +0x3c (0).

The shims (src/hle/exe/carparts.c, cardraws.c, careffects.c) make every call with the registers and stack as the lifted
code sets them; the x87 window by the runtime's own push and pop (fild's shadow kept).

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/cdc_*): both 0 differ. `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/cdf_*). Since then their callees (0x4436b0, 0x44beb0, 0x44c320, 0x44c3f0, the vector helpers) run inside their native run, unchecked there (src/hle/README.md); their own checks above stand.

## The effects (exe 0x4855f0, 0x4856a0, 0x485920)

What they compute ✅ (capstone listing of the patched exe, 2026-11-17). An effect E (the car's
+0x218 holds up to six: +0, +4, +8, +0x10 ...) draws sprites (the lamps, the exhaust 🔶) along a
model's node list, each facing the camera.

- **`exe:0x4855f0`** (ecx E; a, b, c) thiscall `ret 0xc`, frame 0x10: E+0x4c = c; nothing more
  without a model (E+0x28). Else E's direction E+0x50 = (0, 0, 1) turned by E+0x44 then E+0x40
  (0x46b880, 0x46b820: two axis rotations by an angle word), then by -b[1] and -b[0] (b the
  camera's two angles); MGameGL's +0x90 (push); 0x4856a0 (E; a, b, E+0x28, E+0x2c, &n) with a
  counter n = 1 in the frame; MGameGL's +0x98 (pop).
- **`exe:0x4856a0`** (ecx E; a, b, node, other, &n) thiscall `ret 0x14`, frame 0x58: for each node
  (+0x64 the next; `other` a second list walked beside it): v = normalize(E+0x30 - a) (0x46b730,
  0x46b770; with `[0x4d03e0]` set, turned by -b[1], -b[0]); MGameGL's +0x90; the dot d = v · E+0x50
  (0x46b670) stored as float over the `node` argument's slot, doubled (× the float at 0x4952dc)
  for E+0x24 1 or 4; the distance r = |E+0x30 - a| (0x46b730, 0x46b7a0) × 1 / the renderer's zoom
  `[[0x50b110]+0x564c]` (0x46b5a0). When d is below 0 (x87 compare with the float at 0x4952f4):
  MGameGL's +0xa8 (the node's +0x20, +0x24, +0x28 and d × the float at 0x4952dc), E+0x18 = the
  word E+0x48 negated (an integer),
  0x485920 (E; r, d, node, E+0x24, &n) and, when E+0x24 is 0, again with kind 2 and `other`. Then
  the node's child (+0x60) walked the same (0x4856a0: a, b, child, other's +0x60 or 0, &n), and
  MGameGL's +0x98.
- **`exe:0x485920`** (ecx E; r, d, node, kind, &n) `ret 0x14` 🔶 (read once, not written): the
  node's sprite — kind 0 returns at
  once; kind 2 scales the sprite's corners by the farthest of four neighbours (0x46b580's root, a
  table of corner indices at the node), with a one-time constant (0x46b510 (0x888) into
  0x553544, guarded by bit 0 of 0x553540); the others scale its texture coordinates by the float at
  0x4956c0. The size from r and d (clamped by the floats at 0x4d03e4, 0x4d03ec, 0x4d03f0, 0x4d03f4,
  by the race block's +0x54); the sprite's texture and colours from the tables at 0x4d0284 (0x20
  bytes per E+0x24) and 0x553548; its alpha = ftol(the car's +4 () × d-scaled × two constants)
  (0x488630) << 24; its centre through MGameGL's +0xe8; queued by the renderer's 0x46d560. ✅ Read whole 2026-11-20 and native since (src/hle/exe/careffects.c
  hle_485920): kind 2 first measures the quad's four edges (the shortest kept in a frame slot,
  read by nothing; 0x46b580's root leaves xmm0 lane 0 and [0x5085c4]), the size s = r × [0x4d03e4]
  raised to [0x4d03ec], × d, lowered to [0x4d03f0]; the fade 2 (d − [0x4953b0]) or, in the race
  block's +0x54 modes 0, 4, 5, (d − [0x49acec]) × [0x49acd0], raised to [0x4952f4]; d = fade ×
  [0x4d03f4]; each vertex x, y × s. Other kinds: d = 2 (d − [0x4953b0]), 0 when below [0x4952f4];
  x × [0x4956c0]; kind 4 d × [0x4d03fc]. The sprite at [E+8]: E+0x20 the colour slot, its rectangle
  from vertices 0 and 3 and the table at 0x4d0284 (E+0x24), its colour (__ftol(level × d ×
  [0x4958e8] × [0x4956bc]) << 24) | 0xffffff, +0xc = 1; the zero point through the device's +0xe8;
  0x46d560 (the renderer; [E+8], E+0xc, the depth). Check: 0 differ over arcade, arcade_v2, SALU,
  champ10_1 (traces/p11c_*).

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/fxc_*):
0x4855f0 0 differ; 0x4856a0 runs only inside 0x4855f0's native run, so it is checked with it.
`GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1,
gate 1 24/24 (traces/fxf_*).

## The wheels (exe 0x47e450, 2026-11-19)

**`exe:0x47e450`** — `car_wheels_draw` ✅ (read on the patched exe, 2026-11-19): (ecx a car's
wheel set W; a1, kind) thiscall `ret 8`, called by the cars' draws through a vtable. The model of a
wheel object w by the kind: w's +0x24 table entry for 0-3 (2 otherwise), or w+0x2c when that entry
is 0. With the first wheel's model M (`[[W+0x18]]`): the state device `[0x50b118]`'s +0xac (M+0xc,
the texture), +0xf0 (0), +0xe8 (0); unless bit 0 of the byte at `[M+4]`: `[[0x50b110]+0xf688]` = 0
and the D3D object `[[0x50b110]+8]`'s +0x18 (0); MGameGL's +0x54 (M+4, the material). Then for
each wheel i (0-3, w = `[W+0x18]` + 4i, its model m): +0x90 (push); +0xa8 (m+0x20, the float
((m+0x24 − w+0x10) + w+0x38) in x87 rounded at its store, m+0x28); +0xdc (m+0x38); +0xd4 with m+0x34
for wheels 2 and 3, and for wheels 0 and 1 with cvtss2si(the float at 0x4a1498 × `[W+0x1c]`+0x18,
x87 then stored as float) + m+0x34 (0x46b660); +0xcc (w+0x3c + m+0x30); +0xb8 (m+0x40, +0x44,
+0x48); +0x50 (0); 0x46d050 (ecx `[0x50b110]`, m's first word: the mesh's batch drawn); +0x98 (pop).
`pop edi, esi, ebp, ebx`; the flags of the last `cmp edi, 0xc`.

**Natively** (src/hle/exe/objloop.c `hle_47e450`): the same guest calls, registers, stack slots
and x87 window; the device's methods reached through their native code (nat_at: MGameGL's push,
translate, three turns — +0xdc and +0xb8 made Game HLE the same day —, the light, the pop;
MGameD3D's state methods). **Check** ✅ (2026-11-19): `GAMEHLE=check` arcade 29 139, arcade_v2 43 603, SALU 10 775, champ10_1 34 125 calls, 0 differ; MGameGL 0x1000f610 3.37 M and 0x1000f410 1.26 M calls over the four, 0 differ (traces/d2c_*); `GAMEHLE=1` traces and shots identical to cn_*, gate 1 24/24 (traces/d2f_*).
