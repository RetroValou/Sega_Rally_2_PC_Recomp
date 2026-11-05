# platform/linux

The native Linux host (M3; docs/m3-spike.md): the lifted game on
pcrecomp's win32hle (design D9) and SDL3 (D11), with no Wine.

```bash
extern/venv/bin/python scripts/build.py   # lifts what is missing, then the make below
make -C platform/linux            # build/linux/sr2 + build/linux/mods/<stem>.so
tests/oracle/run.py tests/oracle/scenarios/replay_salu.txt --target recomp
```

Needs the lift (`tools/lifter/lift.py`, every module: generated/, never
committed) and SDL3 built into `build/sdl3` (the Makefile builds it from
`extern/sdl3` when missing). Run in a game folder (run.py uses a slot's).

| File | What |
|---|---|
| `main.c` | registers our answers first (they win over win32hle's), boots the exe, starts the harness, runs |
| `hal_sdl3.c` | `src/hal` on SDL3: the window (with an OpenGL 2.1 context; it takes the picture's size, centred, when the game changes it), the keyboard as DIK codes, gamepads (`SR2_FAKE_PAD=1`: a virtual one, `SR2_HEADLESS=1`: no window, no picture), the audio stream |
| `../common/` | what every native host shares: the DLL lifts, the harness, the Win32 shims (its README) |
| `../gl/gfx_gl.c` (shared with the Vita; this folder's `hal_sdl3.c` gives it its context, `gl_host.h`) | `src/hal`'s picture on OpenGL (the GL 2.1 / ES 2.0 subset, design D11): a framebuffer object at the game's size (640x480 unless the widescreen patch asks for another), one shader for the legacy texture blend, colour key, specular and fog; the window shows it scaled at its aspect |

In a test run (run.py, Xvfb) the context is Mesa's llvmpipe, as the
oracle's, and the harness takes the scenario's screenshots as the hook
does (`shot.req`); `tests/oracle/shots_compare.py` compares them with the
oracle's. A test run has no sound and no pad, as the oracle; played, the
game has both (`main.c` registers `src/dx6/dsound.c` only then).

`SR2_GFX_THREAD=1`: a render thread owns the GL context and draws each
frame while the game makes the next (`platform/gl/gfx_thread.c`; the
Vita's default; pictures identical, a frame late). `SR2_VSTAT=1`: how much of each frame's drawn vertices and indices is unchanged since the last draw at their address (`[vstat]` lines every 600 presents; src/dx6/d3d.c). `SR2_SAMPLE=1`
(`SR2_SAMPLE_SECONDS`): the guest functions sampled, the hottest written
to stderr (`platform/common/sampler.c`).
