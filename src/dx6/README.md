# src/dx6

DirectX 6 as the game calls it (`docs/game/musashi.md` § DirectX), on
win32hle's COM objects in guest memory; talks to the platform through
`src/hal` only.

| File | What |
|---|---|
| `dx6.c` | DirectDraw 4 / Direct3D 3: the COM objects, every method in vtable order with its exact argument count, surfaces with guest memory at their pixel format, the enumerations; a 32-bit display, as the oracle's desktop (`com/`: surface, direct3d, ddraw objects) |
| `d3d.c` | the rendering semantics, once: render states, transforms and viewport clip volume to clip-space vertices, fog distance, textures converted as wined3d does (bit replication), the back buffer read and written back around the game's Locks; emits `src/hal`'s picture commands (`d3d/`: lighting, surfaces, native_bg, defer_light, freeze, vstat) |
| `d3d/`, `com/` | parts of `d3d.c` and `dx6.c`, included in their place (one translation unit each: the file's static state is shared); never compiled alone |
| `dxrec.c` | the native ddraw record (docs/testing/ddraw-record.md), compared with the oracle's by `tests/oracle/ddrec_compare.py` |
| `dx6.h` | the objects' layout and what the three share |
| `dinput.c` | DirectInput 5 / 2A: keyboard, mouse, one joystick per game pad (`src/hal`); in a test run the scenario's keys and no pad, as the oracle |
| `xinput.c` | XInput (`XInputGetState`, `XInputSetState`) for sr2-patcher's xinput patch: one XInput pad per game pad (`src/hal`), no rumble; in a test run no pad, as the oracle |
| `dsound.c` | DirectSound (M5): IDirectSound and IDirectSoundBuffer with a software mixer on `src/hal`'s audio stream; MGSound's effects and the music patch's tracks. Registered only when the game is played: a test run's DirectSoundCreate fails as the oracle's (`platform/common/shims.c`). Derived from pcrecomp's win32hle `dsound.c` (MIT) |

## The draws' path, and the fast builds' shortcuts

`d3d_draw` records what a draw reads (states, matrices, lights) and its raw
vertices and indices straight into the platform's command list
(`hal_gfx_job_space`: one copy); `draw_run` makes the platform's vertices
where the picture calls run (the render thread when there is one) into
`hal_gfx_vertex_space` (the fast builds give out batch.c's held vertices, so a
held draw's are not copied again; the exact builds none: the draw copies them
itself). The fast-inaccuracy builds (rules.md « Graphics that
give up authenticity », docs/design.md D14) also: leave the transform to
the vertex shader (one matrix per draw), copy the fields with one loop per
vertex format, draw sr2-patcher's `.bg` pictures as one quad
(`d3d_native_bg`), and light MGameGL's vertices in the draw's own copy
(`d3d_defer_light`); `platform/gl` sorts opaque draws by texture and
compiles one program per drawing case. Switches: `hal_option`.
`light_shader` (fast builds; 1 by default since 2026-11-11: the owner found 2 bound the
Vita's GPU in play, every light kind on the GPU; 2 was the owner's choice of 2026-11-05): that
lighting made by the GPU instead, from the routines' inputs as uniforms
(`hal_light`, src/hal/hal.h) and each vertex's normal as a sixth
attribute, written beside the vertex by `copy_all` (`hal_lit_vertex`, 48 bytes:
one stream for the GPU, no further copy on the render thread): 1 per vertex (arcade's shots against the CPU's: RMSE 0.02-0.04 %),
2 the point lights per pixel, an enhancement (smoother on the cars: s11000
0.52 %). Traces equal either way. A lit draw is drawn at once, not held for
the texture sort; it needs `shader_variants` (its own program).
`lit_direct` (fast builds, 1 by default, 2026-11-10): the deferred vertex
loop no longer copies the vertices to its output array on core 0; the array's
first word gets a stamp, and a draw over that array reads the vertices from
the loop's source instead (`lit_read_from`). The stamp gone (faces.c or
lifted code wrote the array) the array is the draw's again; a draw only
partly over the range gets the array made whole first (`made`), and a draw
over a stale part outside it is counted (`outside`), both printed with the
freeze line when not zero. 0 the copy as before, 2 the array filled with
0xFF instead (a proof run: any reader of the array would draw garbage).
Arcade, SALU, champ10_1 with 1 and with 2: traces and shots identical to
lf_*/lw_champ10_1, made 0, outside 0, gate 1 met (traces/ldf_*, ldp_*).
`d3d_draw_gen` / `d3d_draw_gen_indexed` (fast builds): a draw whose vertices (and indices) a
function makes on the render thread from a payload copied into the job: XYZRHW, or XYZ with the
transforms set at the call; the sprite pass's and the grid pass's native draws (src/hle/exe).
`freeze` (fast builds, on by default; « the scenery never
changes »): the draws MGameGL's 0x1000d440 makes from a model's own pre-lit
data (`d3d_static_hint`) are frozen after three draws: the render thread keeps
their vertices and indices (`freeze_kb`, 8 MB) and compares them with the
game's memory at each draw (NEON, 256 bytes a test, both streams prefetched `fz_pf` bytes
ahead); their later draws carry no vertices. One found
changed is no scenery and is copied from then on (arcade: the countdown's
sign, 16 vertices, positions and texture coordinates; one mesh of ~200
vertices a course rewritten once at the start). Forgotten when a texture is
made or released (a stage load). arcade: 60-180 KB a frame not copied,
1 000-1 200 meshes a course; SALU 1 545 (2.9 MB kept); traces and shots equal
to `freeze=0`. `SR2_FZ_HIDE=1` (a diagnostic) leaves the changed ones undrawn.

The textures' edges and mipmaps (fast builds, on by default; owner 2026-11-05,
« lines on the edges of transparent textures, a dark halo »; picture only):
- `uv_clamp`: a draw whose texture coordinates all lie within [0, 1] (to 1/1024)
  is sampled clamped to the edge instead of wrapped (Direct3D's default address
  mode, which the game leaves on); larger than 640x480, bilinear filtering at
  such a quad's border mixed in the texels of its opposite side (d3d.c draw_run).
- `ckey_fix`: a colour-keyed texture of a format without alpha is converted with
  its keyed texels (0,0,0,0) and every other opaque, i.e. premultiplied; its draws
  (case CKEY 3 of platform/gl/gfx_gl.c) discard below alpha 0.5 and divide the
  colour by alpha: the filtered edge keeps the texel's colour instead of fading
  to black. Draws without the colour key are unchanged (keyed texels black).
- `mipmaps` (2 trilinear, 1 the nearest level, 0 none; 2 by default on the PC, 0 on
  the Vita since 2026-11-09 while its speed is short): the levels made by
  glGenerateMipmap for power-of-two textures, at their first upload only (a
  texture the game rewrites keeps none: no level making in a race), used when
  the game asks for a linear minification; premultiplied keyed textures
  average without a halo. `mip_bias` (tenths, -10 by default; owner: « blurred
  too near »): texture2D's bias in the drawing programs, the blur twice as far.

`freeze_lit` (fast builds, on by default since 2026-11-05 night, owner): the lit
meshes frozen too, keyed by their source in the model. **Warning:** the console
showed that source is not always the model's own data: dozens of meshes found
changed at one address in one frame (a buffer the game refills), each drawn a frame
with vertices not its own (flickering models and crowd, 2 567 « found changed » in a
session). Two guards since: a lit mesh is frozen only after 30 draws with the same
source bytes (probation), and a source address seen with two sizes is banned for
the stage (`fz_src_banned`; « lit sources banned » in the [freeze] line). Linux with
both: arcade 1280x720 and champ10_1 shots identical to `freeze_lit=0`, traces equal.
If models flicker again: `freeze_lit=0`.

The Vita's `msaa` option (2 or 4; 0 by default since 2026-11-09 while the console's
speed is short, 4 from 2026-11-05): vitaGL's display multisampled, and a race's frames (a frame that
starts by clearing the whole picture and follows one with 3D draws) drawn
straight on the display, centred 1:1, without the framebuffer object and the
present's blit; the menus and screens that draw over their former frame keep
the object (the display's buffers alternate). A Lock of the target is then not
read back (the game covers the whole picture: the .bg loader, the logos).
Linux's `SR2_GL_DIRECT=1` runs the same path without multisampling for a test:
menus 9/9 shots equal, races RMSE ≤ 0.26 % (the window's depth buffer), traces
equal.

The drawing programs (fast builds: one per case) made by a former start are
made again at the first loading picture (`hal_gfx_prewarm`, from
`d3d_native_bg`), not at their first draw: platform/gl keeps their list (the
Vita: `ux0:data/sr2/port/programs_<title>.txt`; Linux `SR2_PROGRAM_LIST`) and
logs each one made with its time. On the Vita, hal_vita.c also makes the
folders missing from vitaGL's shader cache once per app (a marker file), so
that vitaGL keeps every compiled shader: vitaGL makes them only at its very
first start, and the owner's card lacked f/4B..FF (a 4.5 s stall at every race
start, run23). vitaGL is not changed. Linux arcade twice with a list: the
second start makes 20 of 23 programs ahead (the 3 others before the first
loading picture), traces and shots equal.

In a test run DirectSound is answered "no device"
(`platform/common/shims.c`), as in the oracle; when the game is played,
`dsound.c`. DirectPlay (network) is M7.

## What the game uses (the corpus: probe, every step, 345 111 calls)

3D as untransformed vertices (FVF `0x1e2`, `DrawIndexedPrimitive` triangle
lists) and, for the start-line marshal, `0x112` lit by the device
(directional and ambient lights, materials by handle); 2D pre-transformed
(`0x1c4`, `DrawPrimitive` strips); render states 1–4, 7–9, 14, 17–23,
26–30, 34–38 (linear table fog, start and end in eye units), 40, 41; no
texture stage state; textures 1555 and 4444 loaded by Lock/Unlock, colour
key `{0,0}` (SRCBLT) on some; present = `Blt` of the back buffer to the
primary (windowed, the `windowed` patch); `Clear2` of target and Z; with
the widescreen patch, a stretched `Blt` of the title's composed picture.

## How it is checked, and what can lie

- The native ddraw record (`SR2D_STEPS`, `dxrec.c`) equals the oracle's on
  probe and menus for the calls that carry content (states, transforms,
  vertex hashes, viewports, clears), ids normalised.
- Shots against the oracle's of the same step (`tests/oracle/shots_compare.py`,
  RMSE tolerance 0.01). On closing M3 (2026-11-01) most shots are within
  it; question #21's residue (2D sprites one row off, race shots at RMSE
  0.013–0.032) is accepted until the final polish.
- A deliberate fault fails: every draw untextured (`SR2_GFX_FAULT=notex`)
  makes all 7 probe shots fail while the trace still equals its baseline.
- What can lie: the oracle's desktop is 24-bit (Xvfb), so its windowed
  back buffer is 32-bit and the game takes its 32-bit paths (`bgrow`,
  `anydepth`): the facade's display is 32-bit too. Pixel centres (D3D
  integer, GL half), wined3d's fog and filtering choices: pictures are
  compared with a tolerance, never bit for bit.
- The facade's answers can change the game's own state (the display's
  depth; reference counts a surface shares with its texture, as ddraw;
  DLLs that must unload, PCR-19): a scenario's trace shows it as a first
  differing step.
