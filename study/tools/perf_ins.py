#!/usr/bin/env python3
"""perf_ins.py — the game thread's instructions by function, from a `perf record -e
instructions:u -c N` of the native build (study/vita-optimisation.md « The PC's
instruction count »): a proxy for the PS Vita's core 0 when the console is not at hand
(an in-order-ish core: its time follows the instructions more than a PC's does).

    extern/venv/bin/python study/tools/perf_ins.py A.perf [B.perf] [--top N] [--period N]
        [--window FUNC]

The game thread is the process's first thread (the pid). Its samples, each worth
--period instructions (100 000 by default), are summed by symbol; the harness's own
(the trace writer, the lockstep clock's spin and waits) are listed apart, as they are
not on the console's bench path. With B: both side by side and the difference.
--window FUNC: only the samples between the first and the last of FUNC's (a function
only one section runs, e.g. sub_0045A310 for champ10_1's second race).

Prints symbols and counts only (rules.md #9).
"""
from __future__ import annotations

import argparse
import collections
import subprocess
import sys

HARNESS = ("write_region", "sub_004287A0", "v_QueryPerformanceCounter", "sr2t_", "trace_", "sched_yield",
           "__sched_yield", "[k]", "harness_", "bench_")


def read(path: str, window: str | None):
    out = subprocess.run(["perf", "script", "-i", path, "-F", "pid,tid,time,ip,sym,dso"],
                         capture_output=True, text=True, check=True).stdout
    rows = []
    for line in out.splitlines():
        p = line.split()
        if len(p) < 4 or "/" not in p[0]:
            continue
        pid, tid = p[0].split("/")
        if pid != tid:
            continue
        t = float(p[1].rstrip(":"))
        sym = p[3] if p[3] != "[unknown]" else "?"
        dso = p[-1].strip("()").rsplit("/", 1)[-1]
        rows.append((t, sym, dso))
    if window:
        ts = [t for t, s, _ in rows if s.startswith(window)]
        if ts:
            rows = [r for r in rows if ts[0] <= r[0] <= ts[-1]]
    c = collections.Counter((s, d) for _, s, d in rows)
    return c


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b", nargs="?")
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--period", type=int, default=100000)
    ap.add_argument("--window")
    args = ap.parse_args()
    ca = read(args.a, args.window)
    cb = read(args.b, args.window) if args.b else None
    def split(c):
        h = sum(v for (s, d), v in c.items() if s.startswith(HARNESS) or d.startswith("["))
        return sum(c.values()) - h, h
    M = args.period / 1e6
    ga, ha = split(ca)
    print(f"A {args.a}: game thread {ga * M:.0f} M instructions (+ harness {ha * M:.0f} M)")
    if cb is not None:
        gb, hb = split(cb)
        print(f"B {args.b}: game thread {gb * M:.0f} M instructions (+ harness {hb * M:.0f} M), "
              f"{100 * (gb - ga) / ga:+.2f} %")
        keys = set(ca) | set(cb)
        rows = sorted(keys, key=lambda k: -abs(cb.get(k, 0) - ca.get(k, 0)))
        print("| A M | B M | B-A M | symbol | dso |\n|--:|--:|--:|---|---|")
        for k in rows[:args.top]:
            print(f"| {ca.get(k, 0) * M:.1f} | {cb.get(k, 0) * M:.1f} | {(cb.get(k, 0) - ca.get(k, 0)) * M:+.1f} | {k[0]} | {k[1]} |")
    else:
        print("| M | % | symbol | dso |\n|--:|--:|---|---|")
        for (s, d), v in ca.most_common(args.top):
            print(f"| {v * M:.1f} | {100 * v / ga:.2f} | {s} | {d} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
