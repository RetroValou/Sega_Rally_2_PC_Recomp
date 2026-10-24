# Trace format (version 1)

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
  for a call counter).
- One line per step N (every `every` steps), written at the **start** of
  step N, so it is the state after step N−1 and the commands of step N.
- A region of 4 bytes or less prints its little-endian value in hex; a
  longer region prints the 64-bit FNV-1a of its bytes; `-` means a null
  pointer, `?` unreadable memory.
- Counters print the number of calls since the start, in decimal.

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
| `mark <text>` | scenario marker |
| `quit` | end of the scenario |
| `ERROR …` | the hook disabled itself (wrong build…) |

`compare.py` ignores the `hook` line and handles, which differ between
sides and runs.

## Compatibility

Bump `SR2T_VERSION` when a line changes meaning; `compare.py` warns when
the region lists of two traces differ.
