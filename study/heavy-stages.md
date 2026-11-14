# The heavy courses and moments of champ10_1 on the console (2026-11-13)

Owner's lead: the heavy courses have a « dynamic » light (the cars' lights, the scenery), the
heaviest those where the light changes during the race; code tied to that, or to the freeze of
the fixed 3D scenery, would make the slow frames. Read from run48 (bench, 98619ff, no per-draw
laps), run27 (ph_* columns), run41 (hot probe, 9288ed6) and a Linux dump run of the light block
(traces/ld_champ10_1, exact build, MGameGL BASE+0x12800..0x12c00 and *[BASE+0x128f0] every 50
steps). Scripts: none committed (one-off reads of bench.csv / hotprobe.txt).

The first race of champ10_1 is the jungle (owner, 2026-11-13; its shot s3000: palms, a village at
dusk, the helicopter); « village » below is its densest part.

## Per course, run48 (ms a frame, race frames > 60 draws) ✅

| part (steps) | shot | total | step (gate) | draw | > 16.67 ms | draws | frozen | lit | fades/verts | sprites/grid |
|---|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| race 1, jungle: its village at dusk (1500-3750) | s3000 | 13.70 | 3.13 | 9.97 | 6.0 % | 190-240 | 140-170 | 25-39 | 90-113 / 4.5-7 k | 0 |
| race 1, jungle after the village (3750-5800) | | 10.86 | 2.70 | 7.58 | 0.6 % | 120-195 | | | ~0 | 0 |
| race 2, tunnel (6000-11000) | s7000 | 9.95 | 2.84 | 6.54 | 0.1 % | 80-195 | | | rare | 0 |
| race 3, snow (11550-16180) | s15000 | 9.97 | 2.62 | 6.76 | 0.1 % | 80-125 | | | 0 | 0 / 240 |
| race 4, town (16300-21750) | s19000 | 14.18 | **3.91** | 9.68 | 10.9 % | 110-190 | | | rare | **210-270 / 210-270** |
| podium, champagne (22250-23200) | s23000 | **17.36** | 2.30 | 14.45 | **69.8 %** | 340-390 | 150-180 | 57-65 | 36-80 | 0 |

The step costs +1.0-1.3 ms a frame over the whole town race (3.9-4.2 ms against 2.6-3.0
elsewhere), from its first frame to its last: not a moment, the course's content.

## The light changes: what they cost in our pipeline ✅ / 🔶

- **The freeze does not break on these courses** ✅ (run48 sr2.log [freeze] lines): 32
  « found changed » over the whole bench, the frozen copies' re-copy 0.0-2.1 KB a frame,
  no « without room ». A frozen draw is keyed on its vertex bytes, never on the light
  (d3d/freeze.c fz_decide); a lit mesh's light is a snapshot sent with each draw and applied
  by the GPU (`light_shader` 1, lighting_defer.c light_snapshot). A change of the light's
  parameters costs nothing more than the same light held constant.
- **The light does vary** 🔶: the material block the vertex lighting reads ([BASE+0x128f0],
  one buffer rewritten per lit object, sampled at a frame's end) climbs steadily in the
  village (base colour 58.5/42.5/39.3 at step 2850 to 75/56.3/47.5 at 3900, then constant to
  the end of race 1); the exe's colour fades (0x4810b0, two vertex colour sets blended by
  [obj+0xd4]) run only in some sections (village 2000-3750, town 18000-18750 and 20000-20250,
  the podium). Not proven: whether that ramp is time (dusk) or position (the village's zone).
  The point-light count [BASE+0x1295c] at a frame's end is 0 in every sample (the cars'
  point lights are set and cleared within the frame).
- So the heavy courses are heavy for **what they draw and update**, not for the light changing:
  more draws (d3d_draw scales with the count, ~11 µs a draw with the probe), the fades on core 0,
  and on the town course the crowd's per-step objects.

## Where the extra time goes, run41's hot probe (own samples per 1 000 frames, ≈ ×1.25 ms) ✅

Windows classed by signature (fades, grid, sprites), compared with snow:
- **jungle (race 1), its village**: MGameD3D 0x10005170 with d3d_draw +1 160 (draw count ×2), 0x4810b0 +325
  (fades), MGameGL 0x1000db40 +207, the course's collection 0x47b8b0/0x47b470/0x47bed0/0x46cfc0
  +520 together, 0x491670 color_lerp +85 (fades made on core 0 for a reader there),
  MGLBackground 0x10002f80/0x10003360 +178 (absent in snow), 0x480460/0x480c60 +81 (lifted, unknown).
- **town**: 0x45d4a0 near_models_draw **+545** (HLE, own time; ~0 elsewhere), 0x4547b0 grid
  +348, 0x454cf0 sprites +245, 0x47af90/0x47b030 (objects' virtual loop, under the step) +322,
  0x45a310 +149, 0x45a4e0 +108, 0x459ff0 +77 (view checks, far 240 and 150), 0x455840 +100,
  0x425170 strip_build +92, MGameGL 0x1000f250 (matrix pop) +117, 0x10003e30 sphere test +101.
- **podium**: d3d_draw +1 670 (390 draws, ~200 not frozen), Champagn 0x10006e10 +499,
  0x10009760 +262, 0x10003c30 +231 (lifted), 0x47af90/0x47b030 +365.

## Leads, by expected gain on the slow frames 🔶

1. **Town: near_models_draw 0x45d4a0** (~0.6 ms a frame there, probe included): its 128-slot
   loop runs the distance test through the emulated x87 for every slot; a kernel testing x/z
   in native double (the same 53-bit result) before entering the guest call sequence would
   leave only the slots in range. Exact if the comparison keeps the x87's precision; else fast.
2. **Town: the step's objects** (+1 ms): 0x45a4e0 and 0x459ff0 (not view checks: the
   billboards' and street lamps' draws, study/crowd.md), 0x47af90 / 0x47b030's virtual loop,
   0x455840. Made Game HLE 2026-11-14 (study/crowd.md: neutral on the PC's instruction count).
3. **Podium**: the Champagn DLL's three routines (~1.2 ms) and its ~200 unfrozen draws a frame
   (refilled buffers of lit models, banned sources). Not gameplay, but 70 % of its frames late.
4. **Jungle (race 1)**: the fades still made on core 0 (0x491670's 85) and the draw count; the course
   collection is already HLE. MGLBackground 0x10002f80 / 0x10003360 (sky, lifted) present only
   on the courses with a changing light: worth reading.

## The light change is a timed colour fade (2026-11-13) ✅

Read on the patched exe (Ghidra, local only) and measured on Linux (exact build under gdb,
champ10_1, a sample every 20 001 calls of 0x4810b0; traces/fg_champ10_1, the log kept in the
session's scratchpad only):
- **0x4810b0** (`object_color_fade`): the course object's factor t ([obj+0xd4], 0 to 1) blends
  each item's two vertex colour sets (the object's +0xd8 and +0xdc arrays, at the item's offset
  from the object's base +0); an item is recoloured only when t moved since its last colours
  (|t − item+0x70| over the threshold at 0x495314), and at most [0x5b9584] items a frame
  (the counter [obj+0xd0]); global switch [0x553510]. Its flagged path (t at the threshold and
  bit 2 of [[obj+0xc4]]) sets the specular to 0x505050 instead.
- **0x480460** and **0x480c60** (lifted; another object class, base +0x18, sets +0x2c / +0x30):
  the same blend on every call, without the « t moved » test; 0x480c60 also blends the alpha
  between the item's +0x70 and +0x74 integers by t (converted by 0x46b660, put in the top byte).
- **t in the jungle** (course object 0x10500920): 0.000, 0.016, 0.205, 0.332, 0.477, 0.601,
  0.731, 0.860, 1.000 then 1.000: linear, ~0.13 a sample, so a fade over time (~25-30 s), not a
  zone; in run48 the fades run steps 2000-3750 of race 1 and stop. The town's object
  (0x10503f00) shows 0.233, 0.603, 0.730 too.
- So during a transition every faded mesh in view is recoloured every frame (up to the cap);
  outside it, none. Cost on the console (run27, laps on): d3d_draw's fade part 0.30 ms a frame in
  the jungle's transition against 0.08 on snow, plus 0x4810b0's tests; the colours themselves
  are made on core 1 for frozen meshes (fz_mode 5).
- **Lead (fast-inaccuracy, D14, picture only)**: recolour a mesh only when t moved by more than a
  step (1/64?) since its colours, or spread the recolouring over frames; the item's +0x70/+0x74
  still written as the game does. 🔶 gain ~0.2-0.4 ms a frame during a transition only.

## near_models_draw's distance test in native double (2026-11-13) ✅ / 🔶

perf on Linux (build/linux_fast, champ10_1, game thread): hle_45d4a0 0.105 % of the run, ~65 µs a
town frame on this PC; by source line ~1/3 the distance test (the x87 sequence: pushes, pops,
the window), ~1/5 the slot's loads (+0x2c, the model, +0x28: cache misses), the rest the prologue
and the calls. The test now computes the same double operations without the x87 stack and writes
the window as the sequence leaves it (st0 the length, st1/st2 x², the three slots brought in by
the pops zeroed, shadows 0), falling back to the sequence when the window would move. Exact by
construction (the emulated x87 is itself double arithmetic). Check (build/linux_hlecheck):
arcade 69 783, SALU 10 775, champ10_1 95 502 calls, 0 differ (traces/nmc_*); fast build: arcade,
SALU, champ10_1 traces and 16/16 shots identical to traces/kg_*, gate 1 24/24 (traces/nmf_*).
Expected gain on the console ~0.1-0.15 ms a town frame 🔶 (not the ~0.5 ms first guessed: the
whole routine is ~65 µs a town frame on the PC); to bench.
