#!/usr/bin/env python3
"""call_spikes.py — which functions a console's slow frames call more: the calls
of every lifted function in each frame (a PC hot-probe run with SR2HP_CALLS,
platform/common/hotprobe.c) against the frame times of a console bench
(bench.csv). In lockstep the same build replays the same steps, so a frame's
calls are the same on both machines; only the times differ.

    extern/venv/bin/python study/tools/call_spikes.py CALLS BENCH [--from N] [--to M]
        [--spike MS] [--steps S,S,...] [--heavy A-B --flat C-D] [--top N]

CALLS  hotprobe_calls.txt (F <step> / c <module> <va> <calls> lines)
BENCH  the console's bench.csv (the same build's functions: the fast build for a
       fast Vita build)

Three readings:
  isolated spikes: steps whose console time is SPIKE ms (default 6) over the median
      of their 8 neighbours (or --steps): the functions called more in them than in
      those neighbours, summed over every spike (a function whose extra calls come
      back spike after spike is the cause; one that shows once is chance).
  correlation: over the range, each function's calls a frame against the console's
      time a frame (Pearson r; the slope in µs a call is a hint, not a cost: the
      counts move together).
  --heavy/--flat: calls a frame in two step ranges (a dense section against a
      flat one).

Addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import argparse
import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path


def read_calls(path: Path, lo: int, hi: int) -> dict[int, dict[tuple[str, int], int]]:
    frames: dict[int, dict[tuple[str, int], int]] = {}
    cur = None
    with path.open(errors="replace") as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == "F":
                s = int(p[1])
                cur = frames.setdefault(s, {}) if lo <= s < hi else None
            elif p[0] == "c" and cur is not None and len(p) >= 4:
                cur[(p[1], int(p[2], 16))] = cur.get((p[1], int(p[2], 16)), 0) + int(p[3])
    return frames


def read_bench(path: Path) -> dict[int, float]:
    out = {}
    for r in csv.DictReader(path.open()):
        if r.get("diag", "0") != "0":
            continue
        out[int(r["step"])] = (int(r["pre_us"]) + int(r["gate_us"]) + int(r["draw_us"])) / 1000
    return out


def name(k: tuple[str, int]) -> str:
    return f"{k[0]}:0x{k[1]:08x}"


def rng(arg: str) -> tuple[int, int]:
    a, _, b = arg.partition("-")
    return int(a), int(b)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("calls", type=Path)
    ap.add_argument("bench", type=Path)
    ap.add_argument("--from", dest="lo", type=int, default=0)
    ap.add_argument("--to", dest="hi", type=int, default=10**9)
    ap.add_argument("--spike", type=float, default=6.0, help="ms over the neighbours' median")
    ap.add_argument("--steps", help="the spike steps, instead of finding them")
    ap.add_argument("--heavy")
    ap.add_argument("--flat")
    ap.add_argument("--top", type=int, default=25)
    a = ap.parse_args()

    calls = read_calls(a.calls, a.lo, a.hi)
    t = read_bench(a.bench)
    steps = sorted(s for s in calls if s in t)
    if not steps:
        print("no step in both files", file=sys.stderr)
        return 1
    print(f"# {len(steps)} steps in both ({steps[0]}-{steps[-1]}); console {statistics.mean(t[s] for s in steps):.2f} ms a frame")

    def neighbours(s: int, exclude: set[int]) -> list[int]:
        return [x for x in range(s - 4, s + 5) if x != s and x in t and x in calls and x not in exclude]

    # ---- isolated spikes
    if a.steps:
        spikes = [int(x) for x in a.steps.split(",")]
    else:
        spikes = []
        for s in steps:
            nb = neighbours(s, set())
            if len(nb) >= 6 and t[s] - statistics.median(t[x] for x in nb) > a.spike:
                spikes.append(s)
    sp = set(spikes)
    extra = defaultdict(float)          # extra calls over the neighbours' median, summed
    seen = defaultdict(int)             # in how many spikes the function had extra calls
    only = defaultdict(int)             # in how many spikes it ran and in no neighbour
    excess_ms = 0.0
    used = 0
    for s in spikes:
        nb = neighbours(s, sp)
        if len(nb) < 4 or s not in calls:
            continue
        used += 1
        excess_ms += t[s] - statistics.median(t[x] for x in nb)
        keys = set(calls[s]) | {k for x in nb for k in calls[x]}
        for k in keys:
            m = statistics.median(calls[x].get(k, 0) for x in nb)
            d = calls[s].get(k, 0) - m
            if d > 0:
                extra[k] += d
                seen[k] += 1
                if all(calls[x].get(k, 0) == 0 for x in nb):
                    only[k] += 1
    print(f"\n## isolated spikes: {used} (of {len(spikes)}), {excess_ms / max(used, 1):.1f} ms over their neighbours on average")
    print(f"steps: {' '.join(map(str, spikes[:60]))}{' ...' if len(spikes) > 60 else ''}")
    print("| in spikes | only there | extra calls a spike | function |")
    print("|--:|--:|--:|---|")
    for k in sorted(extra, key=lambda k: (-seen[k], -extra[k]))[: a.top]:
        print(f"| {seen[k]} | {only[k]} | {extra[k] / max(used, 1):.1f} | {name(k)} |")

    # ---- correlation over the range
    keys = {k for s in steps for k in calls[s]}
    ts = [t[s] for s in steps]
    mt = statistics.mean(ts)
    vt = sum((x - mt) ** 2 for x in ts)
    rows = []
    for k in keys:
        cs = [calls[s].get(k, 0) for s in steps]
        mc = statistics.mean(cs)
        vc = sum((c - mc) ** 2 for c in cs)
        if vc == 0 or vt == 0:
            continue
        cov = sum((c - mc) * (x - mt) for c, x in zip(cs, ts))
        rows.append((cov / (vc * vt) ** 0.5, cov / vc * 1000, mc, max(cs), k))
    rows.sort(key=lambda r: -r[0])
    print("\n## calls a frame against the console's time a frame")
    print("| r | µs a call (slope) | calls a frame | max | function |")
    print("|--:|--:|--:|--:|---|")
    for r, slope, mc, mx, k in rows[: a.top]:
        print(f"| {r:.2f} | {slope:.1f} | {mc:.0f} | {mx} | {name(k)} |")

    # ---- two ranges
    if a.heavy and a.flat:
        H, F = rng(a.heavy), rng(a.flat)
        hs = [s for s in steps if H[0] <= s < H[1]]
        fs = [s for s in steps if F[0] <= s < F[1]]
        if hs and fs:
            print(f"\n## calls a frame, steps {a.heavy} ({len(hs)} frames, {statistics.mean(t[s] for s in hs):.2f} ms)"
                  f" against {a.flat} ({len(fs)}, {statistics.mean(t[s] for s in fs):.2f} ms)")
            print("| heavy | flat | more | function |")
            print("|--:|--:|--:|---|")
            ks = {k for s in hs + fs for k in calls[s]}
            mh = {k: sum(calls[s].get(k, 0) for s in hs) / len(hs) for k in ks}
            mf = {k: sum(calls[s].get(k, 0) for s in fs) / len(fs) for k in ks}
            for k in sorted(ks, key=lambda k: -(mh[k] - mf[k]))[: a.top]:
                print(f"| {mh[k]:.0f} | {mf[k]:.0f} | {mh[k] - mf[k]:+.0f} | {name(k)} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
