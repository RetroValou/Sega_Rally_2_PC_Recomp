# tools/ — the recompilation pipeline

Deterministic programs that turn the user's game into C. They read
`manifest/` and `analysis/` only — never `study/` or `docs/` (rules.md #28).

| Folder | Role | State |
|---|---|---|
| `importer/` | checks `games/Raw_Comparison` against `manifest/` and `analysis/modules.toml`, maps every PE module (sections, imports, relocations) at its fixed base (D12) into `generated/image/` | to write (M3) |
| `lifter/` | `lift.py`: pcrecomp (D9, with `patches/pcrecomp/`) on the exe or a DLL (`--module`, its addresses relative to `BASE_<module>`: D12), with `analysis/<module>/` seeds and catalog; output in `generated/pcrecomp/[<module>/]lift/`, compiled into `obj/` beside it | done for the exe and the 31 DLLs (M2) |

Order of work: `docs/design.md` §7.
