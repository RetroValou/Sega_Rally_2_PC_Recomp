# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## x87 study — PAUSED 2026-10-24 (owner's request)

**Goal.** Decide whether ordinary C reproduces the game's floating point
(x87 transcendentals, SSE estimates, precision), and whether differences
are visible in the game. Output: the lifter's float mode and decision A /
B / C in docs/design.md, and the owner's proposed split: *parity mode*
(bit-exact against the oracle, to develop and debug) + *portable mode*
(behaves like another PC, with measured tolerances). Full results so far:
[docs/game/x87.md](../docs/game/x87.md).

**Where it stopped.**

| Step | State |
|---|---|
| Test 0 inventory | ✅ done (`study/x87_sites.toml`) |
| Test 1 precision in force | ✅ done: `0x027F`, 53-bit, nearest, every thread and step |
| Test 2 C vs x87 per site | ✅ done on SALU and probe |
| Test 3 effect, one site at a time | **1 of 9 runs done**: `round53_fpatan_exe_46b568` → no effect |
| Test 4 sensitivity (24-bit, ulps) | **0 of 8 runs** (scenarios ready) |
| x87_effect.py: distance car vs reference (cm, m) | not written |
| Decision in design.md | not written |

The batch was stopped during run 2 (`round53_fpatan_MGameGL_100042b8`);
its partial output was deleted. Nothing is running.

**Known.**

- Wine runs the x87 at 53 bits, round to nearest, constant. Forcing
  24 bits (what Windows does) changes the physics at once (probe, step
  1671): the game already differs between Windows and Wine.
- Transcendentals: 5 sites run in SALU (`fpatan` ×2, `fsincos` ×3);
  rounded to float, glibc gives the same value in every one of ~516 000
  cases. Replacing `fpatan` 0x46b568 by its double rounding changes
  nothing in the whole SALU replay (times exact).
- SSE estimates (`rcpss` 0x46b5a0, `rsqrtps` 0x46b791, `rsqrtps` MGameGL
  ×2): never equal to the exact value (~12-bit). Probe hint: `exact` on
  `rsqrtps` 0x46b791 leaves position and velocity unchanged.
- 52 FP sites never run in SALU or probe (CRT pow/exp/log, exe `fsin`/`fcos`).
- The hook's activity changes `car+0x6f8` (probably stack garbage, Q13):
  judge on RNG, position, velocity, times, not on the whole car hash.

**Sought.**

1. Does an exact SSE estimate change the game (4 `exact` runs)? → A or B.
2. Do the 3 `fsincos` and MGameGL `fpatan` in double change anything
   (4 `round53` runs)?
3. How far does the car drift with 24-bit precision and with 1 ulp,
   4 ulps, 10⁻⁶ errors, and does a player see it (times, metres)? → the
   tolerances of the portable mode, and whether the physics is chaotic (C).

**Resume.** Commands in [docs/game/x87.md § Resume](../docs/game/x87.md#resume)
(~8 min per run, 16 runs, one at a time). Then: add the distance measure
to `study/tools/x87_effect.py`, fill Tests 3–4 in x87.md, write the
decision (with its status) in docs/design.md, update questions #5,
issues.md, HANDOFF.md, the session log; one commit per step.
