#!/usr/bin/env python3
"""adapt_report.py — the adaptive detail frame by frame, from a Vita bench run's
bench.csv (src/hal/work.h: the ad_*, dr_* and fz_* columns, bench builds since
2026-11-27; owner: « the slow frames and the way up and down »).

    extern/venv/bin/python study/tools/adapt_report.py summary RUN
        the race's frames: over 16.67 / 20 ms (the frame's pre + gate + draw; the
        loads, the menus and the frames under 30 draws apart), what the controller did (its ad_act codes), the brake's
        budget, the settings' mean
    extern/venv/bin/python study/tools/adapt_report.py slow RUN [--before 30] [--max 40]
        each slow frame (over 16.67 ms) with what led to it: the draws against the
        frame before and the 30 before, the meshes newly frozen, a setting coming
        back (ad_ease), the controller's last action; one cause a frame, counted
    extern/venv/bin/python study/tools/adapt_report.py cost RUN [RUN ...]
        core 0's time a frame (ad_core0_us) fitted on the draws by kind (dr_course,
        dr_scene, dr_other), the newly frozen meshes and the vertices: us a unit,
        so the ms each setting buys is measured, not guessed (« P2 »)
    extern/venv/bin/python study/tools/adapt_report.py noise RUN_A RUN_B
        two runs of the same build and bench (« P5 »): their slow frames side by
        side, the frames slow in one only; the noise any later comparison is
        judged against

RUN: a copy of ux0:data/sr2/port/bench/out_<scenario>/runK (bench.csv in it).
A bench.csv from before these columns still gives summary, slow and noise on
the frame times and the draws; cost then fits the draws alone.
"""
from __future__ import annotations

import argparse
import statistics
import sys
from pathlib import Path

ACT = {0: "nothing", 1: "late frame lowered", 2: "window lowered", 3: "up near the overload", 4: "up",
       5: "load (full detail)", 6: "draws' brake", 7: "late frame left (new frozen meshes)", 8: "slow left as the game's own (adapt_geo)"}
SLOW, VSLOW, LOAD = 16670, 20000, 200000


def read(run: Path) -> list[dict[str, int]]:
    path = run / "bench.csv" if run.is_dir() else run
    with open(path) as f:
        head = f.readline().strip().split(",")
        rows = []
        for line in f:
            p = line.strip().split(",")
            if len(p) != len(head):
                continue                            # a line cut by the quit
            try:
                r = {k: int(v) for k, v in zip(head, p)}
            except ValueError:
                continue
            r["total"] = r["pre_us"] + r["gate_us"] + r["draw_us"]
            rows.append(r)
    return rows


def race(rows: list[dict[str, int]]) -> list[dict[str, int]]:
    """the race's frames: not a load (the frame under 200 ms, not the controller's load), not a probe's
    write, and 30 draws or more (the menus and the loading screens draw a handful)"""
    return [r for r in rows if r["total"] < LOAD and r.get("ad_act", 0) != 5 and not r.get("diag", 0)
            and r.get("draws", 30) >= 30]


def pct(n: int, d: int) -> str:
    return f"{n} ({100.0 * n / d:.2f} %)" if d else "0"


def cmd_summary(a) -> None:
    rows = race(read(Path(a.run)))
    n = len(rows)
    if not n:
        sys.exit("no race frame")
    t = [r["total"] for r in rows]
    print(f"{n} frames (the loads apart): {statistics.mean(t) / 1e3:.2f} ms a frame, p95 "
          f"{sorted(t)[int(0.95 * n)] / 1e3:.2f}; over 16.67 ms {pct(sum(x > SLOW for x in t), n)}, "
          f"over 20 ms {pct(sum(x > VSLOW for x in t), n)}")
    if "draws" in rows[0]:
        d = [r["draws"] for r in rows]
        print(f"draws a frame: mean {statistics.mean(d):.0f}, p95 {sorted(d)[int(0.95 * n)]}, max {max(d)}")
    if "ad_act" not in rows[0]:
        print("(no ad_* column: a bench.csv from before 2026-11-27)")
        return
    acts = {}
    for r in rows:
        acts[r["ad_act"]] = acts.get(r["ad_act"], 0) + 1
    print("the controller's actions:", ", ".join(f"{ACT.get(k, k)} {v}" for k, v in sorted(acts.items()) if k))
    for k, name in (("ad_course", "course_lod"), ("ad_far", "draw_far"), ("ad_car", "lod_far")):
        v = [r[k] / 10.0 for r in rows if r[k]]
        if v:
            print(f"{name:10s} mean {statistics.mean(v):5.0f} %, at its lowest {min(v):4.0f} % "
                  f"({100.0 * sum(x <= min(v) + 0.5 for x in v) / len(v):.0f} % of frames)")
    b = [r["ad_budget"] for r in rows if r.get("ad_budget")]
    if b:
        print(f"the draws' budget: mean {statistics.mean(b):.0f}, from {min(b)} to {max(b)}")
    for k in ("dr_course", "dr_scene", "dr_other", "fz_new", "fz_held"):
        if k in rows[0]:
            print(f"{k:9s} a frame: mean {statistics.mean(r[k] for r in rows):.1f}")


def cause(rows: list[dict[str, int]], i: int, before: int) -> tuple[str, str]:
    r = rows[i]
    prev = rows[max(0, i - before):i] or [r]
    d0 = statistics.mean(x.get("draws", 0) for x in prev)
    dd = r.get("draws", 0) - d0
    rising = any(x.get("ad_ease", 0) & 1 for x in rows[max(0, i - before):i + 1])
    fz = r.get("fz_new", 0)
    if r.get("render_wait_us", 0) > 2000:
        c = "render wait (core 1 or the GPU)"
    elif fz and dd <= 40:
        c = "new frozen meshes"
    elif rising and dd > 40:
        c = "the detail coming back"
    elif dd > 40:
        c = "more draws (the scene)"
    else:
        c = "no more draws (the work a draw, or the game)"
    detail = (f"draws {r.get('draws', 0)} ({dd:+.0f} on the {len(prev)} before), fz_new {fz}, "
              f"wait {r.get('render_wait_us', 0) / 1e3:.1f} ms")
    if "ad_act" in r:
        last = next((x["ad_act"] for x in reversed(rows[max(0, i - before):i + 1]) if x["ad_act"]), 0)
        detail += (f", p {r['ad_p'] / 1e3:.2f}, course {r['ad_course'] / 10:.0f} far {r['ad_far'] / 10:.0f} "
                   f"cars {r['ad_car'] / 10:.0f} %, {'rising' if rising else 'steady'}, last action {ACT.get(last, last)}")
    return c, detail


def cmd_slow(a) -> None:
    rows = race(read(Path(a.run)))
    causes: dict[str, int] = {}
    shown = 0
    for i, r in enumerate(rows):
        if r["total"] <= SLOW:
            continue
        c, detail = cause(rows, i, a.before)
        causes[c] = causes.get(c, 0) + 1
        if shown < a.max:
            print(f"step {r['step']:6d} {r['total'] / 1e3:6.2f} ms: {c}; {detail}")
            shown += 1
    n = sum(causes.values())
    print(f"\n{n} slow frames of {len(rows)}:")
    for c, k in sorted(causes.items(), key=lambda x: -x[1]):
        print(f"  {k:5d}  {c}")


def cmd_cost(a) -> None:
    import numpy as np
    rows = [r for run in a.run for r in race(read(Path(run)))]
    if not rows:
        sys.exit("no race frame")
    y_key = "ad_core0_us" if "ad_core0_us" in rows[0] else None
    rows = [r for r in rows if r.get("draws", 0) >= 50 and (not y_key or r[y_key])]
    if y_key is None:
        print("(no ad_core0_us: fitted on the frame's pre + gate + draw less the render wait)")
    keys = [k for k in ("dr_course", "dr_scene", "dr_other") if k in rows[0]] or ["draws"]
    keys += [k for k in ("fz_new",) if k in rows[0]]
    y = np.array([r[y_key] if y_key else r["total"] - r["render_wait_us"] for r in rows], dtype=float)
    X = np.array([[1.0] + [float(r[k]) for k in keys] + [r["draw_verts"] / 1000.0] for r in rows])
    names = ["base"] + keys + ["kverts"]
    coef, *_ = np.linalg.lstsq(X, y, rcond=None)
    fit = X @ coef
    ss = float(((y - fit) ** 2).sum()), float(((y - y.mean()) ** 2).sum())
    print(f"{len(rows)} race frames, core 0 {y.mean() / 1e3:.2f} ms a frame; fitted, R² {1 - ss[0] / ss[1]:.3f}, "
          f"residual sd {np.sqrt(ss[0] / len(y)) / 1e3:.2f} ms")
    for n_, c in zip(names, coef):
        mean = X[:, names.index(n_)].mean()
        print(f"  {n_:10s} {c:8.1f} us a unit   x mean {mean:7.1f} = {c * mean / 1e3:6.2f} ms a frame")


def cmd_noise(a) -> None:
    ra, rb = read(Path(a.run_a)), read(Path(a.run_b))
    sa = {r["step"]: r for r in race(ra)}
    sb = {r["step"]: r for r in race(rb)}
    both = sorted(set(sa) & set(sb))
    if not both:
        sys.exit("no step in common")
    slow_a = {s for s in both if sa[s]["total"] > SLOW}
    slow_b = {s for s in both if sb[s]["total"] > SLOW}
    n = len(both)
    print(f"{n} steps in both: slow in A {pct(len(slow_a), n)}, in B {pct(len(slow_b), n)}, in both "
          f"{len(slow_a & slow_b)}, in one only {len(slow_a ^ slow_b)}")
    ma = statistics.mean(sa[s]["total"] for s in both) / 1e3
    mb = statistics.mean(sb[s]["total"] for s in both) / 1e3
    diff = [abs(sa[s]["total"] - sb[s]["total"]) for s in both]
    print(f"ms a frame: A {ma:.2f}, B {mb:.2f}; a frame's |A - B|: median {statistics.median(diff) / 1e3:.2f} ms, "
          f"p95 {sorted(diff)[int(0.95 * n)] / 1e3:.2f} ms")
    if "draws" in sa[both[0]]:
        dd = sum(sa[s]["draws"] != sb[s]["draws"] for s in both)
        print(f"frames whose draws differ: {pct(dd, n)} (the adaptive detail took other paths)")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    q = sub.add_parser("summary")
    q.add_argument("run")
    q.set_defaults(fn=cmd_summary)
    q = sub.add_parser("slow")
    q.add_argument("run")
    q.add_argument("--before", type=int, default=30)
    q.add_argument("--max", type=int, default=40)
    q.set_defaults(fn=cmd_slow)
    q = sub.add_parser("cost")
    q.add_argument("run", nargs="+")
    q.set_defaults(fn=cmd_cost)
    q = sub.add_parser("noise")
    q.add_argument("run_a")
    q.add_argument("run_b")
    q.set_defaults(fn=cmd_noise)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
