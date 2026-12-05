# A sphere's visibility (MGameGL)

What the routines compute ([how to read these pages](../README.md)).

The 3D device's method +0x100 (`0x10003e30`) and its plane test.

## `MGameGL:0x10003e30` — `sphere_cull`

**Computes** ✅: a sphere (x, y, z, radius) through the matrix at [BASE+0x12c68], stored with its radius at [BASE+0x1292c]; 0 when its near z is at or past the third argument or its far z at or before the near distance [BASE+0x128e0]; else `0x10003bf0` on it. ret 0xc

**Calls**: 1 010 a frame 🔶

**Check** ✅: see [« Checks over several routines »](../README.md#checks-over-several-routines)

## `MGameGL:0x10003bf0` — `sphere_planes_test`

**Computes** ✅: ecx a view-space sphere: 0 outside one of the four side planes (two floats each at [BASE+0x1289c], [+0x128a0], [+0x12898], [+0x12894], chosen by the sign of x and y against BASE+0x12940), else 2 if it crosses the near distance, 1 if not; `comiss` flags as the lift packs them

**Calls**: (in `0x10003e30`)

**Check** ✅: see [« Checks over several routines »](../README.md#checks-over-several-routines)

## Notes and earlier checks

The visibility loop's verdicts in one call (2026-11-05, MGameGL's `e30_batch`,
gfx_native.h `sr2_hle_e30_batch`): exe 0x452570 hands every entry before the
last with a model to one routine that reads the matrix, the four planes and the
two floats once (the per-entry `e30_verdict` reread them through a call the
compiler could not inline: ~340 cycles a test on the console, run22), the same
float operations; refused (-1, the per-entry path) when the table could overlap
any of them. Check: arcade 13 376 calls of 0x452570, SALU 7 501, 0 differ;
GAMEHLE=1 probe 7/7, menus 9/9, arcade 5/5, SALU shots and traces equal, gate 1
24/24 (traces/b5_*). Console (run23, with the light shader): 0x452570 1.09 → 0.73 ms a frame.

On the PS Vita, `e30_batch` puts four sphere centres at a time through the
matrix on NEON , only where no denormal can arise (every
factor zero or at least 2^-51, every translation zero or at least 2^-103:
NEON flushes denormals where the scalar VFP keeps them); any other lane is the
scalar code. The same multiplies and adds in the same order: the same bits.
The diagnostics app (SR2_DIAG) computes each NEON lane again in scalar and logs
« verdicts on NEON: N centres, D differ ». Linux has no NEON: there the scalar
code runs (check arcade 0 differ, traces equal, traces/nn_*).

**Since 2026-11-10: the whole verdict four at a time** (the far and near
distances, the side planes, the near flag as compares and selects, `e30_neon4`),
the four entries loaded as rows and turned into columns (x, y, z, radius), the
list prefetched ahead. A lane is taken only where no denormal can arise, NEON's
compares included: the centre's inputs as before, the transformed centre and the
radius zero or at least 2^-51, the planes' slopes and the three distances checked
once (`e30_neon_consts_ok`); then every product is at least 2^-102 and every
difference zero or normal. Any other lane and the list's tail: `e30_one`, the
scalar code. Entries without a model are skipped and their slot left, as before.
exe 0x452570 finds the last entry with a model from the end of the list (it read
the whole list once more for it). On the PC the same code runs through
`src/hle/neon_emu.h` (the intrinsics lane by lane in plain C), so the PC's traces
test the lanes, the masks and the writes; the Vita's NEON bits are checked by the
diagnostics app's self-check (now per verdict: « verdicts on NEON: N, D differ »).
Check champ10_1 0x452570 20 993 calls, 0 differ, every routine's counts as
traces/kqc_champ10_1 (arcade, SALU likewise); fast probe 7/7, menus 9/9, arcade
5/5, SALU 5/5, champ10_1 6/6 shots and traces identical to lf_*/lw_champ10_1,
gate 1 24/24 (traces/nvc_*, nvf_*). Console: not measured.

## Who uses the verdicts (2026-11-11)

Only the drawing: analysis/exe/visibility_logic.md. `e30_force` (removed 2026-12-05; hal_option, a diagnostic of the
fast builds, never in check builds): every test answers « visible »; the game's state stays
identical (arcade, SALU, champ10_1), only the picture changes.

## The deferred verdicts: core 2, a frame early (D14, fast builds, 2026-11-11) ✅

Not Game HLE (rules.md « Graphics that give up authenticity »): the table 0x452570 hands
0x46d240 may hold more entries than the lifted test's, never fewer, and never in check builds.
The verdicts serve the drawing only (analysis/exe/visibility_logic.md). Option `vis_defer` (on by
default in fast builds; `SR2_OPT_VIS_DEFER=0` on Linux, `vis_defer=0` in the Vita's options.txt);
`vis_defer_verify` computes the exact verdicts as well and counts the differences.

- **Frame N, core 0** (`e30_defer`, called by 0x452570 before e30_batch): the list's entries
  [0, last) — each sphere's four words and whether it has a model — compared with the snapshot
  and copied where they differ; K (the matrix [BASE+0x12c68], the near distance, the planes'
  origin and slopes, the far distance) kept; the job posted to the auxiliary worker
  (`hal_aux_post`, platform/common/aux_worker.c: core 2 on the Vita, a kernel semaphore).
- **Core 2** (`vd_run`): each sphere with a model tested by `e30_one` with frame N's K and its
  radius grown by g = a + b |v| + e, v the centre in frame N's view space, e = 1e-5 × (the
  transform's and the plane test's term sizes), the rounding of both frames' sums.
- **Frame N+1, core 0**: frame N+1's matrix (rows R', translation t') against frame N's (R, t):
  a point's view coordinates go from v to v' = v A + c, A = R⁻¹R', c = t' − t A, so
  |v' − v| ≤ |A − I|_F |v| + |c|. When |A − I|_F ≤ b, |c| ≤ a and the planes and distances are
  bitwise frame N's, a sphere the exact test keeps at N+1 lies in the grown sphere at N, which the
  grown test keeps (it grows with the radius: the slopes are those of a sphere against a plane).
  An entry changed since the snapshot, or past its end, is tested exactly (`e30_one`, K of
  N+1). Otherwise e30_batch, the exact path: no job finished, the camera moved more than the
  growth allows, other planes or distances.
- The growth for the next job: a = 2|c|, b = 2|A − I|_F of the last frame's motion, at least
  a = 0.001 × far, b = 1e-4.
- The last entry with a model still runs the whole lifted way (0x452570's shim), as before.

Measured (Linux fast build, `vis_defer_verify`, traces/vd3_*):

| run | frames deferred | moved too much | other planes | kept by the exact test | missed | extra |
|---|--:|--:|--:|--:|--:|--:|
| arcade | 8 093 of 8 192 counted | 93 | 4 | 37 136 | 0 | 47 463 |
| champ10_1 | 16 205 of 16 384 | 171 | 6 | 278 967 | 0 | 116 325 |
| SALU | 3 451 of 8 192 | 20 | 4 719 | 297 268 | 0 | 230 234 |

(the counts stop at the last power of two of the frames). SALU's replay cameras change their
planes between frames, so the deferred verdicts are used less there; a race played is ~99 %.
Without verify (traces/vd4_*): probe 7/7, menus 9/9, arcade 5/5, champ10_1 6/6, SALU 5/5 shots
and traces identical to the fast baselines (traces/vdf_*), gate 1 24/24. The extra entries are
quads outside the view that 0x46d240 adds to its batch and the GPU clips: the shots show no
pixel of them.

### Core 2 reads the list, core 0 copies its verdicts (`vis_direct`, 2026-11-30) ✅

Owner (2026-11-30): core 2's verdicts trusted, no per-entry check on core 0. Console: −0.43 ms a frame
(performance-facts §4z18), after which the comparison above (each entry against a snapshot, `vis_trust`)
was removed with its option; `vis_direct` is no longer an option either.
- **What the list is** ✅: the cars' wheel marks, each entry a quad with its own four vertices
  (+0x10) and its sphere. Measured on champ10_1 (Linux fast build, traces/vd_champ, 16 384 frames):
  the list replaced 3 times (another address, or shorter), grown at its end in 2 028 frames, never
  another model at an index; its entries rewritten in place by **exe 0x4527c0** alone (thiscall, ecx
  the entry: its sphere, +0x14 = 1, its quad's vertices; gdb hardware watch on entry 0 from frame
  1 000, traces/vd_gdb: every write from 0x4527c0, called by 0x4524f0 from 0x44a8f0 under the
  wheels' effects 0x449db0) when a car lays a mark over an old one.
- **Core 2** (`vdx_run`): reads the list where the game keeps it (no snapshot made by core 0), tests
  each entry as `vd_run` does, and writes the table's word (the model when visible, else 0), the count
  of entries with a model, whether all had one, and four sampled models.
- **Core 0** (`vdx_take`, once the job is done and the camera's motion within the growth): one check a
  frame (the same address, not shorter, every entry with a model, the four models), then the words
  copied in one block; the entries appended since and those 0x4527c0 rewrote since the job was posted
  (its `[[outside]]` notice, exe/visibility.c `vis_mark_4527c0`, up to 64 a frame, more: the exact
  path) are tested exactly. An entry rewritten while core 2 reads it is among those.
- **Checks** (PC, build/linux_vd, wx_c2=0): `vis_defer_verify` over champ10_1, arcade, arcade_v2,
  SALU (traces/vdx_ver_*): 0 missed of 290 156, 42 078, 180 155, 297 670 kept by the exact test;
  12 486, 5 017, 8 934, 783 entries tested as rewritten; the extra entries as before (champ10_1
  116 322). Without verify (traces/vdx_*): probe, menus, arcade, arcade_v2, SALU, champ10_1 traces
  and every shot identical to bx_* and to vis_direct=0 on the same build (traces/vdo_*); gate 1 by
  SALU's trace. Before the notice (the first try: core 2 marking an entry it saw move as visible),
  10 404 missed on champ10_1: the rewrite is seen a job too late.

PC instructions of the game thread (champ10_1, the Vita's -O2 flags, render thread on,
generated/study/opt2/vd0 → vd1): 53 470 M → 50 827 M, **−4.9 %**; e30_batch 4 431 M → 44 M,
e30_defer 1 570 M (the comparison and the table: ~45 instructions an entry), hle_46d240 +31 M
(the extra quads). On the PC e30_batch's four lanes are emulated (neon_emu.h), so its share is
larger than on the console; there 0x452570 was 4.8 % of core 0 in race 1, 7.9 % in race 2
(run17) 🔶: the console's bench decides.

## Far distances: who calls 0x10003e30 with which far (2026-11-11) ✅

The draw distance of each kind of object is the far argument its caller pushes for the 3D
device's +0x100 (0x10003e30), read in the lift at each `call [reg + 0x100]` of the exe:

| caller | far | |
|---|--:|---|
| 0x452af0 (the scene list, from 0x452570) | 75 | |
| 0x455b60, 0x456500, 0x456ab0, 0x459440 (one of two) | 120 | |
| 0x456f90, 0x457120, 0x459ff0 | 150 | |
| 0x459640 | 200 | |
| 0x45a4e0 | 240 | |
| 0x454500 (grid pass), 0x457ee0, 0x459440 (the other), 0x45e2f0, 0x467b60 | 10 000 | |
| 0x414840, 0x458cd0, 0x459720 | a register (data) | ❓ where it comes from |

Plus Champagn 0x10002ec0 (the podium). `draw_far` (MGameGL/cull.c `e30_far`, fast builds, an
enhancement off by default: 100 %) scales all of them in one place, the routine every call goes
through, and its batched forms (e30_verdict, e30_batch, e30_defer). Measured: `draw_far=300` on
arcade, traces identical to the default's, 3 of 5 shots differ (traces/dfar_arcade): the state
does not depend on it (analysis/exe/visibility_logic.md), the picture does. What is drawn far
away is still fogged by the render states' fog end and cut by the projection's far plane, both
the game's: drawing farther in earnest asks for them too ❓ (not done).
