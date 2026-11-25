#!/usr/bin/env python3
"""patch_game.py — builds the project's only copy of the game:
games/ISO  ->  games/Raw_Comparison.

games/Raw_Comparison is the recompilation target and the comparison
reference (rules.md #12, #18): the game as patched with exactly the keys of
manifest/raw-comparison.toml. The recompiler reads these files and the
oracle runs them. It is made for the project, not for playing. Steps:

  1. install from the install disc (data1.cab, an .iso, or a .cue without
     audio tracks) with sr2-patcher --install;
  2. rip the soundtrack from the play disc (a .cue with audio tracks) into
     music/ with sr2-patcher --rip;
  3. re-patch with the keys of manifest/raw-comparison.toml (since
     2026-11-01: every patch but the excluded ones, each with its reason):
     --patch puts every other file back to stock from its .bak;
  4. check the result: exe .bak = European Pentium III build, patched files
     = the target hashes of manifest/builds.toml;
  5. install the test hook (tests/oracle/hook -> MUSASHI\\dinput.dll);
  6. snapshot the files the game writes into .pristine/, copied into each
     test run's slot (tests/oracle/run.py).

games/ISO is read-only for this project (rules.md #16): it is only read.
sr2-patcher is fetched by scripts/download_patch.py if missing. Steps 1 to 4
are scripts/prepare_game.py's, the standalone tool players use (one file,
no project needed); this script runs them with the project's clone of the
patcher, checks that prepare_game.py's constants still equal
manifest/raw-comparison.toml and manifest/builds.toml, then does 5 and 6.

Usage:
    scripts/patch_game.py [--force] [--lang English] [--dry-run]
    scripts/patch_game.py --hook-only        rebuild and reinstall the hook only
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shlex
import shutil
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import prepare_game  # noqa: E402  (the standalone tool: discs, patcher steps, checks)
from prepare_game import EXE, md5, disc_files, split_discs  # noqa: E402,F401
SRC = ROOT / "games" / "ISO"
DST = ROOT / "games" / "Raw_Comparison"
PRISTINE = DST / ".pristine"
PATCHER_DIR = ROOT / "extern" / "sr2-patcher"
PATCHER = PATCHER_DIR / "sr2-patcher.py"
DOWNLOADER = ROOT / "scripts" / "download_patch.py"
MANIFEST = ROOT / "manifest" / "raw-comparison.toml"
BUILDS = ROOT / "manifest" / "builds.toml"
HOOK_DIR = ROOT / "tests" / "oracle" / "hook"
HOOK_DLL = ROOT / "build" / "hook" / "dinput.dll"
TARGET_MD5 = "51b3da97c3c73611d3516b65bb684cb5"   # European Pentium III exe
LANGUAGES = prepare_game.LANGUAGES
# Written by the game itself; snapshot in .pristine/ and copied into every
# test run's slot (tests/oracle/common.py prepare_slot).
MUTABLE = ("SR2.CFG", "SR2.DSP", "SR2_SAVE.DAT", "MPDATA.DAT", "MPDATA.TMP")


def log(msg: str) -> None:
    print(f"[patch_game] {msg}", flush=True)


def die(msg: str, code: int = 1) -> None:
    print(f"[patch_game] ERROR: {msg}", file=sys.stderr, flush=True)
    sys.exit(code)


def ensure_ignored() -> None:
    """Game files are never committed (rules.md #8)."""
    gi = ROOT / ".gitignore"
    text = gi.read_text() if gi.exists() else ""
    if not re.search(r"^/?games/?\*?$", text, re.M):
        gi.write_text(text + ("" if text.endswith("\n") or not text else "\n") + "games/\n")
        log("games/ added to .gitignore")


def ensure_patcher(dry: bool) -> None:
    if PATCHER.exists():
        return
    log("sr2-patcher is not downloaded: launching scripts/download_patch.py")
    cmd = [sys.executable, str(DOWNLOADER)] + (["--dry-run"] if dry else [])
    if subprocess.run(cmd).returncode != 0:
        die("the patcher download failed.")
    if not dry and not PATCHER.exists():
        die(f"{PATCHER} still missing after the download.")


def manifest_keys() -> list[str]:
    """the patcher's keys: the ones listed, or (mode "all-but") every patch
    but the excluded ones, the patcher's leading minus"""
    conf = tomllib.loads(MANIFEST.read_text())
    if conf.get("mode") == "all-but":
        return ["-" + k for k in conf.get("excluded", {})]
    return list(conf["patches"]) + ["-" + k for k in conf.get("excluded_forced", [])]


def verify(dst: Path) -> tuple[bool, bool]:
    """(source build ok, patched target ok): prepare_game.py's checks"""
    return prepare_game.verify(dst)


def same_as_manifests() -> None:
    """prepare_game.py carries the target as constants (it runs without the project): they must
    still be the manifests' (rules.md #18: the patch list and the hashes define the target)"""
    conf = tomllib.loads(MANIFEST.read_text())
    target = tomllib.loads(BUILDS.read_text())["build"]["eu-p3"]
    bad = []
    if conf.get("mode") != "all-but" or tuple(conf.get("excluded", {})) != prepare_game.EXCLUDED:
        bad.append("the excluded patches")
    if conf.get("patcher") != prepare_game.PATCHER_VERSION or target["patched"]["patcher"] != prepare_game.PATCHER_VERSION:
        bad.append("the patcher's version")
    if target["exe_md5"] != prepare_game.SOURCE_EXE_MD5 or TARGET_MD5 != prepare_game.SOURCE_EXE_MD5:
        bad.append("the source exe's MD5")
    if dict(target["patched"]["md5"]) != prepare_game.PATCHED_MD5:
        bad.append("the patched files' MD5")
    if bad:
        die("scripts/prepare_game.py's constants differ from the manifests: " + ", ".join(bad)
            + ". Update both together.", 5)


def target_mismatch() -> None:
    die("the patched files differ from the target of manifest/builds.toml (measured MD5 above). "
        "If the patch list or the patcher changed on purpose, update [build.eu-p3.patched.md5] "
        "and analysis/modules.toml with the measured values and re-qualify the oracle "
        "(rules.md #18-#20); otherwise rebuild with --force.", 4)


def install_hook() -> None:
    if subprocess.run(["make", "-s", "-C", str(HOOK_DIR)]).returncode != 0:
        die("hook build failed (needs i686-w64-mingw32-gcc: ./scripts/setup.py --only system)")
    shutil.copy2(HOOK_DLL, DST / "MUSASHI" / "dinput.dll")
    log("test hook installed: MUSASHI/dinput.dll")


def snapshot(keys: list[str]) -> None:
    shutil.rmtree(PRISTINE, ignore_errors=True)
    shutil.rmtree(DST / "logs", ignore_errors=True)
    PRISTINE.mkdir()
    for name in MUTABLE:
        if (DST / name).exists():
            shutil.copy2(DST / name, PRISTINE / name)
    listing = sorted(p.name for p in DST.iterdir() if p.name != PRISTINE.name)
    (PRISTINE / "listing.json").write_text(json.dumps(listing, indent=1) + "\n")
    (PRISTINE / "build.json").write_text(json.dumps({
        "source": "games/ISO", "patches": keys, "exe_bak_md5": TARGET_MD5,
        "exe_md5": md5(DST / EXE), "hook_md5": md5(HOOK_DLL)}, indent=1) + "\n")


def main() -> int:
    ap = argparse.ArgumentParser(description="Build games/Raw_Comparison from games/ISO.")
    ap.add_argument("--force", action="store_true", help="rebuild if games/Raw_Comparison exists")
    ap.add_argument("--lang", default="English", choices=LANGUAGES,
                    help="language installed from the disc (default English)")
    ap.add_argument("--dry-run", action="store_true", help="show the commands, run nothing")
    ap.add_argument("--hook-only", action="store_true", help="rebuild and reinstall the test hook")
    args = ap.parse_args()

    if args.hook_only:
        if not (DST / EXE).exists():
            die(f"{DST.relative_to(ROOT)} does not exist yet: run without --hook-only.")
        install_hook()
        return 0

    same_as_manifests()
    ensure_ignored()
    if (DST / EXE).exists() and (PRISTINE / "build.json").exists() and not args.force:
        log(f"{DST.relative_to(ROOT)} already built (--force to rebuild); refreshing the hook.")
        install_hook()
        if not verify(DST)[1]:
            target_mismatch()
        return 0
    if not SRC.is_dir() or not any(p for p in SRC.iterdir() if not p.name.startswith(".")):
        die(f"{SRC.relative_to(ROOT)} is empty. Put the two disc images there "
            "(disc 1: .iso, .cue/.bin or data1.cab; disc 2: .cue/.bin with its audio tracks).")
    ensure_patcher(args.dry_run)

    install, play = split_discs(disc_files(SRC))
    if install is None:
        die(f"no install disc in {SRC} (data1.cab, .iso, or a .cue without audio tracks).")
    if play is None:
        die(f"no play disc in {SRC}: a .cue with audio tracks is needed for the music "
            "(an .iso of disc 2 drops them).")
    log(f"install disc: {install.relative_to(SRC)}   play disc: {play.relative_to(SRC)}")
    keys = manifest_keys()

    if not args.dry_run:
        shutil.rmtree(DST, ignore_errors=True)
        DST.mkdir(parents=True)
    steps = (("--install", str(install), str(DST), args.lang), ("--rip", str(play), str(DST)), ("--patch", str(DST), *keys))
    if args.dry_run:
        for st in steps:
            log("would run: sr2-patcher " + " ".join(st))
        log("dry run: nothing executed.")
        return 0
    for st in steps:                            # prepare_game.py's steps, the project's clone of the patcher
        prepare_game.run_patcher(PATCHER.resolve(), *st)

    log(f"verification of {DST.relative_to(ROOT)}:")
    source_ok, target_ok = verify(DST)
    if not source_ok:
        die("the result is not the European Pentium III build (see above).", 3)
    install_hook()
    snapshot(keys)
    if not target_ok:
        target_mismatch()
    log(f"done: {DST.relative_to(ROOT)}. Run a scenario with tests/oracle/run.py.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
