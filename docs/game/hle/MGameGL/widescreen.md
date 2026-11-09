# sr2-patcher's widescreen projection (MGameGL)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

Not the game's code: sr2-patcher's (MIT), in the target since it is patched (rules.md, goal).

## `MGameGL:0x10003a80` — `patcher_widescreen_project`

**Computes** ✅: sr2-patcher's widescreen projection (MIT, its .sr2 section at BASE+0x98000): the original projection 0x10003a88 (left lifted: rcpss), then out moved to the wider screen with three factors; every slot and x87 step as the patch's code; declined at the first call (an import) or with its log on

**Calls**: ~110 a frame (championship's longest course)

**Check** ✅: check champ10_1 4.46 M calls; GAMEHLE=1 (2026-11-05 night): probe, menus, arcade, SALU traces equal to the exact build's, gate 1; champ10_1 trace equal to the fast build without them over 24 373 steps, 6/6 shots identical; arcade 1280x720 5/5 full shots identical

**Gain**: console ❓
