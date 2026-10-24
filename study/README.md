# study/ — understanding the game (never read by the product)

Everything here helps us get to the recompilation; nothing in `tools/`,
`src/`, `platform/` or `scripts/` may depend on it (rules.md #28). What is
learned and proven is written to `docs/game/` (for humans) and promoted to
`analysis/` (for the lifter) with its proof.

| Path | Content |
|---|---|
| `reference/` | the notes this knowledge started from, kept as received (French digest of the sr2-patcher docs, research notes of 2026-10-22, tree proposal). Second-hand: 🔶 until checked |
| `wip.md` | **work in progress**: each started, unfinished task, where it stopped, how to resume |
| `tools/` | analysis scripts (Python, run with `extern/venv/bin/python`) |
| `ghidra/` | Ghidra headless scripts and `run.sh`; projects go to `generated/ghidra-projects/` (ignored) |
| `notes/` | working notes per subject (engine, formats, musashi…) before they are clean enough for `docs/game/` |
| `log/` | one file per session: what was established, how, what failed |
| `questions.md` | open questions (❓), with how to answer them |

## Tools

| Tool | Use |
|---|---|
| `tools/verify_facts.py` | re-checks on the binaries every fact marked "proof: verify_facts" (39 checks) |
| `tools/sr2replay.py` | decodes `.SR2` / `.REP` replays: header, times, 5 input channels |
| `tools/wine_trace_summary.py` | counts the DirectX methods in a Wine log (`run.py --winedebug +ddraw,+dsound,+dinput`) |
| `tools/analysis/pe.py` | minimal PE reader shared by the scripts below |
| `tools/analysis/missing_entries.py` | code pointers in data that Ghidra does not know as functions (seed candidates) |
| `tools/analysis/vtables.py`, `com_calls.py`, `dx_guid_refs.py` | vtables, COM calls by object, DirectX GUIDs referenced |
| `ghidra/run.sh` + `DumpAll.py`, `Stats.py`, `HashFuncs.py`, `FindRefs.py`, `Dec.py`, `Range.py`, `Fails.py` | headless Ghidra: decompile all, statistics, function hashes, references; outputs go to `generated/` |
| `tests/oracle/` (shared) | run the original under Wine with counters, call logs, dumps: the main way to observe behaviour |

The Ghidra scripts are Jython (`# @runtime Jython`) and were written for
Ghidra 11.0.3; `setup.py` installs Ghidra 12.2 with JDK 25. Whether they run
unchanged is ❓ (questions.md #6).

Pseudo-C, disassembly listings, dumps and screenshots are game-derived:
they go to `generated/` or `traces/`, never into this folder (rules.md #4, #9).
