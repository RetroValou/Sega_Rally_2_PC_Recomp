# Replays: formats and use as the oracle

Marks as in [overview.md](overview.md). Decoder:
[`study/tools/sr2replay.py`](../../study/tools/sr2replay.py).

## What a replay holds 🔶 / ✅

A replay holds **inputs only**: the game re-simulates the race from them 🔶
(recording `0x444860`, playback `0x444a50`, both on the pad object). Five
channels, one value per race step:

| Ch. | Codec | Pad field | Meaning |
|---|---|---|---|
| 0 | type 3 | `+0x54` | steering, s8 −127..127 |
| 1 | type 3 | `+0x55` | brake 0..127 |
| 2 | type 3 | `+0x56` | accelerator 0..127 |
| 3 | type 1 | `+0x44` | button mask |
| 4 | type 1 | `+0x45` | second button mask ❓ bits |

At playback the pad update `0x444340` calls `0x483790` (one replay frame)
instead of reading DirectInput, once per race step ✅ (counters
`pad`/`repread` of the hook advance together; repread trails pad by 29: the
first 29 race steps do not read the replay ❓ countdown?).

Codecs 🔶: container `u32 0, u32 n, n × {u32 type, u32 size}` then the data
(`0x483570` write, `0x483630` read). Type 3: delta runs from 0 (`0xC0 v`
absolute value; `b|0x80, n`: delta `sext6(b)` for n frames; `b`: delta for
one frame), vtable `0x4a1718`, methods `0x483100`/`0x483240`. Type 1:
`(value, count)` pairs, vtable `0x4a16f8`, methods `0x482e10`/`0x482eb0`.

## Files

**Replay block** (`0x44f530` copy, `0x44f6a0` restore) 🔶:
`+0x00` u32 size, `+0x04` 0x30 bytes of race settings (`[0x50b108]+0x100`,
first field = car), `+0x34` 0x9C bytes of game settings (`[0x50b108]+0x5c`),
`+0xD0` container.

**`.SR2`** (user replay, written by `Record.dll`, name `REP_%03d.SR2`): a
0x100-byte header then the block. Header: `0x48` data size, `0x88` 3 lap
times (ms), `0x9C` 3×8 sector times (ms), `0xFC` best lap; `0x00` ❓.
The replay gallery lists the `.SR2` files of the game folder ✅.

**`.REP`** (demos): settings at `+0x10`, container at `+0x40`. 31 files ✅:
19 in `BINDATA/CAR` (one per car), 12 in `BINDATA/ADV` (attract mode).

## The attract mode plays the 12 ADV demos ✅ (2026-10-25)

The attract state machine `0x4013c0` (a virtual method: entry of the vtable
`0x495294`) calls `0x417990(n)` once per cycle. `0x417990` builds
`<name>.rep` from the table at `0x4b0cbc` (pairs: `<course>P0`, `<course>P1`,
two cars on a split screen), loads both through `0x41b720`, copies each
file's 0x30 bytes of race settings to `[0x50b108]+0x100` / `+0x130`, and
starts a `0xe10` (3 600) step object. The state machine then advances `n`
(`this+0x1c`) and wraps after 5; a button (mask `0x40`) ends the attract
mode. Code read on the patched exe (Ghidra, `study/tools/card.py`).

| n | Demo pair (BINDATA/ADV) |
|---|---|
| 0 | DESSS1P0 / P1 |
| 1 | ISLSS2P0 / P1 |
| 2 | MNTSS2P0 / P1 |
| 3 | INDSS1P0 / P1 |
| 4 | SNWSS3P0 / P1 |
| 5 | DESSS2P0 / P1 |

Measured with no input (`tests/oracle/scenarios/study/attract_long.txt`,
lockstep, 32 000 steps, ~28 min under Wine on this PC): the first demo
starts at step 1666 and one starts every **5 235 steps** (1666, 6901,
12136, 17371, 22606, 27841); each runs **3 785 steps** (AdvTelop.dll loaded
for its length), then the SEGA logo and the title screen. Files opened
(`+file`): `ADV\DESSS1P0.rep`, `P1` for the first, `ISLSS2P0/P1` for the
second, as the table says. So one scenario of ~31 700 steps covers all 12
ADV demos. The 19 `BINDATA/CAR/<car>.REP` are not loaded by the attract
mode.

## CAR PROFILES plays the CAR demos ✅ (2026-10-26)

Mode select's 9th entry, CAR PROFILES, loads `mselect.dll` (a SELECT CAR
carousel with each car's data; RIGHT turns it). RETURN on a car plays its
demo: Wine's `+file` log of `tests/oracle/scenarios/study/
menu_carprofiles.txt` shows `CreateFileW …\BINDATA\CAR\COROLLA.REP`
for the first car, and the replay reader `0x483790` runs once per step
from step ~1905. The demo ends by itself: COROLLA's after 4 890 reads (its
file holds 7 435 frames, `study/tools/sr2replay.py`), and mselect.dll is
loaded again at step 6805, with or without ESCAPE pressed at 6500. How the
name is built was not found statically (no `.rep` string in mselect.dll,
none in the exe's BINDATA name table `0x4cef48`): measured, not read.
Every carousel position ✅ (2026-10-26, `+file`, one short run per
position, `traces/carpos_all`): with the full-unlock save
(study/test-saves.md) the carousel holds the 19 cars, and position k
plays one `BINDATA/CAR` file each, all 19 covered; position 19 is COROLLA
again (it wraps):

| k | demo | k | demo | k | demo | k | demo |
|---|---|---|---|---|---|---|---|
| 0 | COROLLA | 5 | IMP_WRX | 10 | DELTA | 15 | ALPINE |
| 1 | CELICA | 6 | LANEVO6 | 11 | DELTA16V | 16 | PGT306 |
| 2 | ST185 | 7 | LANEVO4 | 12 | RALLY0 | 17 | PGT106 |
| 3 | ESCORT | 8 | LANEVO3 | 13 | FIAT | 18 | PGT2050 |
| 4 | IMP_99 | 9 | STRATOS0 | 14 | MEGANE | | |

With the install's save the same carousel holds 7 of them (the locked
cars are left out, the order kept). RIGHT presses 80 steps apart are all
taken (40 apart lose some while the carousel turns). One scenario per
car: `tests/oracle/scenarios/car/<car>.txt`.

Baselines ✅ (2026-10-28, `traces/car_oracle/<car>/{1,2}`): each scenario
ends 1 000 steps after the demo's end screenshot, 8 351–9 791 steps.
Two runs per car identical (trace, 43–79 events, 5 shots), 726–1 555 s a
run, 8 in parallel (38 runs, ~1 h 30). In every run the demo ends by
itself: the replay reader stops (2 790–4 890 reads) and mselect.dll is
loaded again (steps 4 895–7 675). `tests/oracle/expected/<car>.toml`.
Natively (`run.py --target recomp`, `traces/car_native`) all 19 match
their baseline, ~4 s each: replay gate 3's CAR half holds for the native
build (state only; no picture yet). With every module substituted
under Wine (`tests/oracle/subst.py --list traces/m2b_all2.list`,
`traces/m2_car`) all 19 equal their baseline too: the CAR half of gate 3
is met.

That scenario is `tests/oracle/scenarios/attract.txt` (31 700 steps, a
shot 2 000 steps into each demo), with a baseline ✅ (2026-10-25,
`tests/oracle/expected/attract.toml`): two runs identical (trace, 56
events, 6 shots), the six demo loads at the steps above; 36–45 min a run
beside other runs, ~28 min alone. Replay gate 3's ADV half (rules.md #25)
compares against it. ✅ Met natively 2026-11-02 (`traces/rg_attract`): trace equal over
31 701 steps (RNG, cars 0-3), the six demos start at the steps above, AdvTelop.dll
unloaded six times.

## The reference replay: SALU.SR2 ✅

The owner's recording (game data: kept in `games/Replays/`, never
committed). Proof: verify_facts.

| | |
|---|---|
| Course, car | MUDDY SS1, car 28 (IMPREZA 99), time attack |
| Frames | 10 335 on all 5 channels |
| Laps | 59 892 / 54 509 / 55 326 ms, best 54 509 |
| Sectors | 3 × 8, each group sums to its lap |
| Recorded | under Proton (53-bit x87) |

Played by `tests/oracle/scenarios/replay_salu.txt` through MODE SELECT →
REPLAY GALLERY → REPLAY, in lockstep (2026-10-24, `traces/lap3`):

| Step | Event |
|---|---|
| 1331 | the race is set up (best lap of the course shown: 62 305) |
| 1517 | race clock starts: lap slot `0x5b2274` +16/17 ms per step |
| 5110 | lap 1 frozen at **59 892** = header ✅ |
| (not traced) | lap 2: **54 509** = header ✅ (dump at step 12100) |
| 11698 | the HUD lap-3 timer `0x5b227c` stops at 55 299 (it is not the lap time) |
| 11700 | the finish: race time `0x4d690c[0]` = **169 727** (last step +10 ms, interpolated crossing), so lap 3 = 169 727 − 59 892 − 54 509 = **55 326** = header ✅; the finish code copies the car's sectors to `0x4fda28`: 24/24 = header ✅; the 10 335 replay frames are consumed at the same step |
| end screen | BEST LAP 0'54"509, TOTAL 2'49"727 ✅ (screenshot) |

All the times are **measured by the simulation** ✅ (2026-10-24,
`tests/oracle/scenarios/study/salu_times.txt`):

- `0x4d690c[i]`, the race time, is written every race step by `0x41bc1f`
  from `car->0x4426f0()` (10 365 writes, steps 1336–11700).
- Each car keeps its sector times at `car+0x7b0` (5 laps × 8 u32, ms),
  counted up live (+16/17 ms per step) and frozen at each checkpoint: lap 1
  sector 1 = 5 886 at step 1870, lap 1 sector 8 = 4 655 at 5110 (end of lap
  1), lap 2 sector 1 = 3 053 at 5293, lap 3 sector 1 = 2 968 at 8559, lap 3
  sector 8 = 4 661 at 11700.
- At the finish, `0x41e611`–`0x41e66a` copies them to `0x4fda28` (3 × 8
  contiguous for 3 laps) and the best lap's 8 to `0x4fda08`. A lap time is
  the sum of its 8 sectors; the replay writer (`0x445026`, `0x44505d`) fills
  the header's `+0x88`, `+0x9c`, `+0xfc` from `0x4fda28` the same way.
- Times that are not whole 1/60 s steps (59 892) come from an interpolated
  crossing inside a step 🔶 (seen on the last increments: +9, +10 ms).

Gate 1 is automatic: `tests/oracle/gate_salu.py` on a `replay_salu.txt`
run (it reads the `.data` dump of step 12100).

## Use for verification (rules.md #25)

1. Times: replay `.SR2` and compare the 24 times with the header.
2. State trace: the hook traces RNG and car state every step; the first
   diverging step is reported.
3. The 31 demos: each completes, trace equal to the oracle's baseline.
4. Coverage: replays with the fallback table active (unknown indirect
   targets logged).
