# importer

Input: `games/Raw_Comparison`, the **patched** files (the recompilation
target, rules.md #12; the `.bak` only identify the source build). Checks:
`analysis/modules.toml` and `manifest/builds.toml` (size, MD5 of every
module, patched and original). Output: `generated/image/<module>/` (mapped
sections, import list, relocation list) for the lifter. To be written (M1).
