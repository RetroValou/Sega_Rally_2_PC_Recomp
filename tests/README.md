# tests/

| Folder | What | Needs the game | CI |
|---|---|---|---|
| `unit/` | runtime, trace, win32, dx6 (today: `src/trace`); `make -C tests/unit` | no | meant to (no CI workflow yet) |
| `lifter/` | instruction-level lifter tests | no | yes |
| `emu/` | original functions under Unicorn vs lifted | yes | no |
| `oracle/` | original under Wine vs recompiled, by scenario (`docs/testing/oracle.md`): `run.py`, `compare.py`, `baseline.py`, `qualify.py`, `noise.py`; level 3 (`subst.py`, `bisect.py`, `sub/`: lifted functions substituted into the game) | yes | no |
| `oracle/expected/` | committed **hashes** of reference traces and screenshots | — | — |
