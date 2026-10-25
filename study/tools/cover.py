#!/usr/bin/env python3
"""cover.py — which candidate functions of the exe run (TODO "confirm or drop
the candidates"): a one-shot breakpoint on each (scenario directive `cover`,
trace format v5), scenarios played under the oracle, hits collected.

    extern/venv/bin/python study/tools/cover.py run tests/oracle/scenarios/probe.txt [more scenarios...]
    extern/venv/bin/python study/tools/cover.py collect      -> analysis/exe/executed.txt

`run` writes traces/cover/sites.txt (the starts of
study/exe_function_candidates.txt) and, per scenario, a copy that includes
it, then runs it (tests/oracle/run.py, out traces/cover/<scenario>). A site
that is not code would change what the game reads: each run's trace is
compared with the plain scenario's baseline (tests/oracle/baseline.py), and
a run that differs proves nothing.

`collect` gathers the `cover` events of the runs whose baseline still
matches (a scenario without a baseline is compared with a plain run of it,
traces/<scenario>, by tests/oracle/compare.py) into analysis/exe/executed.txt (address, scenario: addresses only,
rules.md #9); study/tools/catalog.py takes them as proof "ran".
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "traces" / "cover"
CANDIDATES = ROOT / "study" / "exe_function_candidates.txt"
EXECUTED = ROOT / "analysis" / "exe" / "executed.txt"
PY = sys.executable


def cmd_run(args) -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    sites = [l.split()[0] for l in CANDIDATES.read_text().splitlines() if l and not l.startswith("#")]
    (OUT / "sites.txt").write_text("# cover sites: the candidate starts (study/tools/cover.py)\n"
                                   + "".join(f"cover {a}\n" for a in sites))
    procs = []
    for scen in args.scenario:
        scen = scen.resolve()
        text = []
        for line in scen.read_text().splitlines():      # relative includes rebased to traces/cover/
            w = line.split("#", 1)[0].split()
            if len(w) == 2 and w[0] == "include" and not w[1].startswith("/"):
                line = f"include {os.path.relpath(scen.parent / w[1], OUT)}"
            text.append(line)
        copy = OUT / scen.name
        copy.write_text("\n".join([f"# cover.py: {scen.relative_to(ROOT)} with the cover sites", *text,
                                   "include sites.txt"]) + "\n")
        run = OUT / scen.stem
        # all started at once: run.py queues them on its slots
        procs.append((scen, run, subprocess.Popen([PY, str(ROOT / "tests" / "oracle" / "run.py"), str(copy),
                                                   "--out", str(run), "--timeout", str(args.timeout)])))
    bad = 0
    for scen, run, p in procs:
        rc = p.wait()
        events = run / "events.txt"
        hits = sum(1 for l in events.read_text().splitlines() if l.split()[1:2] == ["cover"]) if events.exists() else 0
        print(f"[cover] {scen.stem}: run rc={rc}, {hits}/{len(sites)} sites hit")
        bad += rc != 0
    return 1 if bad else 0


def cmd_collect(args) -> int:
    found: dict[int, set[str]] = {}
    for run in sorted(p for p in OUT.iterdir() if p.is_dir()):
        meta = json.loads((run / "run.json").read_text())
        if (ROOT / "tests" / "oracle" / "expected" / f"{run.name}.toml").exists():
            check = subprocess.run([PY, str(ROOT / "tests" / "oracle" / "baseline.py"), "check", str(run),
                                    "--scenario", run.name], capture_output=True, text=True).stdout
            # the run carries the cover sites, so its scenario (and the hook) hash differ from the
            # baseline's; what must match is everything the game did
            diff = re.search(r"differs from its baseline: (.*)", check)
            kinds = [k for k in (diff.group(1).split(", ") if diff else []) if not k.startswith("made_with.")]
        else:
            ref = ROOT / "traces" / run.name
            r = subprocess.run([PY, str(ROOT / "tests" / "oracle" / "compare.py"), str(ref), str(run)],
                               capture_output=True, text=True) if (ref / "trace.txt").exists() else None
            kinds = [] if r is not None and r.returncode == 0 else [f"against {ref.relative_to(ROOT)}"]
        if meta.get("end") != "quit" or kinds:
            print(f"[cover] {run.name}: skipped (end {meta.get('end')}, differs: {', '.join(kinds) or '-'})")
            continue
        for l in (run / "events.txt").read_text().splitlines():
            w = l.split()
            if w[1:2] == ["cover"]:
                found.setdefault(int(w[2], 16), set()).add(run.name)
        print(f"[cover] {run.name}: ok")
    EXECUTED.write_text("# Candidate functions of the exe seen executing: a one-shot breakpoint on their\n"
                        "# first byte fired (study/tools/cover.py, hook directive `cover`), in a run whose\n"
                        "# trace, events and screenshots still equal the scenario's baseline.\n"
                        "# start      scenarios\n"
                        + "".join(f"0x{a:08x} {','.join(sorted(s))}\n" for a, s in sorted(found.items())))
    print(f"[cover] {len(found)} functions executed -> {EXECUTED.relative_to(ROOT)}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("scenario", type=Path, nargs="+")
    r.add_argument("--timeout", type=float, default=7200,
                   help="per run; the attract scenario takes ~45 min with other runs beside it")
    sub.add_parser("collect")
    args = ap.parse_args()
    return cmd_run(args) if args.cmd == "run" else cmd_collect(args)


if __name__ == "__main__":
    sys.exit(main())
