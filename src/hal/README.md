# src/hal

What `src/` asks of the platform (design §5): `hal.h`. Implemented by
`platform/linux/hal_sdl3.c`. Today: the window, the keyboard (DIK codes),
game pads, the picture (clip-space vertices and a draw state decided by
`src/dx6`, textures, clears, the render target read and written, present;
`platform/linux/gfx_gl.c`). Sound and files come with their milestones.
