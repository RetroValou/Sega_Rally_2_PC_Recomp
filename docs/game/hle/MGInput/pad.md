# An input action's update (MGInput)

Spec of what the routines compute, for the readable layer (rules.md « Readable
layer » 5, docs/readable-layer.md). Written from our analysis: addresses, offsets
and the computation in words, no instruction or listing of the target. ✅ on a
« Computes » means the shim of `src/hle/` written from this description gives
the lifted code's registers, flags, memory and x87 window call by call
(`GAMEHLE=check`) over the runs its « Check » names. The registry line:
`analysis/hle/registry.toml`.

## `MGInput:0x10008630` — `input_action_update`

**Computes** ✅ (the checks below) — `MGInput:0x10008630` (20th, 2026-11-05, owner: « the pad can be made better
than the game's »): an input action's update without a source (with one, the
device's poll: declined, lifted): the value over its range scaled to
-10000..10000, the dead zone and saturation, the press counter and the
press/repeat/release event (src/hle/MGInput/pad.c says each field). Check:
menus 262 185, arcade 1 048 617, SALU 524 329 computed calls, 0 differ;
GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1 24/24
(traces/pd_*). The test scenarios drive keys, not an analog stick: the scaling
between the dead zone and full travel is checked only as far as they reach it.
`pad_curve` (hal_option, percent, 100 by default = the game's): the analog
value's response curve; another value changes the game's input
(rules.md « Enhancements »: never in a parity run).
