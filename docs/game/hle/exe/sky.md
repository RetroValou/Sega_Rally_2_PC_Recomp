# The course's sky (exe)

What the routines compute ([how to read these pages](../README.md)). Read on the patched exe
(capstone listings, 2026-11-27) and measured with a study build (build/linux_fast_sky, not
committed: every 3D draw without fog logged with its eye depth and height, the sky's meshes tagged
by the colour writer that last wrote them; traces/skyg_sp, skyg_champ, skyg_arcade, skys_t100,
skys_t1000). Written as Game HLE (owner, 2026-11-27) to give src/dx6 a mark it can trust for the
sky's draws (« draw_far » below); they own almost no time.

## What the sky is ✅

Three domes centred on the eye, drawn with the fog off, the depth test and write on (« less or
equal »), each layer at the scale of the one before times `[0x5b9580]`:

| Layer | Drawn by | Mesh (seen) | Eye depth, height | Look |
|---|---|---|---|---|
| 1 the dome | 0x4804c0 | 120 vertices (champ10_1's courses), 145 (the special course) | ±160 to ±240, from 15.24 below the eye up | no texture, no blend |
| 2 the clouds | 0x4807b0 | 100 vertices | 0.96 × the dome's | textured, blended |
| 3 the band at the horizon | 0x480d00 | 50 vertices (champ10_1's course 10) | 0.88 × the dome's, up to 40 above the eye | textured, blended |

The dome's radius is the camera's far distance (+0x28's third word) × `[0x49b4b8]`: 180 on the
special course, 240 or 160 on champ10_1's (its projection's far plane 239.995). No layer is a sea
(a flat plane below the eye): all three rise from the same ring 15.24 below the eye. On the arcade's
three courses the race block's +0x44 has no bit 9 and none is drawn (traces/skyg_arcade).

**0x4580a0 is not the sky** ✅ (2026-11-27): raceframe.md called it so. It draws the objects of
`[0x50b128] + 0x2064` (0x457ee0 each, fog off, at 10 000 units); that list is empty on the special
course for the whole run (the study build's count, traces/skys_t). What it draws elsewhere is open ❓.

## `exe:0x462f50` — `sky_task_draw`

**Computes** ✅ — `(ecx the task)`, plain `ret`; frame `sub esp, 0x14`, `push esi`. Nothing more
when the race block `[0x50b108]`'s +0x44 has no bit 9 (`test ch, 2`). Else, between the device
`[0x50b114]`'s +0x90 and +0x98: the renderer `[0x50b110]`'s +0xf688 = 0 and its `[+8]`'s +0x18 (0)
(the fog off); `[0x50b118]`'s +0x108 (0). When the camera `c = [this + 0x64]` is set (`push edi`):
`[c]`'s +0x14 gives a position p; the device's +0xa8 (p.x, p.y + `[0x5b7f68]` (x87 `fadd`, stored
as float), p.z), the frame's words esp+0x10 = p.y's bits and esp+0x20 = p's fourth word; `[c]`'s
+0x28 (esp+0xc) gives q; q's third float × `[0x49b4b8]` stored at esp+8 and passed three times to
the device's +0xb8 (the scale). With the race block's +0x44 bit 2: `[0x5a2334]` × that scale into
a slot, `[0x5a2330]`, then `[0x49dc04]` × `[0x4952bc]` through __ftol (0x488630), and 0x46bf90
(`[0x50b110]`; those three). Then 0x4811e0 (`[0x50afd8]`); `[0x50b118]`'s +0x108 (the race block's
+0x30); +0xf688 = 1 and +0x18 (1) (the fog on); +0x98; after it, with bit 2 and c set, `[c]`'s
+0x24. Leaves `pop esi`, `add esp, 0x14` (its flags), `ret`.

## `exe:0x4811e0` — `sky_layers_draw`

**Computes** ✅ — `(ecx the sky [0x50afd8])`, plain `ret`: the device's +0x90; 0x4804c0 (ecx this
+ 0x10; `[this + 0xc4]`, `[this + 0xd4]`), 0x4807b0 (this + 0x58; `[this + 0xc4]`), 0x480d00 (this +
0x7c; `[this + 0xc4]`, `[this + 0xd4]`); the device's +0x98. The colour writers under them are
writers.md's 0x480460, 0x480790, 0x480c60.

## `exe:0x4804c0` — `sky_dome_draw`, `exe:0x480d00` — `sky_band_draw`

**Compute** ✅ — `(ecx the layer; a, b)`, thiscall, `ret 8`. Nothing when the layer's mesh `m =
[this + 0x14]` is 0 (the flags of `test esi, esi`). 0x4804c0: when `[0x553510]` and `[this + 0x20]`
are set, 0x480460 (this; `[m]`, b); 0x46cdd0 (`[0x50b110]`; m); the renderer `[[0x50b110]]`'s +0x64
(`[m]`); the device's +0xb8 (`[0x5b9580]` three times). 0x480d00: when `[0x553510]` is set, 0x480c60
(this; `[m]`, a, b); the device's +0xb8 as above; 0x46cdd0 (m); `[0x50b118]`'s +0xe8 (1) and +0xf0
(0); the renderer's +0x64 (`[m]`).

## `exe:0x4807b0` — `sky_clouds_draw`

**Computes** ✅ — `(ecx the layer; s)`, thiscall, `ret 4`; frame `sub esp, 8` (two locals A, B),
`push ebx, ebp, esi, edi`, ebp = this. The mesh `m = [this + 0x10]`, its +0xc set from
`[0x553524]`'s +0xc; when 0, `m = [0x553524]`. 0x46cdd0 (m); `[0x50b118]`'s +0xe8 (1), +0xf0 (0); v
= `[m]`. A flag f: the race block's +0x44 bit 4 and its +0x60 = 10. With `[0x553510]` 0: the device's
+0x64 (v). Else A = `[this + 0x14]` (1.0 with f), and from s's words (+0x14, +0x18 integers, +0x1c,
+0x20 colours), each step through the argument's slot, x87 in double, stored as float:
- `[0x553514]` not −1: k = −s+0x14 as float (in the argument's slot); c = color_lerp (0x491670)
  (s+0x1c, s+0x20, A); the alpha `cvtss2si(k × A + s+0x14) << 24`; when not 0, 0x480790 (v, alpha | c) and the device's +0x64
  (v). Then, when `[0x50afe8]`'s +0xc has bit 24 (the light's flash): B = s+0x18, the alpha
  `cvtss2si((C − A) × (−B) + B) << 24`, C the float at 0x495314; when not 0, 0x46bd40
  (`[0x50b110]`; `[0x553514]`), 0x480790 (v, alpha | c), the device's +0x64 (v).
- `[0x553514]` −1 (with f, only when the flash bit is set): k = (s+0x18 − s+0x14) as float; B =
  color_lerp (s+0x1c, s+0x20, A); the alpha 0x20000000 with f, else `cvtss2si(k × A + s+0x14) <<
  24`; when not 0, 0x480790 (v, alpha | B) and the device's +0x64 (v).

Then the device's +0xb8 (`[0x5b9580]` three times), `[this + 0x20]` = 0, `add esp, 8` (its flags).

**The shims** (src/hle/exe/sky.c): the stack moved as the lifted code moves it (rf_push / rf_pop,
each callee's cleaning followed), the registers at each call as the lifted code sets them, the
frames' words and the argument slots written as it writes them, the x87 window by the runtime's
push and pop. They decline a return slot that is not the lift's.

## draw_far: the sky at the far depth

**Seen** (owner, 2026-11-27, at 500 % and 1000 % with the complete save; a study build without the
sky): far polygons cut by the sky. **Cause** ✅: the domes reach only the game's far distance
(160-240 units) and are drawn with the depth test and write after the scenery; with draw_far the
scenery goes to 500-1000 units (course.md « How far the scenery is drawn ») and every part of it past
the dome is covered by it. At 100 % the scenery's far plane is the dome's distance, so nothing was
covered.

**The change** (fast builds, picture only; option `sky_far`, 1 by default until 2026-11-27, then 2
(below); only when draw_far is not 100 %): with `sky_far=1` 0x4811e0's shim marks each layer's draws (d3d_sky_layer), and src/dx6 (d3d.c draw_state,
d3d/detail.c) gives them the viewport's far depth (depth range [max, max]), the test « less or
equal », no depth write. Vertices, textures, colours and order are unchanged: a pixel where nothing
was drawn takes the layers as before, in their order (the clouds and the band blended on the dome);
the scenery past the dome stays. Nothing for the platform (gfx_gl applies the depth range it is
given). Scenery past the fog's end stays the fog's colour, flat on the sky (the fog stays the game's).

**Seen by the owner** (2026-11-27, PC at 1000 %, the special course): the far scenery no longer cut,
the sky (its clouds) as before: « the problem was the sky ».

**`sky_far=2`, the sky at the draw distance** (owner, 2026-11-27: « the sky follows the dynamic %,
it hides the map's popping and adapts softly »): the domes scaled about the eye by draw_far's
factor (the adaptive detail's until its removal, 2026-11-30), their own depth states kept (d3d/detail.c sky_world: the draw's
world followed by the scale about the eye, taken from the view's inverse). The same pixels as the
game's sky (a uniform scale about the eye projects to the same place: on the special course
against `sky_far=1`, 182-184 pixels over 14 shots, each off by one level, at 300 and 1000 %;
traces/sm1_*, sm2_*); the scenery past k × the dome's radius hidden behind it as the game hides it
at 100 %. On the special course nothing lies past 3 × 180 units, so the two modes look the same
there. It hides only what appears past the dome: objects whose own distance is shorter still appear
in front of it, and scenery seen more than ~5° below the horizon (under the dome's lower ring) has no
sky behind it. Its distance followed the adaptive detail's changes a little every frame until that
was removed (2026-11-30); it is draw_far's, fixed. **The default since 2026-11-27** (owner: « met par défaut =2 »); 1 the far depth, 0 the game's.

## Check ✅ (2026-11-27)

- `GAMEHLE=check` (build/linux_check_sky): arcade_v2 16 249, SALU 10 775, champ10_1 21 132, the
  special course 4 444 calls of each of the five, 0 differ (traces/skc_*). The arcade's three
  courses draw no sky.
- `GAMEHLE=1` (build/linux_fast_sky2) at 100 %: probe, menus, arcade, arcade_v2, SALU, champ10_1
  traces and shots identical to cn_*, gate 1 24/24 (traces/sk_*); the special course's 14 shots
  identical to the build before (traces/sk_sp100 against skys_100).
- At 1000 % on the special course: traces identical; with `sky_far=0` the 14 shots identical to the
  build before (sk_sp1000_off, skys_1000); with it, 37 317 pixels changed over the 14 shots (0 to
  13 331 a shot), **every one equal to the same run with the sky's layers not drawn** (a study
  option, build/sky/sky_hide_study.diff; traces/sk_sp1000_hide): only scenery that the sky covered,
  the sky's visible pixels unchanged. At 500 % 10 of 14 shots change (sk_sp500).
- The Vita's cost: not measured (one flag test a draw, three depth fields for the sky's 3 draws).
