# HANDOFF

State of the work, for the next session (rules.md #15). Session detail:
`study/log/`. Open questions: `study/questions.md`.

## Goal (decided 2026-10-24)

Static recompilation of the **patched** European Pentium III build (the
files of `games/Raw_Comparison/`, sr2-patcher 0.9.1 with
`manifest/raw-comparison.toml`, 18 patches, no diagnostic), for **the same behaviour** as that patched
game under Wine. Not byte parity with the unpatched original, not readable
source. `docs/design.md` D1, D7, D8.

## Current state — M0 mostly done

| Done | Proof |
|---|---|
| `scripts/setup.py` installs everything into `extern/` (JDK 25, Ghidra 12.2, venv, sr2-patcher, SDL3, Wine 10.0 portable + prefix) and builds `games/Raw_Comparison` from `games/ISO` | `setup.py --check` all ok |
| `patch_game.py` checks the original exe (`.bak`) and the 5 patched files against `manifest/builds.toml` | verify() all ok |
| The patched game runs headless under Wine, driven by scenarios through the hook (`MUSASHI/dinput.dll`) | `docs/testing/oracle.md` |
| Lockstep clock: deterministic runs; oracle re-qualified on the current target (rule 20) | 3 identical probe runs (46–48 s) and 3 identical SALU runs (12 110 steps, 461–483 s, `.data` dump identical); baselines in `tests/oracle/expected/` |
| SALU replay plays to the end; laps 1–2 live = header; total and 24 sectors = header at step 11700 | `docs/game/replays.md` |
| 39 facts re-checked on the originals and on the patched target | `verify_facts.py`, `verify_facts.py --patched`: 0 failures |
| `src/trace` (shared scenario/trace library) + unit test | `ctest` 100 % |

## Next, in order

1. Close M0: Q2 (final times measured or copied from the file?); Q3
   (does physics depend on pacing?).
2. Q6: Ghidra scripts on 12.2 (Jython may be gone → PyGhidra); export the
   function list of the patched exe to `analysis/`.
3. Coverage pass: one-shot `int3` on every known function entry during
   SALU, probe and the 31 demos → executed functions, missed entry points.
4. Choose the lifter's language and IR (proposal: Python + capstone → C).
5. M1: lift the RNG `0x46b5f0`, compile i686, substitute it through the
   hook, SALU trace unchanged. Then a float leaf function.
6. M2: instruction tests vs Unicorn, then substitute the exe function by
   function under Wine, bisecting divergences. Native runtime (M3) after.

Tests still to run: SALU with/without audio (does it change the state?), FPU 53 vs 24 bit (Q5), the 31 demos as
baselines, whether `MGameGL.dll` is loaded at all.

## Findings, including the wrong ones

- Frame pacing changes the state: the RNG `0x4cdc20` is shared with the
  per-frame particle update. 1x vs 4x wall clock: RNG diverges at step
  2072. Hence lockstep for every comparison.
- The step function `0x470fd0` is also called nested by the race code; only
  calls from the frame gate `0x4287f0`–`0x428912` are steps. Counting all
  calls (first attempt) gave 3 per step in races.
- MainMode.dll is MODE SELECT, not the race; the race is in the exe.
  (Source notes said otherwise.)
- Stock BINDATA has 3554 files; 3583 was a patched install.
- Ghidra 12.2 needs Java 25; JDK 17 made it fail to start.
- `frametrace` was in the target until 2026-10-24: it hooked the frame gate
  (`0x4287f0`, `0x42890b`) where the hook counts steps, and read the clock
  once more per frame. Removed (rules.md #18, D8). Exe patched vs `.bak`:
  was 159 bytes + `.sr2` 0xb75; now **150 bytes** (15 header, 135
  sections) + `.sr2` **0x7ee**, gate untouched. Only the exe hash changed
  (`450e5481…`); the 4 patched DLLs are identical.
- Effect of removing `frametrace`, measured on SALU (lockstep, same hook
  `bedf…` and scenario, 12 110 steps each, 471 s / 483 s): RNG and `car0b`
  identical on every step; 5/5 screenshots identical; lap, total and the
  24 sector times identical at step 12100. Different: `car0a` from its
  creation at step 1335, and 144 dwords of `.data`, 140 of them heap
  addresses (frametrace loaded `kernel32.dll` and allocated, so the heap
  moved). `car0a` probably holds pointers 🔶 — **a trace region that holds
  pointers cannot match between oracle and recomp**; see questions #11.
- An old probe run (13:37) differs from today's at step 1668: it was made
  with a hook from before lockstep (`hook_md5` 183b…), not comparable. Only
  runs with the same hook, exe and scenario hashes may be compared.
- The oracle runs with audio disabled: the game takes its no-sound path.
  The recomp in test mode must do the same until the effect is measured.
- Code size (capstone sweep, approximate): 2.2 MB of x86 in 32 modules,
  589 KB in the exe; ~27 500 x87 instructions; 12 572 indirect calls
  (mostly COM), 1 857 indirect jumps; SSE almost only in MGameGL /
  MGLBackground; no 3DNow!.

## What not to re-propose

- Recompiling the unpatched `.bak` originals (D1: the target is the
  patched game).
- Reimplementing the Musashi COM servers natively (D2: recompile them).
- A readable/manual decompilation (not the goal).
- A second patched copy of the game besides `games/Raw_Comparison` (rule 31).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
