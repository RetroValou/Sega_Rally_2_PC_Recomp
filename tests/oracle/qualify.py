#!/usr/bin/env python3
"""qualify.py — re-qualifies the oracle (rules.md #20) in one command, after
any change to the hook, run.py, the target or Wine:

    tests/oracle/qualify.py                 # 3x probe, 3x replay_salu, checks only
    tests/oracle/qualify.py --write         # and rewrite tests/oracle/expected/ if they pass
    tests/oracle/qualify.py --runs 2 --scenario probe

For each scenario, N runs into traces/qual/<scenario>-<i>, then:
  1. every run ended on `quit` (run.json);
  2. every run equals the first: trace, events, screenshots (compare.py);
  3. replay_salu: gate 1 on every run (gate_salu.py);
  4. against the committed baseline (baseline.py check): reported; a
     difference other than what the runs were made with (`made_with.*`)
     means the game's behaviour changed, which --write refuses to bless.
With --write and 1-3 passing, the baselines are rewritten from the first
run. Exit 0 when everything passed. Every run is started at once; run.py
queues them on its slots (4 in parallel by default, run.py --slots).
"""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PY = sys.executable
OUT = ROOT / "traces" / "qual"


def run(*cmd: str) -> subprocess.CompletedProcess:
    return subprocess.run([PY, *cmd], capture_output=True, text=True)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--scenario", action="append", help="scenario stem (default probe and replay_salu)")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--write", action="store_true", help="rewrite the baselines when the runs qualify")
    args = ap.parse_args()
    scenarios = args.scenario or ["probe", "replay_salu"]
    if OUT.exists():
        shutil.rmtree(OUT)
    ok = True
    firsts = {}
    procs = {(s, i): subprocess.Popen([PY, str(HERE / "run.py"), str(HERE / "scenarios" / f"{s}.txt"),
                                       "--out", str(OUT / f"{s}-{i}")],
                                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
             for s in scenarios for i in range(1, args.runs + 1)}
    for s in scenarios:
        runs = []
        for i in range(1, args.runs + 1):
            d = OUT / f"{s}-{i}"
            rc = procs[s, i].wait()
            end = json.loads((d / "run.json").read_text()).get("end") if (d / "run.json").exists() else None
            secs = json.loads((d / "run.json").read_text()).get("seconds") if end else None
            print(f"{s}-{i}: end {end}, {secs} s, rc {rc}", flush=True)
            if end != "quit":
                ok = False
            runs.append(d)
        for d in runs[1:]:
            c = run(str(HERE / "compare.py"), str(runs[0]), str(d))
            print(f"  {d.name} vs {runs[0].name}: {'identical' if c.returncode == 0 else 'DIFFERENT'}")
            if c.returncode:
                print("    " + "\n    ".join(c.stdout.strip().splitlines()[:6]))
                ok = False
        if s == "replay_salu":
            for d in runs:
                g = run(str(HERE / "gate_salu.py"), str(d))
                print(f"  gate 1 {d.name}: {g.stdout.strip().splitlines()[-1] if g.stdout.strip() else 'no output'}")
                ok &= g.returncode == 0
        b = run(str(HERE / "baseline.py"), "check", str(runs[0]))
        line = b.stdout.strip().splitlines()[0] if b.stdout.strip() else b.stderr.strip()
        print(f"  baseline: {line}")
        # "<scenario>: differs from its baseline: a, b, ..." -> what differs other than made_with.*
        diffs = line.split("differs from its baseline: ", 1)[1].split(", ") if "differs from its baseline: " in line else []
        behaviour = [k for k in diffs if not k.startswith("made_with.")]
        if behaviour:
            print(f"  the game's behaviour differs from the baseline ({', '.join(behaviour)}): not blessed")
            ok = False
        firsts[s] = runs[0]
    if ok and args.write:
        for s, d in firsts.items():
            print(run(str(HERE / "baseline.py"), "write", str(d)).stdout.strip())
    print(f"qualification: {'PASSED' if ok else 'FAILED'}" + (" (baselines rewritten)" if ok and args.write else ""))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
