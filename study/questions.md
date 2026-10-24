# Open questions

One entry per question: what is unknown, why it matters, how to answer it.
Close an entry by moving the answer, with its proof, to `docs/game/` (and
`analysis/` if the lifter needs it).

| # | Question | Why | How | Priority |
|---|---|---|---|---|
| 11 | Which fields of the car object (`car0a` = first 0x440 bytes) are heap pointers? `car0a` differs between two targets whose only measured differences are heap addresses | trace regions must exclude pointers, or the recompiled build (another heap) can never match | diff two car dumps of the same step from runs with different heap layouts; trace only the non-pointer fields | high |
| 15 | Does the `rsqrtps` normalisation `0x46b770` (exe, 95 % of its executions inside steps, result through memory) need Intel's estimate bit for bit, or is exact `1/sqrt` enough? Same question for MGameGL's estimates (mostly drawing) | D10: the SSE half of the floating-point decision | M1: substitute the lifted function (pcrecomp gives exact values) and compare SALU with the baseline; if it diverges, implement the estimate table | high |
| 4 | Which code in the race uses the RNG besides particles (AI at `0x404e1c`, `0x4063b0`, `0x414963`?) | determinism, AI | `logcalls` on `0x46b5f0` during an arcade race with opponents | medium |
| 12 | Which car fields, besides the draw flag `+0x248`, differ between 1x and 4x (10 041 steps from 1435) while position, velocity and wheels do not? | what a state trace must include or leave out; whether they feed back into the simulation | dump the car object at the same steps in the 1x and 4x runs and diff | medium |
| 13 | What writes `car+0x6f8`? Without FP sites it holds pointer-like values (0x03f1xxxx, then 0x3ffe); with them it stays 0; no instruction uses `[reg+0x6f8]` directly. 🔶 uninitialised stack data copied into the car (exception dispatch rewrites the stack below esp) | a field that depends on stack garbage can never match the recomp; must be left out of compared regions if so | watch the field's writer (hardware watchpoint from the hook), check whether anything reads it | medium |
| 8 | Header field `0x00` of `.SR2` (8871 for SALU), the +6 in the block size, the bits of the second button mask | replay format | decode more replays | low |
| 9 | `0x50b11c`, `0x50b124` interface pointers (the latter is called every frame, vtbl `+0x14`) | Musashi map | break on them in the hook, see which DLL the vtable lives in | low |
| 10 | Speed of the oracle: ~25 steps/s in a race with llvmpipe. Can rendering be made cheaper without changing the steps? | test turnaround (a full replay takes ~8 min) | try `LP_NUM_THREADS`, a smaller Xvfb depth, or Mesa's zink/lavapipe | low |
| 14 | The hook cannot set XMM registers: values written into `ExtendedRegisters` (and the live FXSAVE image) from the exception handler are not kept under Wine's wow64 (a ×1.5 on `rsqrtps` changes nothing) | SSE experiments from the hook | read Wine's wow64 context restore; or patch the instruction to jump to a stub that computes the value | low |

## Closed

| # | Question and answer |
|---|---|
| 1 | ~~Is SALU.SR2 reproduced to the end?~~ **Answered 2026-10-24: yes.** The lap-3 slot `0x5b227c` (stops at 55 299 at step 11698) is the HUD lap timer, not the lap time. The race time `0x4d690c[0]` keeps counting to 169 727 at step 11700 (last increment 10 ms: the crossing is interpolated); 169 727 − 59 892 − 54 509 = 55 326 = header lap 3. Gate 1 is met and automatic: `tests/oracle/gate_salu.py`, 24/24 sectors, 3/3 laps, best lap, on 3 runs |
| 2 | ~~Are the final times measured, or copied from the replay file?~~ **Answered 2026-10-24: measured.** Each car keeps its sectors at `car+0x7b0` (5 laps × 8 u32 ms), counted up +16/17 ms per step and frozen at each checkpoint (lap 1 sector 1: 5 886 at step 1870; lap 3 sector 8: 4 661 at step 11700). The finish code `0x41e611`–`0x41e66a` copies them to `0x4fda28` at step 11700. `0x4d690c[i]` is written every race step by `0x41bc1f` from `car->0x4426f0()`. Proof: `tests/oracle/scenarios/study/salu_times.txt` (values per step, instruction counts), code read on the patched exe |
| 3 | ~~Does the car physics depend on frame pacing?~~ **Answered 2026-10-24: no** (on SALU). Wall clock 1x vs 4x (2.37 vs 4.03 steps per drawn frame), 12 110 steps: position `car+0x24`, velocity `car+0x2c4`, wheels `car+0x24c`, block `+0x440..+0x700` and all times identical on every step; the RNG (from 2072), the draw flag `+0x248` and other car fields differ. Proof: `tests/oracle/scenarios/study/salu_pacing_1x.txt` / `_4x.txt`, `docs/game/runtime.md` |
| 5 | ~~x87 sensitivity, 53-bit vs 24-bit, and what C gives~~ **Answered 2026-10-24** (docs/game/x87.md, design D10): Wine runs 53-bit, round to nearest, everywhere; 24-bit loses the SALU replay; the physics is chaotic (1 float ulp loses it too); C `double` + libm is bit-identical on the whole replay |
| 6 | ~~Do the Jython Ghidra scripts run on Ghidra 12.2?~~ **Answered 2026-10-24: yes, once Jython is installed.** Ghidra 12.2 no longer installs Jython (PyGhidra is built in); it ships it as an optional extension, which `setup.py` now unpacks into `Ghidra/Extensions/`. Proof: `study/ghidra/FpCallers.py` ran headless on the patched exe (2 288 functions) |
| 7 | ~~Meaning of the `frames.log` columns written by `frametrace`~~ — **moot** (2026-10-24): `frametrace` is no longer in the target, `frames.log` is not written; frame counts come from the hook |
