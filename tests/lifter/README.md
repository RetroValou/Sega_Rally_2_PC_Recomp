# tests/lifter — level 0: static checks of the lift

`static/level0.py` (docs/testing/recomp-tests.md level 0; needs the game,
local only): the importer's view of every module, the catalog (no overlap,
seeds are starts, starts are instructions), direct-call targets catalogued
(get-EIP counted apart), decoder consensus with Ghidra and objdump,
optionally two byte-identical lifts. `--module <dll>` or `--all-modules`
(the exe and every catalogued DLL: 32 pass, 2026-10-26).

Planned: a synthetic corpus (tests/lifter/corpus/, our own assembler, no
game byte) that CI can run.
