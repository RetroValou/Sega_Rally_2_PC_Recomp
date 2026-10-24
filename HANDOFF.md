# HANDOFF

State of the work, for the next session (rules.md #15). Session detail:
`study/log/`. Open questions: `study/questions.md`.

## Goal (decided 2026-10-24)

Static recompilation of the **patched** European Pentium III build (the
files of `games/Raw_Comparison/`, sr2-patcher 0.9.1 with
`manifest/raw-comparison.toml`, 18 patches, no diagnostic), for **the same behaviour** as that patched
game under Wine. Not byte parity with the unpatched original, not readable
source. `docs/design.md` D1, D7, D8.

## Current state — M0 done (2026-10-24)

| Done | Proof |
|---|---|
| `scripts/setup.py` installs everything into `extern/` (JDK 25, Ghidra 12.2, venv, sr2-patcher, SDL3, Wine 10.0 portable + prefix) and builds `games/Raw_Comparison` from `games/ISO` | `setup.py --check` all ok |
| `patch_game.py` checks the original exe (`.bak`) and the 5 patched files against `manifest/builds.toml` | verify() all ok |
| The patched game runs headless under Wine, driven by scenarios through the hook (`MUSASHI/dinput.dll`) | `docs/testing/oracle.md` |
| Lockstep clock: deterministic runs; oracle re-qualified on the current target (rule 20) | 3 identical probe runs (46–48 s) and 3 identical SALU runs (12 110 steps, 461–483 s, `.data` dump identical); baselines in `tests/oracle/expected/` |
| Gate 1 (rule 25) met and automatic: 24/24 sectors, 3 laps, best lap = header, on 3 runs; the times are measured by the simulation (car+0x7b0, copied to 0x4fda28 at the finish) | `tests/oracle/gate_salu.py`, `docs/game/replays.md` |
| The car physics does not depend on frame pacing (SALU, wall clock 1x vs 4x, 12 110 steps): position, velocity, wheels, times identical; RNG and some car fields differ | `docs/game/runtime.md`, scenarios `salu_pacing_*` |
| 39 facts re-checked on the originals and on the patched target | `verify_facts.py`, `verify_facts.py --patched`: 0 failures |
| `src/trace` (shared scenario/trace library) + unit test | `ctest` 100 % |

## Paused — x87 study → **study/wip.md** (where it stopped, how to resume)

Paused 2026-10-24 at the owner's request. Done: Tests 0, 1, 2; Test 3 run
1 of 9 (`round53` on `fpatan` 0x46b568: no effect at all on SALU). To do:
8 Test 3 runs, 8 Test 4 runs (~8 min each), then the decision (A/B/C) in
design.md. Owner's direction to confirm with them: parity mode (bit-exact,
for developing) + portable mode (like another PC, with tolerances).

- Inventory of the patched modules done (`study/tools/x87_inventory.py`,
  `study/x87_sites.toml`): 3 354 FP sites in 33 modules, mostly the MSVC
  CRT linked into every screen DLL; the exe has the 18 announced
  transcendentals and also 2 SSE estimates (`rcpss` 0x46b5a0, `rsqrtps`
  0x46b791); MGameGL 14, MGLBackground 1, Options 1.
- Hook v3 (SR2T_VERSION 3, 2026-10-24 evening): phase tagging and stack
  callers in FP records; a per-thread slot leak and a loader-lock call in
  the exception handler fixed; re-qualified: probe ×3 (45–59 s), SALU ×3
  (466–482 s) identical, traces equal the v2 baselines, gate 1 met.
- Hook v2 (SR2T_VERSION 2): `fpu`, `fpcw`, `fpsite`, `fpsse`. Oracle
  re-qualified with it: 3 probe (44–49 s) and 3 SALU (480/479/464 s)
  identical traces, gate 1 met; baselines rewritten.
- Measured: control word 0x027F (53-bit, nearest) on every thread and
  step; forcing 24-bit (what Windows does) changes the physics at once
  (probe, step 1671). Transcendentals: 0 float mismatches against glibc
  over ~516 000 SALU results. SSE estimates (rcpss/rsqrtps, exe and
  MGameGL): never equal to the exact value; effect not yet measured.

## Next, in order

0. Resume the x87 study (study/wip.md), then decide.
0b. **M0b, tools and methods before any recompilation work** (owner's
   direction 2026-10-24; design.md §7, recomp-tests.md § Tooling,
   prior-art.md): function card ✅ (`study/tools/card.py`), then progress
   report, noise map, level 0 checks, level 1 generator + native runner,
   Ghidra round trip, CRT tagging, cold rebuild check. **Evaluate pcrecomp**
   (MIT, x86-32 Win32 → C, docs/prior-art.md) on this exe before writing
   our own lifter: its lifter, its Unicorn differential tests, and its
   `native32` host (real Win32 imports, so a whole recompiled exe could run
   under Wine against the oracle).
   The tests of the recompiler follow docs/testing/recomp-tests.md (rule 32).

1. Q11/Q12: which car fields are heap pointers, which differ with pacing:
   needed to choose the state regions compared against the recomp.
2. Export the function list of the patched exe to `analysis/` (Ghidra
   12.2 + Jython works, Q6 closed: 2 288 functions found).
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
- Ghidra misses executed code: 6 of the 14 caller addresses the hook saw
  on the stack in probe (0x468c34, 0x479efc, 0x44d2b7, 0x44a2ef, 0x44c523,
  0x449fb4) are in no Ghidra function. Run-time return addresses are a
  seed source (recomp-tests.md § Tooling).
- Heap addresses can differ between two oracle runs with the same hook
  (3 dwords of `.data` holding one COM pointer, run 1 vs runs 2-3 of the
  v2 re-qualification), while the traces are identical. Compare values,
  never pointers.
- `car+0x6f8` takes pointer-like values without FP sites and stays 0 with
  them, while position, velocity and RNG are identical: probably
  uninitialised stack data copied into the car (Q13).
- An old probe run (13:37) differs from today's at step 1668: it was made
  with a hook from before lockstep (`hook_md5` 183b…), not comparable. Only
  runs with the same hook, exe and scenario hashes may be compared.
- The oracle runs with audio disabled: the game takes its no-sound path.
  The recomp in test mode must do the same until the effect is measured.
- Code size (capstone sweep, approximate): 2.2 MB of x86 in 32 modules,
  589 KB in the exe; ~27 500 x87 instructions; 12 572 indirect calls
  (mostly COM), 1 857 indirect jumps; SSE almost only in MGameGL /
  MGLBackground; no 3DNow!.

- Q2 answered: the final sector times are not copied from the replay
  file. A first static look found only code copying 0x4fda28 *into* the
  replay header, and the 24 sectors appear all at once at step 11700,
  which looked like a copy; the source is the car's live record at
  car+0x7b0 (beyond the 0x700 bytes traced until then).
- The HUD lap-3 timer 0x5b227c stops 2 steps before the finish; it is not
  the lap time. Lap 3 = race time - laps 1, 2 = 55 326 = header.
- A scenario that declares `trace` lines replaces the default regions
  (rng, cartab, car0-3); add `trace rng 0x4cdc20 4` explicitly.
- The particle block is probably not at car+0x440 (identical at 1x/4x).

## What not to re-propose

- Recompiling the unpatched `.bak` originals (D1: the target is the
  patched game).
- Reimplementing the Musashi COM servers natively (D2: recompile them).
- A readable/manual decompilation (not the goal).
- A second patched copy of the game besides `games/Raw_Comparison` (rule 31).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
- Diagnostic patches (`frametrace` etc.) in the target (rules.md #18).
- Using the HUD lap timer `0x5b227c` as a lap time.
