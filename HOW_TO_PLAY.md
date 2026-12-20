# SEGA Rally Championship 2 on the PS Vita and the Nintendo Switch — installing and playing

This guide is for players who have the application (`sr2.vpk` for the PS Vita, `sr2.nro` for the
Nintendo Switch) and want to play. You do not need to build anything. The game's files (its data,
pictures, sounds and music) are not in the application: you make them yourself, from **your own
discs**, with one script, then copy them to the console.

Step 1 (the game's files, on a computer) is the same for both consoles; then follow
[the PS Vita's part](#the-ps-vita) or [the Nintendo Switch's](#the-nintendo-switch).

## What you need

- The console:
  - a PS Vita or PS TV that runs homebrew (HENkaku / Ensō), with
    [VitaShell](https://github.com/TheOfficialFloW/VitaShell/releases), and about **1 GB** free
    on `ux0:`;
  - or a Nintendo Switch that runs homebrew (Atmosphère and its Homebrew Menu), with about
    **1 GB** free on the SD card and a way to copy files to it (the SD card in the computer, or
    over USB with a file manager such as DBI's MTP mode).
- **Your two discs of the PC game, European release** (the one the port is made for; other
  releases are refused), as disc images:
  - disc 1 (install): an `.iso`, or a `.cue` with its `.bin`;
  - disc 2 (play): a `.cue` with its `.bin` **including the audio tracks**: the game's music
    is on them. An `.iso` of disc 2 has no music.
- A computer (Windows, macOS or Linux) with [Python 3.11 or newer](https://www.python.org/downloads/)
  and an internet connection the first time (the script downloads sr2-patcher, a free tool).
- `prepare_game.py`, the one file of this project that makes the game's files:
  [scripts/prepare_game.py](scripts/prepare_game.py) (download that file alone; nothing
  else of the project is needed).

### Making the disc images

Any tool that reads a CD into `.cue` + `.bin` with its audio tracks works, for example:
- Windows: ImgBurn, « Create image file from disc »;
- Linux: `cdrdao read-cd --read-raw --datafile disc2.bin disc2.toc`, then
  `toc2cue disc2.toc disc2.cue`.

Put the images of both discs in one folder, say `SR2_DISCS`.

## 1. Make the game's files (on the computer)

Open a terminal (Windows: « Command Prompt ») in the folder holding `prepare_game.py` and run:

```
python3 prepare_game.py SR2_DISCS SR2_GAME
```

- `SR2_DISCS`: the folder holding your disc images (the `.iso`, `.cue` and `.bin` files);
- `SR2_GAME`: the folder to create, where the game's files are written (it must not exist yet,
  or be empty).

Both can be full paths, for example `python3 prepare_game.py ~/Downloads/SR2_DISCS ~/SR2_GAME`
(Windows: `py prepare_game.py C:\SR2_DISCS C:\SR2_GAME`). It takes a few minutes: it finds the two
discs, installs the game into `SR2_GAME`, rips the music, applies the patches the port is made
for, and checks every file. It ends with `done: ... is the port's game folder.` Anything else
is said plainly (wrong release, a disc missing); nothing is written to your discs.

Without disc 2: `--no-music` (the game runs without its music).

# The PS Vita

## 2. Copy them to the console

With VitaShell (USB or FTP: press SELECT), copy **the contents** of `SR2_GAME` into
`ux0:data/sr2/`, so that the file `ux0:data/sr2/SEGA RALLY 2.exe` exists (not
`ux0:data/sr2/SR2_GAME/...`). The `*.bak` files may be left out; the `music` folder must be
copied.

## 3. The shader compiler (once per console)

The application compiles its shaders on the console with a system file it is not allowed to
carry: `libshacccg.suprx`. Install
[SharkF00D](https://github.com/Rinnegatamante/SharkF00D/releases) and run it once: it puts that
file in `ur0:data/`. Other homebrew built on vitaGL need it too: if one already runs on your
console, it is there.

## 4. Install and start

Install `sr2.vpk` with VitaShell (open it and confirm), then start **SEGA Rally 2** from the
LiveArea.

- The first start prepares vitaGL's shader cache (`ux0:data/shader_cache/`): it can take a few
  minutes on a slow card. **Let it finish**: an interrupted first start leaves it incomplete.
- A screen asks for the picture: **Enhanced** (the default: smooth edges, sharper textures,
  scenery and cars drawn farther), **Classic** (the original picture, the fastest), or
  **Enhanced options** to set each one. The choice is kept for the next start.
- If the game's files or the shader compiler are missing, a message says so; press START.

## Controls

| Vita | Game |
|---|---|
| left stick | steering |
| d-pad left / right | steering at full lock; the menus |
| right stick up / down | accelerator / brake |
| R / L | accelerator / brake (full) |
| cross | shift up, confirm |
| square | shift down |
| circle | handbrake, back |
| triangle | view |
| START / SELECT | start / back |

The bindings can be changed in the game's own controller menus.

## The save

The game saves its settings, records and championship in `ux0:data/sr2/SR2_SAVE.DAT`. The
port writes it each time the game changes screen (a menu, the end of a race), so closing the
application from the LiveArea loses at most the race in progress.

## Settings (optional)

`ux0:data/sr2/port/options.txt` is written at the first start, every line a comment: remove the
`#` of a line to change its value. The useful ones:

| Line | What |
|---|---|
| `lang=1` | the game's text: 0 English, 1 French, 2 German, 3 Italian, 4 Spanish |
| `log=1` | write `ux0:data/sr2/port/sr2.log` (what to send with a bug report) |

The picture's choice is in `ux0:data/sr2/port/graphics.txt` (the start screen writes it).

## Licence

The application links vitaGL, vitaShaRK (LGPL-3.0) and SceShaccCgExt (GPL-3.0): the
application is under the GPL-3.0, its source is this project
(https://github.com/RetroValou/Sega_Rally_2_PC_Recomp). SEGA Rally Championship 2 is SEGA's.

# The Nintendo Switch

## 2. Copy them to the console

Copy **the contents** of `SR2_GAME` into `sdmc:/switch/sr2/` on the SD card, so that the file
`sdmc:/switch/sr2/SEGA RALLY 2.exe` exists (not `sdmc:/switch/sr2/SR2_GAME/...`). The `*.bak`
files may be left out; the `music` folder must be copied. Then copy `sr2.nro` into
`sdmc:/switch/`.

With the SD card in the computer, any file manager does it. Over USB (DBI's MTP mode, for
example), copy the folder as it is; if a copy stops halfway, copy again the files that are
missing or smaller.

## 3. Start

Open the Homebrew Menu **through a game: hold R while starting any game**, then choose
**SEGA Rally 2**. Started from the album instead, the Homebrew Menu runs with far less memory,
and the game may not start.

- At each start a bar reads « Compiling shaders, please wait... » for a second or two: the
  console keeps no shader cache, so the drawing programs are made then, not in the races.
- A screen asks for the picture: **Enhanced** (the default: smooth edges (FXAA), sharper
  textures, scenery and cars drawn three times farther), **Classic** (the original picture),
  or **Enhanced options** to set each one. **A** chooses, **B** goes back, **X** in the options
  restores their defaults. The choice is kept for the next start.
- Handheld, the picture is 1280x720; docked, 1920x1080. Docking or undocking during the game
  changes it at once (a picture may be lost at the change).

## Controls

| Switch | Game |
|---|---|
| left stick | steering; the menus |
| d-pad left / right | steering at full lock; the menus |
| R or ZR / L or ZL | accelerator / brake (full) |
| right stick up / down | accelerator / brake (by how far) |
| A | shift up, confirm |
| Y | shift down |
| B | handbrake, back |
| X | view |
| + / − | start / back |

As on the Switch's own games, **A** (the right button) confirms and **B** (the bottom one) goes
back. The handheld console, a Pro Controller and a pair of Joy-Con all work this way. The
bindings can be changed in the game's own controller menus.

**One Joy-Con held sideways** works too, recognised by itself: its buttons are taken by where
they sit when held sideways (the right one shifts up and confirms, the bottom one is the
handbrake and goes back, the left one shifts down, the top one is the view), **SR** accelerates,
**SL** brakes, **+** or **−** is start, the stick steers.

### Two players

The game's two-player mode (a split screen) takes the first two controllers: player 1 is the
first controller (or the handheld console), player 2 the second. Two Joy-Con taken off the
console count as **one** controller (a pair) at first; to give one to each player, open
**HOME → Controllers → Change Grip/Order** and press **SL + SR** on each Joy-Con, then go back
to the game.

## The keyboard

When a replay is saved, the Switch's keyboard opens for its name: letters, digits and the dot
are kept (the game's own characters), lower case is made upper case. **B** on the keyboard
cancels; the game's own screen is then used.

## The save

The game saves its settings, records and championship in `sdmc:/switch/sr2/SR2_SAVE.DAT`. The
port writes it each time the game changes screen (a menu, the end of a race), so closing the
game from the HOME menu loses at most the race in progress.

## Settings (optional)

`sdmc:/switch/sr2/port/options.txt` is written at the first start, every line a comment: remove
the `#` of a line to change its value. The useful ones:

| Line | What |
|---|---|
| `lang=1` | the game's text: 0 English, 1 French, 2 German, 3 Italian, 4 Spanish |
| `resolution=1080` | the game itself at 1920x1080 (sharper text and pictures docked; heavier) |
| `vsync=0` | the picture does not wait for the screen (may tear) |
| `log=1` | write `sdmc:/switch/sr2/port/sr2.log` (what to send with a bug report) |
| `joy_rotate=0` | a sideways Joy-Con's stick as the console gives it (only if steering is turned a quarter) |

The picture's choice is in `sdmc:/switch/sr2/port/graphics.txt` (the start screen writes it):
delete that file to see the start screen's defaults again.

## Licence

The application links libnx (ISC), Mesa, libdrm_nouveau and glad (MIT) and Dear ImGui (MIT);
its source is this project (https://github.com/RetroValou/Sega_Rally_2_PC_Recomp). SEGA Rally
Championship 2 is SEGA's.
