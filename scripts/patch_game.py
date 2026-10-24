#!/usr/bin/env python3
"""patch_game.py — patches the game: games/ISO  ->  games/Patched.

games/ISO is read-only for this project (rules.md #16): it is only read.
If sr2-patcher is not downloaded yet, scripts/download_patch.py is launched.

Two kinds of source are recognised in games/ISO:
  * disc images (.iso, .cue/.bin, data1.cab)  -> handed to the patcher, which
    installs and patches into games/Patched;
  * an installed game folder (contains "SEGA RALLY 2.exe") -> copied to
    games/Patched, then patched in place.

How the patcher is called (sr2-patcher 0.9.1 command line)
  disc images:      sr2-patcher.py --install <install disc> <dst> <lang>
                    sr2-patcher.py --rip <play disc .cue> <dst>
  installed folder: sr2-patcher.py --patch <dst> [KEYS]
  The install disc is data1.cab, an .iso, or a .cue with no audio track; the
  play disc is a .cue with audio tracks (an .iso drops the music). Without a
  play disc the music is not ripped. Arguments after -- are patch KEYS (e.g.
  -music); with disc images the defaults are then restored and re-patched.

Usage:
    scripts/patch_game.py [--src games/ISO] [--dst games/Patched]
                          [--lang English] [--force] [--dry-run] [--show-help]
                          [-- patch KEYS]
"""
from __future__ import annotations

import argparse
import hashlib
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PATCHER_DIR = ROOT / "extern" / "sr2-patcher"
PATCHER = PATCHER_DIR / "sr2-patcher.py"
DOWNLOADER = ROOT / "scripts" / "download_patch.py"
EXE = "SEGA RALLY 2.exe"
TARGET_MD5 = "51b3da97c3c73611d3516b65bb684cb5"   # European Pentium III exe
LANGUAGES = ("English", "French", "German", "Italian", "Spanish", "Japanese")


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
    if not DOWNLOADER.exists():
        die(f"{DOWNLOADER} is missing.")
    cmd = [sys.executable, str(DOWNLOADER)] + (["--dry-run"] if dry else [])
    if subprocess.run(cmd).returncode != 0:
        die("the patcher download failed.")
    if not dry and not PATCHER.exists():
        die(f"{PATCHER} still missing after the download.")


def disc_files(src: Path) -> list[Path]:
    """.cue and .iso files, data1.cab, and .bin files that have no .cue beside them."""
    out = []
    for p in sorted(q for q in src.rglob("*") if q.is_file()):
        ext = p.suffix.lower()
        if ext in (".cue", ".iso") or p.name.lower() == "data1.cab":
            out.append(p)
        elif ext == ".bin" and not any(c.suffix.lower() == ".cue" for c in p.parent.iterdir()):
            out.append(p)
    return out


def classify(src: Path) -> tuple[str, list[Path]]:
    if not src.is_dir():
        die(f"{src} does not exist. Put the game there (disc images or an installed folder).")
    if not any(src.iterdir()):
        die(f"{src} is empty.")
    if any(p.name.lower() == EXE.lower() for p in src.rglob("*") if p.is_file()):
        return "installed", []
    discs = disc_files(src)
    if discs:
        return "discs", discs
    die(f"nothing recognisable in {src} (expected .iso/.cue/.bin/data1.cab, or a folder "
        f"containing {EXE}).")
    raise AssertionError


def python_exe() -> str:
    venv_py = ROOT / "extern" / "venv" / "bin" / "python"
    return str(venv_py if venv_py.exists() else sys.executable)


def patcher_help(py: str) -> str:
    out = subprocess.run([py, str(PATCHER), "--help"], capture_output=True, text=True,
                         cwd=PATCHER_DIR, timeout=120)
    return out.stdout + out.stderr


def has_audio(cue: Path) -> bool:
    return re.search(r"^\s*TRACK\s+\d+\s+AUDIO", cue.read_text(errors="replace"),
                     re.M | re.I) is not None


def split_discs(discs: list[Path]) -> tuple[Path | None, Path | None]:
    """(install disc, play disc) among the disc files found."""
    play = next((d for d in discs if d.suffix.lower() == ".cue" and has_audio(d)), None)
    rest = [d for d in discs if d != play]
    rank = lambda d: (0 if d.name.lower() == "data1.cab" else
                      1 if d.suffix.lower() == ".iso" else
                      2 if d.suffix.lower() == ".cue" else 3)
    return (min(rest, key=rank) if rest else None), play


def patcher(py: str, *args: str) -> list[str]:
    return [py, str(PATCHER), *args]


def md5(path: Path) -> str:
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def verify(dst: Path) -> bool:
    ok = True
    exe = dst / EXE
    bak = dst / (EXE + ".bak")
    if not exe.exists():
        print(f"  [--] {EXE} missing in {dst}")
        return False
    print(f"  [ok] {EXE}")
    if bak.exists():
        good = md5(bak) == TARGET_MD5
        print(f"  [{'ok' if good else '--'}] {EXE}.bak MD5 "
              f"{'= European Pentium III target' if good else 'differs from the European P3 target (another build?)'}")
        ok &= good
        print(f"  [{'ok' if md5(exe) != md5(bak) else '--'}] exe differs from its .bak (patched)")
    else:
        print("  [--] no .bak next to the exe: cannot confirm the original build")
        ok = False
    for rel in ("MUSASHI", "BINDATA"):
        present = (dst / rel).is_dir()
        print(f"  [{'ok' if present else '--'}] {rel}/")
        ok &= present
    return ok


def main() -> int:
    ap = argparse.ArgumentParser(description="Patch the game: games/ISO -> games/Patched.",
                                 epilog="Arguments after -- are sr2-patcher patch KEYS (e.g. -music).")
    ap.add_argument("--src", type=Path, default=ROOT / "games" / "ISO")
    ap.add_argument("--dst", type=Path, default=ROOT / "games" / "Patched")
    ap.add_argument("--force", action="store_true", help="redo if games/Patched is not empty")
    ap.add_argument("--dry-run", action="store_true", help="show the command, run nothing")
    ap.add_argument("--show-help", action="store_true", help="print sr2-patcher --help and exit")
    ap.add_argument("--lang", default="English", choices=LANGUAGES,
                    help="language installed from the disc (default English)")
    args, extra = ap.parse_known_args()
    extra = [e for e in extra if e != "--"]
    src, dst = args.src.resolve(), args.dst.resolve()

    ensure_patcher(args.dry_run)
    py = python_exe()
    if args.show_help:
        print(patcher_help(py))
        return 0

    ensure_ignored()
    mode, discs = classify(src)
    log(f"source: {src} ({mode}" + (f", {len(discs)} disc file(s)" if discs else "") + ")")
    for d in discs:
        log(f"  {d.relative_to(src)}")

    if dst.exists() and any(dst.iterdir()):
        if not args.force:
            die(f"{dst} is not empty. Use --force to patch again from scratch.")
        if not args.dry_run:
            shutil.rmtree(dst)
    cmds: list[list[str]] = []
    if mode == "installed":
        log(f"copying {src} -> {dst}")
        if not args.dry_run:
            shutil.copytree(src, dst, symlinks=False)
        cmds.append(patcher(py, "--patch", str(dst), *extra))
    else:
        install, play = split_discs(discs)
        if install is None:
            die(f"no install disc in {src} (data1.cab, .iso, or a .cue without audio tracks).")
        log(f"install disc: {install.relative_to(src)}")
        if not args.dry_run:
            dst.mkdir(parents=True, exist_ok=True)
        cmds.append(patcher(py, "--install", str(install), str(dst), args.lang))
        if extra:   # --install patches with the defaults: start again from the originals
            cmds.append(patcher(py, "--restore", str(dst)))
            cmds.append(patcher(py, "--patch", str(dst), *extra))
        if play:
            log(f"play disc: {play.relative_to(src)}")
            cmds.append(patcher(py, "--rip", str(play), str(dst)))
        else:
            log("no play disc (.cue with audio tracks): the music is not ripped.")

    for cmd in cmds:
        log("$ " + " ".join(shlex.quote(c) for c in cmd))
        if args.dry_run:
            continue
        rc = subprocess.run(cmd, cwd=PATCHER_DIR).returncode
        if rc != 0:
            die(f"sr2-patcher exited with code {rc}. {dst} may be incomplete: "
                "re-run with --force.")
    if args.dry_run:
        log("dry run: nothing executed.")
        return 0
    log(f"verification of {dst}:")
    if not verify(dst):
        die("the result does not look like a patched European P3 install (see above).", 3)
    log("done. Record the patcher commit in HANDOFF.md if it changed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
