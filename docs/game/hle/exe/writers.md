# Writers of model vertices (exe)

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

## `exe:0x484a50` — `morph_blend`

**Computes** ✅ (capstone listing; its writes seen under gdb) — `(a, b, t)`, thiscall, `ret 0xc`: a
key-framed mesh (`this`: `+0` its vertex count, `+0xc` its frames' table, `+0x10` the output
vertices, 32 bytes each): for each vertex, the frames `a` and `b`'s positions blended by `t`
(0x46b730's difference, 0x46b7e0's scale, added) into the output. From 0x484ae0 (the frame and its
fraction from a time), under the course objects' loop (0x459440 from 0x47b030), every step from the
race's start: a 16-vertex mesh of arcade_v2 rewritten 46 times a step, its contents changed only
around the start and the finish (the freeze's « 14 positions, 16 texture coordinates » changes).

## `exe:0x459610` — `mesh_uv_set`

**Computes** ✅ (capstone listing 0x459610-0x459637) — `(mesh, pairs)`, cdecl: for each of `mesh`'s
`[mesh + 0xc]` vertices (32 bytes each from `[mesh]`), the words +0x18 and +0x1c from the next pair.
From 0x459440 with 0x484a50 (the same objects).

## `exe:0x480460`, `0x480790`, `0x480c60` — the sky's and the sea's colours

**Computes** ✅ (capstone listings; their writes seen under gdb, champ10_1 steps 2034-2400,
traces/gw_sky) — each takes the mesh `m` as its first stack argument and writes the colour word
(+0x10) of its `[m + 0xc]` vertices (32 bytes each from `[m]`): 0x480460 (thiscall, `ret 8`) and
0x480c60 (thiscall) blend two colour sets of the object (`this + 0x2c`, `+ 0x30`, offset by the
mesh's place in `this + 0x18`) through 0x491670, 0x480c60 with an alpha from a time; 0x480790
(`ret 8`) sets one colour. Called from 0x4804c0, 0x480d00, 0x4807b0 under 0x4811e0 (from
0x462f50, the course's sky and sea, `.SKY`/`.SEA`, 0x462b80), every few steps: champ10_1's
course 10, 50-, 100- and 120-vertex meshes. Without the freeze's per-frame check (fz_check=0)
their frozen copies kept the first colours: champ10_1's shots s3000, s19000, s23000 off by RMSE
0.22-0.25 (a wrong sky).

## `exe:0x4579d0` — `object_light_cap`

**Computes** ✅ (capstone listing 0x4579d0-0x457aae; its writes seen under gdb, the owner's console
recording of year 3, traces/gw_c11b) — `(this)`, thiscall: 0x483930, then 0x482690 (this + 0xf0;
this + 0x30, `[this + 0xec]`); the mesh `m = [[this + 0x28]]` (its `+0xc` set to −1 when 0); the
cap `c` = the race block `[0x50b108]`'s +0x10 colour; for each of `m`'s `[m + 0xc]` vertices
(32 bytes from `[m]`) the colour word (+0x10) rebuilt with each of red, green and blue lowered to
`c`'s, alpha 0xff. A course object's method under the step's object loop (0x47af90), every step:
year 3's second race (course 11), a 22-vertex mesh recoloured at step 10004 (10 of its vertices)
when the cap changed; the freeze audit's colour-only change there.

**The shims** (src/hle/exe/writers.c): 0x4579d0 calls d3d_fade_hint when the cap differs from the
last one its mesh met (else nothing changes); the sky's three call d3d_fade_hint (the mesh stays
frozen, its colours sent with its next draw, as 0x4810b0's fades); 0x484a50 and 0x459610 mark their mesh never frozen as
0x414840's; 0x482080 raises the freeze's page generations over the
vertices it is about to rewrite (d3d_vertices_written: the mesh is sent whole at its next draw,
frozen again three draws later, no frame drawn from the old copy); 0x414840 marks its mesh never
frozen (d3d_vertices_mobile). Both read only what the lifted code reads and decline.
