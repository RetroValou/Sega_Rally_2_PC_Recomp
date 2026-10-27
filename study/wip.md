# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## champ10_1 natively: car0 at steps 16295–16296 — IN PROGRESS (2026-10-27)

**For.** The last of the six scenarios that natively differs from its
baseline (study/log/2026-10-27.md). car0 appears at 16295 (the next
race) and differs on its first two steps only.

**Where it is.** A sweep with dumps on those steps is running:

    SR2_SLOTS=8 tests/oracle/noise.py run tests/oracle/scenarios/champ10_1.txt --dump-at 16295,16296 --quit-at 16300 --timeout 7200 --out traces/noise2/champ10_1_16295

**Resume.**
1. `tests/oracle/noise.py analyse traces/noise/probe traces/noise/replay_salu
   traces/noise/arcade traces/noise/champ10_1 traces/noise/attract
   traces/noise2/arcade traces/noise2/champ10_1 traces/noise2/attract
   traces/noise2/champ10_1_16295 --write` (look at which car fields are new).
2. Requalify as on 2026-10-27 (rename `traces/qual` first; qualify.py
   + two runs of the four others with `SR2_SLOTS=8`; compare RNG, events,
   shots with `traces/qual_masks1` / `traces/requal_masks`; then
   `baseline.py write` the six). ~75 min.
3. The six natively, `baseline.py check`. Goal 6/6.
