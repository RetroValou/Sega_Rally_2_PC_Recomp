# Models of four-vertex faces (MGameGL)

What the routines compute ([how to read these pages](../README.md)).

## `MGameGL:0x1000cf30` — `faces_light`

**Computes** ✅ (read on the patched module, 2026-11-10): (model) cdecl. The model: +0 its vertices
(32 bytes each: a position, then a normal at +0xc..+0x14), +4 its faces (32 bytes each: four vertex
indices, a normal at +0x10..+0x18, a parameter block's index at +0x1c), +0x10 the face count, +0x18
the faces' texture coordinates (32 bytes a face: four pairs). [BASE+0x129f4] = the vertices; for
each face:
- when the back-face test is on ([BASE+0x113f4] not zero): the face's normal dotted with the third
  column of the current matrix ([BASE+0x12c68] + 8, + 0x18, + 0x28; SSE, products then two sums);
  above [BASE+0x113f8] (comiss, `ja`): the face is skipped;
- else [BASE+0x129ac] = [BASE+0x128f0] + 64 × the face's index (its parameters), [BASE+0x129e4] =
  the face; for its two pairs of vertices, each vertex's 16 bytes (movaps) and its texture pair
  (8 bytes, movlps) to the output array ([BASE+0x12920] onwards, 32 bytes a vertex: +0x18 the pair),
  then the per-vertex routine [BASE+0x129f0] (vertex, out) on each vertex of the pair, cdecl;
- the counts [BASE+0x12918] += 4 (vertices) and [BASE+0x12914] += 6 (indices).

Called by 0x1000d290 through [BASE+0x12a00] (it or 0x1000d090), which then draws the output with the
device's +0xc4 (indexed).

The per-vertex routine seen is **`0x1000de00`** (vertex, out): the parameters' own routine
([[BASE+0x129ac] + 0x3c]) on the vertex, its eax at out+0x10 and 0 at out+0x14. That routine is
**`0x1000c960`** (vertex) or `0x1000c830` (0x1000c700 on the caller's esi and edi: here the face's
texture pairs and the pair's first output vertex, the colour pair it computes at that vertex's
+0x10/+0x14, then overwritten by 0x1000de00's write for the first vertex; as the target does).

`0x1000c960` (vertex) → a colour: d_v = the vertex normal · the light [BASE+0x1288c] (SSE: (x Lx
+ y Ly) + z Lz), d_f = the face normal ([BASE+0x129e4] + 0x10) · the light; with the parameters q
= [BASE+0x129ac]: t = (d_v ([BASE+0x113f0] − q+0x38) + d_f q+0x38) + q+0x34, its sign bit cleared
by [BASE+0x113e0]'s first word, minus q+0xc, times q+0x1c; the four lanes q+0..+0xc plus t, each
floored by q+0x10..+0x1c (maxps); lanes 0, 1, 2 converted (cvtss2si, MXCSR's rounding) and packed
(r << 16 | g << 8 | b) with q+0x30 or-ed in. No clamping to 255.

**Calls**: in the frames before each race's start (champ10_1 steps 1330-1416: 41 models a frame,
~6 000 vertices); console run13: 0x1000cf30 12.3 ms inclusive a frame there (0x1000de00 520 000
calls a window, 0x1000c960 400 000, 0x1000c830 180 000).

The other per-vertex routine seen is **`0x1000de30`** (vertex, out): the parameters' own routine
on the vertex, its eax at out+0x10, then **`0x1000c680`** (vertex) at out+0x14: the vertex normal ·
the second light [BASE+0x12880], plus [BASE+0x113b0], times q+0x2c, broadcast, plus q+0x20..+0x2c,
floored by BASE+0x129b0's four, lanes 0-2 converted and packed (no +0x30). The parameters' routines
seen: 0x1000c960, 0x1000c5f0 (lighting.md) and 0x1000c830. In champ10_1 (Linux, 12 288 calls):
0x1000de00 with c960/c830 one third, 0x1000de30 3 820 calls, a face on 0x1000c5f0 4 455 calls.

**Natively** (2026-11-10): 0x1000cf30 with 0x1000de00 or 0x1000de30, 0x1000c960, 0x1000c680 (and 0x1000c5f0,
0x1000c830 through the existing routines) run as C, each leaving its frame's stack slots, registers, xmm and flags as
its lifted code does; declined when the per-vertex routine is another or a face's parameters'
routine is not one of the three (none in champ10_1 after the extension).

**Check** ✅ (2026-11-10, with 0x1000de30 and c5f0: traces/mqc_champ10_1, mqf_*): GAMEHLE=check champ10_1 13 750 calls, 0 differ, none declined. First form (0x1000de00 only): GAMEHLE=check champ10_1 13 750 calls, 0 differ (traces/kqc_champ10_1, its trace identical to rg_champ10_1 and to the previous check run kjc_champ10_1, shots too); arcade and SALU do not call it. Fast build: probe, menus, arcade, SALU, champ10_1 traces and shots identical to lf_* / lw_champ10_1, gate 1 24/24 (traces/kqf_*).

**Gain** ✅: console run16 against run15 (2026-11-10, the first form, which declined two thirds of the calls: run16 still counted 0x1000de30 648 406 calls, 0x1000de00 781 728): the frames before race 1's start 26.05 → 22.60 ms a frame. The extension: to measure.

**NEON** (fast builds, 2026-11-20): a face's four vertices lit in four lanes (face_light4), each lane
the scalar routine's float operations in its order, for the parameter routines 0x1000c960 and
0x1000c5f0 (and 0x1000c680 under 0x1000de30); cvtss2si by adding and taking 1.5 × 2^23 when every
lane is below 2^22 in magnitude, else the scalar path; maxps as a > b ? a : b. Only where NEON's
lanes are the scalar VFP's (hle_neon_exact) and the MXCSR rounds to nearest. The call's last lit face
runs the scalar way: it leaves the registers, xmm and frames. GAMEHLE=check over champ10_1: 13 750
calls, 0 differ (traces/p13c_champ10_1). platform/vita/docs/performance-facts.md §4q.
