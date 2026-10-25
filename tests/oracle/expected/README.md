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
| `probe.toml` | 2026-10-25, exe `450e5481…`, hook `22fb3871…` (trace format 4, noise masks included) | 3 identical, 46–54 s each |
| `replay_salu.toml` | 2026-10-25, same | 3 identical, 470–561 s each; gate 1 met on each |

The scenarios include the noise map (`tests/oracle/noise/`): heap
pointers and hook- or run-dependent bytes are zeroed before hashing, so a
baseline can be compared with a build that has its own memory. The hash
of the included files is in `made_with.includes_sha256`: a new noise map
means new baselines.
