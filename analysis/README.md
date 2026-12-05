# analysis/ — the bridge between study and recompilation

Machine-readable facts about the game, read by the recompilation pipeline
(`tools/`). Nothing else the study produces is read by the product
(rules.md #28, #29).

**Promotion rule** (rules.md #13): an entry comes here only when it is
verified (✅) on the binaries (the patched target, or an original where the patcher left the bytes alone) or under the oracle, and it says how
(`proof = "..."`). Hypotheses stay in `docs/game/` or `study/` with 🔶/❓.

Layout: one folder per PE module, named as in `modules.toml`; addresses are
that module's own (DLLs at their preferred base `0x10000000`).

| File | Content |
|---|---|
| `modules.toml` | every module: file, size, MD5, base, relocations, timestamp, role |
| `<module>/symbols.toml` | address → name, kind, what it does, proof |
| `<module>/functions.txt` | the verified functions of each module: start, end, proof (both recoveries agree, exception table, vtable, called by a verified function, called through a pointer at run time, CreateThread start routine, export; "ran" is information only), CRT name when Ghidra recognises one — `study/tools/catalog.py [--module]` |
| `<module>/vtables.txt` | C++ vtables: a .rdata address stored by an instruction, then its function starts — `study/tools/vtables.py [--module]` |
| `exe/jumptables.txt` | the exe's jump tables and their targets (135, no gap) — `study/tools/jumptables.py` |
| `<module>/icall_targets.txt` | functions seen called through a pointer at run time, every module substituted (catalog proof `icall`) — `study/tools/census.py` |
| `<module>/imports_used.txt` | the Win32 imports each module's lifted code called, per scenario (the substitution bridge's census) — `study/tools/census.py` |
| `<module>/thread_starts.txt` | `CreateThread` start routines pushed as an immediate (catalog proof `thread-start`) — `study/tools/taken.py` |
| `exe/byteclass.txt` | every byte of the exe's `.text` classified (verified, candidate, table, padding, unknown) and the unknown ranges — `study/tools/byteclass.py` |
| `exe/executed.txt` | candidate starts seen executing in a run equal to its baseline (information, not proof) — `study/tools/cover.py` |
| `<module>/seeds.txt` | entry points automatic analysis misses: so far the C++ exception funclets (handler stubs, unwind actions, catch blocks) read from each FuncInfo — `study/tools/crt_tag.py`; a few entered by hand, each with its proof file named in a comment |
| `<module>/library.txt` | functions of the statically linked MSVC library (CRT and C++ library), with the proof of each (same masked bytes as an exe library function, or called by one) — `study/tools/crt_tag.py`; conservative: untagged code may still be library |
| `<module>/regions.toml` | code regions: the exe's library region (call graph), the C++ exception funclets at the end of `.text` (every module that has them) — `study/tools/crt_tag.py` |
| `<module>/overrides.toml` | functions replaced by native code (to come) |
| `hooks.toml` | interception points: time, files, input, rendering (to come) |

Seeds are bare addresses, one per line, with a header saying how they were
found and on which build (`eu-p3`).
