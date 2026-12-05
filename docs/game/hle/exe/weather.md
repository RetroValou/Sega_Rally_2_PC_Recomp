# The falling particles (exe)

What the routine computes ([how to read these pages](../README.md)). Chosen 2026-11-13 (owner:
the functions that draw the RNG, the heaviest first): of the 50 exe functions that call the
generator (0x46b610 float, 0x46b5f0 integer; all under the simulation step, traces/tg_*), the one
with the most own time in run41 (champ10_1, the console's hot probe: 81 µs own, 243 µs incl a
frame). What the two sets are (snow, rain) is 🔶, from their shapes only.

## `exe:0x453d20`

**Computes** ✅ (read on the patched exe, 2026-11-13; check: analysis/hle/registry.toml
exe_453d20): (ecx this) plain `ret`. `sub esp, 0x20`, `push ebx, ebp, esi, edi`; locals
[esp + 0x10] the view index, [esp + 0x14] the view's vector slot, [esp + 0x18] this,
[esp + 0x1c] the views left.
1. **The views**: 2 when [[0x50b108] + 0x38] is 5, else 1; for view i: its object is
   [[this + 0x14]] when [0x4e67e4] is 0, else exe 0x411690 (stdcall, `ret 4`) of [0x4d6e08] when
   [[0x50b108] + 0x38] is 6, of i otherwise. The object's +0x14 method gives 16 bytes copied to
   this + 0x38 + 16 i; its +0x30 method gives 13 dwords copied (`rep movsd`) to the block
   this + 0x5c + 0x34 i; when the block's first dword has a bit of 0x80008000 its copy at +0x68
   is put back over it. exe 0x4540c0 (this; object, i; `ret 8`). Then, unless the block's first
   dword has 0x8000, the block is copied to +0x68.
2. **The first set**: [this + 0x20] (0 skips), n = max([this + 0x28], [this + 0x2c]) (signed;
   0 skips) items of 0x20 bytes (position +0, velocity +0x10), between the 3D device
   [0x50b114]'s +0x90 and +0x98. Each: velocity x += (2 randf − c) k1 then x ×= d; velocity
   z = (2 randf − c) k2 + z d (c, k1, k2, d the floats at 0x495314, 0x49580c, 0x49d2b0,
   0x495810; randf exe 0x46b610); position += velocity (exe 0x46b6f0); position y less than the
   float at 0x49d2ac (or unordered): y += the float at 0x4956f8.
3. **The second set**: [this + 0x24] (0 skips), n = max([this + 0x30], [this + 0x34]) items of
   0x60 bytes: position += velocity (+0x10, exe 0x46b6f0); y (+4) under the same floor: y += the
   same wrap, and +0x50 and +0x40 = (100000.0, 100000.0, 100000.0, w), w the dword at
   [esp + 0x2c], a local this routine never writes (what the stack held there); the three floats
   go through the locals [esp + 0x20 … 0x28].

x87 in `double`, each `fstp` to float; the deepest point is two (each randf), one in section 3.
Left as the lifted code leaves it: the registers of the last instructions run in the last
section that ran (eax/ecx/edx of the device's +0x98, or of the last item of section 3, or
[this + 0x30] when section 3's pointer is set but its count 0), ebx/ebp/esi/edi restored, xmm0-2
of the last 0x46b6f0, st6/st7 (or st7) zero, the flags of the final `add esp, 0x20`.

The kernels (2026-11-13, readable layer): `src/game/weather.c` `weather_drift` (section 2, on `drift_particle`) and `weather_fall` (section 3, on `falling_particle`); the shim keeps section 1 (lifted calls), the device's +0x90/+0x98 and the machine's side (the last item's frames, xmm0-2 its position after the move, before a raise).

## The update on core 2 (`wx_c2`, fast builds; owner, 2026-11-30)

Who reads the two sets ✅ (read on the patched exe, 2026-11-30): the object's vtable 0x49d2a0 holds
three methods, 0x453c20 (the scalar deleting destructor: 0x453c40, then the pool's free 0x470d00 on
[0x5098c4] when bit 0 of its argument is set), 0x453d20 (this update) and 0x454310 (the draw: for
the views, 0x454500 on the first set and 0x454cf0, itself a Game HLE routine, on the second). So in
fast builds (`wx_c2`, 1 by default, never in check builds) the two kernels run on the auxiliary
worker (core 2 on the PS Vita): the shim makes section 1, calls the device's +0x90 and +0x98 back to
back (the push and pop around the first set: the kernel touches no device state), posts the kernels
and returns. The drifting set draws from a generator of its own (the same LCG, its own state), so
the game's RNG at 0x4cdc20 is no longer advanced by the snow: the later draws of the logic differ
from the target's (accepted by the owner in fast builds; `wx_c2=0` gives the target's sequence
back). Core 0 waits for the job at the next update, at 0x454310 and at 0x453c20 ([[outside]]
notices of analysis/hle/registry.toml: they wait, then decline). Since 2026-12-03 the job also places
the second set's items on the 8-unit grid before their fall (exe 0x4547b0's items but the last,
`grid_c2`: grid.md « On core 2 »). What the target leaves of the last
item (eax/ecx/edx, xmm0-2, the stack words below esp, [0x5085dc]) is made from the item before the
move, not after it: the callers do not read it (0x470ff0's task loop).
