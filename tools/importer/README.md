# importer

Input: `games/Raw_Comparison`, the **patched** files (the recompilation
target, rules.md #12; the `.bak` only identify the source build). Checks:
`analysis/modules.toml` and `manifest/builds.toml` (size, MD5 of every
module, patched and original). Output: `generated/image/<module>/` (mapped
sections, import list, relocation list) for the native runtime, every
module at its fixed base (D12). To be written (M3; until then Wine loads
the modules and the substitution DLL runs the lift inside the game).
