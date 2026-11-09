# Meshes: the vertex loop and the draws (MGameGL)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

## `MGameGL:0x1000cce0` — `vertex_loop_light`

**Computes** ✅: the vertex loop: each vertex's 24 bytes copied to the output array at [BASE+0x12920], then the lighting routine at [BASE+0x129e8]; run here only when that is `0x1000c850`, `0x1000c870` or `0x1000c810` (copy the two colours, then `0x1000c2d0`), called natively instead of through the indirect call's dispatch; any other declined

**Calls**: 21 a frame, ~1 400 lighting calls behind them (2.21 ms own)

**Check** ✅: « Notes and earlier checks » below (its lighting kinds' checks: [lighting.md](lighting.md))

**Gain**: —

## `MGameGL:0x1000db40` — `mesh_draw`

**Computes** ✅: (this, mesh) stdcall 8: the device [0x1001274c]'s +0x148 (device, the matrix [0x10012c68]), then the mesh by its type (+0x18): 0xa 0x1000d440 (its routine called straight away, not in check builds), 0xb 0x1000d320, 1 0x1000d1f0, else 0x1000d290. ebp at sp-4, the method's arguments at sp-0x14, the mesh 8 below the method's esp; registers as the callees leave them, eax the mesh and edx its type at the draw's call, the flags of the last `add esp, 8`

**Calls**: ~135 a race frame, ~210 in the slow frames (run29); own ~0.18 ms

**Check** ✅: check (2026-11-05): arcade 2.37 M, SALU 2.01 M calls; the differences printed are all ecx off by one (a per-draw count the check's double run increments twice: 0x1000d440 shows the same since its callee runs twice); GAMEHLE=1 probe, menus, arcade, SALU traces equal to the exact build's, gate 1; arcade 1280x720 full shots identical

**Gain**: console ❓

## `MGameGL:0x1000d440` — `mesh_draw_type_a`

**Computes** ✅ (the checks below) — `MGameGL:0x1000d440` (19th, 2026-11-05): a type-0xa mesh's draw (from
0x1000db40): its pre-lit branches (render flag 0x2000, or no lighting) run
natively and name the draw's data to src/dx6 for the frozen scenery
(`d3d_static_hint`); the lit branches are declined (lifted). The check build
cannot compare it: its device call draws and counts (MGameD3D's draw counter
[0x10012d64]) once for the routine and once for the lifted code, so ecx differs
by one; proved by the traces instead: GAMEHLE=1 probe 7/7, menus 9/9, arcade
5/5, SALU 5/5 shots and traces equal to traces/gc_*, gate 1 24/24 (traces/d4_*).
Its lit branches too since 2026-11-07 (owner): the three ways the render flags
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
