# tools/ — the recompilation pipeline

Deterministic programs that turn the user's game into C. They read
`manifest/` and `analysis/` only — never `study/` or `docs/` (rules.md #28).

| Folder | Role | State |
|---|---|---|
| `importer/` | checks `games/Raw_Comparison` against `manifest/` and `analysis/modules.toml`, maps every PE module (sections, imports, relocations) at its fixed base (D12) into `generated/image/` | to write (M3) |
| `lifter/` | `lift.py`: pcrecomp (D9) on the exe with `analysis/exe/` seeds and catalog; output in `generated/pcrecomp/lift/` | exe done (M2a); DLLs at M2b |

Order of work: `docs/design.md` §7.
