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
