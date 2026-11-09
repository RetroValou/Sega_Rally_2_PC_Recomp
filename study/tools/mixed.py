#!/usr/bin/env python3
"""mixed.py — the frame side's « mixed » functions: who outside a frame-side root reads
what it wrote, by the reader's class (under the step, outside it, both: frame_split.py's
tags), and where (the effects probe's A lines, 16-byte blocks).

    extern/venv/bin/python study/tools/mixed.py FX TAG [TAG...] [--top N]

FX   the effects probe's file (SR2FX_OUT, platform/common/hotprobe.c; roots by SR2FX_ROOTS)
TAG  hotprobe_tag.txt files (SR2HP_TAG) of runs of the same build's functions

A root is « mixed » when step-side code reads what it (or its callees) wrote: it serves the
game's logic as well as the picture. Addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import argparse
import sys
from collections import defaultdict
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("fx")
    ap.add_argument("tag", nargs="+")
    ap.add_argument("--top", type=int, default=8)
    a = ap.parse_args()
    under = defaultdict(lambda: [0, 0])
    for t in a.tag:
        for line in Path(t).read_text().splitlines():
            w = line.split()
            if len(w) == 5 and w[0] == "T":
                k = (w[1], int(w[2], 16))
                under[k][0] += int(w[3])
                under[k][1] += int(w[4])

    def cls(k):
        if k not in under:
            return "unseen"
        i, o = under[k]
        return "step" if i and not o else "frame" if o and not i else "both"

    fn, roots, esc, addr = {}, {}, [], defaultdict(list)
    for line in Path(a.fx).read_text().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "F":
            fn[int(w[1])] = (w[2], int(w[3], 16))
        elif w[0] == "R":
            roots[int(w[1])] = (w[3], int(w[4], 16), int(w[6]))
        elif w[0] == "X":
            esc.append((int(w[1]), int(w[2]), int(w[3]), int(w[4])))
        elif w[0] == "A":
            addr[(int(w[1]), int(w[2]))].append((int(w[3]) * 16, int(w[4])))
    name = lambda k: f"{k[0]}:0x{k[1]:08x}"
    by_root = defaultdict(lambda: defaultdict(int))
    pairs = defaultdict(list)
    for b, wr, rd, n in esc:
        rk = fn.get(rd, ("?", 0))
        c = cls(rk)
        by_root[b][c] += n
        pairs[(b, c)].append((n, wr, rd))
    print("| root | escapes | read under the step only | by both sides | by the frame side | unseen | verdict |")
    print("|---|--:|--:|--:|--:|--:|---|")
    for b in sorted(roots):
        r = by_root[b]
        v = "mixed" if r["step"] or r["both"] else "frame only" if r["frame"] else "no escape"
        print(f"| {name(roots[b][:2])} | {roots[b][2]} | {r['step']} | {r['both']} | {r['frame']} | {r['unseen']} | {v} |")
    print("\n## the mixed roots: their writes read by step-side code (writer -> reader, where)")
    for b in sorted(roots):
        ps = sorted(pairs[(b, "step")] + pairs[(b, "both")], reverse=True)
        if not ps:
            continue
        print(f"\n### {name(roots[b][:2])}")
        for n, wr, rd in ps[: a.top]:
            w, r = fn.get(wr, ("?", 0)), fn.get(rd, ("?", 0))
            blocks = sorted(addr.get((wr, rd), []), key=lambda x: -x[1])[:4]
            where = ", ".join(f"0x{ad:08x} ({c})" for ad, c in blocks)
            print(f"- {n} reads: {name(w)} ({cls(w)}) -> {name(r)} ({cls(r)}); at {where}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
