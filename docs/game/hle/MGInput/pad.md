# An input action's update (MGInput)

What the routines compute ([how to read these pages](../README.md)).

## `MGInput:0x10008630` — `input_action_update`

**Computes** ✅ (the checks below) — `MGInput:0x10008630`: an input action's update without a source (with one, the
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
