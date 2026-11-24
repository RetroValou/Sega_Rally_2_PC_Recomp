# The frame gate, and its smooth pacing (exe)

What the routine computes ([how to read these pages](../README.md)). Written in C on the
owner's request (2026-11-13: « rewrite it before improving it, behind a build flag of its own,
on by default »): `src/hle/exe/gate.c`, build flag `SR2_GATE` (`GATE=1`, the default, in
platform/linux and platform/vita's Makefiles). Not one of the Game HLE routines (rules.md
« Frame gate in C »): it is in every build, and it is the game's pacing, not a hot spot. Read
on the patched exe, 2026-11-13 (its bytes are stock: docs/game/patcher.md); the frame loop
around it: docs/game/runtime.md « Frame loop ».

## `exe:0x4287f0` — `frame_gate`

**Computes** ✅ — `(ecx the gate's object)`, plain `ret`. The object: +0 the scene root a step
updates, +0xc the input device, +0x1c the clock at the last frame's end, +0x24 one step's
budget (1/60 s in clock ticks). `push ebx, esi, edi`; esi the object, ebx the frame's steps
(1 at the start).
1. **The step and the present.** Outside a race (`[0x4d6a3c]` 0): one step (0x470fd0, ecx
   `[esi]`). In a race: the step unless paused `[0x4d6a6c]` or in the debug view `[0x5a2660]`;
   then, unless `[0x4e68fc]`, the device `[0x50b118]`'s +0x80 then +0x88 (each `push` of the
   device, stdcall).
2. **The catch-up**, in a race, not paused nor in the debug view: edi = `[0x4b2354]` (steps a
   frame: 1, or 2 in the 30 Hz setting; 0 skips the catch-up and the wait, to 4). When
   `[0x4d6930]` (catch-up allowed): `dec edi`; one more step when `[0x4eaca8]` (the network:
   this machine behind), then that flag cleared. Then a loop: while edi ≥ 1 (signed) a step is
   owed without looking at the clock; else the clock (0x4287a0) minus +0x1c, against
   ebx × +0x24 (`imul`): not above, the loop ends. Then ebx = 5 or `[0x4d6930]` 0 ends it; else
   the input device's +8 (ecx +0xc), `dec edi`, `inc ebx`, and a step.
3. **The wait**, when `[0x4b2354]` ≠ 0: the clock read until clock − +0x1c > ebx × +0x24
   (the first read compared after `sub`, then a loop of reads, edx the product).
4. **The end**: the clock read (ecx esi), stored in +0x1c; `pop edi, esi, ebx`.

Registers at the return as the lifted code leaves them: eax the last read, ecx/edx as the last
call (0x4287a0) and the wait's product left them, flags those of 0x4287a0's last read.

**Why a frame a little late costs a picture.** The wait aims at ebx × budget *after the last
end*, and the end is stored as read. A frame of 17 ms runs a catch-up step (step 2) and then
waits to 33.3 ms: shown twice as long, and the time between 21 and 33 ms is spent waiting. A
machine near 60 frames a second flips to 30 on every frame that slips. On the PS Vita (run39:
6.4 % of the race frames over 16.67 ms) that is the stutter seen with `catchup=1`.

## The smooth pacing (`catchup=2`)

The default in `--corrected` builds (the default build; owner, 2026-11-15, docs/issues.md
« Corrections »); `CORRECTED=0` defaults to `catchup=1`, the game's.

The same calls in the same order; only two decisions differ, and they are what a machine of
another speed would have made the game decide:
- **debt**: how far the last frame's end fell after the 60 Hz line (`sr2_gate_debt`, under one
  step's budget; a step or more is dropped, as the game drops it: a loading frame, the catch-up
  exhausted at 5 steps or not allowed).
- **a catch-up step** only when clock − +0x1c + debt reaches (ebx + 1) × budget: a whole step
  behind the line.
- **the wait** ends when clock − +0x1c + debt > ebx × budget: the debt repaid by waiting less.
  The harness's sleep in the clock read aims at the same deadline (platform/common/harness.c).

A 17 ms frame then costs no picture (the next frames start 0.3 ms early); steady 20 ms frames
give 5 pictures for 6 steps (50 a second) instead of 30. Lockstep runs (every trace and gate)
keep the game's pacing (the harness sets it), so the baselines hold. Like the game's own
catch-up in real time, it changes which steps are drawn (docs/game/runtime.md « Frame pacing
changes the state »: the particles' RNG draws, `car+0x248`); the car physics does not depend on
it.

## Proofs

- The rewrite, the game's pacing: the exact Linux build with the gate in C against its
  baselines, lockstep: see HANDOFF.md (2026-11-13, traces/gx_*).
- The smooth pacing: Linux, real clock, a slower machine simulated (`SR2_PACE_SIM`, harness.c):
  see HANDOFF.md (traces/gp_*).

## The lockstep spin skipped (2026-11-24)

In lockstep the harness's clock (platform/common/harness.c) moves one tick a read of
QueryPerformanceCounter, and each drawn frame starts one budget after the last read. A frame that
runs a catch-up step (two steps: the recording's pacing, kept by lockstep) then waits one budget
more: 166 666 reads of 0x4287a0, ~120 ms on the PS Vita (0.7 µs a read), invisible on the PC. Its
bench's 2-step frames were all ~120-135 ms (91 of them in champ10_1, runs 107-109). Now the gate's
spin, in lockstep with the clock read through QueryPerformanceCounter ([+0x28] set), asks the
harness to add the ticks up to the deadline at once (`sr2_harness_clock_skip`): the read that ends
the spin has the value it had, so the state is the same. ✅ Linux fast build: probe, menus, arcade,
arcade_v2, SALU, champ10_1 traces and shots = cn_*, gate 1 24/24 (traces/clk_*).
