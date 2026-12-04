# An input action's update (MGInput)

What the routines compute ([how to read these pages](../README.md)).

## `MGInput:0x10008630` — `input_action_update`

**Computes** ✅ (the checks below) — `MGInput:0x10008630`: an input action's update without a source (with one: the
sources' poll, below): the value over its range scaled to
-10000..10000, the dead zone and saturation, the press counter and the
press/repeat/release event (src/hle/MGInput/pad.c says each field). Check:
menus 262 185, arcade 1 048 617, SALU 524 329 computed calls, 0 differ;
GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 24/24
(traces/pd_*). The test scenarios drive keys, not an analog stick: the scaling
between the dead zone and full travel is checked only as far as they reach it.
`pad_curve` (hal_option, percent, 100 by default = the game's): the analog
value's response curve; another value changes the game's input
(rules.md « Enhancements »: never in a parity run).

## With a source (2026-12-04) ✅

This path was declined until 2026-12-04, and its lifted loop made ~80 queries a frame. For each of
the record's sources i (+0x138 of them, re-read at each turn), the routine calls the source's
method +0x58 with (src, code, &value, &range). The code is the record's +0x13c + 4 i. The value
and the range are written over the routine's own two argument slots: the record's slot gets the
value, the source's slot the range.

A source counts when it answers (eax not negative) with a non-zero value. Then bit i is set in
+0x134, and for the first source (i = 0) the value and the range are also kept in +0x12c and
+0x130.

At the end: eax is the last value (the first argument's slot); ebx, ebp, esi and edi are restored;
ecx and edx are as the last source leaves them; the flags are those of the loop's last compare
(those of `test 0` when there is no source); `ret 8`. When the method is sr2-patcher's query
0x100056c0, it runs natively (fast builds), as a direct call would reach it; check builds call
the lifted function, so that each routine is checked on its own.

