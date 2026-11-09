# MUSASHI servers and the system-API seam

Marks as in [overview.md](overview.md). Addresses are those of each DLL at
its preferred base `0x10000000` (in the process the DLLs are relocated).

The design (D2, D3) recompiles these DLLs and reimplements what they call:
DirectX 6 and Win32. This page lists both sides of that seam.

## Servers

| CLSID | DLL | Imports | Role |
|---|---|---|---|
| `{1A413041-D93C-11D1-8F44-00A0C9697E45}` | `MGameD3D` | DDRAW ✅ | DirectDraw 4 / Direct3D 3 device, 2D drawing |
| `{27AFF141-DA17-11D1-8F44-00A0C9697E45}` | `MGameGL` | — ✅ | 3D library ("MUSASHI Graphic Library", not OpenGL) |
| `{452593F0-F878-11D2-ADB9-00A0C9A0FB23}` | `MGLBackground` | — ✅ | sky and sea |
| `{5784B940-F4BC-11D1-A496-0000C02DB0F3}` | `MGInput` | DINPUT (`DirectInputCreateA` only) ✅ | input actions |
| `{6177AF40-D601-11D1-A496-0000C02DB0F3}` | `MGSound` | DSOUND ✅ | effects and streams |
| `{ACEF8F00-D517-11D1-A496-0000C02DB0F3}` | `MGAudio` | WINMM ✅ | CD audio through MCI |
| `{0D5837F0-3E3C-11D2-924E-00A0C9697E45}` | `MGNetWk` | DPLAYX ✅ | DirectPlay network |
| `{EE799FC0-D56F-11D2-8D16-00105A6B7166}` | `MGameReg` | ADVAPI32 ✅ | registry (`Software\%s\%s`) |
| `{F8743DC0-627C-11D2-BD4E-0000C02DB0F3}` | `MEvent` | — | internal |
| `{08A33BE0-61C6-11D2-BD4E-0000C02DB0F3}` | `MStream` | — | internal |

CLSIDs 🔶 (patcher manifest); imports ✅ (pefile). `MUSASHI\SR2.dll` is the
launcher's settings page, unused by the game. Only MGameD3D, MGInput,
MGSound and MGNetWk touch DirectX ✅.

Which servers the game creates ✅ (read 2026-10-26, patched files: the
CLSID bytes and the code that refers to their address):
- **MEvent**: its CLSID is in six MUSASHI modules (a CLSID table they
  share) but no code of the exe or of any module refers to it, MStream
  included: nothing creates it. Never loaded in any scenario.
- **MStream** (`MUSASHI.MStreamingFile`): created only by MGSound, in the
  vtable method `0x10006d90` (CLSID referred to at `0x10006dae`). That
  method never ran in our scenarios (no lifted hit in any run): the
  oracle's prefix has no audio (rules.md #17), so MGSound opens no
  stream. Question #19.
- **SR2.dll**: no module names it but itself; the game never loads it
  (the external launcher's page).
These three are catalogued, lifted and compiled like the others, and
untested by the scenarios as they stand.

Interface pointers in the exe: MGameD3D `0x50b118` ✅ and MGameGL `0x50b114` ✅
(their objects' vtables in those modules' images, MGameD3D+0xf5d4 and
MGameGL+0x111f0: dumps in a race, traces/hg9_arcade; `mgamed3d_device`,
`mgamegl_device` in analysis/exe/symbols.toml); `0x50b124` an MGameGL object ✅
(vtable MGameGL+0x11330; called every frame by `0x4280a0`, vtbl `+0x14` ✅);
`0x50b110` points to an object of the exe (0x4d6e18 in a race) whose first word
is the MGameGL object ✅, what it is 🔶 (the renderer); sound object `0x50b12c`,
MGNetWk `0x4eac0c`, input manager `0x50b120` 🔶; `0x50b11c` 0 in a race ✅.

## DirectX actually called (Wine trace, 3 min 20, patched DLLs) 🔶

90 methods, besides AddRef/Release/QueryInterface (research notes,
`study/tools/wine_trace_summary.py`):

| Interface | Methods |
|---|---|
| IDirect3DDevice3 (16) | SetTransform, DrawIndexedPrimitive, SetRenderState, SetTexture, DrawPrimitive, Get/SetCurrentViewport, SetLightState, GetRenderState, Begin/EndScene, GetTransform, GetCaps, Add/DeleteViewport, EnumTextureFormats |
| IDirect3D3 (6) | CreateDevice, CreateViewport, CreateLight, CreateMaterial, EnumDevices, EnumZBufferFormats |
| Viewport3 / Light / Material3 / Texture2 | SetViewport2, Clear2, AddLight / SetLight / SetMaterial, GetHandle / Load |
| IDirectDraw, IDirectDraw4 (8) | CreateSurface, EnumDisplayModes, SetCooperativeLevel (with `DDSCL_FPUSETUP`), GetDisplayMode, CreateClipper, GetCaps, GetAvailableVidMem, Initialize |
| IDirectDrawSurface4 (7) | Blt, Lock, Unlock, GetSurfaceDesc, SetColorKey, SetClipper, AddAttachedSurface |
| IDirectDrawClipper (3) | SetHWnd, GetHWnd, GetClipList |
| IDirectSound (7), IDirectSoundBuffer (14 + 6 primary), IKsPropertySet (1) | volume, pan, frequency, streaming; **no 3D sound** |
| IDirectInput / Device (1 + 8) | CreateDevice; GetDeviceState, Acquire, SetDataFormat, SetCooperativeLevel, SetProperty, EnumObjects, GetCapabilities, GetDeviceInfo |

Per frame: ~125 DrawIndexedPrimitive, ~12 DrawPrimitive, ~145 SetTransform,
~70 SetRenderState, 1 Blt (windowed present). `Lock/Unlock` only load
textures. Not covered by the trace ❓: gamepads, fullscreen `Flip`, split
screen, championship, network, force feedback.

## Rendering 🔶

- **2D**: pre-transformed vertices, FVF `0x1c4`, in 640x480 pixels, sent to
  `DrawPrimitive` by six MGameD3D methods (vtbl `+0xb0` triangle, `+0xb4`
  quad, `+0xb8` list, `+0xbc` strip, `+0xc0` fan, `+0xc4` indexed list).
- **3D**: MGameGL sends untransformed geometry (FVF `0x1e2` / `0x112`); the
  device transforms with the matrices MGameGL sets.
- Present: MGameD3D vtbl `+0x80` (`0x10004d50`), called by the gate at
  `0x428836` ✅. Windowed: `Blt` of the back buffer to the client rect.
- Textures: 1555 data with bit 15 set for opaque texels, colour key `{0,0}`;
  opaque black is `0x8000` in X1R5G5B5 (see [../issues.md](../issues.md)).
- The race is always 640x480 in the original (`0x451e8f` forces mode 0);
  the target's widescreen patch gives it the size SR2.CFG names
  (sr2-patcher's docs/WIDESCREEN.md).
  Race field of view 84.375° (15360/65536 of a turn, `0x421819`).
- MGameD3D init: `0x10002090`; steps `DirectDrawCreate` → `IDirectDraw4` →
  `IDirect3D3` → mode check → cooperative level → surfaces → viewport → Z
  buffer and device → texture table.

Measured on the calls themselves ✅ (ddraw records, docs/testing/ddraw-record.md;
probe every step, `traces/ddrec_a`; menus, `traces/ddrec_menus_o`; 2026-10-31):
- 3D is only FVF `0x1e2` (pre-lit, untransformed; `DrawIndexedPrimitive`
  triangle lists), 2D only `0x1c4` (`DrawPrimitive` strips of 4): the
  `0x112` above never comes in probe, menus or attract. It does in arcade
  (measured 2026-11-01, `traces/ddrec_arc_n`, steps 10999-11000): the
  start-line marshal is `0x112` (position, normal, one texture, no colour),
  lit by the device: one directional light (D3DLIGHT2 type 3, colour ~1,
  direction (-0.30, -0.91, -0.30), active), the ambient light state
  (`0x444453`, or 0), a material by handle (SetLightState 1; e.g. diffuse
  1, ambient 0.8, specular 0.5, power 10), specular off (state 29).
  Drawn white until 2026-11-01, now lit by d3d.c (marshal like the oracle's).
- Render states used: 1–4, 7–9, 14, 17–23, 26–30, 34–38, 40, 41; no
  texture stage state. Fog is table fog, linear (`FOGTABLEMODE` 3), start
  and end in eye units (100–344). In a race the projection's `_34` is
  0.906, not 1: w is not the eye depth, so fog must be computed on world ×
  view's z (as wined3d does; natively on w the far trees were less fogged).
  The owner's rule (design D11, 2026-10-31): the fog follows the game's
  look, not Wine's bit-exact arithmetic.
- Textures: a system-memory surface (caps `0x1800`) filled by Lock/Unlock
  through `IDirectDrawSurface` (v1), then `IDirect3DTexture2::Load` into
  its video-memory twin (`0x4005000`); 1555 and 4444.
- The back buffer (640x480, `3DDEVICE`) is locked every frame (1 219 times
  in probe): the screens' `.bg` backgrounds are written into it before the
  3D; a renderer must read its picture back at Lock and take it at Unlock.
- MGameD3D's texture table (`0x10012580`, with `0x10012584`, `0x1001258c`)
  is indexed by the slot the screen DLL asks for; MainMode's manager
  (`0x10001c80`) takes the first free slot from 1 of its own array.
- The game frees each screen DLL when it leaves the screen and loads it
  again later (oracle events: MainMode at 804, 1823, 3125, 4413 in
  `menus`); a host that keeps the old image keeps the DLL's data, and
  MODE SELECT's texture slots move by one (pcrecomp PCR-19).
- The calls the native build makes equal the oracle's, content compared
  (`tests/oracle/ddrec_compare.py`): probe 318 954 calls, menus 620 446,
  attract 7080–7090 with texture pixels. The game leaves D3DLVERTEX's
  reserved dword as the heap had it: whole-vertex hashes differ between
  hosts on a few small objects (record version 3 hashes without it).

## Input ✅ / 🔶

- MGInput uses **DirectInput 2A**: `DirectInputCreateA` (version `0x500` ✅,
  hook event), `QueryInterface(IID_IDirectInput2A)`, then `CreateDevice` for
  the keyboard `{6F1D2B61}` and the mouse `{6F1D2B60}` ✅ (hook events).
- The keyboard state is read with `IDirectInputDevice::GetDeviceState`
  (vtbl `+0x24`) into a 256-byte buffer at `device+0x308`; the keyboard poll
  `0x10005390` answers a scancode with `0x80` when its byte is non-zero ✅
  (disassembly). `GetDeviceData` is never called ✅ (hook counter: 0).
  In menus `GetDeviceState` runs about once per step (1 302 calls for 1 300
  steps, where steps and drawn frames coincide) ✅; whether it follows steps
  or drawn frames in a race ❓.
- The exe's own text and lobby screens read `WM_KEYDOWN` (handler
  `0x41fe20`) instead 🔶. The test hook injects keys both ways.
- Action model 🔶: an action record is `0x34` bytes (id, repeat delay/rate,
  dead zone, saturation, up to 8 source ids AND-ed). Action ids: 0
  accelerator, 1 brake, 2–5 up/down/left/right, 6 gear up, 7 gear down, 8
  handbrake, 9 view, 10 enter, 11 escape, 12 start. Sources: `1–0xff`
  keyboard scancodes, `0x101–0x168` joystick, `0x201–0x20b` mouse.
- Default keyboard bindings of the test install (the owner, 2026-10-26):
  LEFT / RIGHT steer, X accelerator, C brake, UP gear down, DOWN gear up,
  V view. ✅ X measured: a TIME ATTACK race with X held from the start is
  at 34 km/h after 11 s, 7 km/h with UP held (`traces/menus/key_X`,
  `key_*`). In menus RETURN selects and ESCAPE goes back; RETURN in a race
  pauses it, and a paused game makes no simulation step: a scenario's
  clock stops with it (a run then ends "stalled").
- Exe input wrapper `0x47f2d0` (vtbl `0x4a158c` slot +8) builds the menu
  button mask (thresholds ±5000).
- **Pad update `0x444340`** (virtual, pointer at `0x49b9d4` ✅): once per race
  step per pad ✅ (counter). If the replay bit of `[0x50b108]+0x44` (bit 2) is
  set it reads the replay (`0x483790`), otherwise DirectInput (`0x444500`) ✅
  (disassembly). Bit 3 of the same word disables the update.

## Audio 🔶

- MGAudio is the only `winmm` user: CD audio by MCI (`MCI_DEVTYPE_CD_AUDIO`,
  TMSF), volume by the mixer; one thread per command. The play disc's audio
  tracks 2–14 (13 tracks) are the only CD dependency. The `music` patch plays
  `music\trackNN.wav` instead.
- MGSound: DirectSound effects and streams; volume `min + (max−min)·v/10000`
  dB. Co-driver calls are in English on every disc.

## Network 🔶

The exe owns the lobby and its own message protocol (`0x435000`–`0x440400`);
MGNetWk wraps DirectPlay in three objects (network, session, player) with
no thread or timer of its own. **The race is not lockstep**: each machine
simulates its car and sends its state (`0x23`) unreliably every few frames;
the receiver re-simulates the gap (≤ 24 frames). Netplay does not depend on
determinism. The patcher's `net/` (MIT) reimplements MGNetWk over UDP with
the same vtables. Details: `study/reference/sr2-patcher-digest.fr.md` §11.
