# HANDOFF

State of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order) and `study/wip.md` (tasks
started and not finished). Session detail:
`study/log/`. Open questions: `study/questions.md`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, the 18 patches of
`manifest/raw-comparison.toml`, no diagnostic) for **the same behaviour**
as that game under Wine; portable output, not readable source; Linux
first. design D1, D7, D8.

## State (2026-10-25)

| Milestone | State |
|---|---|
| **M0** tooling and oracle | **done**: the game is built from the discs; runs headless, deterministic (lockstep), driven by scenarios; baselines in `tests/oracle/expected/`; gate 1 automatic (`gate_salu.py`) |
| **M0b** tools and methods | started: function card (`study/tools/card.py`), x87 tooling, pcrecomp evaluation tool, **level 1** (`study/tools/forms_difftest.py`: 251/265 forms match Unicorn; 6 pcrecomp bugs found and patched, `patches/modification_pc_recomp.md`, among them `fsincos` returning sin and cos swapped; with the patches 261/267 forms match the real CPU, the rest explained; since 2026-10-25 all 267 forms are tested); **function catalog** (`study/tools/catalog.py` → `analysis/exe/functions.txt`: 2 509 verified with the exception-table seeds, 934 candidates; Ghidra's FunctionID names only 30 CRT functions); **CRT tagging** (`study/tools/crt_tag.py` → `analysis/*/library.txt`, `regions.toml`, `seeds.txt`; docs/game/code-layout.md); **noise map** (`tests/oracle/noise.py` → `tests/oracle/noise/*.txt`, masks included by every scenario; docs/testing/oracle.md § Noise map); **progress report** (`tests/report/progress.py`: 2 509 functions at level 1, base committed); **level 0** (`tests/lifter/static/level0.py`: passes on the exe); the rest listed below |
| M1 … M6 | not started |

pcrecomp patches: `patches/modification_pc_recomp.md` lists each one
(owner, 2026-10-25: kept local, not sent upstream until the end).

Decisions taken this session (design.md §2): D1 (target = patched game),
D8 (patcher code recompiled, no diagnostic patch), D9 (lifter: pcrecomp
first, **to evaluate**), D10 (floating point: `double` + libm, 53-bit).

Oracle: hook `22fb3871…` (`tests/oracle/hook/`: `sr2hook.c` core,
`sr2hook_fp.c` FP study), trace format 4 (masks). Re-qualified 2026-10-25
with the noise masks (probe ×3, SALU ×3, identical, gate 1 met), again
after the code review (`traces/qual6/`, only the hook's hash changed);
baselines rewritten. `traces/` keeps only the runs a tool reads or a note
cites (owner, 2026-10-25): qual6, noise, x87v3, x87v4, lap3, one probe.

## Plan of attack (validated by the owner 2026-10-24; design.md §7)

Same milestone order as design.md §7; what changes is *how*: pcrecomp
replaces writing a lifter, in-game substitution replaces Unicorn as the
main function-level test, and the DirectX layer — now the critical path —
gets its test corpus early.

1. **M0b, tools first (days).**
   - Instruction conformance: pcrecomp's `difftest.py` on every
     instruction form of our exe; x87/SSE forms against the real CPU (an
     i686 runner under Wine). Level 1 of recomp-tests.md.
   - Function catalog = pcrecomp ∪ Ghidra ∪ run-time callers, into
     `analysis/exe/functions.toml` with each entry's proof; level-0 checks.
   - Progress report per function (highest test level passed), base +
     diff.
   - Noise map: the fields that differ between qualified oracle runs or
     with the hook's activity (pointers, `car+0x6f8`), left out of
     comparisons automatically (questions #11, #13).
   - **More oracle content**: the attract mode's `.REP` demos and menu
     paths as scenarios with baselines (coverage, and D10 on more than one
     race).
   - **DirectDraw/Direct3D call recorder**: a proxy `ddraw.dll` like the
     dinput hook, logging every call and argument by step — the corpus
     `src/dx6` is later tested against, frame by frame.
2. **M1, one lifted function in the running game (days).** Hook directive
   `substitute <addr>`: at the entry, the lifted C (pcrecomp output,
   compiled into the hook) runs on the real registers and stack; results
   go back; SALU/probe compared with the baselines, early stop at the
   first difference. First the RNG `0x46b5f0`, then the helpers `0x46b560`,
   `0x46b5a0`, `0x46b770` (settles questions #15), the rotations, then
   whole subtrees; automatic bisection.
3. **M2, the whole exe lifted, under Wine (weeks).** pcrecomp's `native32`
   host ported to GCC (patch in `patches/`), a host for this game (exe
   lifted, MUSASHI and screen DLLs native), `src/trace` in the host
   (`--target recomp`); then the DLLs lifted one by one.
4. **M3–M5, native Linux (months).** `src/win32`, `src/dx6` (DirectDraw 4,
   Direct3D 3) checked against the recorder's corpus, `platform/linux`
   (SDL3 + OpenGL 2.1 / GLES 2.0 subset, D11; deterministic pictures from Mesa llvmpipe); file loader,
   screens, race, sound, input.

## Findings, including the wrong ones

**Oracle and state**
- Frame pacing changes the RNG (shared with per-frame particles); car
  physics does not depend on pacing (1x vs 4x). Hence lockstep for every
  comparison (D6).
- Only calls of `0x470fd0` from the frame gate are steps (counting every
  call gave 3 per race step).
- Heap addresses differ between runs, even between two oracle runs with
  the same hook; `car+0x6f8` follows the hook's activity (probably stack
  garbage). Compare values, never pointers.
- Noise map (2026-10-25): moving the heap needs four ways — the exe's
  malloc (a 40-byte block alone does not move the small-block heap), the
  process heap, VirtualAlloc, and a large environment (the only one that
  moves what is allocated before step 1, the car table's pointers among
  them). Some `.data` dwords (`0x4d6e18`, `0x505084`, `0x50b114`…) differ
  between some pairs of runs only: the map is the union of all analysed
  runs. Masked, the state trace is equal in all seven variants on probe
  and SALU.
- Seeds (2026-10-25): pcrecomp's lifter (`translator.py`) took no seeds,
  only its disassembler did; PCR-7 adds `--seed-functions`. The 607
  exception entry points were aliases in pcrecomp and 383 of them functions
  in Ghidra; seeded, all are starts in both and nothing else is lost.
  Ghidra names their funclets `Unwind@…`: not FunctionID library names.
- Function ends: pcrecomp's `end` is exclusive, Ghidra's inclusive; the
  catalog mixed them (743 apparent overlaps, found by level 0). Ends in
  `analysis/exe/functions.txt` are last bytes since 2026-10-25.
- pcrecomp decodes with capstone: a "consensus" pcrecomp/capstone checks
  nothing; level 0 compares with Ghidra and objdump instead.
- A run that ends on `timeout` (`run.json` `"end"`) is incomplete: two
  SALU runs of the noise map hit the 900 s timeout while the machine
  swapped (a VS Code Node service at 13 GB, killed by the OOM killer twice
  on 2026-10-25), and lacked their last dumps. `.vscode/settings.json` now
  keeps `extern/`, `games/`, `generated/`, traces and build away from the
  file watcher, search and Pylance.
- A scenario that declares `trace` lines replaces the default regions.
- Only runs with the same hook, exe and scenario hashes are comparable (an
  early probe run from a pre-lockstep hook looked like a regression).
- The oracle runs with audio off: the game takes its no-sound path.

**Target**
- `frametrace` patched the frame gate and read the clock once more per
  frame: removed. Exe patched vs `.bak`: 150 bytes + `.sr2` 0x7ee; only the
  exe hash changed (`450e5481…`). Removing it moved the heap (140 of 144
  differing `.data` dwords) and changed nothing measured in the game.

**Replays and times**
- All SALU times are measured by the simulation (car+0x7b0, copied to
  0x4fda28 at the finish by 0x41e611). A first static look suggested a copy
  from the file: wrong. The HUD lap timer 0x5b227c is not a lap time.

**Floating point (docs/game/x87.md)**
- Wine: control word 0x027F (53-bit, nearest) on every thread and step.
- The physics is chaotic: 1 float ulp on one `fpatan`, or 24-bit
  precision, loses the SALU replay within ~20 s (drift 1 200 units, no lap).
- Ordinary C (`double`, libm) is bit-identical on the whole SALU replay.
- The hook cannot set XMM registers under Wine's wow64: the first
  "portable" result for the SSE estimates proved nothing (a ×1.5 changes
  nothing either). x87 writes and the control word do apply.
- The `rcp` helper's result is not used by the physics (10⁻³ error: no
  effect).

**Static analysis and tools**
- Ghidra 12.2 needs Java 25 and no longer installs Jython (setup.py adds
  its bundled extension).
- Ghidra misses executed code: 38 of 151 executed caller sites are in no
  Ghidra function; pcrecomp's catalog covers all 151.
- Most FP instructions of the screen DLLs are the statically linked MSVC
  CRT; the sweep also decodes data (14 `fisttp`, SSE3, in a P3 exe).
- pcrecomp lifts the whole exe in ~20 s, the C compiles with mingw; its
  host is MSVC-only.
- Stock BINDATA has 3 554 files (3 583 was a patched install); MainMode.dll
  is MODE SELECT, not the race.
- The exe's MSVC library is one block, `0x488100`–`0x4924c0` (7 %): the
  library never calls game code (only the CRT entry calls WinMain), so the
  call graph bounds it. The C++ exception funclets follow (`0x4924c0`–
  `0x4946ca`, 224 FuncInfo, 607 entry points reached only through the
  exception tables: `analysis/exe/seeds.txt`). The call-graph method fails
  on the screen DLLs (small, loosely connected game part); masked byte
  signatures of the exe's library functions work there: each screen DLL
  carries its own ~200 library functions, often half its code.
- pcrecomp's `classify` tools are specific to its first game; no MSVC 6
  FunctionID database exists for Ghidra.
- Code size: 2.2 MB of x86 in 32 modules, 589 KB in the exe; ~27 500 x87
  instructions; 12 572 indirect calls.

## What not to re-propose

- Recompiling the unpatched `.bak` originals (D1).
- Reimplementing the Musashi COM servers natively (D2).
- A readable or manual decompilation (not the goal).
- A second patched copy of the game (rule 31).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
- Diagnostic patches in the target (rules.md #18).
- The HUD lap timer `0x5b227c` as a lap time.
- 24-bit (`float`-only) arithmetic in the recompiled game, or a
  tolerance-based portable mode for replays (D10).
- Writing our own lifter before pcrecomp's evaluation is concluded (D9).
- Setting XMM registers from the hook's exception handler under Wine.
- Testing an instruction form through its first instance only: the first
  `add r32, i32` of the exe is `add esp, 4`, so the whole form was skipped
  as an esp writer and never tested (fixed 2026-10-25: a non-esp instance
  is chosen).
- Hand-written lists of pointer fields to leave out of traces: the noise
  map finds them (`tests/oracle/noise.py`); rerun it for a new region.
