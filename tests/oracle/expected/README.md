# tests/oracle/expected

Baselines of reference runs: hashes only, never the traces or images
(rules.md #9, #23). One file per scenario, written and checked by
`tests/oracle/baseline.py`:

```bash
tests/oracle/baseline.py write traces/<scenario>/<run>   # after re-qualifying (rules.md #20)
tests/oracle/baseline.py check traces/<scenario>/<run>   # exit 0 = same run
```

Each holds what the run was made with (exe, hook, scenario, Wine), the last
step, a SHA-256 of the whole trace and per region, a cumulative SHA-256
every 1000 steps (locates a mismatch to 1000 steps), the events and the
pixel hash of each screenshot.

| File | Qualified | Runs |
|---|---|---|
| `probe.toml` | 2026-10-24, exe `450e5481…`, hook `bedf853f…` | 3 identical, 46–48 s each |
| `replay_salu.toml` | 2026-10-24, same | 3 identical, 461–483 s each |

A baseline compares the oracle with itself. Against the recompiled build,
regions holding heap pointers cannot match (study/questions.md #11).
