# Two writers of model vertices (exe)

What the routines compute ([how to read these pages](../README.md)). Found 2026-11-14 under gdb
(hardware watchpoints on the meshes the freeze found changed, study/wip.md); read on the patched
exe (capstone, Ghidra local). The Game HLE entries only tell src/dx6's freeze before the lifted code
writes (fast builds): they always decline.

## `exe:0x482080` — `gate_uv_set`

**Computes** ✅ (capstone listing 0x482080-0x4820cb) — `(state)`, thiscall, `ret 4`: the mesh
`m = [[this + 0xc0]]`; when `[m + 0x18]` (its type) is 0xa, for each of its `[m + 0xc]` vertices
(32 bytes each from `[m]`) the words +0x18 and +0x1c (the texture coordinates) set from the pair
table `[[this + 0xe4] + 4 × state]`, one 8-byte pair a vertex. Called at the race's start (0x4820d0,
0x482140, from 0x418290) and under the step by the checkpoints' logic (0x44e6a0: a gate passed, a
lap) through the object's method +0x18. Seen as the freeze's « 8 vertices, texture coordinates
only » changes, about once a race (arcade_v2 steps 6174, 11102, 15777, 21013).

## `exe:0x414840` — `tri_mesh_step`

**Computes** 🔶 (Ghidra, local; its writes seen under gdb ✅) — `(holder)`, thiscall, `ret 4`: the
mesh `[holder]`'s three vertices (from `[[holder]]`, 32 bytes each) rewritten: x and y from
`this + 0x64` and `+ 0x68` times the floats at 0x4953ac / 0x4953b0, the colours from `this + 0x7c`,
the specular from `[0x4d3a50]`; then the 3D device's push, translate (`this + 0x1c..0x24`), turns,
scale, the sphere test, the mesh drawn by 0x46d050 when visible, pop. Under the step's tasks
(0x414e40), every step (15 956 writes to step 8 000 of champ10_1); its first fill by 0x414be0.

**The shims** (src/hle/exe/writers.c): 0x482080 raises the freeze's page generations over the
vertices it is about to rewrite (d3d_vertices_written: the mesh is sent whole at its next draw,
frozen again three draws later, no frame drawn from the old copy); 0x414840 marks its mesh never
frozen (d3d_vertices_mobile). Both read only what the lifted code reads and decline.
