# src/game

See `src/README.md` and `docs/design.md` §5.

Since 2026-11-07 (D15, `docs/readable-layer.md`): the **kernels** of the
readable layer, plain C on the typed structs of `types.h` (generated from
`analysis/*/structs.toml`), called by the shims of `src/hle/`. No guest
register, flag, stack slot or x87 state in here. One file per subsystem
(`terrain.c`, `car.c`, ...), one function per routine, the routine's address
and registry entry in its header comment.
