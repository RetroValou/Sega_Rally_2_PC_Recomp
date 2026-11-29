# Vertex colours faded (exe)

What the routines compute ([how to read these pages](../README.md)).

## `exe:0x491670` — `color_lerp`

**Computes** ✅: (c0, c1, t) cdecl: the RGB fields' difference × t (cvtsi2ss, cvtss2si) added to c0's; pure

**Calls**: ~1 000 a frame (championship)

**Check** ✅: check: champ10_1 1.63 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

## `exe:0x4810b0` — `object_color_fade`

**Computes** ✅: (ecx an object, item) thiscall ret 4: an object's vertex colours faded between two colour sets by [this+0xd4] (0x491670 per vertex, or 0xff000000), after its x87 tests (|d| against 0x495314/0x4952f4, the counter [this+0xd0]); writes the item's +0x70/+0x74, the vertices' colours

**Calls**: ~100 a frame, a fifth of them fading 71 vertices on average (champ10_1, Linux count 2026-11-06); 3.9-5.5 ms a frame on the console's course of steps 2000-3999 before the fast loop

**Check** ✅: fast loop (2026-11-06: every vertex but the last its colour only, `cblend_value`, the conversion `hle_cvtf_rne`: all 2^32 floats equal to hle_cvt_i32 and cvtss2si): check champ10_1 1 026 580 calls, 0 differ; GAMEHLE=1 champ10_1 trace equal to h4, 6/6 shots (traces/f1_champ10_1, fc1_champ10_1). Before: check champ10_1 1.03 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

## The kernels (readable layer, 2026-11-09)

`src/game/color.c`, called by the shims of `src/hle/exe/fade.c`:
- `color_lerp_products` / `color_lerp_steps` / `color_from_steps` / `color_lerp`: 0x491670's
  arithmetic on the three fields (products in float, rounded to nearest, ties to even, for
  |t| ≤ 100; the shim rounds a larger t, or another MXCSR mode, itself with cvtss2si's rule);
  `color_lerp_quick` the same colour by the double's 1.5 × 2^52 rounding.
- `mesh_color_fade(out, from, to, count, t)`: 0x4810b0's loop, each vertex's diffuse the blend
  of the two sets' at the same index, alpha 0xff, over `mesh_vertex` (analysis/exe/structs.toml).
  The shim runs it on every vertex but the last (the last leaves the registers and frame slots).
- Proofs ✅: tests/unit/test_color.c (3.9 M cases against lrintf, 0 differ); GAMEHLE=check
  0 differ (registry exe_491670, exe_4810b0); fast build probe, menus, arcade, SALU, champ10_1
  traces and shots identical to lf_* / lw_champ10_1, gate 1 24/24 (traces/kff_*).

Which core: of the current kernels only `mesh_color_fade` may leave core 0 (nothing it writes
is read by its caller); the matrix and terrain kernels' answers are read at once.

## On core 1 (2026-11-09, fast builds) ✅ on Linux

exe 0x4810b0's routine hands the fade over (src/dx6 d3d_fade_defer: the mesh, its two colour
sets, t) instead of writing the colours; the mesh's guest colours stay stale until a reader on the
game's thread asks (d3d_fade_flush): a draw that is not frozen or that freezes the mesh, a draw
that meets the mesh partly, MGameGL 0x1000cce0 (the lit path reads +0x10/+0x14, there the normal's
y and z), MGameGL 0x1000db40 before its lifted paths (0x1000d320, 0x1000d1f0, 0x1000d290), the
routine's own flagged path (+0x14 = 0x505050), a stage load. A frozen mesh's draw sends the
parameters (fz_mode 5) and the render thread makes the colours in its copy with mesh_color_fade:
no colour crosses from core 0 to core 1 (before: 8 bytes a vertex, fz_mode 4). The colour sets are
read by the render thread from guest memory (the game does not rewrite them in a stage; a frozen
copy's comparison would see it). `fade_defer=0` in options.txt turns it off.
Proof: fast build probe, menus, arcade, SALU, champ10_1 traces and shots identical to lf_* /
lw_champ10_1, gate 1 24/24 (traces/kdf_*); check arcade, SALU 0 differ, champ10_1 trace identical
to rg_champ10_1 (traces/kd2c_*). champ10_1: 228 612 fades handed over, 143 531 (63 %) made on
core 1, 87 450 made on core 0 for a reader there, 72 612 of them for MGameGL's lit path.
Then (2026-11-10) the lit path too: its output array is a copy of its source, so a draw from it
carries its source's fade (the offset of its part) and the render thread makes it in the job's
copy before the lighting (fd_apply), or in the frozen copy (fz_mode 5); 0x1000cce0 makes it on
core 0 only when it lights there or declines; a draw straddling the output makes the source and
copies it again. Made on core 0 now: 15 688 (draws not frozen 11 809, loads 2 633, newly frozen
1 114, other 132), the [freeze] line's counts by reader. Proof: traces/khf_* (fast: traces and
shots identical, gate 1), khc_* (check clean, champ10_1 trace identical). Console: to measure.

## By the GPU, and the course's faded nodes (2026-11-29, fast builds) ✅ on Linux, measured on the console

- `fade_gpu` (1): a frozen unlit draw whose fade was handed over (fz_mode 5) keeps its copy as it was
  and is converted once with the fade's two colour sets (A in the diffuse, B in the specular's rgb, its
  alpha the vertex fog kept); the draw's state carries t and the shader blends mix(A, B, t), alpha 1. The
  copy's later draws carry the last t (src/dx6/d3d.c draw_exec, freeze.c `gf_*`). The game rounds each
  channel to an integer after the blend, the GPU does not: at most one level of 255 apart (champ10_1
  s3000, in race 1's fade: 851 pixels at 1 level).
- `fade_lit_step` (1): for a lit mesh these words are the normal's y and z that MGameGL's lit path reads
  (not a colour: no GPU blend), so its copy is faded again only when t moved by 1/16 or reached 0 or 1;
  its lighting follows t smoothly (s3000: within 2 levels).
- F2: a fade on, the course's native path (exe objects.c cn_take) runs 0x4810b0 for the node itself
  after its lamps, and the course's job sends its faded draws as d3d_draw would (fz_mode 5).
- Proof: fast traces equal on probe, menus, arcade, arcade_v2, SALU (gate 1 met), champ10_1
  (traces/fg_*, fl_*, ff2_*). Console (performance-facts §4z15-16): race 1's fading frames 21.0 → 2.8 %
  over 16.67 ms, the champ10_1 bench 6.56 → 4.47 %.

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
