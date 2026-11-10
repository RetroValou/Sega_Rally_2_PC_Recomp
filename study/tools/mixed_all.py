#!/usr/bin/env python3
"""mixed_all.py — mixed.py over several effects-probe files (one per root group and scenario):
each frame-side root's escapes summed, by the reader's side, and a verdict.

    extern/venv/bin/python study/tools/mixed_all.py --tag TAG [TAG...] --fx FX [FX...] [--hot HOT --windows A-B]

Verdicts: graphics (no reader on the step side), hybrid (read by code that runs only under the
step), likely graphics (read only by shared code: both sides call it), no escape. Reads by the
screen DLLs (the menus and results after a race, which run under the step) are memory used again
(the heap, freed and handed out anew), not bridges: counted apart.
Addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import argparse
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from frame_split import read_hot, read_tag, names  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--tag", nargs="+", required=True)
    ap.add_argument("--fx", nargs="+", required=True)
    ap.add_argument("--hot")
    ap.add_argument("--windows")
    ap.add_argument("--list", action="store_true", help="print every root, not only the summary")
    a = ap.parse_args()
    calls = read_tag(a.tag)

    screens = {"MSelect", "Record", "ReplayGallery", "Champagn", "Title", "MainMode", "Options", "SegaLogo", "VendorLogo",
               "AdvTelop", "PASSWORD", "MEvent", "spcArcdll"}

    def side(k):
        if k[0] in screens:
            return "screen"                     # the screens after a race: memory used again, not a bridge
        if k not in calls:
            return "unseen"
        i, o = calls[k]
        return "step" if i and not o else "frame" if o and not i else "both"

    own, incl = read_hot(a.hot, a.windows) if a.hot else ({}, {})
    nm = names()
    esc = defaultdict(lambda: defaultdict(int))
    seen = defaultdict(int)
    for p in a.fx:
        fn, roots = {}, {}
        lines = Path(p).read_text().splitlines()
        for line in lines:
            w = line.split()
            if w and w[0] == "F":
                fn[int(w[1])] = (w[2], int(w[3], 16))
            elif w and w[0] == "R":
                roots[int(w[1])] = (w[3], int(w[4], 16))
                seen[(w[3], int(w[4], 16))] += int(w[5])
        for line in lines:
            w = line.split()
            if w and w[0] == "X":
                b, rd, n = int(w[1]), int(w[3]), int(w[4])
                if b in roots:
                    esc[roots[b]][side(fn.get(rd, ("?", 0)))] += n
    rows = []
    for k, act in seen.items():
        if side(k) != "frame" or not act:
            continue
        e = esc.get(k, {})
        v = ("hybrid" if e.get("step") else "likely graphics" if e.get("both") else
             "graphics" if e.get("frame") else "no escape")
        rows.append((v, k, e))
    order = ["hybrid", "likely graphics", "graphics", "no escape"]
    count = defaultdict(int)
    for v, _, _ in rows:
        count[v] += 1
    print(f"# {len(rows)} frame-side roots that ran")
    for v in order:
        print(f"#   {v:16s} {count[v]:4d}")
    if a.list:
        for v in order:
            print(f"\n## {v}")
            print("| root | name | read by step-only code | by both sides | by the frame side | own ms | incl ms |")
            print("|---|---|--:|--:|--:|--:|--:|")
            for vv, k, e in sorted(rows, key=lambda r: -incl.get(r[1], 0)):
                if vv == v:
                    print(f"| {k[0]}:0x{k[1]:08x} | {nm.get(k, '')} | {e.get('step', 0)} | {e.get('both', 0)} | {e.get('frame', 0)} | "
                          f"{own.get(k, 0):.2f} | {incl.get(k, 0):.2f} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
