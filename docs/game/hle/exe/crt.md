# The library's floor (exe)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

MSVC's floor in the exe's run-time library (`0x488100`-`0x4924c0`, docs/game/code-layout.md).

## `exe:0x488a77` (the library's floor, with `_ctrlfp` 0x48bca8 and `__frnd` 0x48bb35 inlined) — `crt_floor`

**Computes** ✅: (double at [esp+4]) -> st0: the control word set from [0x4d0430] (0x173f, round down) under mask 0xffff, the value through frndint, compared with the argument, the old control word put back. Everything in the lifted code's order: the three frames' stack slots, the x87 pushes and pops, eax the word the second `_ctrlfp` found (sign-extended), ecx the word it wrote, the flags of its `or`. Declined: a NaN or infinity, an inexact result with the precision exception unmasked

**Calls**: ~220 a race frame (console run15: 0.61 ms with its callees)

**Check** ✅: arcade 2 131 628 calls, SALU 60 516: 0 declined, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 (2026-11-05)

**Gain**: console ❓
