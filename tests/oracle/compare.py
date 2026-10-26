#!/usr/bin/env python3
"""compare.py — compares two run folders made by run.py (original vs
recomp, or original vs original for the determinism check).

    tests/oracle/compare.py traces/probe/A traces/probe/B [--context 3] [--json out.json]

Reports, in this order (rules.md: the FIRST divergence is what matters):
  - trace: first step where any region differs, which regions, the lines
    around it; then how many steps differ per region;
  - events: first differing event (key, screen DLL load, shot...);
  - shots: same pixels or not (and RMSE when they differ);
  - lengths: last step of each run.
Exit status 0 when both runs are identical over their common length.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path


def read_trace(path: Path) -> tuple[str, dict[int, dict[str, str]]]:
    header, rows = "", {}
    with open(path) as f:
        for line in f:
            if line.startswith("#"):
                header = line.strip()
                continue
            parts = line.split()
            if parts:
                rows[int(parts[0])] = dict(p.split("=", 1) for p in parts[1:])
    return header, rows


def read_events(path: Path) -> list[str]:
    if not path.exists():
        return []
    # pointers and wall-clock details are not comparable between runs
    keep = []
    for line in path.read_text().splitlines():
        words = line.split()
        if len(words) > 1 and words[1] in ("hook", "getdevicestate", "cover", "substitute"):  # instrumentation
            continue
        if len(words) > 1 and words[1] in ("load", "alloc", "palloc", "valloc"):     # drop the handle / address
            line = " ".join(words[:3])
        keep.append(line)
    return keep


def rmse(a: Path, b: Path) -> str:
    out = subprocess.run(["compare", "-metric", "RMSE", str(a), str(b), "null:"],
                         capture_output=True, text=True)
    return out.stderr.strip()


def conditions(ra: dict, rb: dict) -> list[str]:
    """What makes two runs not comparable for the heap-dependent bytes: a
    different environment (the game's CRT copies it to the heap first, so
    pointers, and the attract's demo 4, follow it) or a run without the noise
    masks. Each is a line to print before the comparison."""
    out = []
    if ra.get("env_sha256") and rb.get("env_sha256") and ra["env_sha256"] != rb["env_sha256"]:
        la, lb = ra.get("env_layout"), rb.get("env_layout")
        what = ("variables not recorded: a run older than env_layout" if la is None or lb is None else
                ", ".join(sorted({x.split()[0] for x in set(la) ^ set(lb)})) or "values of the same lengths")
        out.append(f"ENVIRONMENT DIFFERS ({what}): the heap differs, so do heap pointers and the "
                   "heap-dependent bytes (docs/issues.md); a difference below may be that, not behaviour")
    for name, r in (("A", ra), ("B", rb)):
        if r.get("masked") is False:
            out.append(f"{name} RAN WITHOUT NOISE MASKS: heap pointers in the car regions are compared")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="Compare two run folders.")
    ap.add_argument("a", type=Path)
    ap.add_argument("b", type=Path)
    ap.add_argument("--context", type=int, default=2, help="trace lines shown around the divergence")
    ap.add_argument("--json", type=Path, help="write the report as JSON too")
    args = ap.parse_args()

    report: dict = {"a": str(args.a), "b": str(args.b)}
    ra = json.loads((args.a / "run.json").read_text()) if (args.a / "run.json").exists() else {}
    rb = json.loads((args.b / "run.json").read_text()) if (args.b / "run.json").exists() else {}
    report["conditions"] = conditions(ra, rb)
    for line in report["conditions"]:
        print(f"WARNING: {line}")
    ha, ta = read_trace(args.a / "trace.txt")
    hb, tb = read_trace(args.b / "trace.txt")
    if ha.split("target=")[1:2] and ha.split("regions=")[-1] != hb.split("regions=")[-1]:
        print("WARNING: the two traces do not record the same regions")
    common = sorted(set(ta) & set(tb))
    first, per_region = None, {}
    for f in common:
        diff = [k for k in ta[f] if ta[f].get(k) != tb[f].get(k)]
        for k in diff:
            per_region.setdefault(k, [0, f])[0] += 1
        if diff and first is None:
            first = (f, diff)
    report["steps"] = {"a": max(ta, default=None), "b": max(tb, default=None), "common": len(common)}
    print(f"steps: A ends at {report['steps']['a']}, B at {report['steps']['b']}, {len(common)} in common")
    if first is None:
        print("trace: IDENTICAL over the common steps")
        report["trace"] = "identical"
    else:
        f, diff = first
        report["trace"] = {"first_step": f, "regions": diff,
                           "per_region": {k: {"steps": n, "first": s} for k, (n, s) in per_region.items()}}
        print(f"trace: FIRST DIVERGENCE at step {f}, regions {', '.join(diff)}")
        for k, (n, s) in sorted(per_region.items(), key=lambda x: x[1][1]):
            print(f"  {k:10s} differs on {n} step(s), first at {s}")
        for g in range(max(0, f - args.context), f + args.context + 1):
            if g in ta and g in tb:
                print(f"  A {g}: " + " ".join(f"{k}={ta[g][k]}" for k in diff))
                print(f"  B {g}: " + " ".join(f"{k}={tb[g].get(k)}" for k in diff))

    ea, eb = read_events(args.a / "events.txt"), read_events(args.b / "events.txt")
    ediff = next((i for i, (x, y) in enumerate(zip(ea, eb)) if x != y), None)
    if ediff is None and len(ea) == len(eb):
        print(f"events: IDENTICAL ({len(ea)})")
        report["events"] = "identical"
    else:
        i = ediff if ediff is not None else min(len(ea), len(eb))
        print(f"events: differ at #{i}: A '{ea[i] if i < len(ea) else '-'}'  B '{eb[i] if i < len(eb) else '-'}'")
        report["events"] = {"index": i, "a": ea[i] if i < len(ea) else None, "b": eb[i] if i < len(eb) else None}

    shots = {}
    for name in sorted(set(ra.get("shots", {})) | set(rb.get("shots", {}))):
        sa, sb = ra.get("shots", {}).get(name), rb.get("shots", {}).get(name)
        if sa and sb and sa["pixels"] == sb["pixels"]:
            shots[name] = "same"
        elif sa and sb:
            shots[name] = "differ: RMSE " + rmse(args.a / "shots" / f"{name}.png", args.b / "shots" / f"{name}.png")
        else:
            shots[name] = "missing in " + ("A" if not sa else "B")
    if shots:
        same = sum(v == "same" for v in shots.values())
        print(f"shots: {same}/{len(shots)} identical")
        for k, v in shots.items():
            if v != "same":
                print(f"  {k}: {v}")
    report["shots"] = shots
    if args.json:
        args.json.write_text(json.dumps(report, indent=1) + "\n")
    identical = first is None and report["events"] == "identical" and all(v == "same" for v in shots.values())
    return 0 if identical else 1


if __name__ == "__main__":
    sys.exit(main())
