# tests/oracle/expected

Baselines of reference runs: hashes only, never the traces or images
(rules.md #9, #23). One file per scenario, written and checked by
`tests/oracle/baseline.py`:

```bash
tests/oracle/baseline.py write traces/<scenario>/<run>   # after re-qualifying (rules.md #20)
tests/oracle/baseline.py check traces/<scenario>/<run>   # exit 0 = same run
```

Each `<scenario>.toml` holds what the run was made with (exe, hook,
scenario, Wine), the last step, a SHA-256 of the whole trace and per
region, a cumulative SHA-256 every 1000 steps, the events and the pixel
hash of each screenshot. Each `<scenario>.steps` holds 32 bits of the hash
of every step's masked trace line (line i = step i): `run.py --early-stop`
stops a run at the first differing step, `baseline.py check` names it.

| File | Qualified | Runs |
|---|---|---|
| `probe.toml`, `.steps` | 2026-10-25, exe `450e5481…`, hook `efdfbf5a…` (trace format 7, noise masks included; `tests/oracle/qualify.py`) | 3 identical, 98–100 s each in parallel slots |
| `replay_salu.toml`, `.steps` | 2026-10-25, same | 3 identical, 940–951 s each; gate 1 met on each |
| `attract.toml`, `.steps` | 2026-10-25, hook `efdfbf5a…` (format v7), from `traces/attract_v7`, identical to the two v5 runs (`attract`, `attract_2`) but for the hook hash; the six ADV demo loads at the documented steps | 2 157–2 929 s each |

The scenarios include the noise map (`tests/oracle/noise/`): heap
pointers and hook- or run-dependent bytes are zeroed before hashing, so a
baseline can be compared with a build that has its own memory. The hash
of the included files is in `made_with.includes_sha256`: a new noise map
means new baselines.
