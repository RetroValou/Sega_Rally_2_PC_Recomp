# Sega Rally 2 (PC) — static recompilation: project tree

A **static recompilation** project for *SEGA RALLY Championship 2* (PC, 1999, 32-bit Windows x86 executable),
targeting portable C++ with a per-platform porting layer (PC, Switch, others).

This document describes the **target directory tree** and the rules that go with it. It is modelled on
`daytona-arcade-recomp` (tools and analysis committed, everything derived from the game generated locally
and ignored by git), adapted to a PC executable. It builds on the study notes taken from `sr2-patcher`
(`pairomaniac/sr2-patcher`, MIT license).

**No game source code, project files or build files are needed.** We start from the binaries only:
the exe, the DLLs and the data of a legally owned installation.

---

## 1. Principle: what goes in git, what does not

| In git (our work) | Not in git (derived from the game, generated locally) |
|---|---|
| The recompiler / lifter (`tools/`) | The game installation: exe, DLLs, `BINDATA` (`input/`) |
| The runtime, the reimplemented Musashi servers, the platforms (`src/`, `platform/`) | The C++ produced by the recompiler (`generated/`) |
| "Seeds": addresses, names, jump tables, signatures (`analysis/`) | Ghidra projects, pseudo-C, full disassemblies |
| Plain-text study notes (`study/`) | Extracted textures, sounds, models (`extracted/`) |
| Tests and reference **hashes** (`tests/`) | Raw traces, screenshots of the original (`traces/`, `dumps/`) |
| The manifest of the expected installation (hashes only) | Build output (`build/`) |

Extraction is therefore **automatic and reproducible**: what is committed is the *knowledge*
(addresses, names, rules) and the *machine* that turns the binaries into C++. Anyone rebuilds the result
from their own copy of the game.

> Alternative not chosen: matching decompilation ("pret"-style projects), where readable source must be
> committed. That raises a legal problem with Sega code; if you want it, it would be a separate repository.

---

## 2. Target and specifics of this game

These drive the structure (details go in `study/`):

- **Primary target: the European Pentium III exe**, MD5 `51b3da97c3c73611d3516b65bb684cb5`, image base `0x400000`, never relocated.
  The three other builds (American, Australian, DigiCube) serve as **regression tests**.
- **Several x86 modules**, not one: the exe, one DLL per screen (`Title`, `MSelect`, `Options`, `Record`,
  `ReplayGallery`, `AdvTelop`, `Champagn`, `SegaLogo`, `VendorLogo`), **`MainMode.dll` (the race and the physics)**,
  and utilities (`miscdll`, `spcArcdll`, `PASSWORD`, `SR2_MSG`). The DLLs are relocated, each has its own addresses.
- **Neither the exe nor the screen DLLs import DirectX.** Graphics, input, sound, CD and network go through
  **Musashi COM servers** (`MGameD3D`, `MGameGL`, `MGLBackground`, `MGInput`, `MGSound`, `MGAudio`, `MGNetWk`).
  We **reimplement them natively** with the same vtables instead of recompiling them.
- Fixed 60 Hz simulation, SSE math specific to the Pentium III build: the order of floating-point operations must be preserved.
- The game only reads the CD for 13 audio tracks (tracks 2 to 14); we read them from WAV files.

---

## 3. Separating study from raw decompilation

```
  study/  ──(promotion)──▶  analysis/  ──(read by)──▶  tools/  ──(writes to)──▶  generated/
  human + LLM               machine data               pipeline                   raw C++ (ignored)
  free text                 seeds, symbols             deterministic
```

- **`study/`**: everything we *understand* about the game. Free text, hypotheses, Ghidra scripts, formats.
  Nothing consumes it automatically. Never any copied Sega code.
- **`analysis/`**: the **confirmed, machine-readable** subset, split **per PE module**.
  An entry is promoted here only with proof (trace, xref, test). The recompiler reads only this folder.
- **`tools/`** + **`generated/`**: the raw decompilation, 100 % automatic. `generated/` is never edited
  by hand: if it is wrong, fix `analysis/` or `tools/`.

---

## 4. Directory tree

```
sr2pc-recomp/
├── arborescence.md            # this file (rename to README.md at the repository root if desired)
├── rules.md                   # binding rules (git, legal, order of authority) — committed
├── CLAUDE.md                  # local notes for the LLM — in .gitignore; rules.md is its committed copy
├── HANDOFF.md                 # dated log: done, measured, to resume
├── THIRD_PARTY.md             # every dependency: URL, commit, license, modifications
├── LICENSE
├── CMakeLists.txt             # root: global options + one target per platform
├── setup.sh                   # installs dependencies, runs import → recompile → build
├── .gitignore
│
├── manifest/                  # WHAT WE EXPECT from the user (no game bytes)
│   ├── builds.toml            #   per build (eu, us, au, digicube): files, sizes, MD5 of the exe and the 14 DLLs
│   ├── target.toml            #   target build (eu-p3) and regression builds
│   └── README.md
│
├── input/                     # [IGNORED] game installation supplied by the user
│   ├── eu/                    #   full folder: exe, DLLs, MUSASHI\, BINDATA\, SR2.CFG, music\
│   └── .gitkeep
│
├── study/                     # ═══ "STUDY" SIDE (text only, never Sega code) ═══
│   ├── README.md
│   ├── reference/             #   study notes from the patcher (addresses, formats, bugs); sr2-patcher itself goes in extern/
│   ├── overview/              #   PE sections, imports, strings, architecture, module list
│   ├── formats/               #   IS5 CAB, MSZIP, .TXR, .mdl, .bg, .SKY/.SEA, SR2_SAVE.DAT…
│   ├── engine/                #   60 Hz loop, physics, AI, camera, saves; MainMode first
│   ├── musashi/               #   one page per COM server: vtable, methods, observed behaviour
│   ├── ghidra/                #   Ghidra/headless scripts and export recipes — NOT the projects
│   ├── questions.md           #   unknowns and unconfirmed hypotheses
│   └── log/                   #   one file per session: date, what was established, how
│
├── analysis/                  # ═══ BRIDGE STUDY → DECOMPILATION: machine data, committed ═══
│   ├── README.md              #   promotion rule (see §7)
│   ├── modules.toml           #   module list: name, image base, relocation, role
│   ├── exe/                   #   one folder PER MODULE, same layout:
│   │   ├── seeds.txt          #     entry addresses the automatic analysis cannot find
│   │   ├── jumptables.txt     #     switches, dispatch tables, indirect call targets
│   │   ├── vtables.txt        #     C++ classes and callbacks (e.g. 0x49b138, 0x49dca4)
│   │   ├── symbols.toml       #     address → name, signature, calling convention
│   │   └── overrides.toml     #     functions replaced by native code
│   ├── MainMode/              #   (the race) same layout
│   ├── Title/ MSelect/ Options/ Record/ ReplayGallery/ AdvTelop/ Champagn/ …
│   └── hooks.toml             #   global interception points (time, files, rendering, sound, input)
│
├── tools/                     # ═══ "RAW DECOMPILATION" SIDE: the pipeline ═══
│   ├── importer/              #   checks input/ against manifest/, maps PE modules, reads CAB/MSZIP
│   ├── lifter/                #   x86 (incl. x87 and SSE) → IR → C++; reads analysis/, writes generated/
│   ├── disasm/                #   the lifter's x86 decoder
│   ├── ghidra-export/         #   headless Ghidra: exports symbols/xrefs to an IGNORED folder (candidates)
│   ├── oracle/                #   runs the ORIGINAL exe under Wine and observes it (see §8)
│   ├── patcher/               #   patches to the original exe for testing (trace hooks, deterministic mode) — never in the final build
│   ├── trace/                 #   capture and comparison of traces, original vs recompiled
│   └── common/
│
├── scripts/                   # glue: one script = one step
│   ├── fetch_deps.sh          #   SDL3, Ghidra, Unicorn, sr2-patcher… into extern/, pinned
│   ├── import.py              #   input/ → generated/image/
│   ├── recompile.py           #   generated/image/ + analysis/ → generated/cpp/
│   ├── build.py               #   --platform pc|switch|… ; output in build/<platform>/
│   ├── seed_scan.py           #   proposes seeds from a trace
│   ├── run_original.sh        #   runs the original under Wine (see §8)
│   └── check_no_game_data.sh  #   pre-commit hook: refuses files derived from the game
│
├── generated/                 # [IGNORED] pipeline output
│   ├── image/                 #   mapped modules, unpacked data
│   └── cpp/                   #   recompiled C++: one subfolder per module
│
├── src/                       # ═══ COMMON TO ALL PLATFORMS ═══
│   ├── runtime/               #   registers, flags, FPU/SSE, 32-bit guest memory, stack, indirect dispatch, module loader
│   ├── win32/                 #   the Windows APIs actually used: kernel32, ole32/COM, winmm (time), minimal user32, registry
│   ├── musashi/               #   native reimplementation of the COM servers, same vtables as the original
│   │   ├── gamed3d/           #     pre-transformed 2D (FVF 0x1c4) + neutral render command queue
│   │   ├── gamegl/            #     untransformed 3D, matrices, projection; + MGLBackground (sky, sea)
│   │   ├── input/             #     action model (ids 0 to 12) and neutral sources
│   │   ├── sound/             #     effects and streams (MGSound) + music tracks (MGAudio, via WAV)
│   │   └── network/           #     MGNetWk (taken from the patcher: net/sr2net.c, MIT)
│   ├── hal/                   #   INTERFACES each platform implements (see §5)
│   │   ├── video.h  audio.h  input.h  filesystem.h  timing.h  log.h
│   ├── game/                  #   native game-specific code: BINDATA file loader, SR2.CFG config, fixes, options
│   ├── app/                   #   fixed 60 Hz accumulator loop, launcher, game folder selection
│   └── trace/                 #   common trace format (original and recompiled)
│
├── platform/                  # ═══ PLATFORM-SPECIFIC ═══
│   ├── README.md              #   contract: what a platform must provide
│   ├── _template/             #   skeleton to copy
│   ├── pc/                    #   reference target: SDL3 + OpenGL/Vulkan
│   │   ├── CMakeLists.txt  main.cpp  README.md
│   │   └── video/ audio/ input/ system/
│   ├── switch/                #   libnx / devkitPro
│   │   ├── CMakeLists.txt  main.cpp  README.md
│   │   ├── video/ audio/ input/ system/
│   │   └── overrides/         #     replaces a common file (same relative path) when the platform requires it
│   └── <other>/
│
├── tests/                     # ═══ AUTOMATED TESTS ═══
│   ├── unit/                  #   runtime, win32, musashi — no game needed
│   ├── lifter/                #   minimal x86 → expected result (flags, x87, SSE, rounding)
│   ├── emu/                   #   original functions under Unicorn vs recompiled (one per function, uctest.py method)
│   ├── oracle/                #   original under Wine vs recompiled
│   │   ├── scenarios/         #     deterministic scenarios: startup, menu, N race frames
│   │   └── expected/          #     HASHES of traces and captures, never the images
│   ├── regression-builds/     #   same scenarios on the us, au, digicube builds
│   ├── platform/pc/  platform/switch/   # mocks, no GPU required
│   └── scripts/
│
├── docs/                      # design documentation, committed
│   ├── design.md              #   authoritative (see rules.md)
│   ├── getting-started.md  adding-a-platform.md  trace-format.md  issues.md
│
├── cmake/   patches/          # CMake modules; patches on pinned dependencies
├── extern/                    # [IGNORED] cloned, pinned dependencies (SDL3, Unicorn, sr2-patcher, Ghidra)
├── build/                     # [IGNORED] build/<platform>/…
├── traces/  dumps/            # [IGNORED] raw captures
└── .github/workflows/         # CI: per-platform build + unit/lifter/emu tests (oracle stays local)
```

---

## 5. "Common" then "specific": how it fits together

```
generated/cpp/  ──┐
src/runtime/    ──┤
src/win32/      ──┤
src/musashi/    ──┼──▶  libsr2core  ──▶  + platform/<name>/  ──▶  <name> executable
src/game/       ──┤                       (implements src/hal/*)
src/app/        ──┘
```

1. **`src/` contains no platform-specific calls** (no SDL, libnx, real Windows API). It only talks to `src/hal/*`.
2. **`src/musashi/` replaces the Musashi DLLs**: the recompiled game code calls the same vtables as the original, but they
   lead to native code that emits neutral commands (rendering, audio streams, input actions). No platform needs to know DirectX.
3. **`platform/<name>/`** implements `hal/` and provides `main.cpp`. Nothing else.
4. **One-off deviation**: a replaced common file goes in `platform/<name>/overrides/` at the same relative path.
5. **Adding a platform**: copy `platform/_template/`, implement `hal/`, add one line to the root `CMakeLists.txt`.
6. **One build folder per platform**: `build/<platform>/`.
7. **2D in a logical 640x480 space**, scaled by the backend (the engine assumes 640x480 everywhere); fixed 60 Hz loop, no QPC spin.

---

## 6. Workflow

```
 1. STUDY        Ghidra + disassembly + traces of the original   → study/
 2. PROMOTION    proven hypothesis                               → analysis/<module>/
 3. EXTRACTION   scripts/import.py     input/                    → generated/image/
 4. LIFTING      scripts/recompile.py  analysis/ + image         → generated/cpp/
 5. BUILD        scripts/build.py --platform pc
 6. ORACLE       same scenario on the original (Wine) and the recompiled build, compare hashes
 7. LOOP         mismatch → fix analysis/ or tools/lifter/, never generated/
```

Suggested order of work: native file loader → Musashi backends → exe → screen DLLs
(shortest first) → `MainMode.dll` last.

| Test level | Where | Needs the game | In CI |
|---|---|---|---|
| Unit (runtime, win32, musashi) | `tests/unit` | No | Yes |
| Lifter, instruction by instruction | `tests/lifter` | No | Yes |
| Original function under Unicorn vs recompiled | `tests/emu` | Yes | No |
| Full scenario, original vs recompiled | `tests/oracle` | Yes | No |
| Other builds (us, au, digicube) | `tests/regression-builds` | Yes | No |

---

## 7. Promotion rule `study/` → `analysis/`

An entry is promoted only if it cites **proof** in a comment (trace, xref, test).
Seeds are bare addresses, one per line, with a header saying how they were found
and on which build (`eu-p3`). Addresses for the other builds are derived from the mapping table in `study/reference/`.

---

## 8. Letting the LLM run and observe the original exe (Linux)

Goal: the LLM launches the original, sends it input, **looks at the screen** and reads traces, with no human in the loop.
On Linux the practical route is **Wine + a virtual display**, driven by scripts in `tools/oracle/`.

### 8.1 Installation (once)

```bash
sudo apt install wine wine32 xvfb xdotool ffmpeg imagemagick x11-utils mesa-utils
# Fedora: dnf install wine xorg-x11-server-Xvfb xdotool ffmpeg ImageMagick xwd
# dedicated 32-bit Wine prefix, separate from any other use:
export WINEPREFIX=$HOME/.wine-sr2 WINEARCH=win32
wineboot -i
```

Game dependencies: DirectX 6 (DirectDraw/Direct3D 3), DirectInput, DirectSound. Wine provides them.
The patcher documents that the game runs under Wine and Proton once COM is registered (external manifest); reuse its configuration.

### 8.2 Observation loop

```
Xvfb (virtual screen :99, 640x480x24)
   └─ wine "SEGA RALLY 2.exe"            ← the game, with WINEDEBUG for traces
        ├─ xdotool: sends keys, clicks, delays            (input)
        ├─ import -window root / ffmpeg x11grab            (screenshots and video)
        └─ WINEDEBUG=+timestamp,+d3d,+ddraw → file         (call log)
```

Sketch of `scripts/run_original.sh`:

```bash
#!/usr/bin/env bash
# usage: run_original.sh <install_dir> <scenario.txt> <output_dir>
set -euo pipefail
GAME="$1"; SCEN="$2"; OUT="$3"; mkdir -p "$OUT"
export DISPLAY=:99 WINEPREFIX=$HOME/.wine-sr2 WINEARCH=win32
export LIBGL_ALWAYS_SOFTWARE=1            # software rendering: reproducible, no GPU
export WINEDEBUG=-all,+timestamp          # add +d3d,+ddraw as needed
Xvfb :99 -screen 0 640x480x24 & XVFB=$!
cd "$GAME" && wine "SEGA RALLY 2.exe" >"$OUT/wine.log" 2>&1 & GAMEPID=$!
sleep 5
while read -r cmd arg; do                 # scenario: "key Return", "wait 2", "shot menu"
  case "$cmd" in
    key)  xdotool key "$arg" ;;
    hold) xdotool keydown "$arg" ;;
    rel)  xdotool keyup "$arg" ;;
    wait) sleep "$arg" ;;
    shot) import -window root "$OUT/$arg.png" ;;
  esac
done < "$SCEN"
kill $GAMEPID $XVFB 2>/dev/null || true
```

The LLM then reads the `.png` files with its image-reading tool, reads `wine.log`, and adjusts the scenario.

### 8.3 What the LLM can observe

- **Screenshots** at each step (menu, selection, race): checks that the expected screen is displayed.
- **Video**: `ffmpeg -f x11grab -video_size 640x480 -i :99 output.mp4`, then key-frame extraction.
- **Call log**: `WINEDEBUG=+relay,+d3d,+ddraw,+dsound` (very large: filter with `grep`, limit to a time window).
- **Files touched**: `strace -f -e trace=openat -o files.log wine …` to verify the file contract.
- **Game traces**: the patcher provides the `frametrace`, `d3dtrace` and `gltrace` diagnostics; they log the original's behaviour.
- **Debugging**: `winedbg --gdb` + scripted GDB to set breakpoints on addresses from `analysis/` and read registers.

### 8.4 For reliable comparisons

- **Software** rendering (`LIBGL_ALWAYS_SOFTWARE=1`) and a fixed resolution: captures are comparable from one run to the next.
- Compare by **frame hash** or image difference with a tolerance (`compare -metric RMSE`), never by eye alone.
- The game simulates at 60 Hz but does not wait for vblank under Wine: base the scenario clock on the **frame number**
  (trace hook) rather than on `sleep`.
- Short, deterministic scenarios: startup, menu, N race frames with the same inputs.
- Never commit captures: only hashes go in `tests/oracle/expected/`.

### 8.5 Alternatives

- **Windows virtual machine (QEMU/KVM)**: more faithful to Windows 98/XP/10, useful if Wine diverges; input and captures via the QEMU monitor or VNC.
- **Unicorn emulation** (the patcher's `tools/uctest.py` method): runs an isolated function without launching the game, ideal for `tests/emu`.
- **Run the recompiled exe** with the same `run_original.sh`: only the launched binary changes, the scenario and comparisons are identical.

### 8.6 Using it with Claude Code

- Claude Code runs on **your Linux machine**: it launches `run_original.sh` directly and reads the images and logs.
- Put in `CLAUDE.md` the test command, the location of `input/eu/` and the rule "never commit `traces/` or `dumps/`".
- The display tools need a virtual screen (Xvfb): that is what allows running without a desktop and in local CI.

---

## 9. Minimal `.gitignore`

```gitignore
CLAUDE.md
extern/
third_party/
vendor/

# The game and everything derived from it: a legal matter, not tidiness
input/*
!input/.gitkeep
generated/
extracted/
traces/
dumps/
*.m2tr

# Game binaries (explicit exceptions if a Windows tool is committed)
*.exe
*.dll
*.cab
*.mdl
*.txr

# Local analysis
*.gpr
*.rep/
*.gzf
ghidra_*/

# Build
build/
build-*/
cmake-build-*/
CMakeCache.txt
CMakeFiles/
compile_commands.json
*.o
*.a
*.so
*.pdb
*.obj
*.lib

__pycache__/
*.pyc
.DS_Store
```

---

## 10. Legal reminder

No Sega code, binary, texture, sound, disassembly or pseudo-C in the repository. The user supplies
their own copy of the game, the importer checks its hashes and refuses any other file. Every third-party
dependency (including `sr2-patcher`, MIT) is listed in `THIRD_PARTY.md` with URL, commit and license;
GPL code is read for reference but never copied.
