# src/dx6

DirectX 6 as the game calls it (`docs/game/musashi.md` § DirectX), on
win32hle's COM objects in guest memory; talks to the platform through
`src/hal` only.

| File | What |
|---|---|
| `dx6.c` | DirectDraw 4 / Direct3D 3: the COM objects, every method in vtable order with its exact argument count, surfaces with guest memory at their pixel format, the enumerations; a 32-bit display, as the oracle's desktop |
| `d3d.c` | the rendering semantics, once: render states, transforms and viewport clip volume to clip-space vertices, fog distance, textures converted as wined3d does (bit replication), the back buffer read and written back around the game's Locks; emits `src/hal`'s picture commands |
| `dxrec.c` | the native ddraw record (docs/testing/ddraw-record.md), compared with the oracle's by `tests/oracle/ddrec_compare.py` |
| `dx6.h` | the objects' layout and what the three share |
| `dinput.c` | DirectInput 5 / 2A: keyboard, mouse, one joystick per game pad (`src/hal`); in a test run the scenario's keys and no pad, as the oracle |
| `xinput.c` | XInput (`XInputGetState`, `XInputSetState`) for sr2-patcher's xinput patch: one XInput pad per game pad (`src/hal`), no rumble; in a test run no pad, as the oracle |
| `dsound.c` | DirectSound (M5): IDirectSound and IDirectSoundBuffer with a software mixer on `src/hal`'s audio stream; MGSound's effects and the music patch's tracks. Registered only when the game is played: a test run's DirectSoundCreate fails as the oracle's (`platform/common/shims.c`). Derived from pcrecomp's win32hle `dsound.c` (MIT) |

DirectSound is answered "no device" (`platform/common/shims.c`), as in the
oracle; the real one is M5. DirectPlay (network) is M7.
