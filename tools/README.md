# tools/ — the recompilation pipeline

Deterministic programs that turn the user's game into C. They read
`manifest/` and `analysis/` only — never `study/` or `docs/` (rules.md #28).

| Folder | Role | State |
|---|---|---|
| `importer/` | checks `games/Raw_Comparison` against `manifest/` and `analysis/modules.toml`, maps every PE module (sections, imports, relocations) into `generated/image/` | to write (M1) |
| `lifter/` | x86 (integer, x87, SSE) → C, per module, using `analysis/<module>/` seeds and tables; output in `generated/<module>/` | to write (M1–M2) |

Order of work: `docs/design.md` §7.
