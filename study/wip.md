# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## Noise sweep over whole races — TO DO (started 2026-10-26, stopped by the owner: later)

**For.** Natively attract, arcade and champ10_1 still differ from their
baselines (from 17374, 5973, 11550; cars only, the RNG identical on every
step): pointer fields that appear late in a race, which the noise map's
dumps (at 1500 / 3000, 12140 / 12500) did not see. With them masked, all
six scenarios are automatic native regression tests.

**Where it stopped.** Stopped at the owner's request after ~20 min, no
run finished; the partial runs were deleted. To redo from the start
(~3 h on 8 slots; give attract `--timeout 9000`, the others 7200):

    tests/oracle/noise.py run tests/oracle/scenarios/arcade.txt --dump-at 5973,9000,13000,16400 --quit-at 16410 --timeout 7200 --out traces/noise2/arcade
    tests/oracle/noise.py run tests/oracle/scenarios/champ10_1.txt --dump-at 11550,16000,20000,24300 --quit-at 24310 --timeout 7200 --out traces/noise2/champ10_1
    tests/oracle/noise.py run tests/oracle/scenarios/attract.txt --dump-at 17374,22000,26000,31000 --quit-at 31010 --timeout 9000 --out traces/noise2/attract

Each log has 7 `end=` lines when done; every run.json must say
`"end": "quit"`, not `timeout`.

**Resume.**
1. `tests/oracle/noise.py analyse traces/noise/probe traces/noise/replay_salu
   traces/noise/arcade traces/noise/champ10_1 traces/noise/attract
   traces/noise2/arcade traces/noise2/champ10_1 traces/noise2/attract --write`
2. Requalify with the new masks (the masks change the hashes, so
   qualify.py refuses to rewrite: compare the RNG, events and shots with
   the previous runs, `traces/requal_masks`, as on 2026-10-26, then
   `baseline.py write` the six). ~1 h 30.
3. The six natively: `run.py <s> --target recomp`, `baseline.py check`
   (state only for native runs). Goal: 6/6 match.
