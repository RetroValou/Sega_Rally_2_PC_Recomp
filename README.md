# SEGA Rally Championship 2 (PC, 1999) — static recompilation

Turns the x86 code of *SEGA Rally Championship 2* (European Pentium III
build) into C by static recompilation, checked step by step against the
game running under Wine. The final aim is portability: the same C running
natively on other platforms, Linux first, then consoles and handhelds
(the PS Vita build already runs).

**This project was vibecoded with [Claude Code](https://claude.com/claude-code).**
The analysis, the tools, the lifter's inputs, the runtime and the ports were
written by Claude Code agents, directed and tested by the owner; the rules
they work under are in [`rules.md`](rules.md).

## Goal

- **What is recompiled: the patched game.** The input is the European
  Pentium III build *as patched by [sr2-patcher](https://github.com/pairomaniac/sr2-patcher)*
  with the patch list of [`manifest/raw-comparison.toml`](manifest/raw-comparison.toml),
  i.e. exactly `games/Raw_Comparison/`. Those patches already make the game
  work on modern systems (no disc, crash fixes, surfaces, text) and add
  improvements (gamepad, widescreen, music from files); we recompile them
  along with the rest instead of rediscovering them.
- **What counts: the behaviour.** The recompiled game must behave like the
  patched game running under Wine: same simulation step by step, same
  inputs, same pictures within a stated tolerance. Reproducing the original
  unpatched binary byte for byte, or matching its code, is **not** a goal.
- **Generated C, plus a readable layer for the hot code.** The lifted output is
  generated C addressed by original addresses (`MEM32(0x4d6a3c)`), compiled and
  run, never edited. Beside it, the routines that decide the speed (at most 500)
  are rewritten as readable C checked call by call against the lifted code
  (`src/hle/`, `src/game/`, `docs/readable-layer.md`), in the fast builds only.
- **Where it goes: any platform with standard OpenGL.** The game's code never
  calls the host: it goes through the Win32 and DirectX 6 functions it uses,
  reimplemented once (`src/win32/`, `src/dx6/`), above a small platform layer
  (`src/hal/`). The picture is drawn with one OpenGL back end restricted to
  the subset common to OpenGL 2.1 and OpenGL ES 2.0 (`platform/gl/`, design
  D11), so a new platform needs only a window, inputs, sound and a GL
  context: SDL3 on Linux, vitaGL on the PS Vita, the same approach for other
  systems that offer OpenGL or OpenGL ES.

**No game data is in this repository.** You need your own two discs; the
project builds everything else from them, locally.

## Playing on the PS Vita and the Nintendo Switch

[HOW_TO_PLAY.md](HOW_TO_PLAY.md): from your discs to the game on the
console (PS Vita or Nintendo Switch), step by step (no build needed: one script makes the game's files, `scripts/prepare_game.py`,
a single file that needs only Python 3.11+, on Windows, macOS or Linux).

`prepare_game.py` accepts **the European release only** (disc EI-1183-1): the port is a
translation of its Pentium III exe and DLLs as patched by sr2-patcher 0.9.1, and the script
refuses anything else. Any dump of it works (tested with an .iso + .cue/.bin pair and a Redump
.cue with split tracks). It downloads sr2-patcher 0.9.1 (MIT) at its pinned commit, checks it by
SHA-256, installs, rips the music, applies the patches and checks every patched file's MD5.
`--lang` changes only the HTML help and the readme (the European game is in English in every
install; the port's `lang` option picks the text shown).

## Building

[docs/building.md](docs/building.md): from a fresh clone to the native Linux game and the PS Vita
package. In short:

```bash
cp /path/to/disc/images/* games/ISO/
python3 scripts/setup.py --yes                    # pinned tools into extern/, the game into games/Raw_Comparison
extern/venv/bin/python scripts/build.py           # lift + build: build/linux/sr2
extern/venv/bin/python scripts/build_vita.py --release --enhanced   # build/vita_pkg/sr2.vpk (needs VitaSDK)
```

The game folder of the native build and the tests: [docs/building.md](docs/building.md) and
[docs/testing/oracle.md](docs/testing/oracle.md).

## Where things are

| | |
|---|---|
| [`rules.md`](rules.md) | binding rules: legal, git, authority, oracle |
| [`docs/design.md`](docs/design.md) | goal, decisions, directory tree, milestones (binding) |
| [`docs/game/`](docs/README.md) | what is known about the game, every fact marked ✅ / 🔶 / ❓ |
| [`docs/testing/oracle.md`](docs/testing/oracle.md) | running and comparing the patched game and the recompiled game |
| `study/` | the study half: notes, analysis tools, Ghidra scripts, open questions |
| `analysis/` | proven, machine-readable facts read by the recompiler |
| `tools/`, `src/`, `platform/` | the recompilation half: the lifter's driver, the system APIs (`src/dx6`: DirectDraw, Direct3D, DirectInput, XInput, DirectSound), the platforms (`platform/linux`, `platform/vita`) |
| `src/hle/`, `src/game/` | the hot routines rewritten (fast builds): the shims and the readable kernels |
| [`platform/vita/`](platform/vita/README.md) | the PS Vita build; what makes it fast or slow, measured: [`platform/vita/docs/performance-facts.md`](platform/vita/docs/performance-facts.md) |
| `tests/` | the test levels (`tests/README.md`): unit, level 0, level 2 (`emu/`), the oracle and level 3 (`oracle/`), the progress report |
| [`HANDOFF.md`](HANDOFF.md) | state of the work and next steps |
| [`TODO.md`](TODO.md) | everything that remains, in order |
| [`THIRD_PARTY.md`](THIRD_PARTY.md) | dependencies, versions, licences |

The study half helps understand the game; the recompilation half must build
and run without it (`docs/design.md` §3).

## State

Where the work stands, what is next and what not to re-propose:
[HANDOFF.md](HANDOFF.md) (the only place the state is written). What
remains: [TODO.md](TODO.md); the plan: [docs/design.md](docs/design.md) §7.
