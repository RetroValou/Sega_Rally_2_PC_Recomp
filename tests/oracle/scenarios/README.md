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
mask <addr> <len>                      leave these bytes out of every region (zeroed before hashing) (v4)
mask *<addr>+<off> <len>               same, offsets in the object read through the pointer at addr (v4)
include <file>                         read another scenario file here, relative to this one
                                       (shared masks: include ../noise/car.txt); its #!put lines
                                       are ignored (v4)
count <name> <addr>                    number of calls of a function, in every trace line
cover <addr>                           one-shot breakpoint: its first execution is the event
                                       "cover <addr>" (which candidate functions run) (v5)
substitute <addr>                      the function at <addr> runs lifted by pcrecomp instead of the
                                       original (v6, recomp-tests.md level 3): run.py builds
                                       sr2sub.dll (tests/oracle/sub), the hook jumps to it
substitute @<file>                     every address of <file> (one per line, # comments; relative
                                       to the scenario) runs lifted: the DLL of the whole exe,
                                       the list passed to it at run time (v7)
logcalls <name> <addr> <from> <to>     count, and log each call between two steps with its caller
capture <name> <addr> <N>              count, and capture the first N entries (registers, every readable
                                       page, the modules) into capture/ for the level-2 test
                                       (tests/emu/l2.py) (v8)
capture @<file>                        the first entry of each function listed (relative to the scenario;
                                       `0x<addr>` for the exe, `<Module.dll> 0x<preferred addr>` for a
                                       DLL, armed where it is loaded) (v8)
fpu                                    x87 control word and MXCSR in every trace line (v2)
fpcw <word>                            load this x87 control word at the start of every step (v2)
fpsite <name> <module> <addr> <mode> [<arg>] [st0|st1|st01]
                                       one FP instruction (module "exe" or a DLL name, address at
                                       its preferred base): counted, inputs/outputs recorded in
                                       fp_<name>.bin; mode log | round53 | round24 | ulp53 N |
                                       ulp24 N | rel X changes the given outputs (default st0) (v2)
fpsse <name> <module> <addr> <xmm dst> <xmmN|reg+disp> log|exact|rel [X]
                                       an SSE estimate (rcpss, rsqrtps...); exact = replaced by
                                       the correctly rounded 1/x or 1/sqrt(x) (v2); rel X =
                                       every lane times (1 + X) (v3)

<step> tap <KEY> [<steps>]             press for <steps> steps (default 4)
<step> down <KEY>  |  <step> up <KEY>  hold / release
<step> shot <name>                     screenshot shots/<name>.png
<step> dump <name> <addr> <len>        memory to dump_<name>_<step>.bin
<step> dump <name> *<addr>+<off> <len>
<step> mark <text>                     a marker in events.txt
<step> alloc <bytes>                   the exe's own malloc, block leaked: moves every later
                                       allocation (noise map) (v4)
<step> palloc <bytes>                  same from the process heap; valloc: fresh pages (v4)
<step> quit                            end the run
```

Keys: `RETURN ESCAPE UP DOWN LEFT RIGHT SPACE TAB BACK LSHIFT RSHIFT
LCONTROL RCONTROL LMENU A–Z 0–9 F1–F10 NUMPADENTER`, or a DIK scancode
`0x..`. Addresses are those of the original exe (European P3).

Committed scenarios. At the top: the product's scenarios, with baselines in
`tests/oracle/expected/`. Under `study/`: the scenarios of study questions
(no baseline; they answer a question once and are kept to reproduce it).

| File | What | Steps |
|---|---|---|
| `probe.txt` | boot, logos, title, attract demo; screenshots every 300 steps | 2 400 |
| `replay_salu.txt` | MODE SELECT → REPLAY GALLERY → SALU.SR2, the whole replay | 12 110 |
| `attract.txt` | the attract mode with no input: the 12 ADV demos | 31 700 |
| `arcade_v2.txt` | recorded by the owner (2026-11-14): MODE SELECT → OPTIONS, then ARCADE through its four stages to the last one's finish (v1 `arcade.txt` stops before it), records' name entry, EXIT; screenshots every 3 000 steps | 23 917 |
| `menus.txt` | MODE SELECT → RECORDS (record.dll), OPTIONS (Options.dll), CAR SETTINGS (mselect.dll), each and back | 4 900 |
| `study/menu_carprofiles.txt` | study Q17: CAR PROFILES, the first car's demo (BINDATA/CAR/COROLLA.REP) | 3 100 |
| `study/carprofiles_all.txt` | study Q17: every position of the CAR PROFILES carousel, with `--winedebug +file` | 137 400 |
| `study/x87/*.txt` | the floating-point study (docs/game/x87.md), generated by `study/tools/x87_scenarios.py` | 2 400 / 12 110 |
| `study/salu_times.txt` | study Q2: the time variables of SALU per step, and the instructions that write them | 12 110 |
| `study/salu_pacing_1x.txt`, `study/salu_pacing_4x.txt` | study Q3: SALU on the wall clock at 1x / 4x, car position and velocity per step | 12 110 |

Screen timings for writing new ones: `docs/game/overview.md` (start-up
sequence). The first menu answers RETURN from step ~700. MODE SELECT's
entries, top to bottom: ARCADE, 10YEAR CHAMPIONSHIP, TIME ATTACK, 2PLAYER
BATTLE, MULTI-PLAYER (network: M7), RECORDS, REPLAY GALLERY, CAR SETTINGS,
CAR PROFILES, OPTIONS, EXIT; DOWN every 20 steps moves the cursor; RECORDS
loads record.dll, OPTIONS Options.dll, the race modes, CAR SETTINGS and
CAR PROFILES mselect.dll (~100 steps after RETURN); ESCAPE goes back.
