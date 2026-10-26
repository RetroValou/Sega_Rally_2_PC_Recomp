# SEGA Rally Championship 2 (PC, 1999) — static recompilation

Turns the x86 code of *SEGA Rally Championship 2* (European Pentium III
build) into C by static recompilation, to run natively on Linux, checked
step by step against the game running under Wine.

## Goal

- **What is recompiled: the patched game.** The input is the European
  Pentium III build *as patched by [sr2-patcher](https://github.com/pairomaniac/sr2-patcher)*
  with the patch list of [`manifest/raw-comparison.toml`](manifest/raw-comparison.toml),
  i.e. exactly `games/Raw_Comparison/`. Those patches already make the game
  work on modern systems (no disc, crash fixes, surfaces, text); we recompile
  them along with the rest instead of rediscovering them.
- **What counts: the behaviour.** The recompiled game must behave like the
  patched game running under Wine: same simulation step by step, same
  inputs, same pictures within a stated tolerance. Reproducing the original
  unpatched binary byte for byte, or matching its code, is **not** a goal.
- **What it is not: a readable decompilation.** The output is generated C
  addressed by original addresses (`MEM32(0x4d6a3c)`), compiled and run, not
  maintained by hand. The point is to run the game natively on other
  platforms (Linux first), not to produce source a human reads.

**No game data is in this repository.** You need your own two discs; the
project builds everything else from them, locally.

## Quick start (Linux)

```bash
# put the two disc images in games/ISO/ (disc 1 .iso or .cue/.bin, disc 2 .cue/.bin)
./scripts/setup.py                 # tools into extern/ (Wine, Ghidra, venv, SDL3, patcher)
                                   # + games/ISO -> games/Raw_Comparison
./scripts/setup.py --check

tests/oracle/run.py tests/oracle/scenarios/probe.txt        # run the patched game under Wine, headless
tests/oracle/compare.py traces/probe/<run A> traces/probe/<run B>
cmake -S . -B build/linux -G Ninja && cmake --build build/linux && ctest --test-dir build/linux
```

Prerequisites: Python 3.11+, [uv](https://docs.astral.sh/uv/), and the
system packages `setup.py` lists (Xvfb, ImageMagick, ffmpeg, mingw-w64,
CMake, Ninja, a C compiler). Wine is **not** needed on the system: a pinned
portable build is installed into `extern/wine/`.

## Where things are

| | |
|---|---|
| [`rules.md`](rules.md) | binding rules: legal, git, authority, oracle |
| [`docs/design.md`](docs/design.md) | goal, decisions, directory tree, milestones (binding) |
| [`docs/game/`](docs/README.md) | what is known about the game, every fact marked ✅ / 🔶 / ❓ |
| [`docs/testing/oracle.md`](docs/testing/oracle.md) | running and comparing the patched game and the recompiled game |
| `study/` | the study half: notes, analysis tools, Ghidra scripts, open questions |
| `analysis/` | proven, machine-readable facts read by the recompiler |
| `tools/`, `src/`, `platform/` | the recompilation half (pipeline, runtime, Linux layer) |
| `tests/` | the test levels (`tests/README.md`): unit, level 0, level 2 (`emu/`), the oracle and level 3 (`oracle/`), the progress report |
| [`HANDOFF.md`](HANDOFF.md) | state of the work and next steps |
| [`TODO.md`](TODO.md) | everything that remains, in order |
| [`THIRD_PARTY.md`](THIRD_PARTY.md) | dependencies, versions, licences |

The study half helps understand the game; the recompilation half must build
and run without it (`docs/design.md` §3).

## State

M0 (tooling and oracle), M0b (measuring tools), M1 and M2a are done; M2b
is nearly done. The patched game is built from the discs and runs headless
and deterministic, driven by scenarios (also recorded from a player:
`run.py --record`), against committed baselines; the SALU replay
reproduces its 24 sector times exactly. Every module of the game (the exe
and its 31 DLLs, about 11 700 verified functions) is lifted by pcrecomp
(design D9) and, substituted into the game under Wine all at once, gives
the same game on every scenario. Function by function, the original under
Unicorn and the lifted code run natively on Linux agree on every function
whose calls stay in the game (level 2). Next: M3, the native Linux build.
All of it is measured on one PC (Intel Core i7-1355U, `docs/issues.md`).
Details: `HANDOFF.md`.
