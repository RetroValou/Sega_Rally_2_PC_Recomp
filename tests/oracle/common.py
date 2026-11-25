"""Paths and helpers shared by the oracle scripts (run, compare, noise). The
game folder's layout (exe name, files the game writes, the hook) is
scripts/patch_game.py's, which builds it: imported from there, not copied."""
from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from patch_game import EXE, HOOK_DIR, HOOK_DLL, MUTABLE, md5  # noqa: E402

__all__ = ["EXE", "HOOK_DIR", "HOOK_DLL", "MUTABLE", "md5", "ROOT", "GAMES", "RAW", "PRISTINE", "EXTERN", "WINE",
           "WINESERVER", "WINEPREFIX", "RECOMP_BIN", "TRACES", "winpath", "wine_env", "wine_version", "require",
           "SLOTS", "slot_dir", "prepare_slot"]

GAMES = ROOT / "games"
# SR2_GAME_DIR (a study, 2026-11-25): another game folder made by scripts/prepare_game.py (another
# disc dump, another language), with its own .pristine/ (scripts/prepare_game.py --pristine); the
# reference stays games/Raw_Comparison (rules.md #31)
RAW = Path(os.environ["SR2_GAME_DIR"]).resolve() if os.environ.get("SR2_GAME_DIR") else GAMES / "Raw_Comparison"
PRISTINE = RAW / ".pristine"            # the mutable files as built, restored before each run
EXTERN = ROOT / "extern"
WINE = EXTERN / "wine" / "bin" / "wine"
WINESERVER = EXTERN / "wine" / "bin" / "wineserver"
WINEPREFIX = EXTERN / "wine-prefix"
RECOMP_BIN = Path(os.environ["SR2_RECOMP_BIN"]).resolve() if os.environ.get("SR2_RECOMP_BIN") \
    else ROOT / "build" / "linux" / "sr2"      # another native build (the guest window, PCR-20)
TRACES = ROOT / "traces"
SLOTS = ROOT / "build" / "slots"         # one folder per parallel run (run.py)


def winpath(p: Path) -> str:
    """Unix path as the game sees it through Wine's Z: drive."""
    return "Z:" + str(Path(p).resolve()).replace("/", "\\")


def wine_env(display: str | None = None, winedebug: str = "-all") -> dict:
    """The game's whole environment, the same in every run: the exe's CRT
    copies each variable to its own heap block before the game starts, so a
    variable more or a longer value moves what the game allocates, and the
    attract's demo 4 reads memory whose content that changes (2026-10-25).
    Nothing is inherited from the shell that started run.py."""
    env = {"HOME": os.environ.get("HOME", "/tmp"), "PATH": "/usr/local/bin:/usr/bin:/bin", "LANG": "C.UTF-8"}
    env.update(WINEPREFIX=str(WINEPREFIX), WINEDEBUG=winedebug,
               LIBGL_ALWAYS_SOFTWARE="1",     # llvmpipe: same pixels on every machine and run
               # winedbg disabled: a crash ends the game instead of waiting in the debugger
               WINEDLLOVERRIDES="dinput=n,b;winemenubuilder.exe=d;winedbg.exe=d")
    if display:
        env["DISPLAY"] = display
    return env


def wine_version() -> str:
    try:
        return subprocess.run([str(WINE), "--version"], capture_output=True, text=True).stdout.strip()
    except OSError:
        return "?"


def require(path: Path, hint: str) -> None:
    if not path.exists():
        raise SystemExit(f"missing {path.relative_to(ROOT)}: {hint}")


def slot_dir(k: int) -> Path:
    return SLOTS / f"slot{k}"            # one digit: every slot's game path has the same length


def prepare_slot(k: int) -> tuple[Path, Path]:
    """A fresh place for one run, so runs go in parallel and none writes
    games/Raw_Comparison or extern/wine-prefix. The game is a mirror of
    Raw_Comparison: real folders, a symbolic link per file (no game byte is
    copied, rules.md #31), the mutable files copied from .pristine/; only
    what patch_game.py installed (listing.json) is mirrored, so the leftovers
    of an older run and the ddraw recorder are not. The Wine prefix is a
    copy of extern/wine-prefix (~1 s). Returns (game folder, prefix)."""
    base = slot_dir(k)
    game, prefix = base / "game", base / "prefix"
    for d in (game, prefix):
        if d.exists():
            shutil.rmtree(d)
    listing = json.loads((PRISTINE / "listing.json").read_text())
    for name in listing:
        src = RAW / name
        if src.is_dir():
            for d, dirs, files in os.walk(src):
                rel = Path(d).relative_to(RAW)
                (game / rel).mkdir(parents=True, exist_ok=True)
                for f in files:
                    if rel == Path("MUSASHI") and f.lower() == "ddraw.dll":
                        continue
                    (game / rel / f).symlink_to(Path(d) / f)
        elif src.exists():
            game.mkdir(parents=True, exist_ok=True)
            (game / name).symlink_to(src)
    for name in MUTABLE:
        (game / name).unlink(missing_ok=True)
        if (PRISTINE / name).exists():
            shutil.copy2(PRISTINE / name, game / name)
    subprocess.run(["cp", "-a", str(WINEPREFIX), str(prefix)], check=True)
    return game, prefix
