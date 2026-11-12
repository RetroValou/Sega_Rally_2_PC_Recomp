# An input action's state, read (MGInput)

What the routine computes ([how to read these pages](../README.md)).

## `MGInput:0x100078b0` — `input_action_read`

**Computes** ✅ (read on the patched module's lifted code, 2026-11-12; the check below) —
`(this, action, out, mode)`, stdcall, `ret 0x10`: one action's state, read from the device's
bindings.
- **Invalid** (eax `0x80070057`, E_INVALIDARG): `action` negative (signed), or not below
  `[this+0x12c]` (unsigned), or `out` null, or `out`'s size field `[out]` not `0x14`. Nothing
  written but the two pushes (esi, edi); the flags of the test that failed.
- Else `out`'s three values (`+8`, `+0xc`, `+0x10`) are zeroed. The bindings are a circular list
  whose head is `[this+0x124]` (each node's next at `+0`, its object at `+8`); a binding counts
  when its object is not null and its action `[obj+0x10c]` is this one. `out`'s mask `[out+4]`
  asks for the values: bit 0 `[obj+0x120]` (the value) into `out+8`, bit 1 `[obj+0x124]` into
  `out+0xc`, bit 2 `[obj+0x128]` into `out+0x10`.
  - `mode` bit 0 set: the binding whose value `[obj+0x120]` is the largest in magnitude (|v|
    as two's complement: `0x80000000` stays negative, signed comparison; a strictly larger one
    replaces the asked values).
  - clear: the walk stops at the first binding that leaves one of the asked values nonzero
    (checked in the order +8, +0xc, +0x10).
- eax 0 (S_OK), ecx `out`, edx as the path leaves it (`this` after a walk in mode 1; the last
  object, value or field read in mode 0; unchanged when the list is empty), ebx, ebp, esi, edi
  restored; the four pushes in the frame; the flags of `xor eax, eax`.

Callers: MGInput's action queries, ~165 a frame in a race (perf of champ10_1: 1.91 % of the game
thread's instructions, the most of MGInput's).

**Check** ✅ (2026-11-12): GAMEHLE=check arcade 513 694, SALU 124 026, champ10_1 700 694 calls, 0
differ (traces/mic_*; the other modules' differences the same as the check before, cdc_*);
GAMEHLE=1 arcade, SALU, champ10_1 traces and shots identical to lt_*, gate 1 (traces/mif_*).
