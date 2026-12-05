# Meshes: the vertex loop and the draws (MGameGL)

What the routines compute ([how to read these pages](../README.md)).

## `MGameGL:0x1000cce0` — `vertex_loop_light`

**Computes** ✅: the vertex loop: each vertex's 24 bytes copied to the output array at [BASE+0x12920], then the lighting routine at [BASE+0x129e8]; run here only when that is `0x1000c850`, `0x1000c870` or `0x1000c810` (copy the two colours, then `0x1000c2d0`), called natively instead of through the indirect call's dispatch; any other declined

**Calls**: 21 a frame, ~1 400 lighting calls behind them (2.21 ms own)

**Check** ✅: « Notes and earlier checks » below (its lighting kinds' checks: [lighting.md](lighting.md))

**Fast builds, `lit_direct`** ✅ (2026-11-10): when the lighting is deferred to the draw, the 24-byte copy to [BASE+0x12920] is skipped; the array's first word carries a stamp and the draw reads the source instead (src/dx6/README.md « lit_direct »). Proof: with the array filled with 0xFF (`lit_direct` 2) arcade, SALU and champ10_1 traces and shots stay identical to the baselines (traces/ldp_*), so nothing but the draw reads it there

## `MGameGL:0x1000db40` — `mesh_draw`

**Computes** ✅: (this, mesh) stdcall 8: the device [0x1001274c]'s +0x148 (device, the matrix [0x10012c68]), then the mesh by its type (+0x18): 0xa 0x1000d440 (its routine called straight away, not in check builds), 0xb 0x1000d320, 1 0x1000d1f0, else 0x1000d290. ebp at sp-4, the method's arguments at sp-0x14, the mesh 8 below the method's esp; registers as the callees leave them, eax the mesh and edx its type at the draw's call, the flags of the last `add esp, 8`

**Calls**: ~135 a race frame, ~210 in the slow frames (run29); own ~0.18 ms

**Check** ✅: check (2026-11-05): arcade 2.37 M, SALU 2.01 M calls; the differences printed are all ecx off by one (a per-draw count the check's double run increments twice: 0x1000d440 shows the same since its callee runs twice); GAMEHLE=1 probe, menus, arcade, SALU traces equal to the exact build's, gate 1; arcade 1280x720 full shots identical

## `MGameGL:0x1000d440` — `mesh_draw_type_a`

**Computes** ✅ (the checks below) — `MGameGL:0x1000d440`: a type-0xa mesh's draw (from
0x1000db40): its pre-lit branches (render flag 0x2000, or no lighting) run
natively and name the draw's data to src/dx6 for the frozen scenery
(`d3d_static_hint`); the lit branches are declined (lifted). The check build
cannot compare it: its device call draws and counts (MGameD3D's draw counter
[0x10012d64]) once for the routine and once for the lifted code, so ecx differs
by one; proved by the traces instead: GAMEHLE=1 probe 7/7, menus 9/9, arcade
5/5, SALU 5/5 shots and traces equal to traces/gc_*, gate 1 24/24 (traces/d4_*).
Its lit branches too: the three ways the render flags
light a mesh (the lighting on; flag 0x80, [0x100129e0] = the mesh's +8; flag 1,
0x1000c180's light block first), the lighting routine at [0x10012a04] called
on the mesh (0x1000cce0 through its routine, 0x1000cd30 lifted), then the same
draw from the lit array [0x10012920]. Declined when that routine is no known
function, or when 0x1000c180's block could overlap the pointer. Check
champ10_1 (traces/lc2_champ10_1): 3 753 126 calls, ~1.88 M of them lit, every
difference ecx alone (the check's `ecx only` count, hle_common.h: the double
draw above); GAMEHLE=1 champ10_1 (with work counters), arcade, SALU, probe,
menus traces and shots identical to traces/pf_*/fd_*, gate 1 24/24
(traces/lw_champ10_1, lf_*). The work counter `mesh_lit` counted each lit mesh
twice before (declined in 0x1000db40's direct call, then at the lifted entry):
run4/run6's lit-mesh columns are double. Console: not measured yet.

## `MGameGL:0x1000cd30` — `vertex_loop_texcoord`

**Computes** ✅ (read on the patched module, whose bytes equal the `.bak`'s there, 2026-11-19) —
`(list)` cdecl: the vertex loop of the materials with a texture-coordinate kind (flag bits 2-5,
[methods.md](methods.md) « +0x54 »: the cars' bodies). Frame: `push ebp`, `sub esp, 0xc`, ebx, esi,
edi saved at esp, +4, +8. For each of the list's vertices (+0xc of them, 32 bytes each from
`[list]`): its first 16 bytes copied (movaps) to the output array (`[0x10012920]` onward), then
the lighting routine `[0x100129e8]` and the texture-coordinate routine `[0x100129ec]` called with
esi the source, edi the copy; edi, esi += 0x20; edx = the output's next word; ebx (the count) − 1.
Registers restored at the end; the flags of the last `dec` (CF from `add esi`).

**Natively** (2026-11-19, src/hle/MGameGL/mesh.c `hle_cd30`): the loop and both routines in one
native block, without their lifted entries: the lighting by 0x1000cce0's kinds (0x1000c850, c870,
c810, c830, c840), the coordinates by 0x1000cbe0's routine; anything else declined. The pending
colour fades of the source are made first (the lighting reads +0x10/+0x14), as 0x1000cce0 does.
Not deferred to the render thread (the coordinates read the current matrix). **Check** ✅ (2026-11-19): `GAMEHLE=check` arcade 62 180, arcade_v2 132 444, SALU 40 694, champ10_1 78 644 calls, 0 differ (traces/d2c_*); `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/d2f_*).
