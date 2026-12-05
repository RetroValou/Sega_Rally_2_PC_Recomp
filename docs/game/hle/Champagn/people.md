# The podium's people (Champagn)

What the routines compute ([how to read these pages](../README.md)).

## `Champagn:0x10006e10` — `podium_people`

**Computes** ✅ (read on the patched Champagn.dll, 2026-11-20) — `(first, end, angle, k)`, cdecl,
`ret`; B the module's base. ebx, ebp, esi pushed; 0x10007650 (thiscall `[B+0xa7c14]`; k, ret 4).
ebp = `[[B+0xa7790]]` (the person model), esi = B + 0xa6af8 + 16 × first, ebx = −1. first ≥ end:
nothing more. Else edi pushed and set to angle, the k argument's slot becomes the counter (end −
first); for each person (16 bytes: x, y, z, its frame): its frame unlike the last (ebx):
0x10006f20 (`[model]`, frame), cdecl, ebx = frame; the device D = `[B+0xa7c18]` (MGameGL), each
call through its vtable with D pushed last: +0x90 (push), +0xa8 (x, y, z), +0xd4 (angle), +0xe8
(B+0xa3530, 0: the origin into B+0xa3530), `[B+0xa353c]` = 2.0, +0xf8 (B+0xa3530: the sphere test);
non-zero: +0x50 (0), 0x10009760 (thiscall `[B+0xa7c14]`; the model); +0x98 (pop). esi += 16,
the counter decremented. Registers: eax 0, ecx and edx as the last +0x98 leaves them, flags of the
last `dec` (CF of `add esi, 0x10`).

**Native** (fast builds, 2026-11-20): every call as the lifted code makes it, the device's
methods natively when they are routines (MGameGL's gl_method_at, MGameD3D's), 0x10006f20,
0x10007650 and 0x10009760 through their lifted entries. Why: run78's podium, 0.50 ms own a
frame for ~1 400 method calls through their lifted entries (platform/vita/docs/performance-facts.md
§4q). NEON: nothing to vectorise (calls).
