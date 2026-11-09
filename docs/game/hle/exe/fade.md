# Vertex colours faded (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

## `exe:0x491670` — `color_lerp`

**Computes** ✅: (c0, c1, t) cdecl: the RGB fields' difference × t (cvtsi2ss, cvtss2si) added to c0's; pure

**Calls**: ~1 000 a frame (championship)

**Check** ✅: check: champ10_1 1.63 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

**Gain**: console ❓

## `exe:0x4810b0` — `object_color_fade`

**Computes** ✅: (ecx an object, item) thiscall ret 4: an object's vertex colours faded between two colour sets by [this+0xd4] (0x491670 per vertex, or 0xff000000), after its x87 tests (|d| against 0x495314/0x4952f4, the counter [this+0xd0]); writes the item's +0x70/+0x74, the vertices' colours

**Calls**: ~100 a frame, a fifth of them fading 71 vertices on average (champ10_1, Linux count 2026-11-06); 3.9-5.5 ms a frame on the console's course of steps 2000-3999 before the fast loop

**Check** ✅: fast loop (2026-11-06: every vertex but the last its colour only, `cblend_value`, the conversion `hle_cvtf_rne`: all 2^32 floats equal to hle_cvt_i32 and cvtss2si): check champ10_1 1 026 580 calls, 0 differ; GAMEHLE=1 champ10_1 trace equal to h4, 6/6 shots (traces/f1_champ10_1, fc1_champ10_1). Before: check champ10_1 1.03 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

**Gain**: console ❓

## Notes and earlier checks

**exe 0x4810b0, the vertex-colour fade, and core 1** (from src/hle/README.md « Which core », 2026-11-06). Its caller (0x46cfc0) reloads eax,
ecx, edx from memory right after it, and nothing returns; the routine's
cheap part (the object's +0xd0/+0xe4, the item's +0x70/+0x74, the flags, the
last vertex's stack slots) stays on core 0. Its loop (one 0x491670 blend per
vertex, ~60 meshes × 16 vertices a frame in the championship; 0x491670 was up
to 4.8 ms a frame on the console before its HLE) only writes the mesh's
vertex colours (+0x10), which src/dx6 reads when the mesh is drawn. It could
be done at the draw on core 1, from a snapshot (the two colour sets, t, the
mesh), as `defer_light` does. Before doing it: (1) prove no core-0 reader of
those colours between the fade and the draw besides src/dx6 (static xrefs of
the vertex arrays, then a check run); (2) its weight on the console from the
champ10_1 bench (measured: below); (3) it meets the freeze unfrozen by these
fades (fixed 2026-11-06, d3d_fade_hint): with the colours made at the draw, the
frozen mesh can stay frozen and take t instead.

Measured 2026-11-06 (study/vita-optimisation.md « champ10_1 run2 »; now TODO.md
« NEXT SESSION » 3b): 3.9-5.5 ms
of core 0 a frame on the console in the course of steps 2000-3999, the largest
single cost left; 71 vertices a fade on average. Its colours are read on core 0
too: 0x1000cce0 copies them for the lit draws (a third of the faded meshes'
draws), 0x1000d290 (lifted) in 175 draws. So the move to core 1 covers only
the pre-lit draws, with the fade made on core 0 before the other reads; an
exact faster loop on core 0 comes first.
