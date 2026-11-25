#!/usr/bin/env python3
"""prepare_game.py — your SEGA Rally Championship 2 discs (European release) made into the game
files the recompiled port runs.

One file, Python 3.11+ standard library only: copy it anywhere and run it. It
  1. finds the two disc images in a folder (disc 1, the install disc: .iso, .cue/.bin or
     data1.cab; disc 2, the play disc: a .cue with its audio tracks, for the music);
  2. downloads sr2-patcher 0.9.1 (MIT, https://github.com/pairomaniac/sr2-patcher), the one
     file at its pinned commit, checked by SHA-256 (or uses --patcher FILE);
  3. installs the game from disc 1, rips the music from disc 2, and applies the patcher's
     patches the port is built for (every default patch but the network and the few listed in
     EXCLUDED below);
  4. checks the result: the original exe must be the European Pentium III build, and every
     file the patcher changed must have the expected MD5. Anything else is refused: the port is
     a translation of exactly these files.

Nothing of the game is in this script or downloaded by it: the game comes from your discs.

Usage:
    python3 prepare_game.py DISCS_FOLDER OUTPUT_FOLDER [--lang English] [--force]
    python3 prepare_game.py DISCS_FOLDER OUTPUT_FOLDER --no-music      (no play disc: no music)
    python3 prepare_game.py --check OUTPUT_FOLDER                     (only the checks)

The output folder holds the game as the port expects it (the PS Vita: copy its contents to
ux0:data/sr2/; Linux: give it to the port as its game folder).

Exit codes: 0 done; 1 usage or missing input; 2 the patcher failed; 3 not the European
Pentium III build; 4 the patched files are not the expected ones.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

# ---- what the port is built for (the project's manifest/raw-comparison.toml, manifest/builds.toml;
# scripts/patch_game.py checks that these constants still equal them) ----
PATCHER_COMMIT = "6a13f59f09661bc5ce1170133c7bba178f389952"        # tag v0.9.1
PATCHER_VERSION = "0.9.1"
PATCHER_RAW = "https://raw.githubusercontent.com/pairomaniac/sr2-patcher/" + PATCHER_COMMIT + "/"
# the files of its repository it needs at that commit, and their SHA-256: the script, and the
# network DLL its install step's default patches look for beside it (the port leaves that patch out
# afterwards, but the install refuses to run without the file)
PATCHER_FILES = {
    "sr2-patcher.py": "66ded4e9f80046b192639c99afe3dc5a83cb5a70b11851fe75850aae16698ea1",
    "net/MGNetWk.dll": "d950761cc4d1bd666e36fec6d45f4da2a42e02b9bd37690a7223af50de43f90d",
}
# every patch of the patcher's default set but these (the patcher's leading minus)
EXCLUDED = ("borderless", "lobby", "netplay", "starting", "dinput8")
EXE = "SEGA RALLY 2.exe"
SOURCE_EXE_MD5 = "51b3da97c3c73611d3516b65bb684cb5"     # the European Pentium III exe, as installed
PATCHED_MD5 = {
    "AdvTelop.dll": "6d8e54fdddcbde12b627fa522fdc913e",
    "MUSASHI/MGAudio.dll": "7793a537317e3a45dd51c1776af63e90",
    "MUSASHI/MGInput.dll": "3e59469f91a610ff8ca0159b34428e70",
    "MUSASHI/MGSound.dll": "f53d3c4ca507da0f04e8a81f0882388b",
    "MUSASHI/MGameD3D.dll": "fc92ba062c980626ecdb4672ecb03396",
    "MUSASHI/MGameGL.dll": "0dddd6b6300d818c009d409043b2424c",
    "Options.dll": "f0601c2431f4806bfab49b9a1ab9cc20",
    "Record.dll": "4bd22e63738427d385aeb9d98a752f5f",
    "ReplayGallery.dll": "259d1cb3560245d16ac63d0390ec5b73",
    "SEGA RALLY 2.exe": "62530e8352e114c6303e12c287ea8bb7",
    "Title.dll": "432a6d65e596f4c909d9c07af64e8a4b",
}
# the languages of the European discs' install; every one installs the same game files (only HELP/
# and README.txt differ: checked 2026-11-25); the language shown in the game is the port's setting
# (SR2_LANG, the PS Vita's options.txt lang). Japanese: sr2-patcher 0.9.1 refuses its files.
LANGUAGES = ("English", "French", "German", "Italian", "Spanish")


def log(msg: str) -> None:
    print(f"[prepare_game] {msg}", flush=True)


def die(msg: str, code: int = 1) -> None:
    print(f"[prepare_game] ERROR: {msg}", file=sys.stderr, flush=True)
    sys.exit(code)


def md5(path: Path) -> str:
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


# ---- the discs ----
def disc_files(src: Path) -> list[Path]:
    """.cue and .iso files, data1.cab, and .bin files that have no .cue beside them"""
    out = []
    for p in sorted(q for q in src.rglob("*") if q.is_file()):
        ext = p.suffix.lower()
        if ext in (".cue", ".iso") or p.name.lower() == "data1.cab":
            out.append(p)
        elif ext == ".bin" and not any(c.suffix.lower() == ".cue" for c in p.parent.iterdir()):
            out.append(p)
    return out


def has_audio(cue: Path) -> bool:
    return re.search(r"^\s*TRACK\s+\d+\s+AUDIO", cue.read_text(errors="replace"), re.M | re.I) is not None


def split_discs(discs: list[Path]) -> tuple[Path | None, Path | None]:
    """(install disc, play disc) among the disc files found"""
    play = next((d for d in discs if d.suffix.lower() == ".cue" and has_audio(d)), None)
    rest = [d for d in discs if d != play]
    rank = lambda d: (0 if d.name.lower() == "data1.cab" else 1 if d.suffix.lower() == ".iso"
                      else 2 if d.suffix.lower() == ".cue" else 3)
    return (min(rest, key=rank) if rest else None), play


# ---- the patcher ----
def get_patcher(given: str | None, cache: Path) -> Path:
    """the patcher's script: --patcher (a clone or release of it, net/MGNetWk.dll beside), or its
    files downloaded at the pinned commit into the cache, each checked by SHA-256"""
    if given:
        p = Path(given).resolve()
        if not p.is_file():
            die(f"--patcher {p}: no such file")
        if sha256(p) != PATCHER_FILES["sr2-patcher.py"]:
            log(f"warning: {p} is not sr2-patcher {PATCHER_VERSION} at the pinned commit (SHA-256 differs): "
                "the result will most likely be refused by the checks")
        return p
    home = cache / f"sr2-patcher-{PATCHER_VERSION}"
    for rel, want in PATCHER_FILES.items():
        p = home / rel
        if p.is_file() and sha256(p) == want:
            continue
        p.parent.mkdir(parents=True, exist_ok=True)
        url = PATCHER_RAW + rel
        log(f"downloading sr2-patcher {PATCHER_VERSION}'s {rel} (MIT): {url}")
        import urllib.request                   # here: only a download needs it
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "prepare_game.py"})
            with urllib.request.urlopen(req, timeout=120) as r:
                data = r.read()
        except OSError as e:
            die(f"the download failed ({e}). Get sr2-patcher {PATCHER_VERSION} yourself and give its "
                "sr2-patcher.py with --patcher FILE.")
        if hashlib.sha256(data).hexdigest() != want:
            die(f"the downloaded {rel}'s SHA-256 is not the pinned one: refused.")
        tmp = p.with_name(p.name + ".tmp")
        tmp.write_bytes(data)
        tmp.replace(p)
    return home / "sr2-patcher.py"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run_patcher(patcher: Path, *args: str) -> None:
    cmd = [sys.executable, str(patcher), *args]
    log("$ " + " ".join(f'"{c}"' if " " in c else c for c in cmd))
    out = subprocess.run(cmd, cwd=patcher.parent, capture_output=True, text=True)
    for line in out.stdout.splitlines():        # its per-file lines are many: the summary only
        if not re.search(r"backup written|back to stock|^install: .*files$|written, pad", line):
            print("   " + line)
    if out.returncode != 0:
        print(out.stderr, file=sys.stderr)
        die(f"sr2-patcher exited with code {out.returncode}; the output folder may be incomplete "
            "(run again with --force).", 2)


# ---- the checks ----
def verify(dst: Path, music: bool = True) -> tuple[bool, bool]:
    """(the European Pentium III build, the expected patched files); each check printed"""
    exe, bak = dst / EXE, dst / (EXE + ".bak")
    if not exe.exists():
        print(f"  [--] {EXE} missing in {dst}")
        return False, False
    ok = True
    if bak.exists():
        got = md5(bak)
        good = got == SOURCE_EXE_MD5
        print(f"  [{'ok' if good else '--'}] the original exe: "
              + ("the European Pentium III build" if good else f"MD5 {got}, not the European Pentium III build"))
        ok &= good
    else:
        print("  [--] no original exe (.bak) beside the exe: the build cannot be confirmed")
        ok = False
    for rel in ("MUSASHI", "BINDATA") + (("music",) if music else ()):
        present = (dst / rel).is_dir()
        print(f"  [{'ok' if present else '--'}] {rel}/")
        ok &= present
    target = True
    for rel, want in PATCHED_MD5.items():
        got = md5(dst / rel) if (dst / rel).exists() else "missing"
        good = got == want
        print(f"  [{'ok' if good else '--'}] {rel}" + ("" if good else f": MD5 {got}, expected {want}"))
        target &= good
    return ok, target


def main() -> int:
    ap = argparse.ArgumentParser(description="SEGA Rally 2 (European discs) -> the port's game files.")
    ap.add_argument("discs", nargs="?", help="the folder holding the two disc images")
    ap.add_argument("output", nargs="?", help="the folder to make (the game, patched)")
    ap.add_argument("--lang", default="English", choices=LANGUAGES, help="the language installed (English)")
    ap.add_argument("--force", action="store_true", help="replace an existing output folder")
    ap.add_argument("--no-music", action="store_true", help="no play disc: the game without its music")
    ap.add_argument("--patcher", help="sr2-patcher.py already downloaded (else fetched and checked)")
    ap.add_argument("--cache", help="where the patcher is kept (default: ~/.cache/sr2-prepare)")
    ap.add_argument("--check", metavar="FOLDER", help="only check a folder made before")
    a = ap.parse_args()

    if a.check:
        src_ok, tgt_ok = verify(Path(a.check))
        if not src_ok:
            die("not the European Pentium III build, or files are missing (above).", 3)
        if not tgt_ok:
            die("the patched files are not the ones the port is built for (above).", 4)
        log("the folder is the port's game.")
        return 0
    if not a.discs or not a.output:
        ap.print_usage()
        return 1
    src, dst = Path(a.discs).resolve(), Path(a.output).resolve()
    if not src.is_dir():
        die(f"{src}: no such folder")
    if dst == src or src in dst.parents:
        die("the output folder must not be inside the discs' folder (the discs are only read).")
    install, play = split_discs(disc_files(src))
    if install is None:
        die(f"no install disc in {src} (disc 1: data1.cab, an .iso, or a .cue without audio tracks).")
    if play is None and not a.no_music:
        die(f"no play disc in {src}: disc 2 as a .cue with its audio tracks is needed for the music "
            "(an .iso of disc 2 drops them). --no-music to go on without it.")
    log(f"install disc: {install.name}" + (f"   play disc: {play.name}" if play else "   (no music)"))
    if dst.exists() and any(dst.iterdir()):
        if not a.force:
            die(f"{dst} exists and is not empty: --force to replace it.")
        if not (dst / EXE).exists() and not (dst / "BINDATA").exists():
            die(f"{dst} does not look like a folder made by this script: not replaced.")
        shutil.rmtree(dst)
    dst.mkdir(parents=True, exist_ok=True)
    cache = Path(a.cache) if a.cache else Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "sr2-prepare"
    patcher = get_patcher(a.patcher, cache.resolve()).resolve()

    run_patcher(patcher, "--install", str(install), str(dst), a.lang)
    if play:
        run_patcher(patcher, "--rip", str(play), str(dst))
    run_patcher(patcher, "--patch", str(dst), *("-" + k for k in EXCLUDED))

    log(f"checking {dst}:")
    src_ok, tgt_ok = verify(dst, music=play is not None)
    if not src_ok:
        die("the result is not the European Pentium III build (above): these discs are another release.", 3)
    if not tgt_ok:
        die("the patched files are not the ones the port is built for (above).", 4)
    log(f"done: {dst} is the port's game folder.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
