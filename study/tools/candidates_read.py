#!/usr/bin/env python3
"""candidates_read.py — read the function candidates no run reached (TODO M2):
what points at each start in its module's code and data, and whether it is lifted.

    extern/venv/bin/python study/tools/candidates_read.py

Output study/candidates/reading.txt and one summary line per class. Addresses
only (rules.md #9). Each class is a lead (🔶); nothing here enters analysis/.

Classes, first match wins:
    get-eip     a call to the next instruction: code reading where it is
    inner       inside a function of analysis/<module>/functions.txt
    called      the target of a `call` from code read here
    taken       its address is in an aligned word of any section (data, jump
                tables) or in an instruction's immediate
    jump-only   reached only by jumps: a chunk of another function
    no-ref      nothing in the module points at it
"""
from __future__ import annotations

import re
import sys
from bisect import bisect_right
from collections import Counter
from pathlib import Path

import capstone
import pefile

ROOT = Path(__file__).resolve().parents[2]
CAND = ROOT / "study" / "candidates"
LIFT_NAME = re.compile(rb"^void sub_([0-9a-fA-F]{8})\(void\) \{", re.M)


def read_list(path: Path) -> list[tuple[int, int, str]]:
    rows = []
    for line in path.read_text().splitlines():
        w = line.split()
        if len(w) >= 3 and w[0].startswith("0x"):
            rows.append((int(w[0], 16), int(w[1], 16), w[2]))
    return rows


def module_file(stem: str) -> Path:
    game = ROOT / "games" / "Raw_Comparison"
    if stem == "exe":
        return next(p for p in game.iterdir() if p.suffix.lower() == ".exe")
    return next(p for p in game.rglob("*") if p.suffix.lower() == ".dll" and p.stem.lower() == stem.lower()
                and ".pristine" not in p.parts)


def lifted_set(stem: str) -> set[int]:
    lift = ROOT / "generated" / "pcrecomp" / ("" if stem == "exe" else stem) / "lift"
    found: set[int] = set()
    for f in lift.glob("*"):
        if f.is_file():
            found |= {int(m, 16) for m in LIFT_NAME.findall(f.read_bytes())}
    return found


def read_module(stem: str):
    cands = read_list(CAND / f"{stem}.txt")
    fns = read_list(ROOT / "analysis" / stem / "functions.txt")
    pe = pefile.PE(str(module_file(stem)))
    base = pe.OPTIONAL_HEADER.ImageBase
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    want = {c[0] for c in cands}
    calls, jumps, imm = set(), set(), set()
    for start, end, _ in fns + cands:
        try:
            code = pe.get_data(start - base, max(end - start + 1, 0))
        except pefile.PEFormatError:
            continue
        for _a, _n, mnem, ops in md.disasm_lite(code, start):
            for tok in re.findall(r"0x[0-9a-f]+", ops):
                t = int(tok, 16)
                if t not in want or t == start:
                    continue
                if mnem == "call":
                    calls.add(t)
                elif mnem.startswith(("j", "loop")):
                    jumps.add(t)
                else:
                    imm.add(t)
    data = set()
    for s in pe.sections:      # the code sections too: MSVC's jump tables are there
        raw = s.get_data()
        data |= {int.from_bytes(raw[i:i + 4], "little") for i in range(0, len(raw) - 3, 4)} & want
    starts = [f[0] for f in fns]
    lifted = lifted_set(stem)
    rows = []
    for a, e, how in cands:
        i = bisect_right(starts, a) - 1
        if how == "get-eip":
            c = "get-eip"
        elif i >= 0 and fns[i][0] < a <= fns[i][1]:
            c = "inner"
        elif a in calls:
            c = "called"
        elif a in imm or a in data:
            c = "taken"
        elif a in jumps:
            c = "jump-only"
        else:
            c = "no-ref"
        rows.append((stem, a, how, c, "lifted" if a in lifted else "not-lifted"))
    return rows


def main() -> int:
    rows = []
    for f in sorted(CAND.glob("*.txt")):
        if f.stem not in ("taken", "reading"):
            rows += read_module(f.stem)
    with open(CAND / "reading.txt", "w") as out:
        out.write("# Function candidates read by study/tools/candidates_read.py (🔶).\n# module  start  found by  class  lifted\n")
        for m, a, how, c, lf in rows:
            out.write(f"{m:14} 0x{a:08x} {how:14} {c:10} {lf}\n")
    for (c, lf), n in sorted(Counter((r[3], r[4]) for r in rows).items()):
        print(f"{c:10} {lf:11} {n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
