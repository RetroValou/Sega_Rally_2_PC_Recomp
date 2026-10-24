# Open questions

One entry per question: what is unknown, why it matters, how to answer it.
Close an entry by moving the answer, with its proof, to `docs/game/` (and
`analysis/` if the lifter needs it).

| # | Question | Why | How | Priority |
|---|---|---|---|---|
| 1 | **Is SALU.SR2 reproduced to the end?** Laps 1 and 2 are measured live at `0x5b2274`/`0x5b2278` and equal the header to the ms (lap 1 frozen at 59 892 at step 5110). The lap-3 slot `0x5b227c` stops at 55 299 at step 11698; the replay data ends at step 11700 (10 335 frames read), and at that step the total `0x4d690c` = 169 727 and sector 24 = 4 661 are written, both equal to the header. So the lap-3 slot is not the final lap time; the final times appear exactly when the file ends | replay gate 1 (rules.md #25) | settle question 2; then check the car crosses the line at step 11700 (trace its position) | high |
| 2 | Are the final times (`0x4fda28` sectors, `0x4d690c` total) measured, or copied from the replay file when playback ends? They are zero during the race and written at the very step the replay data runs out | decides whether they can serve as the automatic gate | run a recorded (not replayed) time attack with injected keys and watch the same addresses; or `logcalls` on the writer of `0x4d690c` | high |
| 3 | Does the car **physics** depend on frame pacing, or only fields stored in the car object (particles at `+0x440`, flag `+0x248`)? | if physics depends on pacing, replays recorded in real time drift under lockstep | locate the physics block (position, velocity; `+0x24c` is a lead) and compare it between clock real 1x and 4x | high |
| 4 | Which code in the race uses the RNG besides particles (AI at `0x404e1c`, `0x4063b0`, `0x414963`?) | determinism, AI | `logcalls` on `0x46b5f0` during an arcade race with opponents | medium |
| 5 | Exact x87 sensitivity: 53-bit (Wine) vs 24-bit (Windows `DDSCL_FPUSETUP`) | lifter float mode | force `fldcw 0x007F` each step from the hook and compare SALU traces | medium |
| 6 | Do the Jython Ghidra scripts (`study/ghidra/`, written for Ghidra 11.0.3) run on Ghidra 12.2? (JDK fixed 2026-10-24: Ghidra 12.2 needs Java 25, setup now installs Temurin 25; `analyzeHeadless` starts) | static analysis | `study/ghidra/run.sh games/Raw_Comparison/'SEGA RALLY 2.exe' Stats.py generated/stats.json`; if Jython is gone, port to PyGhidra | medium |
| 7 | ~~Meaning of the `frames.log` columns written by `frametrace`~~ — **moot** (2026-10-24): `frametrace` is no longer in the target, `frames.log` is not written; frame counts come from the hook | — | — | closed |
| 8 | Header field `0x00` of `.SR2` (8871 for SALU), the +6 in the block size, the bits of the second button mask | replay format | decode more replays | low |
| 9 | `0x50b11c`, `0x50b124` interface pointers (the latter is called every frame, vtbl `+0x14`) | Musashi map | break on them in the hook, see which DLL the vtable lives in | low |
| 11 | Which fields of the car object (`car0a` = first 0x440 bytes) are heap pointers? `car0a` differs between two targets whose only measured differences are heap addresses | trace regions must exclude pointers, or the recompiled build (another heap) can never match | diff two car dumps of the same step from runs with different heap layouts; trace only the non-pointer fields | high |
| 10 | Speed of the oracle: ~25 steps/s in a race with llvmpipe. Can rendering be made cheaper without changing the steps? | test turnaround (a full replay takes ~8 min) | try `LP_NUM_THREADS`, a smaller Xvfb depth, or Mesa's zink/lavapipe | low |
