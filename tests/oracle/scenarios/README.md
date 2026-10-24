# Scenarios

One file = one deterministic run. Time is the **step number** (simulation
steps made by the frame gate, from 0), never seconds. Parsed by
`src/trace/sr2trace.c` (both sides) and, for `#!` lines, by
`tests/oracle/run.py`.

```
# comment                              anything after # is ignored
#!put <source> <name>                  run.py copies <source> (repo-relative or absolute)
                                       into the game folder before the run
clock lockstep|real                    lockstep (default): one step per drawn frame
speed <N>                              clock real only: wall clock N times faster
every <N>                              trace one step in N (default 1)
trace <name> <addr> <len>              hash (or value if len <= 4) of memory, every traced step
trace <name> *<addr>+<off> <len>       same, through the pointer stored at addr
count <name> <addr>                    number of calls of a function, in every trace line
logcalls <name> <addr> <from> <to>     count, and log each call between two steps with its caller
fpu                                    x87 control word and MXCSR in every trace line (v2)
fpcw <word>                            load this x87 control word at the start of every step (v2)
fpsite <name> <module> <addr> <mode> [<arg>] [st0|st1|st01]
                                       one FP instruction (module "exe" or a DLL name, address at
                                       its preferred base): counted, inputs/outputs recorded in
                                       fp_<name>.bin; mode log | round53 | round24 | ulp53 N |
                                       ulp24 N | rel X changes the given outputs (default st0) (v2)
fpsse <name> <module> <addr> <xmm dst> <xmmN|reg+disp> log|exact
                                       an SSE estimate (rcpss, rsqrtps...); exact = replaced by
                                       the correctly rounded 1/x or 1/sqrt(x) (v2)

<step> tap <KEY> [<steps>]             press for <steps> steps (default 4)
<step> down <KEY>  |  <step> up <KEY>  hold / release
<step> shot <name>                     screenshot shots/<name>.png
<step> dump <name> <addr> <len>        memory to dump_<name>_<step>.bin
<step> dump <name> *<addr>+<off> <len>
<step> mark <text>                     a marker in events.txt
<step> quit                            end the run
```

Keys: `RETURN ESCAPE UP DOWN LEFT RIGHT SPACE TAB BACK LSHIFT RSHIFT
LCONTROL RCONTROL LMENU A–Z 0–9 F1–F10 NUMPADENTER`, or a DIK scancode
`0x..`. Addresses are those of the original exe (European P3).

Committed scenarios:

| File | What | Steps |
|---|---|---|
| `probe.txt` | boot, logos, title, attract demo; screenshots every 300 steps | 2 400 |
| `replay_salu.txt` | MODE SELECT → REPLAY GALLERY → SALU.SR2, the whole replay | 12 110 |
| `salu_times.txt` | study Q2: the time variables of SALU per step, and the instructions that write them | 12 110 |
| `salu_pacing_1x.txt`, `salu_pacing_4x.txt` | study Q3: SALU on the wall clock at 1x / 4x, car position and velocity per step | 12 110 |

Screen timings for writing new ones: `docs/game/overview.md` (start-up
sequence). The first menu answers RETURN from step ~700.
