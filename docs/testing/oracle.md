# The oracle: running and comparing the patched game and the recompiled game

The patched game (the recompilation target, `games/Raw_Comparison/`) runs headless under a pinned Wine, driven by a scenario;
the recompiled build will run the same scenario; both write the same trace;
`compare.py` reports the first step where they differ. Everything is
scriptable, so an agent can run, observe and compare without a human.

## Setup (once)

```bash
./scripts/setup.py            # tools into extern/, then games/ISO -> games/Raw_Comparison
./scripts/setup.py --check    # what is installed
```

Needs the two disc images in `games/ISO/` (disc 1: `.iso`, `.cue/.bin` or
`data1.cab`; disc 2: `.cue/.bin` with its audio tracks). System packages:
`Xvfb`, ImageMagick (`import`, `compare`, `identify`), `ffmpeg` (videos),
`i686-w64-mingw32-gcc` (the hook), `make`. Wine itself is **not** a system
package: `setup.py` installs a pinned portable build (Kron4ek Wine 10.0,
wow64: no 32-bit system library needed) into `extern/wine/`, and the
prefix into `extern/wine-prefix/` (audio disabled; winebus's hidraw, evdev and SDL off, so no pad of the host reaches a run: the target's xinput patch would read it, 2026-11-01).

## What is where

| Path | Role |
|---|---|
| `games/ISO/` | the user's discs, read-only |
| `games/Raw_Comparison/` | the patched game, the recompilation target, built by `scripts/patch_game.py` with only the patches of `manifest/raw-comparison.toml`, plus the test hook `MUSASHI/dinput.dll`. `.pristine/` holds the files the game writes. Runs never write this folder |
| `build/slots/slot<k>/` | one run's place (run.py): `game/` mirrors `Raw_Comparison` with a symbolic link per file, the mutable files copied from `.pristine/`, the hook (and the recorder) copied into `MUSASHI/`; `prefix/` a copy of `extern/wine-prefix/`. Rebuilt at every run |
| `games/Replays/` | replays used by scenarios (e.g. `SALU.SR2`), game data, never committed |
| `tests/oracle/hook/` | the hook: a proxy `dinput.dll` (C, mingw i686) |
| `src/trace/` | scenario parser + trace writer, shared by the hook and the recompiled build |
| `tests/oracle/run.py` | runs one scenario on `--target original` (default) or `--target recomp` |
| `tests/oracle/compare.py` | compares two run folders |
| `tests/oracle/baseline.py` | writes / checks the committed hashes of a run (`tests/oracle/expected/`); a native run (`run.json` target `recomp`) is checked on the state only (last step, trace, regions, per-step checkpoints, exe, scenario, masks): its events are worded by the native harness, it has no picture yet, no hook, no Wine |
| `tests/oracle/replay_metrics.py` | how far a run is from a reference run: first differing step, replay completed or not, position and speed gaps over time (when the scenario traces `pos_*`/`vel_*`), sector and lap gaps against the `.SR2` header; the portable mode's measure (design D10). Unit-tested on synthetic traces (`tests/unit/test_replay_metrics.py`) |
| `tests/oracle/scenarios/` | committed scenarios ([syntax](../../tests/oracle/scenarios/README.md)) |
| `traces/` | run output, ignored |

## Running

```bash
tests/oracle/run.py tests/oracle/scenarios/probe.txt          # ~35 s
tests/oracle/run.py tests/oracle/scenarios/replay_salu.txt    # full SALU replay
tests/oracle/run.py <scenario> --video                        # + video.mp4
tests/oracle/run.py <scenario> --winedebug +ddraw,+dsound     # Wine channels into wine.log
tests/oracle/compare.py traces/probe/<run A> traces/probe/<run B>
```

**Recording a player** (`--record NAME`, 2026-10-26): the game opens in a
640x480 Wine virtual desktop on the current `DISPLAY`; a person plays;
the hook samples the real keyboard once per step, the game sees that
sample for the whole step, and every change is written as `<step>
down|up 0x<scancode>`; the steps are paced at 60 per second of real time
(the game still sees the virtual clock). At the end
`traces/record/NAME/NAME.txt` is a scenario: the base's settings and
includes (default `scenarios/record_base.txt`, with the noise masks), the
keys, `quit`. Copied to `tests/oracle/scenarios/`, it replays the run
headless. Checked: a scripted TIME ATTACK race "played" through record
mode gives back its 20 key changes at the same steps; the replay of the
recording equals a plain run of the script (trace, events, 3/3 shots),
and the recorded run itself equals it with the masks. The recorded run is
not a reference: its replay, under the oracle, is.

A run folder contains `trace.txt` (one line per step), `events.txt` (keys,
DLL loads, shots, dumps, call logs, errors, by step), `shots/*.png`, `wine.log`, `dump_*.bin`, and `run.json` (versions, hashes, end reason,
duration, last step, pixel hash of each shot). Exit status 0 = the scenario
reached `quit` without error. A run that stalls (`--stall` seconds, 300 by
default, with neither a step traced nor an event written) also gets
`stall.txt`: winedbg's backtrace of every thread of the game, taken before
it is killed (2026-10-26; the hook's frames show as `dinput`).

Runs need no supervision (2026-10-25):

- **In parallel** (2026-10-25). A run takes the first free slot of
  `--slots` (default `$SR2_SLOTS` or 4; a lock per slot,
  `build/slots/slot<k>.lock`) and rebuilds it: a link mirror of the game
  and a copy of the Wine prefix, its own Xvfb display and its own
  wineserver. When every slot is busy it waits, so runs can be started
  from several shells or all at once (qualify.py, cover.py, noise.py do).
  Measured, probe (2 400 steps) on this PC (12 threads): 63 s alone (55–57
  s before slots: ~6 s to build the slot); 4 at once 112 s, 6 at once
  153 s (~2.3× the throughput of one at a time). `LP_NUM_THREADS=3` gave
  nothing (112 s). Every run, alone or in parallel, equal to the probe
  baseline (only `made_with.hook_md5` differs, the hook not yet
  re-qualified): the game's path and the prefix's path changing did not
  move anything the masked trace sees.
- **The same environment in every run** (2026-10-25). The game's
  environment changes its heap layout, and the attract's demo 4 depends on
  it (docs/issues.md). `run.py` builds it from nothing (HOME, a fixed
  PATH, LANG, the Wine and hook variables, every optional one present with
  a neutral value), puts the scenario (`scenario.txt`, includes made
  absolute), the substitution list (`sub.list`) and the game's output
  folder (`out/`, moved to `--out` at the end) at fixed paths of the slot,
  and gives slot k the display `:9k`. `run.json` records `env_sha256`.
  A variable added on purpose goes through `run.py --env NAME=VALUE`
  (`env_extra` in `run.json`): noise.py's `heapE` variant uses it.
- **Early stop.** `--early-stop [BASELINE]` ends the run at the first step
  whose masked trace line differs from `expected/<BASELINE>.steps`
  (written by `baseline.py write`); `run.json` `"end": "diverged at step N"`.
- **Stopping.** `tests/oracle/run.py --stop` sends SIGTERM to every run
  in progress; each, like a closed terminal (SIGHUP) or Ctrl-C, ends the
  run cleanly: game, wineserver, Xvfb and ffmpeg stopped, `run.json` written
  with `"end": "stopped (…)"`. Never `pkill` by pattern: the command lines
  of the shells that started the run match too.
- **End reasons** in `run.json`: `quit` (the scenario's quit was reached:
  the only complete run), `stalled` (no new step or screenshot for
  `--stall` seconds, default 300: a hung or crashed game), `timeout`
  (`--timeout`, default 2 h, a last resort), `exit` (the game ended by
  itself, e.g. a crash: Wine's debugger is disabled so it cannot wait), or
  `stopped`. Tools that read runs check `"end" == "quit"`.
- **Clean starts.** The output folder's files of an earlier run are removed
  first; a wineserver left by a killed run is stopped; the hook and the
  recorder are replaced by rename, so a game still running keeps its copy.
- The hook flushes `trace.txt` at every step (a crash keeps every finished
  step), waits up to 60 s for a screenshot, and puts a breakpoint's byte
  back for good, with an `ERROR` event, rather than crash the game when it
  runs out of re-arm slots (64 threads).

## How the hook works

`MUSASHI/dinput.dll` is loaded instead of Wine's (`WINEDLLOVERRIDES=dinput=n,b`;
COM loads MGInput with its own folder as search path). Without `SR2H_OUT`
in the environment it is a plain pass-through. Otherwise, in memory only:

- **step clock**: an `int3` on `0x470fd0` and a vectored exception handler
  count the calls made by the frame gate (return address in
  `0x4287f0`–`0x428912`). Nested calls by the race code are counted apart.
  The displaced byte is read at run time, so the source holds no game byte;
- **clock**: the exe's `QueryPerformanceCounter` and `timeGetTime` (patched
  in its import table) return a virtual clock. In **lockstep** (default)
  it advances one tick per read, and at each drawn frame (`int3` on
  `0x4280a0`) one frame budget less a tick past its last read: the gate
  never catches up and its spin ends after a read or two, one step per
  drawn frame. (Until 2026-11-01 frame k started at k budgets: the gate's
  strict comparison made each frame two ticks later, its spin grew two
  reads a frame, attract ~500 million hooked reads.) `GetTickCount` has its
  own lockstep clock (a millisecond per read), and the `Sleep` the target's
  `loadhold` patch finds through `GetProcAddress` yields on the game's
  thread instead of sleeping. In `clock real` it is the wall clock,
  optionally `speed N` times faster;
- **keys**: OR-ed into the 256-byte keyboard state returned by
  `IDirectInputDevice::GetDeviceState`, and posted as `WM_KEYDOWN`/`WM_KEYUP`
  to the game window (`0x5088ac`);
- **screenshots**: the hook writes `shot.req` and waits; `run.py` grabs the
  Xvfb screen and deletes the file; the game resumes. The picture is the
  last presented frame before that step;
- **trace, dumps, counters, call logs**: `src/trace/sr2trace.c`;
- **DLL loads**: the exe's `LoadLibraryA`/`FreeLibrary` are logged.

The hook checks the exe's link timestamp (`0x380e75fb`) and disables itself
on another build.

## Measured properties ✅ (2026-10-24)

| Property | Result |
|---|---|
| Two runs of `probe.txt` (boot, logos, title, attract demo; 2 400 steps) | identical trace, events and 7 screenshots |
| `probe.txt` on a `Raw_Comparison` rebuilt from the ISOs | identical to the runs before the rebuild |
| Two lockstep runs of the SALU replay, 6 000 steps | identical trace (RNG, car), events, screenshot |
| SALU replay, wall clock 1x vs 4x | menus identical; RNG diverges at step 2072, car at 2073: pacing changes the state → lockstep |
| Same, current target, whole replay (204 s / 101 s) | car position, velocity, wheels and all times identical on 12 110 steps; RNG, draw flag `+0x248` and other car fields differ: pacing does not reach the physics |
| **Re-qualification after removing `frametrace`** (exe `450e5481…`, hook `bedf853f…`, rules.md #20) | 3 runs of `probe.txt` (2 400 steps, 46–48 s each) identical; 3 runs of `replay_salu.txt` (12 110 steps, 483 / 461 / 463 s) identical: trace, 38 events, 5 screenshots, and the 1.1 MB `.data` dump at step 12100 byte for byte. Baselines: `tests/oracle/expected/` |
| **Re-qualification with the noise masks** (2026-10-25, exe `450e5481…`, hook `7ee32bf1…`, trace format 4, 1 160 masks) | 3 runs of `probe.txt` (49–51 s) identical; 3 runs of `replay_salu.txt` (459–471 s) identical: trace, 39 events, 5 screenshots; gate 1 met on each. Against the previous baselines only the masked regions' hashes changed (car, cartab); `rng`, events and screenshots equal. Baselines rewritten |
| Same after the code review (hook `22fb3871…`: an uninitialised error string, regions above 16 KB refused) | 3 probe, 3 SALU identical, gate 1 met; against the previous baselines only `hook_md5` differs. Baselines rewritten |
| **Re-qualification after the record and capture changes** (2026-10-26, hook `db6ec895…`, trace format 8; 12 runs on 8 slots at once, 53 min) | 3 probe (184–193 s), 3 SALU (1 766–1 913 s, slower with 8 games on the CPU) identical, gate 1 met on each; menus and attract against their baselines: only `hook_md5` differs, rewritten; arcade and champ10_1 (recorded by the owner): two runs each identical, first baselines (16 418 and 24 374 steps) |
| **Re-qualification with the noise map over whole races** (2026-10-27, hook `340b362e…`, 688 car + 1 834 data masks; 14 runs on 8 slots, ~75 min, the PC kept awake) | 3 probe, 3 SALU identical, gate 1 met on each; menus, arcade, champ10_1, attract two runs each identical; against the previous runs RNG on every step, events and screenshots identical on all six; the six baselines rewritten (the masks change the trace hashes, so qualify.py refuses on purpose) |
| Speed | lockstep with llvmpipe: ~25 steps/s in a race (~0.4× real time), faster in menus |

## Noise map ✅ (2026-10-25)

The bytes of the traced memory that cannot match between two runs that
should agree are masked (`mask` lines, trace format v4) before hashing.
`tests/oracle/noise.py run` plays a scenario in seven variants, each
dumping `.data`..`MGAMEMAT` (`0x4a8000`–`0x63a000`) and the car objects
(0x800 bytes through the car table `0x4d64bc`) at the same steps:

| Variant | Change | Class of a dword it moves |
|---|---|---|
| base1, base2 | none | run |
| hook | counters on 7 hot functions (more breakpoint exceptions) | hook |
| heapA, heapB | the exe's malloc `0x489245` called at step 1 and leaked (40 + 70 000, 1 000 + 300 000 bytes) | heap |
| heapP | process heap (3 000, 200 000) and VirtualAlloc (4 MB) | heap |
| heapE | ~480 KB environment: moves what is allocated before step 1 | heap |

`noise.py analyse --write` writes the dwords that differ, by class, to
`tests/oracle/noise/exe_data.txt` and `car.txt`; `probe.txt` and
`replay_salu.txt` include both. Made from `probe` (dumps at 1000, 1800,
2300) and `replay_salu` (3000, 6000, 9000):

| Region | run | hook | heap |
|---|---|---|---|
| `.data`..`MGAMEMAT` | 6 ranges (`0x4d6e18` 12 bytes, `0x505084` 8, `0x50b114` 8, `0x50b124`, `0x556abc`, `0x556c50`; not every pair of runs) | `0x5a11b8` | 985 ranges |
| car object | — | `+0x6f8` (question #13) | 20 ranges, `+0x4` … `+0x7ac` |

Since 2026-10-27 the map also holds dumps late in the race (arcade,
champ10_1, attract: up to step 31 000; `traces/noise2`): 688 car and
1 834 data masks. A map must fit `SR2T_MAX_MASKS` (8 192, minus 256 for
a scenario's own): beyond it the hook writes `out/hook_error.txt` and the
game runs on with no trace; `noise.py analyse` refuses to write it.

Car masks are written for the 8 car slots `0x4d64bc`–`0x4d64d8`.
A replay has only car0 (car1..3 are null).

Check: the seven variants rerun with the masks give a state trace equal
to base1's in every variant, on probe (2 400 steps) and on SALU (9 010
steps); unmasked, the heap variants diverge at the first traced pointer
(probe step 1669, SALU 1335). Seven SALU variants take ~6 min each under
Wine on this PC (330–360 s, lockstep). A run ending on `timeout` instead
of `quit` (`run.json` `"end"`) is incomplete and must not be analysed.

### Guards: never compare heap noise (2026-10-26)

A trace without the masks, or two runs whose game environment differs,
shows heap pointers as differences: a race "diverged at step 2755" twice
on 2026-10-26 for that alone (a test scenario without the includes; the
car's 6 differing dwords were all heap pointers, the physics bit for bit
equal). So the tools refuse or say it first:

- `run.py` refuses a scenario that compares heap-dependent memory without
  masks (no `mask` line in it or its includes, and the hook's default
  regions or more than 4 bytes traced through a pointer); `--no-masks`
  accepts it on purpose (`noise.py`, which measures the noise). Every
  committed scenario has them, study ones included.
- `run.json` records `env_sha256`, `env_layout` (names and value lengths)
  and `masked`. `compare.py` prints `WARNING: ENVIRONMENT DIFFERS (names)`
  or `RAN WITHOUT NOISE MASKS` before anything else; `baseline.py` keeps
  `env_sha256` in a baseline's `made_with` and warns when a run's differs;
  `subst.py` fails such a run as "not comparable".

Why the environment: the game's C runtime copies the environment to the
heap at start-up, before the hook exists, so its size moves every later
allocation (docs/issues.md). Patching the game to fix the heap was
considered and set aside (owner and agent, 2026-10-26): the patch would
become part of the recompilation target (rules.md #18), and in a race
only pointers move; the one known case where the content moves (the
attract's demo 4) is a behaviour of the game the recompilation keeps.

## Replay gates

`replay_salu.txt` plays SALU.SR2 from the gallery (MODE SELECT → 7th entry
→ REPLAY): 12 110 steps, 461–483 s in lockstep.

```bash
tests/oracle/gate_salu.py traces/replay_salu/<run>     # gate 1: exit 0 = met
tests/oracle/baseline.py check traces/replay_salu/<run> # gate 2 against the oracle's own baseline
```

Gate 1 ✅ (2026-10-24, 3 runs): the 24 sectors at `0x4fda28` (dump of step
12100) equal the header, and so do the 3 laps (sums of 8 sectors: 59 892,
54 509, 55 326 ms) and the best lap. The times are measured by the
simulation, not copied from the file ([../game/replays.md](../game/replays.md)).
The check fails on a 1 ms change of one sector (tested).

## The recompiled side

`run.py --target recomp` runs `build/linux/sr2` with the working directory
in `games/Raw_Comparison` and `SR2H_OUT` / `SR2H_SCENARIO` as Unix paths.
The recompiled build must:

1. link `src/trace/sr2trace.c` and call `sr2t_step()` at the start of every
   step **made by its frame gate** (the recompiled `0x4287f0`), and count the
   scenario's `count`/`logcalls` functions through its function table;
2. read guest memory for the trace through the runtime memory bus
   (`sr2t_read_fn`), at the original addresses;
3. run its main loop in lockstep in this mode (one step per drawn frame);
4. inject the scenario's keys where `GetDeviceState` and `WM_KEYDOWN` are
   reimplemented (`src/dx6/`, `src/win32/`);
5. handle `shot.req` the same way (write, wait for deletion).

Then `compare.py traces/<s>/<original run> traces/<s>/<recomp run>` gives
the first diverging step.
