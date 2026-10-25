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
| `tests/` | unit tests and the oracle harness |
| [`HANDOFF.md`](HANDOFF.md) | state of the work and next steps |
| [`TODO.md`](TODO.md) | everything that remains, in order |
| [`THIRD_PARTY.md`](THIRD_PARTY.md) | dependencies, versions, licences |

The study half helps understand the game; the recompilation half must build
and run without it (`docs/design.md` §3).

## State

M0 (tooling and oracle) and M0b (measuring tools) are done: the patched game
is built from the discs, runs headless and deterministic (lockstep clock),
driven by scenarios, with traces, screenshots, comparisons and committed
baselines; the SALU replay reproduces its 24 sector times exactly
(`tests/oracle/gate_salu.py`). M1 is done: functions lifted by pcrecomp,
substituted into the game under Wine, give the same game (design D9:
pcrecomp is the lifter). M2a is in progress: with every verified function
of the exe substituted, probe and SALU equal the original. All of it is
measured on one PC (Intel Core i7-1355U, `docs/issues.md`). Details:
`HANDOFF.md`.
