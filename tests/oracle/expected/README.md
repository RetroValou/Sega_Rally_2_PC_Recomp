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
| *All, 2026-11-02* | requalified with the hook whose lockstep clock no longer drifts (TODO.md, docs/testing/oracle.md): probe and SALU 3 runs identical, the rest 2 runs (`traces/qual_clock_a`, `traces/qual_clock_b`); traces unchanged but arcade and champ10_1 (no catch-up step any more), rewritten | — |
| `probe.toml`, `.steps` | 2026-11-01 on the target with the improvements (traces/qual_newtarget, 3 identical, trace equal to the previous); before: 2026-10-26, exe `450e5481…`, hook `db6ec895…` (trace format 8), run.py's fixed environment (`tests/oracle/qualify.py`, `traces/requal/`) | 3 identical, 184–193 s each, 8 runs in parallel |
| `replay_salu.toml`, `.steps` | same | 3 identical, gate 1 met on each |
| `menus.toml`, `.steps` | same, one run; equal to the previous baseline but for `hook_md5` | 449 s |
| `attract.toml`, `.steps` | same, one run; equal to the previous baseline but for `hook_md5`. The demos depend on the environment (docs/issues.md) | 3 560 s |
| `arcade.toml`, `.steps` | same; first baseline of the owner's recording (`run.py --record`) | 2 identical, ~2 400 s |
| `<car>.toml`, `.steps` (the 19 of `scenarios/car/`) | 2026-10-28, same hook and noise map as the six of 2026-10-27; CAR PROFILES demos (docs/game/replays.md) | 2 identical per car, 726–1 555 s, 8 in parallel |
| `champ10_1.toml`, `.steps` | same; first baseline of the owner's recording (championship, 10 years) | 2 identical, ~3 120 s |

The scenarios include the noise map (`tests/oracle/noise/`): heap
pointers and hook- or run-dependent bytes are zeroed before hashing, so a
baseline can be compared with a build that has its own memory. The hash
of the included files is in `made_with.includes_sha256`: a new noise map
means new baselines.
