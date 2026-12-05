# Trace format (version 8)

Written by `src/trace/sr2trace.c`, the same code on both sides (the hook in
the original, the recompiled build). Read by `tests/oracle/compare.py`.

## trace.txt

```
# sr2trace 1 target=original every=1 regions=rng:0x4cdc20:0x4,car0a:*0x4d64bc+0x0:0x440,frame:count:0x4280a0
0 rng=41c67ea6 car0a=- frame=1
1 rng=41c67ea6 car0a=- frame=2
...
2000 rng=7d30fbc0 car0a=953d66fa7f1792df frame=1001
```

- Header: version, side, sampling period, then every region in order
  (`name:addr:len`, `name:*ptr+off:len` for a pointer, `name:count:addr`
  for a call counter, `name:fp:module:addr` for an FP site, and `fpcw,mxcsr`
  last when the scenario has `fpu`).
- One line per step N (every `every` steps), written at the **start** of
  step N, so it is the state after step N−1 and the commands of step N.
- A region of 4 bytes or less prints its little-endian value in hex; a
  longer region prints the 64-bit FNV-1a of its bytes; `-` means a null
  pointer, `?` unreadable memory.
- Counters and FP sites print the number of calls / executions since the
  start, in decimal.
- With `fpu`: `fpcw=<hex>` and `mxcsr=<hex>`, the main thread's x87 control
  word and MXCSR at the start of the step (version 2).
- With `mask` lines (version 4): the header ends with ` masks=<n>:<fnv>`,
  the number of masks and a 64-bit FNV-1a of them (kind, addr, off, len as
  four u32 each), so two traces made with different masks are told apart.
  The masked bytes of a region are zeroed before it is hashed or printed:
  a direct mask (`mask <addr> <len>`) applies to every direct region it
  overlaps, a pointer mask (`mask *<ptr>+<off> <len>`, offsets in the
  object) to every region read through the same pointer `<ptr>`. Masks
  come from the noise map (`tests/oracle/noise.py`, files in
  `tests/oracle/noise/`).

Default regions when a scenario declares none: `rng` (`0x4cdc20`, 4),
`cartab` (`0x4d64bc`, 32), `car0`..`car3` (the four first car objects,
`0x700` bytes each).

## events.txt

`<step> <event>`, in order:

| Event | Meaning |
|---|---|
| `hook installed: …` | scenario, counts, clock mode (original side) |
| `dinput …` | DirectInput objects created (original side) |
| `load <dll> <handle>` / `free <dll>` | the exe's LoadLibraryA / FreeLibrary |
| `key <NAME> down|up` | injected key state change |
| `shot <name>` | screenshot taken (`TIMEOUT` if the runner did not answer) |
| `dump <name> <addr> <len>` | memory written to `dump_<name>_<step>.bin` |
| `call <name> from <ret>` | a `logcalls` function was entered, with its return address |
| `capture <name> <k>: <pages> pages, <changed> changed, <new> new` | version 8: an entry captured (files in `capture/`, tests/emu/l2.py): `capture <name> <addr> <N>`'s k-th, or `capture @<list>`'s (k 0; name `f<addr>` for the exe, `<Module.dll>_<preferred addr>` for a DLL); the pages mapped, those changed since the previous capture, those whose content was new |
| `capture module <Module.dll> at <base>: <n> sites armed` | version 8: a `capture @<list>`'s DLL functions armed where the module was loaded (at every load until captured) |
| `alloc` / `palloc` / `valloc <bytes> at <addr> (step <n>)` | the hook allocated a block (the exe's malloc, the process heap, VirtualAlloc; version 4); the line is stamped one step later |
| `cover 0x<addr>` | the first execution of a `cover` site (version 5); the byte is put back, the site never fires again |
| `substitute 0x<addr> -> <entry>` / `substitute 0x<addr> calls <n>` | a `substitute` line installed (a jmp to sr2sub.dll), and at quit how many calls went through it (version 6); `ERROR substitute …` when it could not be installed. Instrumentation: left out of the comparison like `cover` |
| `substitute list: <n> installed, <m> left real (…), <k> in sr2sub.dll` | `substitute @<file>` (version 7): the entries of the list installed; those under the hook's instruments (an int3 site in their first 5 bytes, the frame gate) stay real |
| `substitute totals: <on> on, <ran> entered from real code, <entries> entries, <calls> calls out to real code` | at quit (version 7): entries switched on, how many of them real code entered and how often, calls from lifted code into real code |
| `mark <text>` | scenario marker |
| `fpu context flags …` | which FPU parts the exception context carries (original side, once) |
| `fpcw <hex> (precision …, rounding …) mxcsr <hex>` | the control word changed (with `fpu`) |
| `fpu thread <tid> cw=<hex> mxcsr=<hex>` | another thread's FPU state, sampled every 1000 steps (with `fpu`) |
| `fpsite <name> armed at <addr> (<module> <addr>)` / `disarmed` | an FP site follows its module |
| `fpsite <name> executions <n> recorded <m>` | at quit: how many executions, how many records |
| `fpmod <id> <file> base <addr>` | at quit (v3): the modules met while scanning stacks, for the `caller_mod` ids of `fp_<name>.bin` |
| `quit` | end of the scenario |
| `ERROR …` | the hook disabled itself (wrong build…) |

`compare.py` ignores the `hook` line and handles, which differ between
sides and runs.

## fp_<name>.bin (version 3)

One 80-byte little-endian record per execution of an FP site (every
execution up to 262 144, then one in 64; `step` says which):

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | step |
| 4 | 2 | x87 control word before the instruction |
| 6 | 1 | kind: 0 x87, 1 SSE |
| 7 | 1 | 1 when the mode changed the result |
| 8 | 4 | MXCSR before |
| 12 | 20 | inputs: x87 ST0, ST1 (10 bytes each, 80-bit); SSE: the source, 16 bytes |
| 32 | 20 | outputs after the instruction: x87 ST0, ST1; SSE: the destination, 16 bytes |
| 52 | 10 | the value the mode wrote (x87: first changed output; SSE: first 10 bytes) |
| 62 | 1 | phase: 1 inside a simulation step (between the gate's call of `0x470fd0` and its return), 0 outside (drawing, input, menus), 2 another thread |
| 63 | 1 | number of callers found (0–3) |
| 64 | 12 | callers: the first three return addresses on the stack (inside an executable section, right after a `call`), at their module's preferred base |
| 76 | 3 | the callers' module ids (`fpmod` events) |
| 79 | 1 | padding |

Version 2 records were 64 bytes (offsets 0–61 the same, no phase or
callers).

Read by `study/tools/x87_compare.py`. Game data: never committed. With FP
sites, the hook also breaks on the four return addresses of the gate's step
calls (`0x42880a`, `0x428825`, `0x42888d`, `0x4288cf`) to know when a step
ends.

## Compatibility

Bump `SR2T_VERSION` when a line changes meaning; `compare.py` warns when
the region lists of two traces differ.
