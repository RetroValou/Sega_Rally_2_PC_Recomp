# SEGA Rally Championship 2 on the PS Vita — installing and playing

This guide is for players who have the application (`sr2.vpk`) and want to play. You do
not need to build anything. The game's files (its data, pictures, sounds and music) are not in
the application: you make them yourself, from **your own discs**, with one script, then copy
them to the console.

## What you need

- A PS Vita or PS TV that runs homebrew (HENkaku / Ensō), with
  [VitaShell](https://github.com/TheOfficialFloW/VitaShell/releases).
- About **1 GB** free on `ux0:`.
- **Your two discs of the PC game, European release** (the one the port is made for; other
  releases are refused), as disc images:
  - disc 1 (install): an `.iso`, or a `.cue` with its `.bin`;
  - disc 2 (play): a `.cue` with its `.bin` **including the audio tracks**: the game's music
    is on them. An `.iso` of disc 2 has no music.
- A computer (Windows, macOS or Linux) with [Python 3.11 or newer](https://www.python.org/downloads/)
  and an internet connection the first time (the script downloads sr2-patcher, a free tool).
- `prepare_game.py`, the one file of this project that makes the game's files:
  [scripts/prepare_game.py](../../scripts/prepare_game.py) (download that file alone; nothing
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

(Windows: `py prepare_game.py SR2_DISCS SR2_GAME`.) It takes a few minutes: it finds the two
discs, installs the game into `SR2_GAME`, rips the music, applies the patches the port is made
for, and checks every file. It ends with `done: ... is the port's game folder.` Anything else
is said plainly (wrong release, a disc missing); nothing is written to your discs.

Without disc 2: `--no-music` (the game runs without its music).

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

## If it does not work

- **It closes at once, or a message says the files are missing:** check that
  `ux0:data/sr2/SEGA RALLY 2.exe` exists (step 2), and `ur0:data/libshacccg.suprx` (step 3).
  On the computer, `python3 prepare_game.py --check SR2_GAME` checks the folder again.
- **Slow or uneven in races:** choose **Classic** at the start screen.
- **Anything else:** set `log=1` in `options.txt`, start again, and keep `sr2.log`.

## Licence

The application links vitaGL, vitaShaRK (LGPL-3.0) and SceShaccCgExt (GPL-3.0): the
application is under the GPL-3.0, its source is this project
(https://github.com/RetroValou/Sega_Rally_2_PC_Recomp). SEGA Rally Championship 2 is SEGA's.
