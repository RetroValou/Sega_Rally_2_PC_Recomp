# A race frame drawn, and the relays to the scene (exe)

What the routines compute ([how to read these pages](../README.md)). Written as Game HLE for
reading (owner, 2026-11-13): they own almost no time; the C shows the order in which a race
frame is drawn. Read on the patched exe's lifted code, 2026-11-13.

Where they sit (the hot probe's draw note over champ10_1, traces/hd_champ10_1; % of all draws,
the share drawn from the frozen scenery in brackets):

```
0x4280a0 frame
 └ 0x418b00 race_frame_draw ............ 79.7 % (69 %)
    ├ 0x470ff0 the tasks
    │  └ 0x41b290 task_draw_callback ... 53.8 % (79 %)
    │     └ 0x45f1a0 scene_relay
    │        └ 0x47c280 scene_view_draw
    │           └ 0x47bed0 the scene drawn ... 49.0 % (79 %): 0x46cfc0 33.7 %, 0x47b610 14.8 %
    ├ the cars, far to near (+0x80), 0x44aec0 9.8 % (60 %)
    ├ 0x4580a0 the fogless objects ... 2.7 % (100 %)
    └ 0x452570 the scene list (quads, native gen draws)
```

## `exe:0x418b00` — `race_frame_draw`

**Computes** ✅ — `(ecx the race's owner; arg)`, thiscall, `ret 4`. The frame: `sub esp, 0x44`,
`push ebx, ebp, esi, edi`; locals: the camera's distance (float, esp + 0x10), the cars'
distances (floats, esp + 0x14 …) and their objects (esp + 0x34 …). The cars' table is
0x4d64bc (`[race + 0xfc]` players, then `[race + 0xf8]` others; race = `[0x50b108]`).
1. The device `[0x50b114]`'s +0x84; 0x418eb0 (arg).
2. **Each player's car**: when `[0x4e6834 + 4i]` is set, that object's +0x174 = 2 (not drawn).
   Else, unless the race mode (+0x38) is 6 or bit 11 of +0x44 is clear, the car's +0x14 answers
   whether it is drawn (0: +0x174 = 2). Then +0x174 = 1, +0x228 = 1; in mode 6 with the
   view table's entry `[race + 0x12c + 0x30·[0x4d6e08]]` = 1 the car of `[0x4e67e4]`'s +0x38 is
   the camera's own: its +0x228 = 0 and it is hidden (+0x174 = 2) when `[0x4e67e4]`'s
   +0x14 table says 3 and its +0x20 entry's +0x84 is 0; the same for the car `arg` names. The
   others: their sphere (car + 0x24) against the view through the camera `[this + 0x60]`'s +0x14
   (16 bytes passed by value) by 0x47d340; outside: +0x174 = 2.
3. 0x418f30 (Game HLE); `this + 0xe0` = the camera's +0x1c.
4. **Each other car**: +0x174 = 1, unless bit 1 of `[race + 0x44]` is set or the same sphere
   test fails (+0x174 = 2); +0x228 = 1.
5. 0x470ff0 (`this`): the tasks; the scene and the course are drawn under it (above).
6. Unless `[race + 0x44]` has 0x90: the camera's distance (the device's +0x40 on the camera's
   +8, a float in st0), each car's (+0x2c through the same method) subtracted from it
   (`fsubr`), stored as floats; the cars sorted by a bubble sort on those floats (x87
   `fcomp`, swapped when the first is below the second: the farthest first), then each drawn
   by its +0x80; then `[0x4efee8]`'s +8 when set.
7. 0x4580a0 (`[0x4d6900]`; the objects of `[0x50b128] + 0x2064`, fog off, all of its draws frozen:
   not the sky, which is 0x462f50's task under 0x470ff0, sky.md); 0x452570 (`[0x4d6a40]`, arg: the
   scene list); each car's +0x94 (the object when set); `[0x4efee4]`'s +8 when set.
8. `[0x50b118]`'s +0x108 (0); a float into the argument's slot: `[0x4b0e28] × [0x49ae3c]`
   when bit 2 of `[race + 0x44]` is set, else 0xbd8557a2 (−0.0651); 0x46c210
   (`[0x50b110]`, that float); +0x108 (`[race + 0x30]`); `[0x50b124]`'s +0x14.
9. `pop edi, esi, ebp, ebx`, `add esp, 0x44`, `ret 4`.

## `exe:0x41b290` — `task_draw_callback`

**Computes** ✅ — `(ecx a task)`, plain `ret`. When the task's +0x14 is not zero, it is called
(`call eax`, cdecl) with the task's +0x1c pushed and in ecx; the argument's slot popped back
into ecx. Flags of `test eax, eax` when nothing is called.

## `exe:0x45f1a0` — `scene_relay`

**Computes** ✅ — ecx = `[0x505404]`, eax = its vtable, `jmp [eax + 8]`: the callee returns to
0x45f1a0's caller.

## `exe:0x47c280` — `scene_view_draw`

**Computes** ✅ — `(ecx the scene's owner)`, plain `ret`. `push ecx, esi`. Nothing more when
`[[this + 0x2c]]` is 0 (`pop esi, ecx`). Else `push ebx, edi`; the device `[0x50b114]`'s
+0x90 (begin) and +0x50 (0); the view `v = [[this + 0x2c]]`; its first word kept over the
pushed ecx; `v`'s +0x14 (a value), `v`'s +0x10 (that value), then `this`'s +0x40 with
`[[this + 0x30]]` and that result (the scene drawn: 0x47bed0 for the race); `this`'s +0x3c;
the device's +0x98 (end); `pop edi, ebx, esi, ecx`.

**The shims** (src/hle/exe/raceframe.c): the stack moved as the lifted code moves it
(`rf_push`/`rf_pop` follow esp as each callee leaves it), the registers at each call as the
lifted code sets them, the x87 window by the runtime's push and pop.

**Check**: trace only (src/hle/exe_hle.c `HLE_TRACE_ONLY_VAS`): checking a relay would run
every routine under it lifted (the check's nested calls decline) and 0x418b00's tasks twice.
Proof (2026-11-13): GAMEHLE=1 arcade, champ10_1, SALU traces and shots identical to the fast
baselines (traces/rff_*); the console's bench trace next.
