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
| Test 2b where/when (Ghidra callers, hook phase + real callers) | ✅ done: exe sites run in the simulation, MGameGL's mostly in drawing |
| Test 3 effect, one site at a time | 1 run done: `round53_fpatan_exe_46b568` → no effect (hook v2, against its v2 reference `traces/x87/none_salu`). **Replaced** (owner's agreement 2026-10-24) by the 3 runs below |
| **3 decisive runs** (hook v3, against `traces/x87v3/none_salu`) | queued after the v3 qualification: `portable_salu` (every exe and MGameGL site as C would compute it: transcendentals round53, SSE estimates exact; 29 sites), `cw0x007f_salu` (24-bit, as on Windows), `ulp241_fpatan_exe_46b568_salu` (1 float ulp: chaotic or damped?) |
| x87_effect.py: distance car vs reference (cm, m) | ✅ written (needs px/py/pz in both runs: all SALU x87 scenarios have them now) |
| Decision in design.md | not written |

The first batch was stopped during run 2 (`round53_fpatan_MGameGL_100042b8`);
its partial output was deleted. The remaining runs are to be made with
hook v3 against `traces/x87v3/none_salu`.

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

**Sought, and the rule decided before running** (rules.md #33): the
parity mode needs none of these runs (on x86-64 it runs the real
instructions). For the portable mode:

- `portable` drifts **less than or as much as** `cw0x007f` (the difference
  that already existed between two PCs of 1999: Windows 24-bit vs 53-bit)
  → **A**: ordinary C is enough; the drift and time differences measured
  become the portable mode's tolerances.
- `portable` drifts **more** → split it site by site (the old per-site
  scenarios are kept for that) and give the guilty sites a fixed
  estimate table / exact routine → **B**.
- `ulp241` tells whether the physics amplifies an error (chaotic) or damps
  it; if chaotic, replays recorded on one platform may not finish the same
  on another (C, for replays only).
- Limit: `rcpss` MGameGL 0x10003aec (absolute operand, source not read) and
  6 exe sites that may not be code are left out of `portable`.

**Hook v3** (phase, callers, per-thread slot freed, no loader call in the
handler) needs its own qualification before Test 3/4 comparisons: the
batch of 2026-10-24 evening reruns probe ×3, SALU ×3 and the reference
`traces/x87v3/none_salu`; Test 3/4 runs compare against that reference.

**Resume.** Commands in [docs/game/x87.md § Resume](../docs/game/x87.md#resume)
(~8 min per run, 3 runs, one at a time). Then: fill Tests 3–4 in x87.md, write the
decision (with its status) in docs/design.md, update questions #5,
issues.md, HANDOFF.md, the session log; one commit per step.

---

## pcrecomp evaluation (design D9) — IN PROGRESS 2026-10-24

**Goal.** Know whether pcrecomp (MIT, pinned in setup.py) can be our lifter
instead of writing one.

**Done** (docs/prior-art.md § pcrecomp on our exe; `study/tools/pcrecomp_eval.py`
reproduces it in ~3 min): recovery 2 834 functions, 151/151 executed sites
covered (Ghidra 113); whole exe lifted (590 561 lines); 18/18 files compile
with mingw i686 -O2; 39 unimplemented instructions.

**Next.**
1. Port the `native32` host's 5 MSVC inline-asm blocks to GCC as a patch
   in `patches/` (rules.md #16), or run MSVC under Wine.
2. A host `main` for this game: map the exe, bind its imports to the real
   DLLs (MUSASHI COM servers, screen DLLs stay native), run under Wine.
3. Trace from the host with `src/trace` (the hook's int3 sites cannot work
   on a lifted exe) and compare with the oracle: first boot, then probe,
   then SALU (recomp-tests.md level 3 at the scale of the exe).

**Known risks.** `lift32` is the portable FP semantics (x87.md decides if
that is acceptable); parity needs `lift32_cpu` (80-bit x87). Hybrid
pitfalls are documented by pcrecomp (docs/HYBRID.md).
