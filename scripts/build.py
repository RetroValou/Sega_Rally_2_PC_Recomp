#!/usr/bin/env python3
"""build.py — the native game in one command: lift what is missing, then
build a platform.

    extern/venv/bin/python scripts/build.py                       # Linux (platform/linux)
    extern/venv/bin/python scripts/build.py --platform vita       # PS Vita (platform/vita)
    extern/venv/bin/python scripts/build.py --relift              # lift every module again
    extern/venv/bin/python scripts/build.py -j 8 -- LIFTDEF=-DRECOMP_LOCAL_REGS   # make variables after --

Needs what scripts/setup.py installs (pcrecomp patched, the venv, SDL3's
sources for Linux, VitaSDK for the Vita) and the game it builds in
games/Raw_Comparison/. The lift reads only the module and analysis/<name>/
(rules.md #29: tools/lifter/lift.py); a module is lifted when its folder of
generated/ has no C yet, or with --relift. Everything built is game-derived
or a build product: generated/ and build/, never committed (rules.md #8, #9).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "games" / "Raw_Comparison"
ANALYSIS = ROOT / "analysis"
GENERATED = ROOT / "generated" / "pcrecomp"
PYTHON = ROOT / "extern" / "venv" / "bin" / "python"


def modules() -> list[tuple[str, str | None]]:
    """(analysis name, the DLL relative to the game folder; None for the exe),
    every module analysis/ has a catalog for and the game has a file for"""
    out: list[tuple[str, str | None]] = [("exe", None)]
    for d in sorted(p for p in ANALYSIS.iterdir() if p.is_dir() and p.name != "exe"):
        found = None
        for folder in (GAME, GAME / "MUSASHI"):
            for f in folder.iterdir() if folder.is_dir() else ():
                if f.suffix.lower() == ".dll" and f.stem.lower() == d.name.lower():
                    found = f.relative_to(GAME).as_posix()
        if found:
            out.append((d.name, found))
        else:
            print(f"[build] analysis/{d.name}: no such DLL in the game folder, not lifted", file=sys.stderr)
    return out


def lifted(name: str) -> bool:
    lift = GENERATED / "lift" if name == "exe" else GENERATED / name / "lift"
    return any(lift.glob("recomp_*.c"))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--platform", choices=("linux", "vita"), default="linux")
    ap.add_argument("--relift", action="store_true", help="lift every module again")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("make_vars", nargs="*", help="make variables, after --")
    args = ap.parse_args()
    if not GAME.is_dir():
        sys.exit("[build] no games/Raw_Comparison: run scripts/setup.py first")
    if not PYTHON.exists():
        sys.exit("[build] no extern/venv: run scripts/setup.py first")

    t0 = time.time()
    for name, dll in modules():
        if lifted(name) and not args.relift:
            continue
        cmd = [str(PYTHON), str(ROOT / "tools" / "lifter" / "lift.py"), "--no-compile"]
        if dll:
            cmd += ["--module", dll]
        print(f"[build] lift {dll or 'the exe'}", flush=True)
        if subprocess.run(cmd, cwd=ROOT).returncode:
            sys.exit(f"[build] lifting {dll or 'the exe'} failed")

    folder = ROOT / "platform" / args.platform
    print(f"[build] make -C platform/{args.platform} -j{args.jobs} {' '.join(args.make_vars)}", flush=True)
    r = subprocess.run(["make", "-C", str(folder), f"-j{args.jobs}", *args.make_vars])
    if r.returncode:
        return r.returncode
    out = "build/linux/sr2" if args.platform == "linux" else "build/vita/sr2.vpk"
    print(f"[build] {out} ({time.time() - t0:.0f} s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
