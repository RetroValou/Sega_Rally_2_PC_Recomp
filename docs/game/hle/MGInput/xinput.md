# sr2-patcher's XInput query (MGInput)

What the routine computes ([how to read these pages](../README.md)). sr2-patcher's code (MIT) in the
patched module, part of the recompilation target.

## `MGInput:0x100056c0` — `patcher_xinput_query`

**Computes** ✅ (read on the patched module's lifted code, 2026-11-12; the check below) —
`(obj, code, value out, range out)`, stdcall, `ret 0x10`. The patch's hook in front of the game's
control query: `0x100056c0` jumps (via `0x1001800f`) to `0x10018cc5`, which takes B = BASE + 0x18000
by a get-EIP call (`0x1001801e`), then asks `0x10018d9f` (and `0x10018e19`) about `code`; with the
carry set it writes the answer and returns, with it clear it jumps to the game's own query
(B − 0x12937) with the same arguments.

The patch answers itself only for an **XInput control** (`code` 0x300-0x37f):
- pad `(code − 0x300) >> 6`, control the low six bits; a control with bit 5 set (but 0x3d-0x3f)
  has it dropped when the patch's flag `[B+0x1164]` is clear, else goes to the game's query;
- the pad's cached state is at `B + 0x1178 + 16 pad` (XINPUT_STATE: the buttons' word at `+4`);
- a **button** (control below 0x10): pressed (its bit in the buttons' word) → value 0x80, range
  0x80; released → the game's query;
- a **stick half-axis** (controls 0x12-0x19, k = control − 0x12): the 16-bit value at the offset
  `[B + 0x10e9 + 2k]` in the state, negated when the flag `[B + 0x10ea + 2k]` is 0; at or below 0 →
  the game's query; the dead zone t = (dz × 0x7fff, 32-bit) / 10 000 unsigned, dz `[B + 0x2674 + 4 pad]`;
  at or below t → the game's query; else value = ((v − t) × 10 000, 32-bit) / (0x7fff − t) unsigned:
  below 10 000 → that value, range 10 000; 10 000 or more → the game's query;
- the triggers (0x10, 0x11), 0x3d-0x3f and the rest → the game's query.

When it answers: the range at `range out`, the value at `value out` (each when not null); eax 0,
ecx `value out`, edx the range; ebx, esi, edi restored; in the frame the three pushes, the calls'
return slots and, for a stick, its value pushed; the flags of `xor eax, eax`.

The shim answers the same cases and declines the others before writing anything, so the lifted
code runs them (with its jump to the game's query).

**The other codes, folded (2026-12-04)** ✅ (read on the patched module's lifted code; the check is
pending, see trivial.md). Before this change these ~80 calls a frame were all declined, so the
patch's lifted code ran each time. The shim now writes the patch's frame as the patch leaves it:
ebx, esi and edi pushed; the calls' return slot at sp − 0x10; the get-EIP call's pushed address,
BASE + 0x18023, at sp − 0x14. Then:
- **codes 0x400-0x4ff**: the patch answers from a byte table, the device's +0x308 when its type
  byte +0x260 is 3 (otherwise there is no table). The value is 0x80 when there is a table, the flag
  [B+0x1164] is clear and the code's byte (index code − 0x400) is non-zero; otherwise it is 0. The
  range is 0x80. The registers and outputs are as for an XInput answer: eax 0, ecx = `value out`,
  edx = the range, the flags of `xor eax, eax`.
- **any other code**: the patch jumps to the game's query (the lifted MGInput 0x100056c9). Before
  calling it, the shim sets eax = obj, ecx = obj's +0xc, edx = the jump's target BASE + 0x56c9, the
  flags of `test ecx, ecx`, and esp back at the call.

**Check** ✅ (2026-11-12): the test scenarios have no pad (as the oracle), so the patch's answering
paths need one: `SR2_XINPUT_FUZZ=1` (src/dx6/xinput.c, a test only) makes pad 0 random at each
XInputGetState (buttons, triggers, sticks with their extremes). GAMEHLE=check arcade with it:
1 283 300 calls, ~90 000 answered (the module's declines less 0x10008630's, by difference), 0
differ (traces/xz_arcade); without it arcade 158 458, SALU 160 391, champ10_1 1 853 118 calls,
nearly all declined, 0 differ (traces/xc_*). GAMEHLE=1 arcade, SALU, champ10_1 traces identical
to lt_*, gate 1.
