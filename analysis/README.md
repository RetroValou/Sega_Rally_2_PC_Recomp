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
| `exe/functions.txt` | the verified functions of the exe: start, end, proof (both recoveries agree, or seen running), CRT name when Ghidra recognises one — `study/tools/catalog.py` |
| `<module>/seeds.txt` | entry points automatic analysis misses (to come) |
| `<module>/jumptables.txt`, `vtables.txt` | indirect targets (to come) |
| `<module>/overrides.toml` | functions replaced by native code (to come) |
| `hooks.toml` | interception points: time, files, input, rendering (to come) |

Seeds are bare addresses, one per line, with a header saying how they were
found and on which build (`eu-p3`).
