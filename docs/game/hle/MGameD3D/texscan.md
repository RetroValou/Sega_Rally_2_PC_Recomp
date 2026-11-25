# sr2-patcher's texture scan (MGameD3D, `.sr2` section)

What the routines compute ([how to read these pages](../README.md)). Code of sr2-patcher 0.9.1 in
the patched MGameD3D.dll's own section `.sr2` (the address 0x10018ed0 lies there in the patched file,
nowhere in the `.bak`; checked 2026-11-24 by the section table): origin « patcher », counted as the
game's (rules.md « Game HLE »).

## `MGameD3D:0x10018d82` — the scan (lifted)

✅ (read on the lift, 2026-11-24): ebx the patcher's object, edi... its argument at [esp+0xc] a
descriptor (+0 the pixels, 16 bits each; +4 the side n; +8 flags). After 0x1001740b and the state
words +0x1fb0.. +0x1fcc reset: flags with any of 0x1700 → nothing; [ebx+0x1fd8] = flags & 8 (8: the
4444 format, else 1555); n² pixels walked with 0x10018ed0: the first pixel it does not take (CF) ends
the walk ([ebx+0x1fc4] that pixel, [ebx+0x1fc8] the count left, state 4); else each pixel whose
r + g + b is 6 or less counted in [ebx+0x1fe0]; at the end [ebx+0x1fcc] = 2 when 4 × that count
is 3n² or more, else 1 (state 5). Then 0x100181e2 and a jump through ebp + 0x4129. 🔶 A dark texture
test (three quarters of its pixels near black).

**Cost** (console run107, its frames over 16.67 ms): 0x10018ed0 19 863 calls, 2.14 ms own a slow
frame, the probe's own cost (35-130 ns a call) inside: textures made during a race.

**Lifted inside the create** ✅ (generated MGameD3D lift, 2026-11-25): the jump 0x10017068 → 0x10018d82
was a `goto` into a copy of the scan inside `sub_10003F90` (and a second copy in another function),
so no HLE entry could take it: the probe counted it as 0x10003f90's own time. Since 2026-11-25,
analysis/MGameD3D/tail_starts.txt makes that jump a tail call to `sub_10018D82` (the scan never
comes back into the create's body: its only exit is `jmp edx` to BASE+0x4129, itself a function of
the lift, called as a tail; no `ret` in 0x10018d82..0x10018ece, read on the patched bytes). The
relift changed exactly those two lines.

**Natively** (2026-11-25, owner: point 4 of the slow frames): src/hle/MGameD3D/texscan.c `hle_18d82`,
from the read above and wide2d.asm's texload (MIT): the object's words +0x1fb0..+0x1fe0 and the kind
at +0x2008 + 4 × the texture's number, the walk with 0x10018ed0 inlined, the 31 words zeroed at
esp+0x20, the stack words (ebp, ebx, the calls' return slots, getbase's pushed BASE+0x17410 or the
pushed edi, the last widening's return slot and green), eax 0, ecx 0, edi esp+0x9c, edx BASE+0x4129,
the flags of 0x100181e2's `cmp` with the trace off; then BASE+0x4129 called as the lift's tail.
Declines with the trace on. **Check**: the create's rest makes the texture's surfaces and cannot run
twice, so in check builds the shim computes, keeps its result, puts memory back and declines; at
0x10004129 (a check-only entry, registry [[outside]]) the lifted scan's machine is compared with it:
registers, flags, the object's words, the kind, the stack words, the zeroed words. ✅ (2026-11-25,
build linux_check16, traces/c16_*): arcade, arcade_v2, champ10_1 at least 256 textures each (the
count is printed at powers of two), SALU 64: 0 differ. The relifted exact build equals the oracle's
baselines on probe, menus, arcade, SALU, champ10_1, gate 1 24/24 (traces/ex16_*); the fast build's
traces and shots equal cn_* on the six scenarios, gate 1 (traces/f16_*). The console's gain: run111.

## `MGameD3D:0x10018ed0` — a pixel's channels

**Computes** ✅ (read on the lift, 2026-11-24): eax a 16-bit pixel, ebx the object, plain `ret`.
- [ebx+0x1fd8] = 8 (4444): edx = the alpha nibble (eax >> 12); not 0xf → CF set (stc after the
  cmp). Else red, green, blue nibbles widened to 5 bits by 0x10018f27 ((v >> 3) + 2v) in eax, edx,
  edi; three calls, each pushing edx: below esp its return slot and the last push (the widened
  green). CF clear (clc after the last call's `shr`).
- Else (1555): bit 15 clear → CF set (stc after the test). Else eax, edx, edi = bits 10-14, 5-9, 0-4;
  CF clear (clc after the last `and`).

**Natively** (2026-11-24, owner: « transformer en hle MGameD3D 0x10018ed0 »): src/hle/MGameD3D/texscan.c
`hle_18ed0`, 0x10018f27 inlined; registers, flags and the two stack words as the lifted code leaves
them. Never declines but for its return slot. NEON (owner's question): not in a routine of one
pixel; the walk 0x10018d82 could take 8 pixels a lane set (the next step).

**Check** ✅ (2026-11-24): GAMEHLE=check arcade 6 187 878, arcade_v2 9 019 630, SALU 3 020 656,
champ10_1 8 645 041 calls, 0 differ (traces/tsc_*); fast build traces and shots = cn_* on the six
scenarios, gate 1 24/24 (traces/tsf_*). The console's gain: not measured.
