# MGameGL's writer of model vertices

What the routine computes ([how to read these pages](../README.md)). Found 2026-11-14 under gdb
(hardware watchpoints on a 200-vertex mesh the freeze audit found changed at arcade's step 1423,
traces/gw_big); read on the patched MGameGL.dll (capstone). The Game HLE entry only tells
src/dx6's freeze before the lifted code writes (fast builds): it always declines.

## `MGameGL:0x10003fb0` — `mesh_compose`

**Computes** ✅ (capstone listing 0x10003fb0-0x100040e0) — `(_, parts, n)`, `ret 0xc` (corrected
2026-11-20: first written « cdecl »): for each of
the `n` 16-byte entries at `parts` (`+0` a mesh holder, `+4` a vertex index in that mesh, `+8` a
vertex index in the array `[[0x10012c14]]`, `+0xc` flags), the array's vertex `[+8]` (32 bytes)
has its position transformed by the matrix at `[0x10012c68]` (0x10003b50: its first argument the
source, its second the destination, an aligned 16-byte store) into the mesh's vertex
`[[+0]] + [+4] x 32`; flag 1: its normal too (0x10003b90, at +0xc); flag 2: its texture
coordinates (+0x18, +0x1c) copied. When the device's state `[[0x10012c14] + 0x18]` is 1 or 0xa
the same with the colours (+0x10, +0x14) in place of the coordinates. Called through the
device's method from the exe's starter walk (0x458db0), every step from the race's start:
arcade's 200-vertex figure at 0x11c3f260 written from step 1419 (22 to 44 writes a watched word
to step 1440). A first reading took the array as the destination (2026-11-14): the shim then
marked the wrong vertices and the audit still found the figure changed.

**The shim** (src/hle/MGameGL/writers.c): marks each destination vertex's page never frozen
(d3d_vertices_mobile), reads only what the lifted code reads, and declines.
