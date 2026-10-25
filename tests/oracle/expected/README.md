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
| `probe.toml`, `.steps` | 2026-10-26, exe `450e5481…`, hook `efdfbf5a…` (trace format 7, noise masks included), run.py's fixed environment (`tests/oracle/qualify.py`) | 3 identical, 91–116 s each in parallel slots; equal to the baseline made in the shell's environment |
| `replay_salu.toml`, `.steps` | 2026-10-26, same | 3 identical, gate 1 met on each; equal to the previous baseline |
| `attract.toml`, `.steps` | 2026-10-26, same, from `traces/attract_env1`; `attract_env2` identical. Differs from the baseline made in the shell's environment from step 12139 (demo 3): the demos depend on the environment (docs/issues.md) | ~2 760 s each |

The scenarios include the noise map (`tests/oracle/noise/`): heap
pointers and hook- or run-dependent bytes are zeroed before hashing, so a
baseline can be compared with a build that has its own memory. The hash
of the included files is in `made_with.includes_sha256`: a new noise map
means new baselines.
