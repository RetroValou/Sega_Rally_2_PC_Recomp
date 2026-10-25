# TODO — what remains, in order

State at 2026-10-25. The plan is design.md §7 (validated by the
owner); the context of each item is in HANDOFF.md, the task in progress in
study/wip.md. Tick an item in the commit that finishes it.

## M0b — tools and methods (in progress)

Done: function card (`study/tools/card.py`); x87 study and its tools;
pcrecomp evaluation (`study/tools/pcrecomp_eval.py`); level 1 against
Unicorn and the real CPU (`study/tools/forms_difftest.py`,
`cpu_runner.py`), 6 pcrecomp bugs patched (`patches/modification_pc_recomp.md`);
function catalog with proofs (`study/tools/catalog.py` →
`analysis/exe/functions.txt`).

- [x] **Noise map** — `tests/oracle/noise.py` (seven variants: runs, hook,
      heap moved four ways) → `tests/oracle/noise/*.txt`, masks (trace
      format v4) included by every scenario; masked traces equal in all
      variants on probe and SALU (docs/testing/oracle.md § Noise map).
      Left: question #12 (1x vs 4x fields), #13's writer.
- [x] **Progress report** — `tests/report/progress.py`, base
      `tests/report/progress_base.json`: 2 509 functions, all at level 1.
      Levels 2–4 come from `generated/report/level<N>.txt` once their
      tools write them (M1's substitution writes level 3).
- [x] **CRT tagging** — `study/tools/crt_tag.py` → `analysis/*/library.txt`,
      `regions.toml`, `seeds.txt` (docs/game/code-layout.md): exe library
      `0x488100`–`0x4924c0` by the call graph; DLLs by masked byte
      signatures; the C++ exception funclets and their 607 (exe) entry
      points. pcrecomp's `classify` tools are Gunman-specific, no MSVC 6
      FunctionID database exists. Left: question #16 (an unknown shared
      block in the screen DLLs; miscdll, spcArcdll untagged).
- [x] Feed `analysis/exe/seeds.txt` to the catalog and both recoveries
      (PCR-7: `translator.py --seed-functions`; `ListFunctions.py <seeds>`):
      2 509 verified, 934 candidates (were 1 902 / 1 316). The DLLs' seeds
      follow when the DLLs are catalogued.
- [ ] **Demos and menu paths as scenarios** — the attract mode's `.REP`
      demos (probe shows one at step 1666) and the menu paths, each with a
      baseline in `tests/oracle/expected/`; check decision D10 on more than
      the SALU race.
- [ ] **DirectDraw / Direct3D call recorder** — a proxy `ddraw.dll` like the
      dinput hook, logging every call, argument, render state and texture
      format by step: the corpus `src/dx6` will be tested against.
- [ ] (optional) **D7VK as a second renderer for the oracle**, to tell game
      behaviour from wined3d quirks in pictures (docs/prior-art.md).
- [x] Level 0 checks: `tests/lifter/static/level0.py` (importer, catalog,
      direct calls, decoder consensus with Ghidra and objdump, determinism)
      passes on the exe. Left for later: byte classification, jump-table
      bounds, the DLLs, warnings of the generated C.
- [ ] Confirm or drop the 934 candidate functions
      (`study/exe_function_candidates.txt`): by execution (hook) or reading.

## M1 — one lifted function inside the running game

- [ ] Hook directive `substitute <addr>`: at the entry, run the function
      lifted by pcrecomp (compiled into the hook, i686) on the real
      registers and stack, put the results back (eax, edx, the x87 top),
      return to the caller.
- [ ] Per-step checkpoints in the baselines and an early stop at the first
      difference (`tests/oracle/baseline.py`).
- [ ] First function: the RNG `0x46b5f0`; then the helpers `0x46b560`
      (atan2), `0x46b5a0` (rcp), `0x46b770` (rsqrt normalisation: settles
      questions #15), the rotations `0x4797b0`/`0x479850`/`0x4798f0`.
- [ ] Automatic bisection over sets of substituted functions.

## M2 — the whole exe lifted, under Wine

- [ ] Port pcrecomp's `native32` host to GCC (5 MSVC inline-asm blocks), as
      a patch in `patches/pcrecomp/`.
- [ ] A host for this game: map the exe, bind its imports to the real DLLs
      (MUSASHI COM servers and screen DLLs stay native), `src/trace` in the
      host (`run.py --target recomp`).
- [ ] probe, SALU and the demos equal the oracle; then lift the DLLs one by
      one.

## M3–M5 — native Linux

- [ ] `src/win32` (the imported Win32 functions), file loader.
- [ ] `src/dx6`: DirectDraw 4 and Direct3D 3, emulating the fixed-function
      pipeline with our own shaders on the OpenGL 2.1 / GLES 2.0 subset
      (design D11), checked against the recorder's corpus.
- [ ] `platform/linux`: SDL3 + OpenGL; deterministic test pictures with
      Mesa llvmpipe.
- [ ] Title and menus (M3), the race with replays matching (M4), sound,
      input and every screen (M5).

## Open questions (study/questions.md)

High: #11 pointer fields of the car, #15 the `rsqrtps` normalisation.
Medium: #4 RNG users in the race, #12 car fields that follow pacing, #13
`car+0x6f8`. Low: #8, #9, #10 (oracle speed), #14 (the hook cannot set XMM
registers under Wine).

## Not decided yet

- Whether pcrecomp stays our lifter (design D9, "to evaluate"): decided by
  M1 and M2.
- The SSE estimates' half of D10 (exact values or Intel's tables): M1.
