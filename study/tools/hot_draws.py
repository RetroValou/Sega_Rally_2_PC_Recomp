#!/usr/bin/env python3
"""hot_draws.py — what the heavy views draw more of: a hot probe's draws by function by slices of
frames (platform/common/hotprobe.c sr2hp_draw_frame, the « [hdb] » lines of sr2.log, a probe
built from 2026-11-19 on), for two ranges of bench frames side by side.

    extern/venv/bin/python study/tools/hot_draws.py SR2LOG LIGHT HEAVY [N]
    e.g. traces/vita_card_2026-11-20/sr2_run76.log 16600-17600 19500-20000 50

LIGHT and HEAVY are ranges of bench frames (bench.csv's frame column); a slice counts when it
lies wholly inside. Each function is counted once a draw when it is on the game thread's shadow
call stack at that draw (a parent counts its children's draws too): a draw's whole chain of
callers shows. Printed: draws a frame in each range, the difference, the share of the heavy
range's draws drawn from the frozen scenery, and whether the function is a Game HLE routine
(analysis/hle/registry.toml). Addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import sys
import tomllib
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(log: Path):
    slices = []                         # (first, last, frames, us, draws, {key: (draws, frozen, verts)})
    cur = None
    for line in log.read_text(errors="replace").splitlines():
        if not line.startswith("[hdb] "):
            continue
        f = line.split()
        if f[1] == "B":
            cur = [int(f[2]), int(f[3]), int(f[5]), int(f[7]), int(f[9]), {}]
            slices.append(cur)
        elif cur is not None and len(f) == 6:
            cur[5][(f[1], int(f[2], 16))] = (int(f[3]), int(f[4]), int(f[5]))
    return slices


def total(slices, lo, hi):
    frames = us = draws = 0
    per = defaultdict(lambda: [0, 0, 0])
    for a, b, n, u, d, fns in slices:
        if a < lo or b > hi:
            continue
        frames += n
        us += u
        draws += d
        for k, v in fns.items():
            for i in range(3):
                per[k][i] += v[i]
    return frames, us, draws, per


def main() -> None:
    log, light, heavy = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
    n = int(sys.argv[4]) if len(sys.argv) > 4 else 50
    reg = {}
    for r in tomllib.load(open(ROOT / "analysis" / "hle" / "registry.toml", "rb"))["routine"]:
        va = r["va"] if isinstance(r["va"], int) else int(r["va"], 16)
        reg[(r["module"], va)] = r.get("name") or "HLE"
    slices = read(log)
    if not slices:
        sys.exit("no [hdb] lines: a hot probe built before 2026-11-19, or SR2HP_DRAW_BUCKET=0")
    rng = [tuple(map(int, s.split("-"))) for s in (light, heavy)]
    A, B = total(slices, *rng[0]), total(slices, *rng[1])
    for name, (fr, us, dr, _) in (("light", A), ("heavy", B)):
        if not fr:
            sys.exit(f"no whole slice inside the {name} range")
        print(f"# {name}: {fr} frames, {us / fr / 1000:.2f} ms a frame (probe build), {dr / fr:.1f} draws a frame")
    fa, fb = A[0], B[0]
    keys = set(A[3]) | set(B[3])
    rows = sorted(keys, key=lambda k: -(B[3][k][0] / fb - A[3][k][0] / fa))
    print("| light draws/f | heavy draws/f | difference | heavy frozen % | function | HLE |")
    print("|--:|--:|--:|--:|---|---|")
    for k in rows[:n]:
        a, b = A[3][k], B[3][k]
        fz = 100 * b[1] / b[0] if b[0] else 0
        print(f"| {a[0] / fa:.1f} | {b[0] / fb:.1f} | {b[0] / fb - a[0] / fa:+.1f} | {fz:.0f} | {k[0]}:0x{k[1]:08x} | {reg.get(k, '')} |")


if __name__ == "__main__":
    main()
