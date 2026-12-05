# src/hal

What `src/` asks of the platform (design §5): `hal.h`, and `prof.h` for
the profiling build. Implemented by `platform/linux/hal_sdl3.c` and
`platform/vita/system/hal_vita.c`, the picture by `platform/gl/gfx_gl.c` for
both. Today: the window, the keyboard (DIK codes), game pads, the picture
(clip-space vertices and a draw state decided by `src/dx6`, textures,
clears, the render target at the game's size read and written, present),
the sound (one stereo stream mixed by `src/dx6/dsound.c`; none yet on the
Vita). Files are win32hle's.
