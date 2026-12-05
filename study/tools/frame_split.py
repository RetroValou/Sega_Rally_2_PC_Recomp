#!/usr/bin/env python3
"""frame_split.py — which lifted functions serve the simulation step and which only
the rest of the frame (the drawing walk, the HUD): the hot probe's tag file
(SR2HP_TAG, platform/common/hotprobe.c) of one or more runs, weighted by a
console hot probe (own and inclusive ms a frame).

    extern/venv/bin/python study/tools/frame_split.py TAG [TAG...] [--hot HOT --windows A-B] [--top N]

TAG   hotprobe_tag.txt lines: T <module> <va> <calls under the step> <calls outside it>
HOT   a console hotprobe.txt (one run's part), for the weights (the frames of WINDOWS)

Classes (over every TAG file given; a function seen in any run under the step
is « step »-side):
  frame only  called on the game's thread, never under the step: the drawing
              side's candidates (graphics or the frame's own code). Not yet a
              proof that the game does not read what they write: the effects
              probe and a drop run say that (hot_report.py).
  step only   only under the step: the game's logic.
  both        shared helpers (maths, the library): their callers decide.

Addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import argparse
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read_tag(paths):
    calls = defaultdict(lambda: [0, 0])
    for p in paths:
        for line in Path(p).read_text().splitlines():
            w = line.split()
            if len(w) == 5 and w[0] == "T":
                k = (w[1], int(w[2], 16))
                calls[k][0] += int(w[3])
                calls[k][1] += int(w[4])
    return calls


def read_hot(path, windows):
    lo, _, hi = windows.partition("-") if windows else ("0", "", "99999")
    lo, hi = int(lo), int(hi or lo)
    on, frames = False, 0
    own, incl = defaultdict(int), defaultdict(int)
    for line in Path(path).read_text(errors="replace").splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "W":
            on = lo <= int(w[1]) <= hi
        elif on and w[0] == "S":
            frames += int(w[1])
        elif on and w[0] == "T" and len(w) >= 6:
            k = (w[1], int(w[2], 16))
            own[k] += int(w[4])
            incl[k] += int(w[5])
    f = max(frames, 1)
    return {k: v / f for k, v in own.items()}, {k: v / f for k, v in incl.items()}


def names():
    out = {}
    try:
        import tomllib
    except ImportError:
        return out
    for mod_dir in (ROOT / "analysis").iterdir():
        p = mod_dir / "symbols.toml"
        if p.is_file():
            mod = "exe" if mod_dir.name == "exe" else mod_dir.name
            for s in tomllib.loads(p.read_text()).get("symbol", []):
                out[(mod, s["addr"])] = s["name"]
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("tag", nargs="+")
    ap.add_argument("--hot")
    ap.add_argument("--windows")
    ap.add_argument("--top", type=int, default=40)
    a = ap.parse_args()
    calls = read_tag(a.tag)
    own, incl = read_hot(a.hot, a.windows) if a.hot else ({}, {})
    nm = names()
    cls = {}
    for k, (i, o) in calls.items():
        cls[k] = "step only" if i and not o else "frame only" if o and not i else "both"
    by = defaultdict(list)
    for k, c in cls.items():
        by[c].append(k)
    print(f"# {len(calls)} functions called on the game's thread in the tagged steps")
    for c in ("step only", "frame only", "both"):
        ks = by[c]
        print(f"#   {c:10s} {len(ks):5d}, console own {sum(own.get(k, 0) for k in ks):.2f} ms a frame" if own else f"#   {c:10s} {len(ks):5d}")
    for c in ("frame only", "both", "step only"):
        ks = sorted(by[c], key=lambda k: (-own.get(k, 0), -sum(calls[k])))
        print(f"\n## {c}" + (" (by console own time)" if own else " (by calls)"))
        print("| function | name | calls under the step | outside | own ms | incl ms |")
        print("|---|---|--:|--:|--:|--:|")
        for k in ks[: a.top]:
            i, o = calls[k]
            print(f"| {k[0]}:0x{k[1]:08x} | {nm.get(k, '')} | {i} | {o} | {own.get(k, 0):.2f} | {incl.get(k, 0):.2f} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
