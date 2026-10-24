#!/usr/bin/env python3
"""x87_effect.py — Tests 3 and 4 of docs/game/x87.md: the effect on the game
of one changed FP site (or a forced control word), against a reference run
of the same base scenario with no site (x87/none_salu.txt).

    extern/venv/bin/python study/tools/x87_effect.py traces/x87/none_salu traces/x87/<run>...

Per run: the first step where each traced quantity differs from the
reference (rng, car position and velocity, race time, car object halves),
how many steps differ, and the SALU times against the file's header
(tests/oracle/gate_salu.py). Prints steps, counts and times only.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tests", "oracle"))
from compare import read_trace  # noqa: E402

KEYS = ("rng", "pos", "vel", "t0", "car0a", "car0b")
DATA_BASE, SECTORS = 0x4A8000, 0x4FDA28


def times(run: str) -> list[int] | None:
    p = os.path.join(run, "dump_data_12100.bin")
    if not os.path.exists(p):
        return None
    d = open(p, "rb").read()
    s = struct.unpack_from("<24I", d, SECTORS - DATA_BASE)
    return [sum(s[i * 8:(i + 1) * 8]) for i in range(3)] + list(s)


def main() -> int:
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    ref = sys.argv[1]
    _, rrows = read_trace(os.path.join(ref, "trace.txt"))
    rt = times(ref)
    print(f"{'run':44} " + " ".join(f"{k:>12}" for k in KEYS) + "   gate   laps (ms, vs reference)")
    for run in sys.argv[2:]:
        _, rows = read_trace(os.path.join(run, "trace.txt"))
        cells = []
        for k in KEYS:
            diff = [s for s in sorted(set(rows) & set(rrows)) if rows[s].get(k) != rrows[s].get(k)]
            cells.append(f"{diff[0]}({len(diff)})" if diff else "same")
        g = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "oracle", "gate_salu.py"), run],
                           capture_output=True, text=True)
        gate = "MET" if g.returncode == 0 else "NOT MET"
        t = times(run)
        laps = " ".join(f"{t[i]}({t[i] - rt[i]:+d})" for i in range(3)) if t and rt else "-"
        nsect = sum(a != b for a, b in zip(t[3:], rt[3:])) if t and rt else "-"
        print(f"{os.path.basename(run):44} " + " ".join(f"{c:>12}" for c in cells)
              + f"   {gate:7} {laps}  sectors differing: {nsect}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
