#!/usr/bin/env python3
"""vita_bench.py — the PS Vita bench: a scenario replayed on the console in
lockstep, every drawn frame timed (platform/vita/measure/bench.c, harness.c).

    extern/venv/bin/python study/tools/vita_bench.py pack arcade
        -> build/vita_bench_pack/bench/: copy it to ux0:data/sr2/port/bench/
    extern/venv/bin/python study/tools/vita_bench.py report RUN [--from N] [--to M]
        RUN: a copy of ux0:data/sr2/port/bench/out_<scenario>/runK
    extern/venv/bin/python study/tools/vita_bench.py diff RUN_A RUN_B [--from N] [--to M]
    extern/venv/bin/python study/tools/vita_bench.py work RUN [--from N] [--to M] [--slice S]
        the per-frame work counters (src/hal/work.h, bench builds since 2026-11-06):
        the work per slice, 0x4810b0's cold/warm time a vertex, the frame time
        fitted on the counters (µs per unit)
    extern/venv/bin/python study/tools/vita_bench.py stages RUN [--skip N]
        every bench.csv column's mean a frame per race (the races found in the
        trace: car0 traced), to say what one course does more of than the others

The build: scripts/build_vita.py --bench (also with --hotprobe, which then
writes its hotprobe.txt over the same steps).

report: per frame, in ms, the mean, median and 95th percentile of
  pre   the frame's start to the gate's step (input update)
  gate  the step (in lockstep one per frame), the Present, the gate's spin
  draw  the drawing walk 0x63b9f5, the HUD, the end of the frame
  wait  of those, the game waiting for the render thread
  harness  the harness's own work (the trace), already out of gate
and the trace against the oracle's baseline (tests/oracle/expected/
<scenario>.steps): the first step that differs. The Vita runs the portable
float mode (design D10), so a difference from the oracle is expected and
said, not a failure; what matters between two Vita builds is diff.
diff: the same figures side by side, and the first step where the two
traces differ: an exact optimisation leaves them equal (on ARM, the same
steps), so a difference there is a change of results.

Game-derived files (the save, SALU.SR2) go to build/ only (rules.md #8).
"""
from __future__ import annotations

import argparse
import shutil
import statistics
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "oracle"))
from baseline import read_steps, step_hash  # noqa: E402
from compare import read_trace  # noqa: E402

SCENARIOS = ROOT / "tests" / "oracle" / "scenarios"
PRISTINE = ROOT / "games" / "Raw_Comparison" / ".pristine"
PACK = ROOT / "build" / "vita_bench_pack" / "bench"
COLS = ("pre_us", "gate_us", "draw_us", "render_wait_us", "harness_us")
NAMES = ("pre", "gate", "draw", "wait", "harness")


# ---------------------------------------------------------------- pack
def includes(path: Path) -> list[Path]:
    out = []
    for line in path.read_text().splitlines():
        w = line.split()
        if len(w) == 2 and w[0] == "include":
            inc = (path.parent / w[1]).resolve()
            out += [inc] + includes(inc)
    return out


def pack(args) -> int:
    scen = Path(args.scenario)
    if not scen.exists():
        scen = SCENARIOS / f"{args.scenario}.txt"
    scen = scen.resolve()
    if not scen.is_file():
        sys.exit(f"no scenario {args.scenario}")
    base = SCENARIOS.parent                    # tests/oracle: scenarios/ and noise/ below it
    if PACK.exists():
        shutil.rmtree(PACK)
    (PACK / "files").mkdir(parents=True)
    for f in [scen] + includes(scen):
        try:
            rel = f.relative_to(base)
        except ValueError:
            sys.exit(f"{f}: outside tests/oracle, cannot be packed")
        (PACK / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(f, PACK / rel)
    files = []
    for f in sorted(PRISTINE.iterdir()):       # the mutable files as a test slot starts them
        if f.is_file() and f.suffix != ".json":
            shutil.copy2(f, PACK / "files" / f.name)
            files.append(f.name)
    for line in scen.read_text().splitlines():
        if line.startswith("#!put"):
            _, src, dest = line.split(None, 2)
            dest = dest.strip()
            if "/" in dest or "\\" in dest:
                sys.exit(f"#!put {dest}: only files at the game folder's top are supported")
            shutil.copy2(ROOT / src, PACK / "files" / dest)
            if dest not in files:              # a #!put over a pristine file (the save): listed once,
                files.append(dest)             # or bench.c would set the player's file aside twice
    name = scen.stem
    rel = scen.relative_to(base).as_posix()
    (PACK / "bench.txt").write_text(f"scenario port/bench/{rel}\nout port/bench/out_{name}\n"
                                    + "".join(f"file {f}\n" for f in files))
    print(f"[vita_bench] {PACK}: scenario {name}, {len(files)} files ({', '.join(files)})\n"
          f"  copy the folder to ux0:data/sr2/port/bench/ (replacing an older bench.txt),\n"
          f"  start the bench build (scripts/build_vita.py --bench); it quits at the scenario's end.\n"
          f"  results: ux0:data/sr2/port/bench/out_{name}/runN/ ; the [bench] lines of sr2.log")
    return 0


# ---------------------------------------------------------------- report
def read_csv(run: Path, lo: int, hi: int) -> list[list[int]]:
    rows = []
    with open(run / "bench.csv") as f:
        head = f.readline().strip().split(",")
        idx = [head.index(c) if c in head else -1 for c in COLS]     # harness_us: since 2026-11-02 evening
        step_i = head.index("step")
        for line in f:
            p = line.strip().split(",")
            if len(p) == len(head) and lo <= int(p[step_i]) <= hi:
                rows.append([int(p[i]) if i >= 0 else 0 for i in idx])
    return rows


def stats(rows: list[list[int]]) -> list[tuple[float, float, float]]:
    out = []
    for c in range(len(COLS) + 1):
        v = sorted((r[0] + r[1] + r[2]) if c == len(COLS) else r[c] for r in rows)
        if not v:
            out.append((0.0, 0.0, 0.0))
            continue
        out.append((statistics.fmean(v) / 1e3, v[len(v) // 2] / 1e3, v[min(len(v) - 1, int(len(v) * 0.95))] / 1e3))
    return out


def scenario_of(run: Path) -> str | None:
    ev = run / "events.txt"
    if ev.exists():
        for line in ev.read_text().splitlines():
            if "native harness: scenario" in line:
                return Path(line.split("scenario", 1)[1].split(",")[0].strip()).stem
    return None


def first_diff(rows_a: dict, rows_b: dict) -> int | None:
    for s in sorted(set(rows_a) | set(rows_b)):
        if rows_a.get(s) != rows_b.get(s):
            return s
    return None


def against_oracle(run: Path, scen: str | None) -> str:
    scen = scen or scenario_of(run)
    ref = read_steps(scen) if scen else None
    if not (run / "trace.txt").exists():
        return "no trace.txt"
    _, rows = read_trace(run / "trace.txt")
    last = max(rows) if rows else -1
    if not ref:
        return f"last step {last}; no baseline for {scen}"
    for s in sorted(rows):
        if s >= len(ref) or step_hash(rows[s]) != ref[s]:
            return (f"last step {last} (oracle {len(ref) - 1}); first step differing from the oracle: {s} "
                    f"(portable float mode, D10: expected)")
    return f"last step {last} (oracle {len(ref) - 1}); equal to the oracle over every step"


def table(heads: list[str], cols: list[list[tuple[float, float, float]]]) -> None:
    print(f"{'ms per frame':<14}" + "".join(f"{h:>28}" for h in heads))
    print(f"{'':<14}" + "".join(f"{'mean':>12}{'p50':>8}{'p95':>8}" for _ in heads))
    for i, name in enumerate(NAMES + ("total",)):
        print(f"{name:<14}" + "".join(f"{c[i][0]:>12.2f}{c[i][1]:>8.2f}{c[i][2]:>8.2f}" for c in cols))


SLOW_US = 16667                                 # a 60 Hz frame


def tail(run: Path, lo: int, hi: int) -> list[str]:
    """The slow frames (pre + gate + draw over 16.67 ms): how many, with and
    without the frames a diagnostic's writing slowed, and the 250-step slices
    where they bunch. A bench.csv from 2026-11-05 evening on says which frames
    a diagnostic wrote in (its `diag` column); for an older one they are
    inferred: the frame numbers modulo 120 (the [prof] window) at which slow
    frames bunch, three times what an even spread gives."""
    with open(run / "bench.csv") as f:
        head = f.readline().strip().split(",")
        ix = {c: head.index(c) for c in head}
        rows = []
        for line in f:
            p = line.strip().split(",")
            if len(p) == len(head) and lo <= int(p[ix["step"]]) <= hi:
                us = int(p[ix["pre_us"]]) + int(p[ix["gate_us"]]) + int(p[ix["draw_us"]])
                d = int(p[ix["diag"]]) if "diag" in ix else -1
                rows.append((int(p[ix["frame"]]), int(p[ix["step"]]), us, d))
    if not rows:
        return []
    how = "the diag column"
    if rows[0][3] < 0:
        slow_mods: dict[int, int] = {}
        for fr, _, us, _ in rows:
            if us > SLOW_US:
                slow_mods[fr % 120] = slow_mods.get(fr % 120, 0) + 1
        nslow = sum(slow_mods.values())
        bad = {m for m, c in slow_mods.items() if c >= 3 * max(1, nslow / 120) and c >= 10}
        rows = [(fr, st, us, 1 if fr % 120 in bad else 0) for fr, st, us, _ in rows]
        how = f"inferred, frames mod 120 in {sorted(bad)}"
    out = []
    for name, sel in (("all frames", rows), ("without diag frames", [r for r in rows if not r[3]])):
        v = sorted(r[2] for r in sel)
        n = len(v)
        if not n:
            continue
        over = sum(x > SLOW_US for x in v)
        out.append(f"{name:<20} {n:>6}  p90 {v[int(n * .9)] / 1e3:6.2f}  p99 {v[min(n - 1, int(n * .99))] / 1e3:6.2f} ms"
                   f"  over 16.67 ms {100 * over / n:5.1f} %  over 20 ms {100 * sum(x > 20000 for x in v) / n:5.2f} %")
    keep = [r for r in rows if not r[3]]
    buckets: dict[int, list[int]] = {}
    for _, st, us, _ in keep:
        buckets.setdefault(st // 250 * 250, []).append(us)
    worst = sorted(buckets.items(), key=lambda kv: -sum(x > SLOW_US for x in kv[1]) / len(kv[1]))[:6]
    out.append(f"diag frames: {sum(r[3] for r in rows)} ({how})")
    out.append("slowest 250-step slices (step: % over 16.67, mean ms): " + "  ".join(
        f"{k}: {100 * sum(x > SLOW_US for x in vs) / len(vs):.0f} % {sum(vs) / len(vs) / 1e3:.1f}" for k, vs in worst))
    return out


def report(args) -> int:
    run = Path(args.run)
    rows = read_csv(run, args.lo, args.hi)
    print(f"[vita_bench] {run}: {len(rows)} frames timed (steps {args.lo}-{args.hi if args.hi < 1 << 30 else 'end'})")
    table([run.name], [stats(rows)])
    for line in tail(run, args.lo, args.hi):
        print("tail:", line)
    if (run / "bench.txt").exists():
        print("console summary:", (run / "bench.txt").read_text().strip())
    print("trace:", against_oracle(run, args.scenario))
    return 0


def diff(args) -> int:
    a, b = Path(args.a), Path(args.b)
    ra, rb = read_csv(a, args.lo, args.hi), read_csv(b, args.lo, args.hi)
    sa, sb = stats(ra), stats(rb)
    print(f"[vita_bench] A {a} ({len(ra)} frames)  B {b} ({len(rb)} frames)")
    table(["A", "B"], [sa, sb])
    print(f"{'B / A mean':<14}" + "".join(
        f"{name} {sb[i][0] / sa[i][0]:.3f}  " if sa[i][0] else f"{name} -  " for i, name in enumerate(NAMES + ("total",))))
    for tag, run in (("A", a), ("B", b)):
        for line in tail(run, args.lo, args.hi):
            print(f"tail {tag}:", line)
    _, ta = read_trace(a / "trace.txt")
    _, tb = read_trace(b / "trace.txt")
    d = first_diff(ta, tb)
    print("traces A and B:", "equal over every step" if d is None else f"first difference at step {d}")
    return 0


# ---------------------------------------------------------------- work
# the per-frame work counters (src/hal/work.h; bench builds since 2026-11-06)
FIT = (("fade_verts", 1, "faded vertex"), ("draws", 1, "draw"), ("draw_verts", 1, "drawn vertex"),
       ("copy_bytes", 1024, "KB copied"), ("lit_verts", 1, "lit vertex"), ("mesh_lit", 1, "lit mesh (lifted)"),
       ("tex_bytes", 1024, "KB of texture"), ("blt_pixels", 1024, "K Blt pixels"), ("vis_entries", 1, "visibility entry"),
       ("sprite_items", 1, "sprite item"), ("grid_items", 1, "grid item"))
SHOW = ("fade_verts", "draws", "draw_frozen", "draw_verts", "copy_bytes", "lit_verts", "mesh_lit", "tex_bytes",
        "blt_pixels", "sprite_items", "grid_items")


def solve(a: list[list[float]], b: list[float]) -> list[float]:
    """least squares by the normal equations, Gaussian elimination (no numpy in the venv)"""
    n = len(a[0])
    m = [[sum(r[i] * r[j] for r in a) for j in range(n)] + [sum(r[i] * y for r, y in zip(a, b))] for i in range(n)]
    for i in range(n):
        m[i][i] += 1e-9 * (m[i][i] or 1.0)      # a column that is always zero
        p = max(range(i, n), key=lambda k: abs(m[k][i]))
        m[i], m[p] = m[p], m[i]
        for k in range(n):
            if k != i and m[i][i]:
                f = m[k][i] / m[i][i]
                m[k] = [x - f * y for x, y in zip(m[k], m[i])]
    return [m[i][n] / m[i][i] if m[i][i] else 0.0 for i in range(n)]


def work(args) -> int:
    run = Path(args.run)
    with open(run / "bench.csv") as f:
        head = f.readline().strip().split(",")
        if "fade_verts" not in head:
            print("no work columns: a bench built before 2026-11-06 (src/hal/work.h)")
            return 1
        col = {c: i for i, c in enumerate(head)}
        rows = []
        for line in f:
            p = line.strip().split(",")
            if len(p) != len(head) or not (args.lo <= int(p[col["step"]]) <= args.hi) or int(p[col["diag"]]):
                continue
            r = {c: int(p[i]) for c, i in col.items()}
            r["ms"] = (r["pre_us"] + r["gate_us"] + r["draw_us"]) / 1e3
            if r["ms"] < 100:                   # loads and the bench clock's spin out
                rows.append(r)
    if not rows:
        print("no frame in range")
        return 1
    print(f"{len(rows)} frames (diag frames and frames over 100 ms left out)\n")
    print("per slice of", args.slice, "steps: frame ms, share over 16.67 ms, mean work a frame")
    print("| steps | ms | >16.67 | " + " | ".join(SHOW) + " |")
    print("|--:|--:|--:|" + "--:|" * len(SHOW))
    sl: dict[int, list[dict]] = {}
    for r in rows:
        sl.setdefault(r["step"] // args.slice, []).append(r)
    for k in sorted(sl):
        g = sl[k]
        n = len(g)
        print(f"| {k * args.slice} | {sum(r['ms'] for r in g) / n:.2f} | {100 * sum(r['ms'] > 16.67 for r in g) / n:.0f} % | "
              + " | ".join(f"{sum(r[c] for r in g) / n:.0f}" for c in SHOW) + " |")
    s = [r for r in rows if r["fade_sverts"]]
    if s:
        sv = sum(r["fade_sverts"] for r in s)
        cold = sum(r["fade_cold_ns"] for r in s) / sv
        hot = sum(r["fade_hot_ns"] for r in s) / sv
        print(f"\n0x4810b0, sampled fades: {sv} vertices; {cold:.0f} ns a vertex as the game runs it, {hot:.0f} ns "
              f"again at once (warm): {100 * (cold - hot) / cold if cold else 0:.0f} % of it is the cache")
    names = [c for c, _, _ in FIT if any(r[c] for r in rows)]
    a = [[1.0] + [r[c] / dict((x, d) for x, d, _ in FIT)[c] for c in names] for r in rows]
    b = [r["ms"] for r in rows]
    w = solve(a, b)
    pred = [sum(x * y for x, y in zip(row, w)) for row in a]
    mean = sum(b) / len(b)
    r2 = 1 - sum((y - q) ** 2 for y, q in zip(b, pred)) / max(1e-9, sum((y - mean) ** 2 for y in b))
    print(f"\nframe ms fitted on the counters (least squares, R² {r2:.2f}): {w[0]:.2f} ms fixed, then a unit's cost")
    print("| per | µs | mean a frame | ms a frame |\n|---|--:|--:|--:|")
    unit = {c: (d, t) for c, d, t in FIT}
    for c, k in zip(names, w[1:]):
        m = sum(r[c] for r in rows) / len(rows) / unit[c][0]
        print(f"| {unit[c][1]} | {k * 1e3:.3f} | {m:.1f} | {k * m:.2f} |")
    print("(the counters move together, e.g. draws with their vertices and bytes: read the costs as a hint;"
          " the slices above are the facts)")
    return 0


# ---------------------------------------------------------------- stages
def races(run: Path, skip: int) -> list[tuple[int, int]]:
    """the races of a run: the spans where car0 is traced (car0=- between them, while a
    course loads), each without its first `skip` steps (the start)"""
    out, start = [], None
    for line in (run / "trace.txt").read_text().splitlines():
        p = line.split()
        if not p or p[0].startswith("#"):
            continue
        c0 = next((w for w in p if w.startswith("car0=")), None)
        on = c0 is not None and c0 != "car0=-"
        step = int(p[0])
        if on and start is None:
            start = step
        elif not on and start is not None:
            out.append((start, step - 1))
            start = None
    if start is not None:
        out.append((start, step))
    return [(a + skip, b) for a, b in out if b - a > skip + 600]


def stages(args) -> int:
    """mean a frame of every bench.csv column, per race (the frame's times in µs,
    work counters as counted): what a course does more of than the others"""
    spans = races(Path(args.run), args.skip)
    with open(Path(args.run) / "bench.csv") as f:
        head = f.readline().strip().split(",")
        si, di = head.index("step"), head.index("diag") if "diag" in head else -1
        sums = [[0.0] * len(head) for _ in spans]
        n = [0] * len(spans)
        for line in f:
            p = line.strip().split(",")
            if len(p) != len(head) or (di >= 0 and p[di] == "1"):
                continue
            st = int(p[si])
            for k, (a, b) in enumerate(spans):
                if a <= st <= b:
                    n[k] += 1
                    for i, v in enumerate(p):
                        sums[k][i] += float(v)
    cols = [i for i, c in enumerate(head) if c not in ("frame", "step", "diag") and any(s[i] for s in sums)]
    print(f"races (car0 traced, the first {args.skip} steps left out; diag frames left out):\n")
    print("| column | " + " | ".join(f"{a}-{b}" for a, b in spans) + " |")
    print("|---|" + "--:|" * len(spans))
    for i in cols:
        print(f"| {head[i]} | " + " | ".join(f"{sums[k][i] / n[k]:.0f}" if n[k] else "-" for k in range(len(spans))) + " |")
    print("| frames | " + " | ".join(str(x) for x in n) + " |")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("pack", help="the folder for ux0:data/sr2/port/bench/")
    p.add_argument("scenario", help="a name of tests/oracle/scenarios (arcade, replay_salu...) or a path")
    for name, fn in (("report", report), ("diff", diff)):
        q = sub.add_parser(name)
        if name == "report":
            q.add_argument("run", help="a copy of ux0:data/sr2/port/bench/out_<scenario>/runN")
        else:
            q.add_argument("a")
            q.add_argument("b")
        if name == "report":
            q.add_argument("--scenario", help="the baseline's name, when the run's events do not say it")
        q.add_argument("--from", dest="lo", type=int, default=0, help="first step counted")
        q.add_argument("--to", dest="hi", type=int, default=1 << 30, help="last step counted")
        q.set_defaults(fn=fn)
    q = sub.add_parser("work", help="the per-frame work counters of a bench built since 2026-11-06")
    q.add_argument("run")
    q.add_argument("--from", dest="lo", type=int, default=0)
    q.add_argument("--to", dest="hi", type=int, default=1 << 30)
    q.add_argument("--slice", type=int, default=1000, help="steps a slice")
    q.set_defaults(fn=work)
    q = sub.add_parser("stages", help="every bench.csv column's mean a frame, per race (found in the trace)")
    q.add_argument("run")
    q.add_argument("--skip", type=int, default=200, help="steps left out at each race's start")
    q.set_defaults(fn=stages)
    p.set_defaults(fn=pack)
    args = ap.parse_args()
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
