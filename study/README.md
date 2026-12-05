# study/ — understanding the game (never read by the product)

Everything here helps us get to the recompilation; nothing in `tools/`,
`src/`, `platform/` or `scripts/` may depend on it (rules.md #28). What is
learned and proven is written to `docs/game/` (for humans) and promoted to
`analysis/` (for the lifter) with its proof.

| Path | Content |
|---|---|
| `reference/` | the notes this knowledge started from, kept as received (French digest of the sr2-patcher docs, research notes of 2026-10-22, tree proposal). Second-hand: 🔶 until checked |
| `x87_sites.toml` | the FP-site inventory (addresses, mnemonics) |
| `candidates/<module>.txt` | function starts found by one recovery only (🔶), to confirm (exe.txt, and one per DLL catalogued) |
| `archive.md` | what was removed from the tree, why, and the commit that still holds it |
| `wip.md` | **work in progress**: each started, unfinished task, where it stopped, how to resume |
| `tools/` | analysis scripts (Python, run with `extern/venv/bin/python`) |
| `ghidra/` | Ghidra headless scripts and `run.sh`; projects go to `generated/ghidra-projects/` (ignored) |
| `log/` | one file per session: what was established, how, what failed |
| `questions.md` | open questions (❓), with how to answer them |
| `test-saves.md` | the save files the tests use (the install's, the full-unlock one), their hashes and sources |
| `patches/` | experiments not kept in `src/`, as patches against the commit they name (lit_wide, sec_occ: performance-facts.md) |
| `vita_microbench/` | the PS Vita's hardware costs measured apart from the game (divisions, copies, clock reads, cross-core hand-overs): the source of platform/vita/docs/performance-facts.md §1 |
| `vita_gpubench/` | vitaGL and the GPU apart from the game, with the port's settings: a draw's cost by client arrays or GPU buffers, and GPU buffer lifetimes (why static_vbo broke) |

## Notes

What was studied, measured and concluded, by subject. The state of the work is in
`HANDOFF.md`, what remains in `TODO.md`; these keep the reasoning and the numbers behind them.

| Note | Content |
|---|---|
| `findings.md` | every session's findings to 2026-11-14, the wrong turns included (moved from HANDOFF.md), and each finished item since |
| `vita-optimisation.md` | the PS Vita: what each change gained on the console, the hot probes, the Game HLE candidates. The settled costs and rules are in platform/vita/docs/performance-facts.md |
| `graphics-vs-logic.md` | which routines serve the picture and which the game's logic: what may leave core 0 or be simplified for the picture |
| `heavy-stages.md` | champ10_1's heavy courses and moments on the console (2026-11-13) |
| `arcade-v2-town.md` | the town course of arcade_v2 on the console (2026-11-14) |
| `crowd.md` | the crowd's code, cost and levers (2026-11-13) |

## Tools

| Tool | Use |
|---|---|
| `tools/verify_facts.py` | re-checks every fact marked "proof: verify_facts" (39 checks) on the `.bak` originals, or with `--patched` on the target |
| `tools/card.py` (+ `ghidra/FuncCard.py`) | the card of one function before working on it: callers, callees, references, FP sites, patched or not |
| `tools/crt_tag.py` | the MSVC library, exception funclets and seeds of every module → `analysis/*/library.txt`, `regions.toml`, `seeds.txt` (docs/game/code-layout.md) |
| `tools/catalog.py` | the function catalog: both recoveries, exception tables, vtables, direct calls → `analysis/exe/functions.txt` (✅) and `candidates/exe.txt` (🔶); `--module` for a DLL; execution is recorded, never a proof alone |
| `tools/cover.py` | which candidate starts run (one-shot `cover` breakpoints) → `analysis/exe/executed.txt` |
| `tools/jumptables.py` | the exe's jump tables from the lift, every entry checked against the exe's bytes → `analysis/exe/jumptables.txt` |
| `tools/byteclass.py` | every byte of the exe's .text classed (verified / candidate code, jump table, padding, unknown) → `analysis/exe/byteclass.txt` |
| `tools/census.py` | the run-time censuses of every module from runs with functions substituted (sr2sub.dll's `fallbacks*.txt`, `imports*.txt`; runs equal to their baseline) → `analysis/<module>/icall_targets.txt` (proof `icall`), `imports_used.txt` |
| `tools/taken.py` | the static census: every code address a DLL holds (its relocations) checked against its lift's dispatch table → `candidates/taken.txt` (🔶 gaps); `CreateThread` start routines of every module → `analysis/<module>/thread_starts.txt` |
| `tools/vtables.py` | the vtables a constructor stores in the exe or a DLL (`--module`) → `analysis/<module>/vtables.txt` (proof `vtable`) |
| `tools/forms_difftest.py`, `cpu_runner.py`, `pcrecomp_bugs.py`, `pcrecomp_eval.py`, `pcrecomp_cc.sh` | level 1 against Unicorn and the real CPU; the pcrecomp bug record's checks; the pcrecomp evaluation (it runs the lift through `tools/lifter/lift.py`) |
| `tools/x87_inventory.py` | FP instructions of every patched module → `x87_sites.toml` (docs/game/x87.md) |
| `tools/x87_scenarios.py`, `x87_compare.py`, `x87_effect.py` | the x87 study: scenarios with FP sites, C vs x87 per site, effect on the game |
| `tools/sr2replay.py` | decodes `.SR2` / `.REP` replays: header, times, 5 input channels |
| `tools/wine_trace_summary.py` | counts the DirectX methods in a Wine log (`run.py --winedebug +ddraw,+dsound,+dinput`) |
| `tools/analysis/pe.py` | minimal PE reader shared by the scripts below |
| `tools/analysis/missing_entries.py` | code pointers in data that Ghidra does not know as functions (seed candidates) |
| `tools/analysis/vtables.py`, `com_calls.py`, `dx_guid_refs.py` (+ `dx_iids.txt`, the IIDs it looks for) | vtables, COM calls by object, DirectX GUIDs referenced |
| `ghidra/run.sh` + `ListFunctions.py`, `DumpAll.py`, `Stats.py`, `HashFuncs.py`, `FindRefs.py`, `Dec.py`, `Range.py`, `Fails.py`, `FpCallers.py`, `InstrList.py`, `DecMake.py`, `FuncCard.py` | headless Ghidra: function list (with seeds), decompile all, statistics, function hashes, references, decompile given functions (or the one holding an address; `DecMake.py` makes a function Ghidra missed first, in memory), the card of tools/card.py, callers of FP sites, every decoded instruction (level 0's decoder consensus); outputs go to `generated/` |
| `tools/hot_now.py`, `hot_report.py`, `hot_spikes.py`, `hot_split.py`, `call_spikes.py`, `frame_split.py` | the hot probe's readings (platform/common/hotprobe.c): own time and calls per frame, the slow frames against the average, the step against the drawing walk, which functions the console's slow frames call more |
| `tools/mixed.py`, `mixed_all.py`, `dead_readers.py` | graphics-vs-logic.md: who reads what a frame-side routine writes; the globals only code that never runs reads |
| `tools/perf_ins.py`, `arm_static.py` | the console's cost without the console: the game thread's instructions by function on the PC (perf), and what the Vita build's ARM code does in chosen functions (its objects) |
| `tools/vita_bench.py`, `vita_record.py` | the console's bench (a scenario replayed in lockstep, every frame timed: `pack`, then read) and its recordings turned into PC scenarios |
| `tools/patch_sites.py`, `candidates_read.py` | the entry points sr2-patcher's code jumps back to (seeds); the function candidates no run reached, read |
| `tests/oracle/` (shared) | run the original under Wine with counters, call logs, dumps: the main way to observe behaviour |

The Ghidra scripts are Jython (`# @runtime Jython`) and were written for
Ghidra 11.0.3; `setup.py` installs Ghidra 12.2 with JDK 25 and unpacks its
Jython extension (Ghidra 12 does not install it by default), so they run
(`FpCallers.py` checked 2026-10-24; every other script re-run on the patched
exe 2026-10-25, no error, each under 25 s).
Projects go to `generated/ghidra-projects/` (questions.md #6, closed).

Pseudo-C, disassembly listings, dumps and screenshots are game-derived:
they go to `generated/` or `traces/`, never into this folder (rules.md #4, #9).
