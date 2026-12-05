# The podium's writers of model vertices (Champagn)

What the routines compute ([how to read these pages](../README.md)). Found 2026-11-14 under gdb
(hardware watchpoints on the meshes the freeze audit found changed at champ10_1's podium,
study/wip.md); read on the patched Champagn.dll (capstone). Since 2026-11-23 (owner: for the
code's reading) each is computed natively (src/hle/Champagn/writers.c, the vertices through
src/game/mesh.c); the freeze is told before the write, as before.
Addresses are the DLL's preferred ones; its globals are read at the module's base + their RVA.

## `Champagn:0x10004720` — `podium_banner_step`

**Computes** ✅ (capstone listing 0x10004720-0x1000484d) — no arguments: when `[0x100a69bc]` is
set (a mesh holder `h`), the key-framed object `[0x100a69b8]` is blended to a time from the table
at 0x100a34d8 (0x1000e3d0, which calls 0x1000e340: the same blend as the exe's 0x484a50, its
output vertices at the object's +0x10), the 16 vertices at `[[h]]` (32 bytes each) get the
texture coordinates (words +0x18, +0x1c) of the pairs at `[0x100a6968 + 4i]`, and the mesh is
drawn with a translation from 0x100a697c; four times (i = 0..3), every step of the podium.
Its writes seen under gdb from champ10_1's step 22 237 (the podium), 816 to 1304 a watched word.

## `Champagn:0x10006f20` — `podium_quad_uv`

**Computes** ✅ (capstone listing 0x10006f20-0x10006f4f) — `(verts, n)`, cdecl: the 4 vertices at
`verts` get the texture coordinates (+0x18, +0x1c) of the 32-byte entry `n` of the table at
0x1001c8f0 (four pairs). Its only caller 0x10006e62 (0x10006e10: the podium's figures), every
step: 4 892 writes to one watched word over steps 22 238-22 400.

## `Champagn:0x10004cb0` — `spray_drop_draw`

**Computes** ✅ (capstone listing 0x10004cb0-0x10004df2) — `(item, _)`, cdecl: the device's push
(+0x94), a translation to the item's +0xc, a scale from its +0x4c (× the float at 0x1001c8ac,
doubled unless the race block `[0x100a7c0c]`'s +0x38 is 1, at least the float at 0x1001c8a8 else
0.7), a turn from 0x100071b0, then the shared quad mesh `m = [[0x100a69c0]]`: `[m + 8]`'s first
word = −1 and **every one of its `[m + 0xc]` vertices' colour word (+0x10) = an alpha** (the
scale × the float at 0x1001c8a4 through 0x10007270, clamped 0..255) `<< 24 | 0xffffff`; the
mesh drawn by 0x10009760 between two +0x3c states, pop. Called by 0x10004c40 for each item of the
lists at `[0x100a69d0]` (the champagne's drops), every step of the podium: champ10_1's 4-vertex
mesh rewritten 651 times a watched word over steps 22 238-22 400 (traces/gw_podc). Found by the
freeze audit's colour-only log (2026-11-15).

**The shims** (src/hle/Champagn/writers.c, 2026-11-23): the vertices through
`mesh_set_texture_coordinates` (0x10006f20, 0x10004720's 16 pairs) and `mesh_set_colour`
(0x10004cb0's alpha); the device's methods, 0x10006910, 0x10007650, 0x1000e3d0, 0x100071b0,
0x10007270 and 0x10009760 called as the lifted code calls them; the scale's x87 compare (below or
unordered: 0.7) and the translation's three x87 sums stored as floats; registers, flags, slots and
the x87 window as the lifted code leaves them. They decline a quad of no vertex and writes
overlapping what is read again. The freeze: 0x10004cb0's quad as a fade (it stays frozen), the
other two never frozen (d3d_vertices_mobile).

**Check** ✅ (2026-11-23, traces/wrc_*): GAMEHLE=check arcade_v2 and champ10_1 (the podium), 0
differ for the three; fast traces and shots identical to cn_* (traces/wrf_*).
