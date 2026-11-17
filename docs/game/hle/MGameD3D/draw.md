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

**Since 2026-11-11** the draw goes to src/dx6's own `d3d_draw` directly when
the device's vtable is src/dx6's (`dx6_device_vtable`) and no ddraw record
runs: the same call dev_DrawIndexedPrimitive makes (type 4, the format,
arguments 2-5; DD_OK; its 8 arguments and return popped), without the
import's lookup and win32hle's shim. Anything else goes through the import
as before.

## `MGameD3D:0x10005dd0` — the world matrix

**Computes** ✅ (the check: arcade 4 625 730, SALU 3 773 897, champ10_1 7 612 337 calls, 0 differ, traces/w1c_*, 2026-11-11; read from the lifted code of the patched module, whose bytes
equal the `.bak`'s there: the game's own code) — `(this, m)`, `ret 8`: eax =
m, or `BASE+0x11260` (a 64-byte identity) when m is null; ecx the Direct3D
device `[BASE+0x12564]`, edx its vtable; push eax, 1, ecx; call the device's
`+0x64` (SetTransform: WORLD = m); eax its result. Flags: those of
`test` on the argument (the call does not change them in src/dx6).

The shim (src/hle/MGameD3D/draw.c `hle_5dd0`) writes the same frame slots
and registers; with src/dx6's own device (and no ddraw record) it calls
`d3d_transform(1, m)` as dev_SetTransform does for a non-null m (the matrix
copied), eax DD_OK; else the method through its import, as the lifted
code. Called ~200 times a race frame (run16, console: 6 690 a second).

## `MGameD3D:0x10005030` — the strip draw (sr2-patcher's hook)

**Computes** ✅ (listing, 2026-11-16) — `(this, verts, n)` ret 0xc: a jump into sr2-patcher's hook
(0x10017054 → the common path 0x100170a7, the same as 0x10005170's: an overlay flushed, debug
text, a 2D draw rescaled), which returns into the original code at BASE+0x503a with eax = n and
ecx = `[BASE+0x12764]`: `[BASE+0x12764]` = ecx + 3n − 6, the Direct3D device's +0x70
(DrawPrimitive: 5 the triangle strip, the format `[BASE+0x1121c]`, verts, n, the flags
`[BASE+0x11220]`), its result to `[BASE+0x11fc4]`, the draw counter `[BASE+0x12d64]` + 1.

**The shim**: declined when the hook would do anything (as 0x10005170's); src/dx6's own device:
d3d_draw(5, format, verts, n) directly. **Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0 differ.
