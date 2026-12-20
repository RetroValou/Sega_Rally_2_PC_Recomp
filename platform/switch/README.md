# platform/switch — the Nintendo Switch host

The recompiled game as a homebrew `.nro` for the Nintendo Switch (design
D16, M6). It is the same lifted game as `platform/linux` and `platform/vita`:
the exe's lift and the 31 DLL lifts linked into one executable, pcrecomp's
win32hle with the guest's memory in a 128 MB window of the heap (D12,
PCR-20), `src/dx6`, and `platform/gl`'s renderer on **Mesa** (devkitPro's
`switch-mesa`, the nouveau driver) through EGL.

**State (2026-12-06):** builds and links: `build/switch/sr2.nro` (37.9 MB; the
ELF's code 37.2 MB, data and bss 19.5 MB, then the 128 MB guest window). Not run
yet: no console or emulator here. The target is the fast build, as the Vita's
release (owner): `FAST=1` and the start screen (Enhanced, Classic, the enhanced options)
are the defaults, the measuring apps (`PROF=1`, `BENCH=1`) `ENHANCED=1` without the screen.
First goal: the title screen on the console.

## What it needs

- **devkitPro** with devkitA64 and libnx (`$DEVKITPRO`, default
  `/opt/devkitpro`): a prerequisite installed by the user, as VitaSDK is for
  the Vita (https://devkitpro.org/wiki/Getting_Started). Then:

  ```bash
  sudo dkp-pacman -S switch-dev switch-mesa switch-glad switch-libdrm_nouveau
  ```

- the lift in `generated/pcrecomp` (`scripts/build.py` makes it), and
  `extern/pcrecomp` patched (`scripts/setup.py`, PCR-48 for this host).

## Building

```bash
make -C platform/switch -j4              # fast-inaccuracy, Game HLE, the start screen: build/switch/sr2.nro
make -C platform/switch -j4 PROF=1 BENCH=1 OUT=../../build/switch_diag_enh NRO=sr2_diag_enh   # the bench app
make -C platform/switch -j4 FAST=0 ENHANCED=0 OUT=../../build/switch_exact   # the exact build
```

The whole lift is compiled for AArch64 at `-O2` (tens of minutes at `-j4`
on this PC, not timed). A whole-lift build is better capped in memory (memory note « Lift
builds and OOM »):
`systemd-run --user --scope -p MemoryMax=9G -p MemorySwapMax=0 make ...`.

The `.nro` holds the lifted game code, game-derived like `generated/`
(rules.md #8): it is never distributed.

## The NRO's icon

Your own image in `platform/switch/logo/`, named `icon.jpg`, `icon.jpeg` or `icon.png`, becomes
the icon the Homebrew Menu shows: the build makes it a 256x256 baseline JPEG (ImageMagick's
`convert`, stretched if it is not square) in `$(OUT)/icon.jpg` and puts it in every `.nro` it
makes. No image: libnx's default icon. That folder's images are never committed (`.gitignore`:
everything but its `.gitkeep`); do not put there a logo or image taken from the game or its
discs: it is Sega's (rules.md #8).

## On the console

For players, step by step: [HOW_TO_PLAY.md](../../HOW_TO_PLAY.md) « The Nintendo Switch ». In detail:

1. A console that runs homebrew (Atmosphère and the Homebrew Menu).
2. The game's files, from the user's own discs (`scripts/prepare_game.py`,
   HOW_TO_PLAY.md), copied to `sdmc:/switch/sr2/` (`SEGA RALLY 2.exe` directly
   in it).
3. `sr2.nro` anywhere under `sdmc:/switch/`, started from the Homebrew Menu.
   **Started as a title (hold R while starting a game)**, not from the album:
   the album's applet mode leaves far less memory.
4. Or sent from the PC, its log printed there:
   `$DEVKITPRO/tools/bin/nxlink -s -a <switch-ip> build/switch/sr2.nro`.

The port's own files are in `sdmc:/switch/sr2/port/`: `sr2.log` (when not
sent by nxlink) and `options.txt` (written once, every switch commented at its
default; the same reading as the Vita's).

## The picture's size (owner, 2026-12-06: the console's resolution, followed when docked or undocked)

The game runs at **1280x720** (960x720 in 4:3; `resolution=1080` in options.txt
makes it 1920x1080), docked or not: its size table (sr2-patcher's resolution
patch, in guest memory) offers only those two, SR2.CFG's `Resolution` is set to
the 16:9 one (`system/resolution.c`). The picture is drawn at the **screen's
own size**: 1920x1080 docked, 1280x720 handheld, followed live. At a change of
mode the window's buffers are made again on the render thread (`window_follow`,
hal_switch.c), and `platform/gl` draws at the new size from the next frame
(`gl_host_render_size`: the game's pixels, its viewports, scissors and clears,
scaled; its positions are already in GL's space). The geometry is then sharp
at 1080p; the textures and the 2D stay the game's, scaled. `render_follow=0`
draws at the game's size, scaled by the present. 🔶 Not seen on the console yet.

## The start screen and the shaders (owner, 2026-12-06: « fais comme sur vita »)

The app the player starts (`MENU=1`, not the measuring ones) opens on the Vita's
start screen (`screens/ui.cpp`, `screens/graphics.c`, Dear ImGui from
`extern/imgui`, fetched by `scripts/setup_vita.py`): **Enhanced**, **Classic**,
**Enhanced options** (the distances, antialiasing, mipmaps, anisotropy); A
confirms, B goes back, X resets the options. The choice is kept in
`port/graphics.txt`; a line of `options.txt` still wins.

Then every drawing program is made, with a « Loading shaders » bar, **at each
start**: devkitPro's Mesa is built without its shader cache (its
`disk_cache.c` is empty in `libEGL.a`), and without this step each program
was compiled at its first draw, in the loadings and at the race's start (the
owner saw them very slow). The cases drawn are remembered in
`port/programs.txt`, made with the known ones at the next start.

The antialiasing (`msaa`, the start screen's « Antialiasing »): 1 **FXAA**, the
default, a pass of platform/gl's present over the race's frames
(`gl_host_post_aa`; the menus' text stays sharp); 2 or 4, MSAA, a multisampled
framebuffer object in platform/gl (`gl_host_fbo_samples`), resolved into the
picture's texture before it is shown or read back: devkitPro's Mesa offers no
multisampled window (« no 4x multisampled config », seen on the console), and
4x in that object made the game slow (owner): FXAA by default since. The window stays plain, so the
start screen's choice needs no new context. The context is made on the game's
thread for these screens, then let go for the render thread.

## Controls

Two players (owner, 2026-12-06: the game's split screen): player 1 is Npad No1
or the handheld, player 2 No2, Xbox pads 0 and 1 for the target's XInput patch;
player 2's pad is there once connected. Each may hold the handheld, a Pro
Controller, a Joy-Con pair or **one Joy-Con sideways**, detected without a
setting (its style, or a pair with one half connected): its buttons are turned
to where they sit sideways (the one on the right confirms), SR accelerates, SL
brakes, + or - is Start, its stick steers, turned a quarter here (HID gives
it as held upright, seen on the console; `joy_rotate=0` leaves it so). Two
detached Joy-Con are one player's pair by default: for one each, the system's
HOME → Controllers → Change Grip/Order (owner's choice: nothing in the game).
The start screen reads both players the same way (`sr2_nx_pad_read`).
sr2.log says each player's controller when it changes.

A controller is one Xbox pad for the target's XInput patch. A (right) confirms, the Xbox A,
and B (bottom) goes back, its B, as the Switch's own games (owner); Y is its X,
X its Y; + Start, - Back. **R and ZR accelerate, L and ZL brake** (owner: both
shoulders of a side, digital); the right stick's y is an analog accelerator
(up) and brake (down); the d-pad's left and right steer at full lock, as on
the Vita.

## The keyboard (owner, 2026-12-06)

When the game asks for a name (saving a replay), the system's keyboard opens,
as on the Vita (`screens/swkbd.c`, libnx's `swkbd` applet on a thread of its
own). Its text, once confirmed, is typed into the game's field (A-Z, 0-9 and
« . »; the rest dropped), then RETURN. Cancelled: nothing typed, B goes back.

## Files

| File | What it does |
|---|---|
| `system/nx_host.h` | the game's folder (`sdmc:/switch/sr2`), the screen's size, the functions the files share |
| `system/main.c` | the log (nxlink or `sr2.log`), the options' template, the game on a thread of its own (16 MB stack), a text screen when the game's files are missing |
| `system/hal_switch.c` | `src/hal`: the controllers (libnx pad), the sound (audout, 44.1 → 48 kHz), EGL and Mesa for `platform/gl` (`gl_host.h`, compatibility profile, ES 2.0 if refused), options.txt |
| `system/posix.c` | `pread` and `futimens`, which newlib and libnx lack (win32hle's MapViewOfFile and SetFileTime) |
| `system/resolution.c` | the two sizes chosen at start (docked or handheld) and written into the game's size tables and SR2.CFG (the Vita's resolution.c with the Switch's sizes) |
| `measure/bench.c`, `measure/prof_wrap.c` | `BENCH=1`, `PROF=1`: the Vita's bench and probe waits (copies) |
| `screens/ui.cpp`, `screens/graphics.c` | the start screen and the « Loading shaders » bar (the Vita's, with libnx's pad, EGL's swap and the window's size) |
| `screens/swkbd.c` | the system's keyboard (libnx's swkbd applet) when the game asks for text (a replay's name), its text typed into the game's field as keys (the Vita's ime.c) |
| `system/cores.c` | the game's thread on core 0, the render thread on core 1, every other `pthread_create`d thread on core 2 (`--wrap=pthread_create`) |
| `Makefile` | the lifts, win32hle, `src/dx6`, `platform/common`, `platform/gl`, linked with libnx's `switch.specs`; `elf2nro` and `nacptool` make the `.nro` |

## What bit (2026-12-06)

- **GCC 16.1 for AArch64 crashes** (internal compiler error in
  `aarch64_function_arg_alignment`, at `-O0` too) when a call's argument is
  arithmetic on a value of pcrecomp's `aligned(1)` memory types:
  `f(MEM32(a) + 1)` crashes, `f(MEM32(a))` does not, a cast does not help.
  `src/hle/hle_common.h` gives our HLE code the same accesses through a packed
  member of plain type on AArch64 (the same machine code on a small case). The
  lifts never pass such arguments and keep pcrecomp's macros.
- `hle_neon_exact` read the ARMv7 FPSCR (`vmrs`): AArch64 has no such
  instruction, and its vector lanes follow the scalar FPCR anyway (exact).
- newlib defines `UTIME_OMIT` for Cygwin and RTEMS only (PCR-48).
- Our header was first called `switch.h`, which hid libnx's `<switch.h>`:
  `system/nx_host.h`.

## Not done yet

- Checked on the console: nothing yet (2026-12-06).
- The screenshots of the Vita's diagnostics app.
- The network (M7).
