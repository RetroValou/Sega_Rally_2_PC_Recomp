# Building the game from this repository

From a fresh clone to the native Linux game and the PS Vita package. Everything is fetched
and pinned by the scripts; the only things installed by hand are the system packages, uv and
(for the Vita) VitaSDK. Players who only want to play on the PS Vita do not build anything:
[platform/vita/playing.md](../platform/vita/playing.md).

## 1. What the machine needs

- Linux, x86-64 (developed on Ubuntu; Fedora and Arch package names are known to setup.py).
- Python 3.11 or newer, git, and [uv](https://docs.astral.sh/uv/) (`curl -LsSf https://astral.sh/uv/install.sh | sh`).
- The system packages: setup.py checks them and offers to install the missing ones with
  apt, dnf or pacman (it asks first; `--yes` to agree). On Ubuntu:
  ```bash
  sudo apt install git cmake ninja-build build-essential pkg-config xvfb xdotool imagemagick \
      ffmpeg x11-utils mesa-utils mingw-w64
  ```
  Xvfb, xdotool, ImageMagick, x11-utils, mesa-utils and mingw-w64 serve the tests (the
  oracle under Wine); building and playing need only git, CMake, Ninja, a C compiler and
  pkg-config. SDL3 is built from its sources: if its configure step finds no window or sound
  back end, add the development files (Ubuntu: `libx11-dev libxext-dev libgl-dev
  libasound2-dev libpulse-dev`).
- **Your two discs of the game, European release**, as images (disc 1: `.iso` or `.cue`/`.bin`;
  disc 2: `.cue`/`.bin` with its audio tracks). No game data is in this repository.
- Disk: about 2 GB to build and play (the game 1 GB, `extern/` 0.25 GB, the lift and the build
  0.7 GB); about 4.5 GB more with the tests' tools (Wine and its prefix, Ghidra, the JDK).

## 2. Tools and the game

```bash
git clone https://github.com/RetroValou/Sega_Rally_2_PC_Recomp.git
cd Sega_Rally_2_PC_Recomp
cp /path/to/your/disc/images/* games/ISO/      # disc 1 and disc 2
python3 scripts/setup.py --yes                 # everything into extern/, then games/Raw_Comparison
python3 scripts/setup.py --check               # each component: present and at its pinned version
```

`setup.py` downloads every dependency at a pinned version (URL + SHA-256 in
`manifest/deps.sha256`, or a git commit): the Python environment `extern/venv` (made with uv),
sr2-patcher 0.9.1, SDL3, pcrecomp (with this project's patches, `patches/pcrecomp/`), Wine,
Ghidra and its JDK. Its last step installs the game from `games/ISO/` into
`games/Raw_Comparison/`, applies the patcher and checks every file's hash; any other release is
refused. `setup.py --list` names the components. To build and play only, the tests' tools can be
left out:

```bash
python3 scripts/setup.py --yes --only system,venv,sr2-patcher,sdl3,pcrecomp,game
```

## 3. The Linux game

```bash
extern/venv/bin/python scripts/build.py        # lifts every module (first time: long), then builds
```

The result is `build/linux/sr2` and its modules `build/linux/mods/`. The first run lifts the
exe and the DLLs into `generated/` (game-derived, never committed), builds SDL3 and compiles
everything: about 5 minutes on a 12-thread PC (checked from a fresh clone, 2026-12-05). Later
runs build only what changed. Short of memory: `build.py -j 2`.

To play, run it in a game folder of its own (the game writes its save and settings there;
never in `games/Raw_Comparison/`, the test reference):

```bash
python3 scripts/prepare_game.py games/ISO ~/SR2_GAME     # or: cp -r games/Raw_Comparison ~/SR2_GAME
cd ~/SR2_GAME && /path/to/Sega_Rally_2_PC_Recomp/build/linux/sr2
```

Keyboard and pads (XInput layout), sound, and the resolutions of the game's Options menu.

The builds, all with `make -C platform/linux` (`build.py` passes what follows `--`):

| Variables | What |
|---|---|
| (none) | the exact build: the lifted code only, what every check compares with the original |
| `FAST=1 GAMEHLE=1 OUT=build/linux_fast` | the fast build: the hot routines rewritten in C, the speed paths (rules.md « --fast-inaccuracy ») |
| `ENHANCED=1` (with `FAST=1`) | the picture's enhancements on by default |
| `CORRECTED=0` | the original's own bugs kept (the fixes are on by default: docs/issues.md « Corrections ») |
| `WORK=1`, `HOTPROBE=1`, `DRAWCAP=1` | measuring builds (the bench's counters, the time per function, the draw capture) |

## 4. The PS Vita package

Install [VitaSDK](https://vitasdk.org) once (in `/usr/local/vitasdk`, or set `VITASDK`), with
taiHEN: `vdpm taihen`. Then, after step 2:

```bash
extern/venv/bin/python scripts/build_vita.py --release --enhanced    # build/vita_pkg/sr2.vpk
```

The first time it fetches vitaGL and its libraries at pinned commits and builds them
(`scripts/setup_vita.py`), and lifts the game if `build.py` has not: about 15 minutes on a
12-thread PC (checked from a fresh clone, 2026-12-05). `--release
--fast-inaccuracy` is the same without the enhancements on by default (the start screen offers
them either way); without `--fast-inaccuracy` the exact build, slower. The other kinds (the
diagnostics, the bench, the time probe) and the console's files:
[platform/vita/README.md](../platform/vita/README.md). Installing on the console:
[platform/vita/playing.md](../platform/vita/playing.md).

## 5. Checking a build

```bash
cmake -S . -B build/ctest -G Ninja && cmake --build build/ctest && ctest --test-dir build/ctest   # unit tests, no game
tests/oracle/run.py tests/oracle/scenarios/probe.txt --target recomp --out traces/probe_n     # the native build on a scenario
tests/oracle/baseline.py check traces/probe_n                                                 # equal to the committed baseline?
```

The oracle (the patched game under Wine, headless) and the replay gates:
[docs/testing/oracle.md](testing/oracle.md).

## When something fails

- `setup.py` names the missing system package, or the download whose hash differs (a changed
  upstream file is refused, not used).
- `build.py`: « no games/Raw_Comparison »: the game step of setup.py did not run (discs missing
  in `games/ISO/`, or another release).
- The lift's compile is killed: not enough memory; `build.py -j 2`.
