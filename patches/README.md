# patches

Changes to pinned dependencies, as patch files (rules.md #16): the clones in
`extern/` are the upstream commit pinned by `scripts/setup.py` plus these
patches, which setup.py applies in name order and `setup.py --check`
verifies.

| Folder | Upstream | What and why |
|---|---|---|
| `pcrecomp/` | sp00nznet/pcrecomp at `PCRECOMP_COMMIT` (setup.py) | lifter bug fixes found by our level-1 tests; each patch, the bug it fixes and its upstream state: `modification_pc_recomp.md` (not sent upstream) |
