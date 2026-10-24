# tests/

| Folder | What | Needs the game | CI |
|---|---|---|---|
| `unit/` | runtime, trace, win32, dx6 | no | yes (`ctest`) |
| `lifter/` | instruction-level lifter tests | no | yes |
| `emu/` | original functions under Unicorn vs lifted | yes | no |
| `oracle/` | original under Wine vs recompiled, by scenario (`docs/testing/oracle.md`) | yes | no |
| `oracle/expected/` | committed **hashes** of reference traces and screenshots | — | — |
