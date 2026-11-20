# vita_gpubench

A small PS Vita app, apart from the game (owner, 2026-11-20: « un build spécial juste pour comprendre
vitagl et le gpu », with the port's settings). Nothing of the game is in it: its meshes are made up.
It runs the port's vitaGL (extern/vitagl, the release profile) with hal_init's settings (pool sizes,
garbage collector on core 2, 2 display buffers, no MSAA, a 960x544 RGBA + depth16 target through a
framebuffer object), the port's clocks, on core 1 (the render thread's), vsync off; writes
`ux0:data/sr2/gpubench.txt` and exits (~1-2 min).

    make -C study/vita_gpubench          # build/vita_gpubench/gpubench.vpk (SRCH90010)

- **B, the cost of a draw** on this thread, client arrays (vitaGL copies them in the call: what the
  port does) against GPU buffers, 81 to 4 225 vertices of 32 bytes; and the GPU's time
  (glFinish after the frame's draws).
- **A, buffer lifetimes** (why `static_vbo` drew one-frame nonsense polygons, 2026-11-15,
  platform/vita/docs/performance-facts.md §4g): the same 600 frames drawn seven ways (big meshes
  whose contents change every 37 frames, small ones as client arrays between them), each frame
  read back three frames later from a ring of four targets (no wait for the GPU: vitaGL waits only
  when the target read is the one in use) and its checksum compared with the reference's (client
  arrays, glFinish every frame). Mode 1 is the control of the read-back; mode 2 is static_vbo as it
  was; mode 5 the plan (no buffer deleted while racing, attributes reset); mode 6 a deliberately
  dangling attribute (it may crash: it runs last, every line before it is written).
- **C (run 2), static_vbo with what the port had and run 1 did not**: 36-byte vertices with a fog
  attribute, lit draws (48 bytes, normals, a sixth attribute on and off, a second program), textures
  (one uploaded again every 50 frames), VRAM nearly full, a heavy frame (96 big meshes and a merged
  client run of ~20 000 vertices); one at a time, then together; each drawn three ways (its own
  reference, static_vbo as it was, the plan), the drawing on a thread of core 1 as the port's.
  Run 2 runs C only (RUN_A, RUN_B in main.c).
