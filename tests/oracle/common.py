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
           "reset_state"]

GAMES = ROOT / "games"
RAW = GAMES / "Raw_Comparison"
PRISTINE = RAW / ".pristine"            # the mutable files as built, restored before each run
EXTERN = ROOT / "extern"
WINE = EXTERN / "wine" / "bin" / "wine"
WINESERVER = EXTERN / "wine" / "bin" / "wineserver"
WINEPREFIX = EXTERN / "wine-prefix"
RECOMP_BIN = ROOT / "build" / "linux" / "sr2"
TRACES = ROOT / "traces"


def winpath(p: Path) -> str:
    """Unix path as the game sees it through Wine's Z: drive."""
    return "Z:" + str(Path(p).resolve()).replace("/", "\\")


def wine_env(display: str | None = None, winedebug: str = "-all") -> dict:
    env = dict(os.environ)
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


def reset_state() -> list[str]:
    """Restore the mutable files and remove what earlier runs created at the
    top level of games/Raw_Comparison (logs, new replays...). Returns what
    was removed."""
    listing = json.loads((PRISTINE / "listing.json").read_text())
    removed = []
    for entry in RAW.iterdir():
        if entry.name not in listing and entry.name != PRISTINE.name:
            removed.append(entry.name)
            shutil.rmtree(entry) if entry.is_dir() and not entry.is_symlink() else entry.unlink()
    for name in MUTABLE:
        src = PRISTINE / name
        if src.exists():
            shutil.copy2(src, RAW / name)
    return removed
