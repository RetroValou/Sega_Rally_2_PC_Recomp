# MGameD3D's state methods

What the routines compute ([how to read these pages](../README.md)). Read on the patched
MGameD3D.dll (capstone, 2026-11-16). Each object's draw sets the texture and a few render states
through these methods (owner, 2026-11-16: the small lifted methods); each goes to the Direct3D
device `[BASE+0x12564]` (src/dx6's own in the native builds). `[BASE+0x11fc4]` keeps the last
device call's result; `[BASE+0x12d68]` counts render-state calls, `[BASE+0x12d6c]` texture calls.

| Address | Computes ✅ (listing) |
|---|---|
| 0x10005360 | (this, t) ret 8: t equal to `[BASE+0x11224]`: result 0, nothing else. Else SetTexture(0, t's bit 31 ? 0 : `[[BASE+0x12580] + 4t]`), `[BASE+0x11224]` = t, result kept, the texture count + 1. esi saved and restored |
| 0x100054e0 | (this, v) ret 8: render state 0x1b (ALPHABLENDENABLE) cached at `[BASE+0x11234]`; a change: the count + 1, SetRenderState(0x1b, v) |
| 0x10005490 | (this, v) ret 8: render state 0x1d cached at `[BASE+0x11230]`, as 0x100054e0 |
| 0x10005760 | (this, v) ret 8: render state 0x1c (FOGENABLE) cached at `[BASE+0x11244]`, as 0x100054e0 |
| 0x10005580 | (this, v) ret 8, +0xf0: render state 0x29 (COLORKEYENABLE) cached at `[BASE+0x11238]`, as 0x100054e0 |
| 0x10005a40 | (this, v) ret 8: render state 0x16 (CULLMODE) cached at `[BASE+0x11258]`; a change: the count + 1, SetRenderState(0x16, v = 0x64 ? 2 : v ≠ 0 ? 3 : 1) |
| 0x10005530 | (this, a, b) ret 0xc: SetRenderState(0x13 SRCBLEND, a); unless its result is negative, the count + 2 and SetRenderState(0x14 DESTBLEND, b) |
| 0x10004f00 | (this, fvf, flags) ret 0xc, +0x94: `[BASE+0x1121c]` = fvf, `[BASE+0x11220]` = flags (what 0x10005170 draws with), result 0 |
| 0x10005d90 | (this, m) ret 8: SetTransform(3 PROJECTION, m) |

**The shims** (src/hle/MGameD3D/state.c): when the device is src/dx6's own and no ddraw record
runs, the method's work is called directly (d3d_render_state, dx6_set_texture0, d3d_transform:
what src/dx6's SetRenderState, SetTexture and SetTransform do, DD_OK), as 0x10005170 and
0x10005dd0 already do ([draw.md](draw.md)); else declined before anything is written. The frame's
pushes, registers and flags as the lifted code leaves them.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0 differ but a few calls a run in the flags alone (the lifted call goes through the import shim, which leaves its own flags; as 0x10005dd0).
