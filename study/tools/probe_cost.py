#!/usr/bin/env python3
"""probe_cost.py — the hot probe's own cost, measured and taken out (owner, 2026-11-23: « measures
without the probe's slowdown, or with it known »). Reads platform/common/hotprobe.c's hotprobe.txt
(its C, W, M, F, T lines) and the bench's bench.csv. Addresses and counts only (rules.md #9).

    # each function's own time a frame, with the probe's cost of its calls taken out
    extern/venv/bin/python study/tools/probe_cost.py correct HOT [--windows A-B] [--steps A-B] [--ns N|hot|cold] [-n 40]
    # the probe's real cost a frame: two bench runs of one build and scenario (lockstep: the same
    # frames), options.txt hp_mode=1 (ON) and hp_mode=0 (OFF); the cost a call that fits it
    extern/venv/bin/python study/tools/probe_cost.py fit ON_DIR OFF_DIR [--steps A-B] [--hot ON_HOT]
    # hp_mode=2 (a window on, a window off in one run): the frames' work in each kind of window
    extern/venv/bin/python study/tools/probe_cost.py windows HOT
    # hp_mode=3, the default (a bench frame on, the next off): ONE run gives the real times (the off
    # frames, measured), the cost a call (each on frame against its two off neighbours, its calls
    # counted exactly) and the profile corrected with it
    extern/venv/bin/python study/tools/probe_cost.py bench RUN_DIR HOT [-n 30]

The cost a call: the calibration's C line (made at the probe's start on the machine that runs it:
hot, one record; cold, records past the caches), or `fit`'s, which holds everything (the caches the
counters take from the game, the cleanup at every return) and is the one to trust once measured.
A function's own probe cost is its calls x the cost a call: what the probe adds to its own samples
(the entry and the return run in the function's frame). Its corrected time is its own time less
that, at 0 at least. The incl times are left as measured: their callees' cost is inside them.
"""
from __future__ import annotations

import argparse
import collections
import csv
import sys
from pathlib import Path


def read(path: Path):
    """the C line, and per window: number, seconds, samples, idle, on, frames, frame us, steps, T rows"""
    cal_box, wins = [None], []
    for line in path.read_text().splitlines():
        try:
            read_line(line, wins, cal_box)
        except (ValueError, IndexError):
            continue                                    # a line torn by the card's write (sp_hot8): skipped
    return cal_box[0], wins


def read_line(line: str, wins: list, cal_box: list) -> None:
    if True:
        p = line.split(" ")
        if p[0] == "C":
            cal_box[0] = dict(hot=float(p[1]), on=float(p[1]), cold=float(p[2]), off=float(p[3]))
        elif p[0] == "W":
            wins.append(dict(no=int(p[1]), sec=float(p[2]), samples=int(p[3]), idle=int(p[4]), on=1, frames=0, us=0,
                             steps=None, t={}, a=None))
        elif not wins:
            return
        elif p[0] == "M":
            wins[-1]["on"] = int(p[1])
        elif p[0] == "F":
            wins[-1]["frames"], wins[-1]["us"] = int(p[1]), int(p[2])
        elif p[0] == "P":
            wins[-1]["steps"] = (int(p[1]), int(p[2]))
        elif p[0] == "A":                               # hp_mode 3: frames on (count, us, calls), off (count, us)
            wins[-1]["a"] = (int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]))
        elif p[0] == "S" and not wins[-1]["frames"]:   # a probe from before the F lines: its frame count
            wins[-1]["frames"] = int(p[1]) - int(p[5])
        elif p[0] == "T":
            wins[-1]["t"][(p[1], int(p[2], 16))] = (int(p[3]), int(p[4]), int(p[5]))   # calls, self, incl


def pick(wins, windows: str | None, steps: str | None):
    out = wins
    if windows:
        a, _, b = windows.partition("-")
        out = [w for w in out if int(a) <= w["no"] <= int(b or a)]
    if steps:
        a, _, b = steps.partition("-")
        out = [w for w in out if w["steps"] and int(a) <= w["steps"][0] and w["steps"][1] <= int(b or a)]
    return out


def cmd_correct(a):
    cal, wins = read(Path(a.hot))
    wins = [w for w in pick(wins, a.windows, a.steps) if w["on"]]
    if not wins:
        sys.exit("no window with the probe on")
    if a.ns in ("hot", "cold"):
        if not cal:
            sys.exit("no C line (a probe from before 2026-11-23): give --ns N")
        ns = cal[a.ns]
    else:
        ns = float(a.ns)
    # hp_mode 3: the samples come from the probed frames only: their time is those frames' share of
    # the window, and the times are per probed frame
    alt = any(w["a"] and w["a"][3] for w in wins)
    frames = sum((w["a"][0] if alt and w["a"] else w["frames"]) for w in wins) or 1
    per = collections.defaultdict(lambda: [0.0, 0.0, 0])          # self ms, incl ms, calls
    total_ms = 0.0
    for w in wins:
        share = 1.0
        if alt and w["a"] and (w["a"][1] + w["a"][4]):
            share = w["a"][1] / (w["a"][1] + w["a"][4])
        ms_a_sample = w["sec"] * 1000.0 * share / max(w["samples"], 1)
        total_ms += w["sec"] * 1000.0
        for k, (calls, s, i) in w["t"].items():
            r = per[k]
            r[0] += s * ms_a_sample
            r[1] += i * ms_a_sample
            r[2] += calls
    probe = sum(r[2] for r in per.values()) * ns * 1e-6
    work = sum((w["a"][1] if alt and w["a"] else w["us"]) for w in wins) / 1000.0
    print(f"# {len(wins)} windows on, {frames} {'probed ' if alt else ''}frames; {ns:.1f} ns a call ({a.ns}); "
          f"calls {sum(r[2] for r in per.values()) / frames:.0f} a frame (the sampled functions')")
    if work:
        print(f"# the frames' work {work / frames:.2f} ms a frame as measured, the probe's {probe / frames:.2f} ms of it: "
              f"{(work - probe) / frames:.2f} ms without it (the calibration's estimate; `fit` measures it)")
    else:
        print(f"# the probe's {probe / frames:.2f} ms a frame (no F line: the frames' work is in bench.csv)")
    print("| own ms/frame | probe ms/frame | corrected ms/frame | incl ms/frame | calls/frame | function |\n|--:|--:|--:|--:|--:|---|")
    rows = []
    for (mod, va), (s, i, c) in per.items():
        p = c * ns * 1e-6
        rows.append((max(s - p, 0.0), s, p, i, c, mod, va))
    for corr, s, p, i, c, mod, va in sorted(rows, reverse=True)[: a.n]:
        print(f"| {s / frames:.3f} | {p / frames:.3f} | {corr / frames:.3f} | {i / frames:.3f} | {c / frames:.1f} | {mod}:0x{va:08x} |")


def bench_work(d: Path, steps: str | None):
    """step -> the frame's work in us (pre + gate + draw: the harness's own apart), diagnostics' frames out"""
    lo, hi = 0, 1 << 30
    if steps:
        x, _, y = steps.partition("-")
        lo, hi = int(x), int(y or x)
    out = {}
    with open(d / "bench.csv") as f:
        for r in csv.DictReader(f):
            s = int(r["step"])
            if lo <= s <= hi and r.get("diag", "0") == "0":
                out[s] = int(r["pre_us"]) + int(r["gate_us"]) + int(r["draw_us"])
    return out


def cmd_fit(a):
    on, off = Path(a.on), Path(a.off)
    w_on, w_off = bench_work(on, a.steps), bench_work(off, a.steps)
    common = sorted(set(w_on) & set(w_off))
    if not common:
        sys.exit("no common step (the same scenario, lockstep?)")
    d = sum(w_on[s] - w_off[s] for s in common)
    print(f"# {len(common)} frames in both runs: work {sum(w_on[s] for s in common) / len(common) / 1000:.3f} ms a frame with the probe, "
          f"{sum(w_off[s] for s in common) / len(common) / 1000:.3f} without: the probe {d / len(common) / 1000:.3f} ms a frame")
    hot = Path(a.hot) if a.hot else on / "hotprobe.txt"
    if hot.exists():
        cal, wins = read(hot)
        lo, hi = common[0], common[-1]
        wins = [w for w in wins if w["on"] and w["steps"] and lo <= w["steps"][0] and w["steps"][1] <= hi]
        calls = sum(c for w in wins for (c, _, _) in w["t"].values())
        frames = sum(w["frames"] for w in wins)
        if calls and frames:
            # the probe's cost in those windows' frames over their calls
            win_steps = [s for w in wins for s in range(w["steps"][0], w["steps"][1] + 1) if s in w_on and s in w_off]
            dw = sum(w_on[s] - w_off[s] for s in win_steps)
            print(f"# {calls / frames:.0f} probed calls a frame in the windows inside both runs: {dw * 1000.0 / calls:.1f} ns a call fits "
                  f"(calibration: {cal['on']:.1f} hot, {cal['cold']:.1f} cold)" if cal else f"# {dw * 1000.0 / calls:.1f} ns a call fits")
    # the cost by 500-step slice: where it weighs most
    print("| steps | frames | with ms | without ms | probe ms |\n|--|--:|--:|--:|--:|")
    sl = collections.defaultdict(list)
    for s in common:
        sl[s // 500].append(s)
    for k in sorted(sl):
        ss = sl[k]
        print(f"| {k * 500}-{k * 500 + 499} | {len(ss)} | {sum(w_on[s] for s in ss) / len(ss) / 1000:.2f} | "
              f"{sum(w_off[s] for s in ss) / len(ss) / 1000:.2f} | {sum(w_on[s] - w_off[s] for s in ss) / len(ss) / 1000:.2f} |")


def cmd_windows(a):
    cal, wins = read(Path(a.hot))
    for kind in (1, 0):
        ws = [w for w in wins if w["on"] == kind and w["frames"]]
        fr = sum(w["frames"] for w in ws)
        if fr:
            print(f"probe {'on ' if kind else 'off'}: {len(ws)} windows, {fr} frames, {sum(w['us'] for w in ws) / fr / 1000:.3f} ms of work a frame")
    print("(windows of a run differ in what they show: `fit` on two runs compares the same frames)")


def cmd_bench(a):
    rows = []
    with open(Path(a.run) / "bench.csv") as f:
        for r in csv.DictReader(f):
            if "hp" not in r:
                sys.exit("bench.csv has no hp column: a probe from before hp_mode 3")
            rows.append((int(r["step"]), int(r["pre_us"]) + int(r["gate_us"]) + int(r["draw_us"]), int(r["hp"]), int(r["hp_calls"]),
                         r.get("diag", "0") != "0"))
    ok = [r for r in rows if not r[4] and r[1] < 200000]          # the diagnostics' and the loads' frames apart
    off = [r for r in ok if not r[2]]
    if not off:
        sys.exit("no frame without the probe (hp_mode was not 3?)")
    over_off = sum(r[1] > 16670 for r in off)
    print(f"# the real times, the frames without the probe ({len(off)} of {len(ok)}, measured): {sum(r[1] for r in off) / len(off) / 1000:.3f} ms a frame, "
          f"{over_off} over 16.67 ms ({100 * over_off / len(off):.2f} %), {sum(r[1] > 20000 for r in off)} over 20 ms")
    # the cost a call: each probed frame against the mean of its two neighbours without the probe
    extra = calls = 0
    for i in range(1, len(rows) - 1):
        p, b, n = rows[i - 1], rows[i], rows[i + 1]
        if b[2] and not p[2] and not n[2] and not (p[4] or b[4] or n[4]) and max(p[1], b[1], n[1]) < 200000:
            extra += b[1] - (p[1] + n[1]) / 2.0
            calls += b[3]
    ns = extra * 1000.0 / calls if calls else 0.0
    on = [r for r in ok if r[2]]
    print(f"# the probe: {calls / max(len(on), 1):.0f} calls a probed frame, {ns:.1f} ns a call measured (neighbouring frames), "
          f"{extra / max(len(on), 1) / 1000:.3f} ms a probed frame")
    corr = [r[1] - r[3] * ns / 1000.0 if r[2] else r[1] for r in ok]
    over = sum(t > 16670 for t in corr)
    print(f"# every frame, the probed ones corrected: {sum(corr) / len(corr) / 1000:.3f} ms a frame, {over} over 16.67 ms ({100 * over / len(corr):.2f} %)")
    if a.hot:
        a.ns, a.windows, a.steps = str(ns), None, None
        cmd_correct(a)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("correct")
    c.add_argument("hot")
    c.add_argument("--windows")
    c.add_argument("--steps")
    c.add_argument("--ns", default="hot", help="hot, cold (the C line) or a number (fit's)")
    c.add_argument("-n", type=int, default=40)
    f = sub.add_parser("fit")
    f.add_argument("on")
    f.add_argument("off")
    f.add_argument("--steps")
    f.add_argument("--hot", help="the ON run's hotprobe.txt (default ON_DIR/hotprobe.txt; the console writes it in PORT_DIR)")
    bb = sub.add_parser("bench")
    bb.add_argument("run")
    bb.add_argument("hot", nargs="?")
    bb.add_argument("-n", type=int, default=30)
    w = sub.add_parser("windows")
    w.add_argument("hot")
    a = ap.parse_args()
    {"correct": cmd_correct, "fit": cmd_fit, "windows": cmd_windows, "bench": cmd_bench}[a.cmd](a)


if __name__ == "__main__":
    main()
