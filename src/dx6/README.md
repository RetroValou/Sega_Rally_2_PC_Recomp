# src/dx6

DirectX 6 as the game calls it (`docs/game/musashi.md` § DirectX), on
win32hle's COM objects in guest memory; talks to the platform through
`src/hal` only.

| File | What |
|---|---|
| `dx6.c` | DirectDraw 4 / Direct3D 3: every method in vtable order with its exact argument count, surfaces with guest memory, the enumerations. A facade: it **draws nothing** (M3 spike); the rendering on OpenGL (D11) replaces the bodies that only log |
| `dinput.c` | DirectInput 5 / 2A: keyboard, mouse, one joystick per game pad (`src/hal`); in a test run the scenario's keys and no pad, as the oracle |

DirectSound is answered "no device" (`platform/linux/shims.c`), as in the
oracle; the real one is M5. DirectPlay (network) is M7.
