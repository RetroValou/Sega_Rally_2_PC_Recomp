"""Paths and helpers shared by the oracle scripts (run, compare) and mirrored in scripts/patch_game.py."""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAMES = ROOT / "games"
RAW = GAMES / "Raw_Comparison"
PRISTINE = RAW / ".pristine"            # the mutable files as built, restored before each run
EXTERN = ROOT / "extern"
WINE = EXTERN / "wine" / "bin" / "wine"
WINESERVER = EXTERN / "wine" / "bin" / "wineserver"
WINEPREFIX = EXTERN / "wine-prefix"
HOOK_DIR = ROOT / "tests" / "oracle" / "hook"
HOOK_DLL = ROOT / "build" / "hook" / "dinput.dll"
RECOMP_BIN = ROOT / "build" / "linux" / "sr2"
TRACES = ROOT / "traces"
EXE = "SEGA RALLY 2.exe"
EXE_MD5 = "51b3da97c3c73611d3516b65bb684cb5"

# Files of the game that the game itself writes: restored from PRISTINE before
# every run, so every run starts from the same state.
MUTABLE = ("SR2.CFG", "SR2.DSP", "SR2_SAVE.DAT", "MPDATA.DAT", "MPDATA.TMP")


def md5(path: Path) -> str:
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def winpath(p: Path) -> str:
    """Unix path as the game sees it through Wine's Z: drive."""
    return "Z:" + str(Path(p).resolve()).replace("/", "\\")


def wine_env(display: str | None = None, winedebug: str = "-all") -> dict:
    env = dict(os.environ)
    env.update(WINEPREFIX=str(WINEPREFIX), WINEDEBUG=winedebug,
               LIBGL_ALWAYS_SOFTWARE="1",     # llvmpipe: same pixels on every machine and run
               WINEDLLOVERRIDES="dinput=n,b;winemenubuilder.exe=d")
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
