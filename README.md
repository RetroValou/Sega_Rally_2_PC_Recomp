# SEGA Rally Championship 2 (PC, 1999) — static recompilation

Turns the x86 code of *SEGA Rally Championship 2* (European Pentium III
build) into C by static recompilation, checked step by step against the
game running under Wine. The final aim is portability: the same C running
natively on other platforms, Linux first, then consoles and handhelds
(the PS Vita build already runs).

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
  run, never edited. Beside it, the routines that decide the speed (at most 200)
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

## Your game files (for players)

`scripts/prepare_game.py` turns your discs into the game folder the port runs. It is one file
that needs only Python 3.11+: copy it anywhere, no need for the rest of this repository.

```bash
python3 prepare_game.py MY_DISCS/ SR2_GAME/       # MY_DISCS: disc 1 and disc 2 images
python3 prepare_game.py --check SR2_GAME/         # check a folder made before
```

- **The European release only** (disc EI-1183-1): the port is a translation of its Pentium III
  exe and DLLs as patched by sr2-patcher 0.9.1, and the script refuses anything else. Any dump
  of it works: tested with two (an .iso + .cue/.bin pair, and a Redump .cue with split tracks):
  the same game files, only the music's samples aligned differently.
- **Disc 1** (install): an `.iso`, a `.cue`/`.bin`, or `data1.cab`. **Disc 2** (play): a `.cue`
  with its audio tracks, for the music (`--no-music` without it).
- It downloads sr2-patcher 0.9.1 (MIT) at its pinned commit, checks it by SHA-256, installs,
  rips the music, applies the patches the port is built for, and checks every patched file's
  MD5.
- `--lang` (English, French, German, Italian, Spanish) changes only the HTML help and the
  readme: the European PC game itself is in English in every language (checked 2026-11-25).
  Japanese is not offered: sr2-patcher 0.9.1 refuses that install's files.

Then: the PS Vita, the folder's contents into `ux0:data/sr2/`; Linux, the folder as the
native build's game folder.

## Quick start (Linux)

```bash
# put the two disc images in games/ISO/ (disc 1 .iso or .cue/.bin, disc 2 .cue/.bin)
./scripts/setup.py                 # tools into extern/ (Wine, Ghidra, venv, SDL3, pcrecomp, patcher)
                                   # + games/ISO -> games/Raw_Comparison
./scripts/setup.py --check

extern/venv/bin/python scripts/build.py   # lift every module, build the native game: build/linux/sr2

# the oracle: the patched game under Wine, headless; then the native build on the same scenario
tests/oracle/run.py tests/oracle/scenarios/probe.txt --out traces/probe_o
tests/oracle/run.py tests/oracle/scenarios/probe.txt --target recomp --out traces/probe_n
tests/oracle/baseline.py check traces/probe_n           # equal to the committed baseline?

# the unit tests (no game needed)
cmake -S . -B build/ctest -G Ninja && cmake --build build/ctest && ctest --test-dir build/ctest
```

To play the native build, run it from a copy of the game folder (a test
slot's, `build/slots/slot<k>/game/`, made by any run): keyboard and pad
(XInput), sound, and the resolution set in Options (the patcher's
widescreen). It never writes to `games/Raw_Comparison/`.

Prerequisites: Python 3.11+, [uv](https://docs.astral.sh/uv/), and the
system packages `setup.py` lists (Xvfb, ImageMagick, ffmpeg, mingw-w64,
CMake, Ninja, a C compiler). Wine is **not** needed on the system: a pinned
portable build is installed into `extern/wine/`.

**PS Vita build**, after the steps above (`scripts/build.py` has lifted the
game): `extern/venv/bin/python scripts/build_vita.py --release --fast-inaccuracy`
gives `build/vita_pkg/sr2.vpk`. Prerequisite, installed by hand once:
[VitaSDK](https://vitasdk.org) with taiHEN (`vdpm install taihen`), in
`$VITASDK` or `/usr/local/vitasdk`. vitaGL and its libraries are fetched at
pinned commits and built by the script itself (`scripts/setup_vita.py`).
Without `--fast-inaccuracy` the build is the exact one (no game HLE, no
speed paths). `--enhanced` (with `--release`, say) turns the picture's
enhancements on by default: mipmaps, 4x multisampling, anisotropic filtering,
the scenery and the cars drawn farther (platform/vita/README.md). On the console: `ur0:data/libshacccg.suprx` and the game's
folder in `ux0:data/sr2/` (`platform/vita/README.md`).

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
