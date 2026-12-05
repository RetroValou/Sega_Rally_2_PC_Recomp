#!/usr/bin/env python3
"""startstate.py — what the start-up code left, oracle against native (TODO M2).

    extern/venv/bin/python tests/oracle/startstate.py

The hook installs too late to substitute or trace the code before the first
step, so this compares its result: the exe's writable sections at step 1, in two
oracle runs and one native run of `probe`. A word that differs is left out when the
two oracle runs disagree, when the noise map masks it, when both values look like
pointers, or when EXPLAINED names it. Anything else is printed and exit is 1.
Addresses and values of system answers only (rules.md #9). Runs in traces/m2_start/.
"""
from __future__ import annotations

import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "traces" / "m2_start"
BASE, SIZE = 0x4a8000, 0x192000      # .data .. MGAMEMAT, as noise.py

# Read 2026-11-02 (docs/game/runtime.md § What start-up leaves): the system's answers.
EXPLAINED = {
    **dict.fromkeys((0x4d5e18, 0x5088ac, 0x5a2434), "the window handle"),
    0x4e67e8: "the hook handle (SetWindowsHookExA)",
    0x5088b0: "the accelerator handle (LoadAcceleratorsA)",
    0x5a26fc: "the IME context (ImmAssociateContext's previous one)",
    0x4d6ac8: "the free video memory (COM call in 0x421380, read in 0x428140)",
    **dict.fromkeys((0x4e687c, 0x4e68e0), "a surface description's flags and caps (0x415210)"),
    **dict.fromkeys((0x59fc3c, 0x59fc40, 0x59fc44, 0x59fc48), "the Windows version (CRT, GetVersion)"),
    **dict.fromkeys((0x59fd90, 0x59fdd8, 0x59fe04), "the CRT's choice of wide or ANSI calls"),
    **dict.fromkeys((0x505234, 0x505244, 0x505254, 0x505264, 0x505274, 0x505284), "a stack word never set (0x458f10)"),
    **dict.fromkeys((0x4efa44, 0x4efa84, 0x4efab4, 0x4efae4, 0x4efb14), "a stack word copied with a table (0x440530)"),
}


def looks_pointer(v: int) -> bool:
    return 0x700000 <= v < 0x7fffffff


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    scen = OUT / "s.txt"
    scen.write_text("include ../../tests/oracle/scenarios/probe.txt\n"
                    f"1 dump data {BASE:#x} {SIZE:#x}\n")
    runs = {"w1": [], "w2": [], "n1": ["--target", "recomp"]}
    procs = [subprocess.Popen([sys.executable, str(HERE / "run.py"), str(scen), "--out", str(OUT / r), *a],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) for r, a in runs.items()]
    for p in procs:
        p.wait()
    w1, w2, n = (next((OUT / r).glob("dump_data_*.bin")).read_bytes() for r in runs)
    masked = set()
    for line in (HERE / "noise" / "exe_data.txt").read_text().splitlines():
        w = line.split()
        if len(w) >= 3 and w[0] == "mask":
            masked |= set(range(int(w[1], 16), int(w[1], 16) + int(w[2], 16), 4))
    counts, left = dict.fromkeys(("unstable", "noise", "pointers", "explained"), 0), []
    for i in range(0, len(n), 4):
        if w1[i:i + 4] == n[i:i + 4]:
            continue
        a, va, vn = BASE + i, *struct.unpack("<II", w1[i:i + 4] + n[i:i + 4])
        if w1[i:i + 4] != w2[i:i + 4]:
            counts["unstable"] += 1
        elif a in masked:
            counts["noise"] += 1
        elif looks_pointer(va) and looks_pointer(vn):
            counts["pointers"] += 1
        elif a in EXPLAINED:
            counts["explained"] += 1
        else:
            left.append(f"0x{a:08x}: oracle 0x{va:x}, native 0x{vn:x}")
    print(f"[startstate] {len(n) // 4} words; differ: {counts}; unexplained {len(left)}")
    print("\n".join(left[:40]))
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main())
