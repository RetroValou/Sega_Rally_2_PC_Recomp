# tests/

The test plan is `docs/testing/recomp-tests.md` (rules.md #32). The "CI"
column says what `.github/workflows/ci.yml` runs: what needs neither the
game nor `extern/` (rules.md #27).

| Folder | What | Needs the game | CI |
|---|---|---|---|
| `unit/` | `src/trace` (scenario parser, trace output), `src/dx6`'s arithmetic, the performance probe, `replay_metrics.py`; `cmake -S . -B build/ctest -G Ninja && cmake --build build/ctest && ctest --test-dir build/ctest` | no | yes |
| `docs/` | `check_paths.py`: every path the documentation names exists | no | yes |
| `lifter/` | level 0, static checks of the lift (`static/level0.py`, every module) | yes | no |
| `emu/` | level 2: a function captured in the game, the original under Unicorn against every module's lift natively on Linux (`l2.py`, `l2host.c`, README there) | yes | no |
| `oracle/` | the original under Wine, by scenario (`docs/testing/oracle.md`): `run.py` (also `--record`), `compare.py`, `baseline.py`, `qualify.py`, `noise.py`, `gate_salu.py`, `integrity.py`, `make_list.py`; level 3 (`subst.py`, `bisect.py`, `sub/`: lifted functions substituted into the game, `make -C sub test` the bridge without the game) | yes | no |
| `oracle/expected/` | committed **hashes** of reference runs (`.toml`, `.steps`) | — | — |
| `oracle/scenarios/` | the scenarios (README there); `study/` the study questions' | — | — |
| `report/` | `progress.py`: each catalogued function's highest test level, per module, against the bases in `report/base/` | yes | no |
| `regression-builds/` | the other builds (US, Australian, DigiCube): planned | yes | no |
