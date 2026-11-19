#!/usr/bin/env python3
"""build_hotprobe.py — the Linux builds of the per-function probes
(platform/common/hotprobe.h), each in its own folder; never the normal build.

    extern/venv/bin/python scripts/build_hotprobe.py         # build/linux_hot: the time
    extern/venv/bin/python scripts/build_hotprobe.py --fx    # build/linux_fx: the effects
    extern/venv/bin/python scripts/build_hotprobe.py --fast  # build/linux_fast_hot: the time,
        the fast build's functions (FAST=1 GAMEHLE=1, the Vita's fast set),
        with the bench's work counters (WORK=1)
    extern/venv/bin/python scripts/build_hotprobe.py --fast --edges  # build/linux_fast_edges: the
        same, every call counted by caller and callee (hotprobe_edges.txt; study/tools/hle_lifted_callees.py)

Time: the Vita's lift options, so a window reads like the console's, relatively.
Effects: a copy of the lift with every guest access noted
(tools/lifter/probe_effects.py), the PC's default options; far slower. Run with
SR2_RECOMP_BIN=build/linux_hot/sr2 tests/oracle/run.py ... The console's build:
scripts/build_vita.py --hotprobe. The reports: study/tools/hot_report.py.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--fx", action="store_true", help="the effects probe")
    ap.add_argument("--fast", action="store_true", help="the time probe of the fast build (FAST=1 GAMEHLE=1)")
    ap.add_argument("--edges", action="store_true", help="with --fast: the calls by caller and callee")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()
    out = ROOT / "build" / ("linux_fx" if args.fx else "linux_fast_edges" if args.fast and args.edges
                            else "linux_fast_hot" if args.fast else "linux_hot")
    make = ["make", "-C", str(ROOT / "platform" / "linux"), f"-j{args.jobs}", f"OUT={out}", "HOTPROBE=1"]
    if args.fx:
        gen = out / "gen"
        subprocess.run([sys.executable, str(ROOT / "tools" / "lifter" / "probe_effects.py"), str(ROOT / "generated" / "pcrecomp"), str(gen)], check=True)
        make += ["FX=1", f"GEN={gen}"]
    else:
        make += ["LIFTOPT=-O2", "LIFTDEF=-DRECOMP_LOCAL_REGS -DRECOMP_MEM_PLAIN"]
        if args.fast:
            make += ["FAST=1", "GAMEHLE=1", "WORK=1"] + (["EDGES=1"] if args.edges else [])
    subprocess.run(make, check=True)
    print(f"[build_hotprobe] {out / 'sr2'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
