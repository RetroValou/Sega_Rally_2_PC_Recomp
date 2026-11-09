# sr2-patcher's indexed draw (MGameD3D)

What the routines compute ([how to read these pages](../README.md)).

Not the game's code: sr2-patcher's hook (MIT) of MGameD3D's indexed draw.

## `MGameD3D:0x10005170` — `patcher_draw_indexed_hook`

**Computes** ✅ (the checks below) — `MGameD3D:0x10005170`: the indexed draw through sr2-patcher's
hook (src/hle/MGameD3D/draw.c): the 3D draws (no overlay, no debug text, no 2D
rescale) go straight to the original code's DrawIndexedPrimitive call; the rest
declined. The device's method is a host function: looked up right before each
call, never kept (win32hle's shim_entry learns which shim from the lookup; a
kept pointer called the last one looked up, SetTransform: the first try crashed
at the first 3D draw, found by its core dump). exe/exe_shim.h's caches keep no host
function either. Check: arcade 2 097 152 calls (46 203 declined), SALU
1 048 576, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots
equal, gate 1 24/24 (traces/m6_*).
