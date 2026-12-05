# Issues: bugs of the original, and Wine vs Windows

Bugs are reproduced by the recompiled build until parity is reached; fixes
then go behind the build flag `--corrected`, on by default (owner, 2026-11-15;
« Corrections » below; rules.md, standing rules). Marks as in
[game/overview.md](game/overview.md).

## Bugs of the original 🔶

From the sr2-patcher notes; the patch that fixes each is in brackets.

| Bug | Detail |
|---|---|
| `DeleteAttachedSurface(0, NULL)` | MGameD3D passes a literal NULL at four places (`0x10002b25`, `0x10002d05`, `0x10002920`, `0x100037df`); Proton dereferences it and the process dies before its window (`zdetach`) |
| Texture release without range check | `0x10004430` does not compare N with the count; `VendorLogo.dll` releases texture −128 (`texrange`) |
| Replay freed twice | leaving the gallery (`0x100046c0`) frees MainMode's static buffer; Windows 9x ignored it, modern heaps abort (`replayfree`) |
| No surface restore | after ALT+TAB every flip fails, black screen (`altab`, `restoreall`) |
| Opaque black = `0x8000` in X1R5G5B5 | with colour key `{0,0}`, modern drivers mask bit X and drop black texels: black menu text vanishes (`texfmt`) |
| `SetTextColor(-1)` | meant white on old drivers; lobby text invisible (`textcolor`) |
| 640x480x16 required | `EnumDisplayModes` may lack it → `E_FAIL`; windowed path refuses a non-16-bit desktop (`anymode`, `anydepth`) |
| `.bg` copied with `rep movsd` per line | half-width pictures on a 32-bit desktop (`bgrow`, `titlebg`) |
| DirectInput device scan | null-type devices scanned too: white window at start (`nogeneric`) |
| Video card warning | < 4 MB free or caps bits missing → OK/Cancel box at every start (`nocardwarn`) |
| Desert glow drift | `de_light.mdl` root z moves one step per race (models kept loaded) |
| Draw order HUD / lake | HUD drawn before the lake on *Mountain* (`hudlast`) |
| `FindPlayerByIndex` | must return an object even for an empty slot (lobby reads it anyway) |
| Guest loop without timeout | `0x4402a0` waits for its index forever |
| Turn arrow on the podium ✅ | the co-driver's red turn sign (the HUD's pace note) stays on screen during the podium after champ10_1's race 2 (steps 22300-22700): in the oracle (the patched game under Wine, traces/kro2_oracle_podium) as in the exact and fast recompiled builds (kre_podium, krn_podium; RMSE 0.002-0.004 against the oracle, its usual noise); seen by the owner on the Vita (2026-11-10). The game's or the patch set's, not found in the notes; reproduced (parity) |

## Corrections (`--corrected`, on by default) ✅

The fixes of the original's own bugs and shortcomings, behind one build flag (owner, 2026-11-15;
rules.md « Enhancements »): `SR2_CORRECTED`, Linux `make CORRECTED=1` (the default; 0 the
original's behaviour), the Vita `scripts/build_vita.py --corrected` (the default) or
`--no-corrected`. Most bugs of the list above are fixed by sr2-patcher in the target itself; what
is left to fix goes here.

| Correction | What the original does | With `--corrected` | Lockstep (traces, gates) |
|---|---|---|---|
| The smooth catch-up (pacing, platform/common/harness.c, src/hle/exe/gate.c) | a frame a little late costs a drawn picture: up to 4 steps run without drawing, then a wait for the next 1/60 s (the 30 fps flicker) | `catchup=2` by default: the frames' ends kept on the 60 Hz line, a lateness under one step carried and repaid, the most pictures drawn; options.txt `catchup=1` gives the game's | unchanged (lockstep keeps the game's pacing) |
| The co-driver's turn sign held (src/hle/exe/navi.c, docs/game/hle/exe/navi.md; owner, 2026-12-05) | the sign is shown while one word of the call plays: « left, easy, maybe » shows it during « easy » alone, gone when « maybe » starts | the sign stays `navi_hold` more draws (options.txt, 40 by default, about two thirds of a second; 0 the game's) after its word, until a new call or a pause | unchanged (the queues and voices are the game's; only the HUD's picture) |

Candidates (not fixed): the desert glow drift, the turn arrow on the podium, the guest loop
without timeout (above); the crowd's deformation on the console (2026-11-15) if the original has
it too (study/wip.md).

## Behaviour that matters for testing ✅

| Issue | Detail | Handling |
|---|---|---|
| **State depends on frame pacing** | the particle update `0x424e90` draws from the shared RNG; how many steps are drawn changes the RNG from then on (diverges at step 2072 of the SALU replay between 1x and 4x wall clock) | all comparisons in lockstep ([design.md](design.md) D6) |
| `car+0x248` written by drawing | render state in the car object | do not compare it as simulation state |
| **The attract demos depend on the process environment** (2026-10-25) | the fourth demo (SNWSS3, loaded at step 22606) gives other car states from step 22609 when the game's environment has one variable more (any name, `SR2SUB_ESTIMATE=host` or `XXXXXX_XXXXXXXX=host`; no substitution at all); with run.py's fixed environment instead of the shell's, the third (MNTSS2) already differs from step 12139. The exe's CRT copies every variable to its own heap block, so the heap layout moves; the demo's car set-up evidently reads memory whose content follows it (an uninitialised field or local: not located yet, `study/questions.md` #18). probe and SALU are not affected (their baselines are unchanged under the fixed environment) | `run.py` gives the game the same environment in every run (fixed paths in the slot, display `:9<slot>`, nothing inherited, `env_sha256` in `run.json`). The native build (M3) will not have Wine's heap: the read must be found and its value reproduced |
| Nested step calls | the race manager calls the scene-tree update on its subtrees | the step clock counts gate calls only |
| **State depends on the CPU** (2026-10-25) | `rcpss`/`rsqrtps` return an estimate whose bits differ between CPU vendors (Intel vs AMD) and possibly generations; the physics reads the `rsqrtps` normalisation `0x46b770` (exact values move the cars from step 1854 of probe). **Every oracle run, baseline and gate so far ran on one PC: Intel Core i7-1355U (13th gen, GenuineIntel, family 6 model 186 stepping 3).** The same game on another CPU may not replay SALU or match these baselines; this is platform dependence, not a recompilation bug | the lift runs the host's instruction (PCR-8): equal to the oracle on this PC. Before calling the port portable: rerun the oracle and the recompiled build on other platforms (an AMD CPU, ARM, another Intel generation) and compare (TODO.md, M6) |

## Wine vs Windows

| Difference | Effect | Status |
|---|---|---|
| `DDSCL_FPUSETUP` ignored by Wine | x87 at 53 bits instead of 24 | ✅ 53-bit measured (`0x027F` on every thread, [game/x87.md](game/x87.md)). Forcing 24-bit loses the SALU replay: the car is 1 unit off at step 2 742 and completes no lap. **A replay plays back only in the precision it was recorded in**: SALU (53-bit, Proton) under Wine; the `.REP` demos (24-bit, Windows) may not play back as recorded under Wine |
| SSE estimates `rcpss`/`rsqrtps` (exe 0x46b5a0, 0x46b791; MGameGL) | ~12-bit approximations whose tables differ between CPU vendors 🔶 | one Intel CPU measured; the `rcp` helper's result is not used by the physics (a 10⁻³ error changes nothing); the `rsqrtps` normalisation: open until M1 ([game/x87.md](game/x87.md)). If it matters, the game itself already differed between Intel and AMD PCs |
| Hook: XMM registers set in the exception context are not kept | Wine's wow64 restores them from elsewhere; x87 registers and the control word are kept | x87 changes only from the hook; SSE effects are measured through lifted code (M1) — questions #14 |
| Software rendering (llvmpipe) on Xvfb | a race frame takes longer than 1/60 s to draw | lockstep makes it irrelevant for comparisons; runs take ~2× real time |
| No vblank wait under Wine | the game runs free at 60 Hz on the QPC spin | lockstep replaces the clock |
| Audio driver disabled in the oracle prefix | no DirectSound device; the game runs without sound ✅ | — |

## PC (x86) vs PS Vita (ARM)

Extremes whose result depends on the host were removed rather than kept host-dependent (owner,
2026-11-15; study/log/2026-11-15.md). 🔶: each is a range test read and built, none was seen
reached in a scenario.

| Difference | Effect | Status |
|---|---|---|
| C's cast of a NaN, infinity or out-of-range double to an integer | x86 gives the x87's « integer indefinite », ARM saturates and makes a NaN 0: a lifted `fistp` could store different values | PCR-45: the x87's indefinite on every host |
| `rcpss`/`rsqrtss` portable form (`1/x`, `1/sqrt(x)`) | the instructions take a denormal input as zero (an infinity) and flush a denormal result; the plain division does not | PCR-45: the edges kept |
| VFP flush-to-zero and default NaN (FPSCR FZ, DN) | denormals and NaN payloads differ from x86's SSE and x87. ✅ measured on the console (sr2.log, d80f007): the game's thread started with FPSCR 0x03000000 (RunFast: FZ and DN on), the render thread 0x00000000 | exact builds: cleared on every Vita thread (platform/vita/system/cores.c), the old value logged. **Fast builds keep RunFast** (owner, 2026-11-15: IEEE cost 1.5 % a frame, run59 12.36 against run60 12.18 ms, champ10_1; run60's trace equal to run58's at every step). options.txt `ieee_fp` 0/1 overrides |
| A GPU given a NaN or infinity (a vertex, a lighting or fog term) | undefined: black or white pixels, screen-wide triangles, differently by GPU | the shaders' `inversesqrt` and fog divisions guarded; a fast draw with a NaN/inf position not drawn |
| The default NaN of an invalid operation (0/0, inf − inf) | negative on x86 (0xFFC00000), positive on ARM (0x7FC00000) | left: only code testing a NaN's sign bit sees it; no cheap fix |
| NEON flushes denormals whatever FPSCR says | a NEON lane and its scalar twin differ on denormals | the NEON paths take a lane only where none can arise (d3d.c, cull.c) |
