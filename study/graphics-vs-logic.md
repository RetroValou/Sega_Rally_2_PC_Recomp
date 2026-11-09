# Which of the game's routines serve the picture, and which the game's logic

Owner, 2026-11-09: « analyse every routine of the game that could serve the graphics and not the
game's logic ». The aim: what can leave core 0, be simplified for the picture (rules.md « Graphics
that give up authenticity », fast builds only) or be rewritten without touching the simulation.
✅ measured, 🔶 deduced, ❓ open (rule 13).

## Pass 1: under the step or not (2026-11-09) ✅

The hot probe counts each lifted function's calls under the simulation step (exe 0x470fd0 called
by the frame gate 0x4287f0, rules.md #21) and on the game's thread outside it (`SR2HP_TAG`,
platform/common/hotprobe.c; `study/tools/frame_split.py`). Exact build (no HLE: every function of
the game, those the HLE replaces too), build/linux_hot; runs arcade steps 1500-16000, champ10_1
1450-5700 (race 1) and 16000-22900 (race 2): traces/tg_arcade, tg_champ1, tg_champ2, each trace
equal to its exact baseline (rg_*). Weights: the console's own ms a frame (run11's hot probe, fast
build, windows 5-60). Table: `frame_split.py traces/tg_*/hotprobe_tag.txt --hot
traces/vita_probe_2026-11-09/run11_hotprobe.txt --windows 5-60` (traces/tg_split.md).

| class | functions | console own ms a frame | by module |
|---|--:|--:|---|
| under the step only (logic) | 1 444 | 2.45 | exe 966 (2.10 ms), MSelect, Champagn, MGLBackground 37, MGameD3D 21, MGameGL 14 |
| outside the step only | 353 | 14.73 | exe 206 (12.27, of which the bench harness's gate 7.35 and clock spin 0.39), MGameGL 39 (1.45), MGameD3D 18 (0.65), MGInput 19 (0.33) |
| both | 214 | 2.63 | exe 95 (1.41: the vector helpers, __ftol, the terrain), MGameGL 54 (0.92), MGameD3D 30, MGInput 13 |

What it says:
- On the console the frame's side costs ~3× the step's (≈ 7 ms against 2.5, the harness apart).
- **Outside the step is not « graphics only »**: exe 0x47bed0, the scene walk (outside only),
  writes what three step-only functions read (0x453fb0, 0x47b530, 0x47ad20 at 97 %; the effects
  probe and a drop run of 2026-11-02: dropped, arcade differs at step 1483). The input
  (MGInput 0x10008630 and 19 others) is read outside the step too, and feeds it.
- **Some drawing runs inside the step**: MGameGL's lighting (0x1000c2d0 62 485 calls, 0x1000c680),
  0x1000fa80 176 185, 0x1000f250/f1d0, MGameD3D 0x10005d90 (22 389): drawing-module code called
  from the simulation ❓ (models prepared or drawn from an object's update?).
- Shown graphics-only by a drop run (2026-11-02, arcade and SALU traces equal, readers all
  graphics; study/vita-optimisation-early.md « 3. »): exe 0x452570 (with 0x452af0), exe 0x46cfc0,
  MGameGL 0x1000db40 (in the race).

The frame side's heaviest roots (console, incl ms): the main loop 0x427940 22.5 → the draw walk
0x63b9f5 → 0x418b00 12.6 → 0x471080 9.2 → 0x47bed0 3.1 → 0x46cfc0 1.5; MGameGL 0x1000db40 2.6
(mesh_draw); MGameD3D 0x10005170 2.0; exe 0x452570 1.4; 0x47b610 0.8; 0x454cf0 0.8; 0x45e2f0 0.5.

## Pass 2: who reads the frame side's writes (2026-11-09, night) ✅

The effects probe (build/linux_fx, exact build; SR2FX_ROOTS = the frame side's heaviest roots plus
two controls, the step 0x470fd0 and the particle update 0x424e90) over arcade, all 16 417 frames
(traces/fxm_arcade: fx.txt, roots.txt; trace equal to its exact baseline). The probe now also notes
each escape's 16-byte block (A lines). `study/tools/mixed.py traces/fxm_arcade/fx.txt
traces/tg_*/hotprobe_tag.txt` (traces/fxm_arcade/mixed.md) classes each escape by its reader's
side (pass 1's tags).

| root | escapes | read by step-only code | by code of both sides | by the frame side | |
|---|--:|--:|--:|--:|---|
| 0x63b9f5 the draw walk | 2.04 M | 1.43 M | 0.60 M | 16 k | mixed |
| 0x47bed0 the scene walk | 2.54 M | 0.30 M | 2.03 M | 0.21 M | mixed |
| 0x46cfc0 object items | 1.83 M | 0 | 1.72 M | 0.11 M | mixed (both-side MGameGL lighting reads) |
| 0x452570 scenery list | 0.37 M | 28 k | 0.17 M | 0.17 M | mixed |
| 0x4036e0 | 4.20 M | 3.83 M | 0.34 M | 28 k | mixed: terrain queries read by the step |
| 0x449db0 | 140.6 M | 2.99 M | 1.31 M | 136.3 M | mixed; draws the RNG (129 k) |
| 0x453d20 | 2.97 M | 3 k | 2.94 M | 20 k | mixed; draws the RNG (3.9 M) |
| 0x425170 | 4.55 M | 90 k | 0.17 M | 4.29 M | mixed: the particles |
| 0x47c050, MGameGL 0x1000db40, MGameD3D 0x10005170 | | 0 | 0 | all | frame only |
| 0x4810b0 (fades), 0x45d4a0 | 0 | | | | no escape |

The bridges, writer → step-side reader (where; reads over the race):
- **0x418f30 → 0x457c50**, one 16-byte block at **0x4d6dd0** (533 k): a global the drawing writes
  and the step reads ❓ (a frame counter, the camera, a « drawn » flag? docs/game/runtime.md: pacing
  is state).
- **0x47b470 → 0x47ad20, 0x453fb0, 0x47b530**, a heap object (~315 k): the scene walk's known bridge.
- **0x44c430 → 0x449db0** (a heap object, 119 k); 0x449db0 itself draws the RNG.
- **0x425170 → 0x424e90**, the particles' block (90 k): what the frame side writes into the
  particles is read by their update, which draws the RNG: the pacing dependency of
  docs/game/runtime.md « Frame pacing changes the state », located.
- **0x4036e0 → the terrain (0x477700, 0x477830, 0x479040, 0x4784b0) → 0x44d370** (step, ~1.7 M):
  ground queries made from the frame side, their answers read by the step.
- **0x452af0 (visibility verdicts) → 0x63b030** (24 k) and → MGameGL's lighting.

Next: for each bridge, a static reading of writer and reader (what the block is), then decide per
root: graphics only after the bridge is split off (the bridge kept on core 0, the rest moved), or
logic. Pure graphics already: 0x47c050, MGameGL 0x1000db40, MGameD3D 0x10005170, 0x4810b0, 0x45d4a0.
