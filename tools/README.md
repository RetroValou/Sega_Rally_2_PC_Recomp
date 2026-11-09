# tools/ — the recompilation pipeline

Deterministic programs that turn the user's game into C. They read
`manifest/` and `analysis/` only — never `study/` or `docs/` (rules.md #28).

| Folder | Role | State |
|---|---|---|
| `importer/` | checks `games/Raw_Comparison` against `manifest/` and `analysis/modules.toml`, maps every PE module (sections, imports, relocations) at its fixed base (D12) into `generated/image/` | to write (M3) |
| `lifter/` | `lift.py`: pcrecomp (D9, with `patches/pcrecomp/`) on the exe or a DLL (`--module`, its addresses relative to `BASE_<module>`: D12), with `analysis/<module>/` seeds and catalog; output in `generated/pcrecomp/[<module>/]lift/`, compiled into `obj/` beside it | done for the exe and the 31 DLLs (M2) |
| `hle/` | `gen_registry.py`: the Game HLE registry (`analysis/hle/registry.toml`) checked against `src/hle/`'s tables, and the lists of `src/hle/game_hle.h` and the tables of `src/hle/README.md` generated from it (`--check` in CI; rules.md « Readable layer » 4) | done 2026-11-09 |
| `structs/` | `gen_types.py`: `src/game/types.h` from `analysis/<module>/structs.toml` (padding between proven fields, `offsetof`/`sizeof` asserts; `--check` in CI, compiled by the unit test `types`) | done 2026-11-09 |

Order of work: `docs/design.md` §7.
