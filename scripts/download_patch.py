#!/usr/bin/env python3
"""download_patch.py — downloads sr2-patcher into extern/sr2-patcher.

Standalone (stdlib + git). Launched by setup.py, and by patch_game.py when the
patcher is missing. sr2-patcher is MIT-licensed (pairomaniac/sr2-patcher); the
clone is a read-only reference (rules.md #16).

Usage:
    scripts/download_patch.py             clone if absent
    scripts/download_patch.py --force     delete and clone again
    scripts/download_patch.py --ref TAG   clone a given tag/branch instead
    scripts/download_patch.py --dry-run   print what would be done
"""
from __future__ import annotations

import argparse
import datetime
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXTERN = ROOT / "extern"
DEST = EXTERN / "sr2-patcher"
STATE = EXTERN / "installed.json"
URL = "https://github.com/pairomaniac/sr2-patcher"
VERSION = "0.9.1"          # version analysed in the research notes
SCRIPT = "sr2-patcher.py"


def log(msg: str) -> None:
    print(f"[download_patch] {msg}", flush=True)


def warn(msg: str) -> None:
    print(f"[download_patch] ATTENTION: {msg}", file=sys.stderr, flush=True)


def git(*args: str) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], capture_output=True, text=True)


def find_ref() -> str | None:
    out = git("ls-remote", "--tags", URL)
    if out.returncode != 0:
        raise RuntimeError(f"git ls-remote failed: {out.stderr.strip()}")
    tags = [l.split("refs/tags/")[1] for l in out.stdout.splitlines()
            if "refs/tags/" in l and not l.endswith("^{}")]
    return next((t for t in tags if VERSION in t), None)


def ensure_ignored() -> None:
    """extern/ in .gitignore; VS Code's repository scan skips extern/ (rules #6;
    portable settings, same as setup.py's ensure_git_ignored)."""
    gi = ROOT / ".gitignore"
    text = gi.read_text() if gi.exists() else ""
    if not re.search(r"^/?extern/?$", text, re.M):
        gi.write_text(text + ("" if text.endswith("\n") or not text else "\n") + "extern/\n")
        log("extern/ added to .gitignore")
    settings = ROOT / ".vscode" / "settings.json"
    try:
        data = json.loads(settings.read_text()) if settings.exists() else {}
    except ValueError:
        warn(f"{settings} is not plain JSON; make VS Code's repository scan skip extern/ yourself.")
        return
    before = json.dumps(data, sort_keys=True)
    data["git.autoRepositoryDetection"] = "subFolders"
    folders = data.setdefault("git.repositoryScanIgnoredFolders", ["node_modules"])
    if "extern" not in folders:
        folders.append("extern")
    if json.dumps(data, sort_keys=True) != before:
        settings.parent.mkdir(exist_ok=True)
        settings.write_text(json.dumps(data, indent=4) + "\n")
        log("VS Code: extern/ left out of the repository scan")


def record(ref: str, commit: str) -> None:
    try:
        state = json.loads(STATE.read_text())
    except (OSError, ValueError):
        state = {}
    state["sr2-patcher"] = {
        "url": URL, "ref": ref, "commit": commit, "license": "MIT",
        "path": str(DEST), "date": datetime.date.today().isoformat(),
    }
    STATE.write_text(json.dumps(state, indent=2, sort_keys=True) + "\n")


def main() -> int:
    ap = argparse.ArgumentParser(description="Download sr2-patcher into extern/.")
    ap.add_argument("--force", action="store_true", help="delete and clone again")
    ap.add_argument("--ref", help="tag or branch to clone")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    if (DEST / SCRIPT).exists() and not args.force:
        head = git("-C", str(DEST), "rev-parse", "HEAD").stdout.strip() or "?"
        log(f"already present: {DEST} (commit {head[:12]})")
        return 0
    if not shutil.which("git"):
        warn("git not found (Debian/Ubuntu: sudo apt install git; or run ./setup.py).")
        return 1
    if args.dry_run:
        log(f"would clone {URL} (tag containing {VERSION}) into {DEST}")
        return 0

    try:
        ref = args.ref or find_ref()
    except RuntimeError as exc:
        warn(str(exc))
        return 1
    if ref is None:
        warn(f"no tag contains {VERSION}; cloning the default branch. "
             "Compare the commit with the 0.9.1 file you analysed.")

    EXTERN.mkdir(exist_ok=True)
    if DEST.exists():
        shutil.rmtree(DEST)
    cmd = ["clone", "--depth", "1"] + (["--branch", ref] if ref else []) + [URL, str(DEST)]
    log("$ git " + " ".join(cmd))
    if subprocess.run(["git", *cmd]).returncode != 0:
        warn("git clone failed.")
        return 1

    if not (DEST / SCRIPT).exists():
        pys = ", ".join(p.name for p in DEST.glob("*.py")) or "none"
        warn(f"{SCRIPT} not found at the repository root (python files there: {pys}). "
             "The repository layout may have changed; patch_game.py expects that name.")
    head = git("-C", str(DEST), "rev-parse", "HEAD").stdout.strip()
    ensure_ignored()
    record(ref or "default-branch", head)
    log(f"done: {DEST} (commit {head[:12]}). Record it in THIRD_PARTY.md (rules.md #11).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
