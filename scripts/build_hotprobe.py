#!/usr/bin/env python3
"""build_hotprobe.py — the Linux builds of the per-function time probe
(platform/common/hotprobe.h), each in its own folder; never the normal build.

    extern/venv/bin/python scripts/build_hotprobe.py         # build/linux_hot
    extern/venv/bin/python scripts/build_hotprobe.py --fast  # build/linux_fast_hot: the fast
        build's functions (FAST=1 GAMEHLE=1, the Vita's fast set), with the bench's work
        counters (WORK=1)

The Vita's lift options, so a window reads like the console's, relatively. Run with
SR2_RECOMP_BIN=build/linux_hot/sr2 tests/oracle/run.py ... The console's build:
scripts/build_vita.py --hotprobe. The reports: study/tools/hot_report.py.
(The effects probe --fx and the call edges --edges were removed on 2026-12-05.)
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
    ap.add_argument("--fast", action="store_true", help="the time probe of the fast build (FAST=1 GAMEHLE=1)")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()
    out = ROOT / "build" / ("linux_fast_hot" if args.fast else "linux_hot")
    make = ["make", "-C", str(ROOT / "platform" / "linux"), f"-j{args.jobs}", f"OUT={out}", "HOTPROBE=1"]
    make += ["LIFTOPT=-O2", "LIFTDEF=-DRECOMP_LOCAL_REGS -DRECOMP_MEM_PLAIN"]
    if args.fast:
        make += ["FAST=1", "GAMEHLE=1", "WORK=1"]
    subprocess.run(make, check=True)
    print(f"[build_hotprobe] {out / 'sr2'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
