# Where the knowledge comes from

Every fact in `docs/game/` carries a mark. This page says what the marks
rest on and what was checked when.

## Sources

| Source | Kept at | Nature | Trust |
|---|---|---|---|
| sr2-patcher 0.9.1 documentation and tables (`extern/sr2-patcher/docs/`: GAME.md, MAP.md, NOTES.md, GAMEPAD.md, NETWORK.md, BUILDS) | `extern/sr2-patcher/` (pinned) | the author's reverse engineering, checked by them on the running game | 🔶 second-hand (rules.md #12) |
| Digest of the above, in French, with an analysis section | `study/reference/sr2-patcher-digest.fr.md` | summary written 2026; sections marked [Suggestion] are opinions | 🔶 |
| Research notes of 2026-10-22, in French (Ghidra statistics, Wine trace, replay format) | `study/reference/research-notes-2026-10-22.fr.md` | our own earlier analysis, with ✅/🔶/❓ marks | its ✅ were checked then on the `.bak` files; Ghidra 11.0.3 |
| Tree proposal | `study/reference/tree-proposal.md` | draft of the directory layout | superseded by [../design.md](../design.md) where they differ |
| The binaries | `games/Raw_Comparison/*.bak` (built from `games/ISO`) | ground truth (rules.md #12.1) | ✅ |
| The patched game running under the oracle | `tests/oracle/` | behaviour | ✅ |

No leaked source or SDK has been used (rules.md #10).

## Verification log

**2026-10-24** (study/log/2026-10-24.md):

- Re-checked on the binaries with `study/tools/verify_facts.py` (39 checks,
  all OK): the 15 MD5 of the target build, exe layout, entry, timestamp, no
  relocation, no DirectX import, 9 `CoCreateInstance` sites, the RNG (code,
  state address, initial value, call-site counts), the step function and its
  6 call sites, the gate's catch-up limit, two virtual methods, DLL bases and
  relocations, MainMode exports, demo counts, BINDATA count, SALU.SR2 header.
- Measured under the oracle: screen sequence and steps, MODE SELECT layout,
  `MainMode.dll` = MODE SELECT, the race runs in the exe, nested step calls,
  pad update once per race step, frame-pacing dependence of the RNG and of
  `car+0x248`, lockstep determinism.
- **Corrections** to the sources: `MainMode.dll` is not the race; a stock
  `BINDATA` holds 3 554 files, not 3 583; the string block starts with
  `BINDATA\TENYEAR\…` at `0x5a2978`, not `SEGARALLY2`; "the physics is
  deterministic and independent of pacing" is false for the whole state (RNG
  shared with particles).
