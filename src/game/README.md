# src/game

See `src/README.md` and `docs/design.md` §5.

Since 2026-11-07 (D15, `docs/readable-layer.md`): the **kernels** of the
readable layer, plain C on the typed structs of `types.h` (generated from
`analysis/*/structs.toml`), called by the shims of `src/hle/`. No guest
register, flag, stack slot or x87 state in here. One file per subsystem
(`terrain.c`, `car.c`, ...), one function per routine, the routine's address
and registry entry in its header comment.

Files (2026-11-09):
- `types.h`, `globals.h`: generated (`tools/structs/gen_types.py`), never edited.
- `game.h`: what kernels share (types.h, `vec3f`).
- `matrix.c`: the current matrix (exe 0x479990, 0x4797b0, 0x479850, 0x4798f0).

A kernel file is included by its shim's file in `src/hle/<module>/` (one
translation unit per module: the kernels inline into their shims, `static
inline`); it includes nothing of `src/hle/` and touches no guest register,
flag, stack slot or x87 state. A guest structure reaches it as a typed pointer
(`GP(T, addr)` in the shim).
