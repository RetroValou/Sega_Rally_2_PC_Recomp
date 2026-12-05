#!/usr/bin/env python3
"""make_list.py — a substitution list (tests/oracle/subst.py --list) from the
catalogs: every verified function of the given modules that is at least 5
bytes long (the hook's jmp rel32 must fit in it).

    tests/oracle/make_list.py exe VendorLogo.dll SegaLogo.dll -o traces/m2b.list
    tests/oracle/make_list.py --screen -o traces/m2b.list          # the exe and every screen DLL with a catalog
    tests/oracle/make_list.py --all -o traces/m2b.list             # and the MUSASHI DLLs

`exe` is the exe (`0x<addr>` lines), a DLL name its own (`<Module.dll>
0x<addr>` lines, from analysis/<stem>/functions.txt; study/tools/catalog.py
--module makes it, tools/lifter/lift.py --module lifts the module).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "games" / "Raw_Comparison"


def entries(module: str) -> list[str]:
    stem = "exe" if module == "exe" else Path(module).stem
    catalog = ROOT / "analysis" / stem / "functions.txt"
    if not catalog.exists():
        raise SystemExit(f"no {catalog.relative_to(ROOT)}: study/tools/catalog.py --module {module}")
    out = []
    for line in catalog.read_text().splitlines():
        if line.startswith("0x"):
            start, end = (int(x, 16) for x in line.split()[:2])
            if end - start + 1 >= 5:
                out.append(f"0x{start:08x}" if module == "exe" else f"{Path(module).name} 0x{start:08x}")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("module", nargs="*", help="exe, or DLL names")
    ap.add_argument("--screen", action="store_true", help="the exe and every screen DLL (game folder) with a catalog")
    ap.add_argument("--all", action="store_true", help="the exe and every DLL with a catalog, MUSASHI's too")
    ap.add_argument("-o", "--out", type=Path, required=True)
    args = ap.parse_args()
    mods = list(args.module)
    if args.screen or args.all:
        dlls = sorted(GAME.glob("*.dll")) + (sorted((GAME / "MUSASHI").glob("*.dll")) if args.all else [])
        mods = ["exe"] + [p.name for p in dlls if p.name.lower() != "dinput.dll"
                          and (ROOT / "analysis" / p.stem / "functions.txt").exists()]
    if not mods:
        ap.error("modules or --screen")
    lines = [e for m in mods for e in entries(m)]
    args.out.write_text("".join(f"{l}\n" for l in lines))
    print(f"[make_list] {len(lines)} functions of {', '.join(mods)} -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
