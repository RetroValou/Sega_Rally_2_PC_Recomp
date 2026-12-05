# Before working on a function or a subsystem

**Binding** (rules.md #33). Before an experiment on part of the game, an
override, or its first recompilation, answer these questions and write the
answers in the study notes (`study/wip.md` for the task, then `docs/game/`).
Most take seconds; each comes from time lost on the x87 study
(docs/game/x87.md) or on M0. Whole-game tests (replays, qualification,
gates) do not need it.

The function card tool answers the questions marked ⚙ in one call:
`study/tools/card.py <module> <addr>`.

## 1. What is it? (static, rules.md "Look before you measure")

- ⚙ **The function that holds it**, its size, its callers and callees
  (Ghidra, `generated/ghidra-projects/`). Called directly, or only through
  a pointer (vtable slot, callback)? Then its indirect callers are seeds,
  not facts.
- ⚙ **Known names** in `analysis/<module>/symbols.toml` and `docs/game/`.
- ⚙ **Shared code**: is it the statically linked MSVC CRT (the same code
  sits in every screen DLL at another address)? Then it is studied once.
- ⚙ **Special instructions** in it: x87 transcendentals, `fldcw` and
  `fistp` (rounding mode), 80-bit loads/stores, SSE estimates
  (`study/x87_sites.toml`); indirect jumps (jump tables), `fs:` (SEH).

## 2. Is it the target's code?

- ⚙ **Patched by sr2-patcher?** Any byte of the function different in the
  patched file from the `.bak`: the recompiled code is the patched one
  (design D1, D8), and the patch's code in `.sr2` belongs to it too.

## 3. Does it run, when, and does it matter?

- **Executed in the scenarios at all?** 52 of 63 FP sites never ran in
  probe or SALU: a test of code that never runs proves nothing. Count it
  (`count`, `fpsite ... log`) on probe and SALU first; if it does not run,
  find a scenario that runs it (a demo, a menu path) before testing.
- **In a simulation step or outside** (drawing, menus, another thread)?
  Only code run inside a step can change the game state (hook phase
  tagging, x87.md). Code outside a step is judged on pictures, not traces.
- **Which callers really call it** (hook stack scan), and how often per
  race: this ranks what to look at first.

## 4. What can make a comparison lie?

- **Pointers and stack garbage**: heap addresses differ between runs and
  between oracle and recomp; `car+0x6f8` follows the hook's activity
  (questions #11, #13). Compare values; list the regions used.
- **Wall-clock reads outside the exe's import table** (a DLL calling the
  clock itself) escape the lockstep clock.
- **CPU- and system-dependent results**: SSE estimates (vendor tables),
  x87 precision (53-bit under Wine, 24-bit on Windows), threads.
- **A stale baseline**: the oracle must be qualified with the current hook
  and scenario (rules.md #19, #20) before anything is compared.

## 5. What will count as a result?

- **Write the expected outcome and the pass criterion before running**,
  with the reference run it is compared to.
- **See the check fail once** on a deliberate fault (a 1 ms sector, a
  relative error of 10⁻²), or it has not been shown to test anything.
- **Sweep beyond the value you believe** (rules.md standing rules).
- **Estimate the cost**: runs × minutes on this PC (a SALU run is
  ~8 min, probe ~45 s), and say it.

## 6. Record

- The task's section in `study/wip.md` (goal, where it stands, known,
  sought, how to resume) when it starts, not when it is interrupted.
