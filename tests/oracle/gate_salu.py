#!/usr/bin/env python3
"""gate_salu.py — replay gate 1 (rules.md #25): the 24 sector times and the
3 lap times SALU.SR2 produces under the oracle equal the file's header.

    tests/oracle/gate_salu.py traces/replay_salu/<run> [--replay games/Replays/SALU.SR2]

Reads the `.data` dump that replay_salu.txt takes at step 12100
(dump_data_12100.bin, 0x4a8000..0x5b8000). The times are measured by the
simulation (study/questions.md #1, #2, answered 2026-10-24): each car keeps
its sectors at car+0x7b0 (5 laps x 8 dwords, ms), counted up live and frozen
at each checkpoint; the race-end code 0x41e611..0x41e66a copies them to
0x4fda28 (3 laps x 8 contiguous dwords for a 3-lap race). A lap time is the
sum of its 8 sectors (the replay writer 0x445026 computes the header's lap
times the same way). Prints only times, never game bytes. Exit 0 = gate met.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA_BASE, SECTORS = 0x4A8000, 0x4FDA28
LAPS, PER_LAP = 3, 8
# .SR2 header (docs/game/replays.md): lap times at 0x88, sectors at 0x9C, best lap at 0xFC
H_LAPS, H_SECTORS, H_BEST = 0x88, 0x9C, 0xFC


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("run", type=Path)
    ap.add_argument("--replay", type=Path, default=ROOT / "games" / "Replays" / "SALU.SR2")
    args = ap.parse_args()
    dump = args.run / "dump_data_12100.bin"
    if not dump.exists():
        sys.exit(f"{dump} missing: run tests/oracle/scenarios/replay_salu.txt")
    data, head = dump.read_bytes(), args.replay.read_bytes()[:0x100]

    n = LAPS * PER_LAP
    got = struct.unpack_from(f"<{n}I", data, SECTORS - DATA_BASE)
    want = struct.unpack_from(f"<{n}I", head, H_SECTORS)
    want_laps = struct.unpack_from(f"<{LAPS}I", head, H_LAPS)
    want_best = struct.unpack_from("<I", head, H_BEST)[0]
    laps = [sum(got[i * PER_LAP:(i + 1) * PER_LAP]) for i in range(LAPS)]

    bad = 0
    for i in range(n):
        if got[i] != want[i]:
            bad += 1
            print(f"  sector {i + 1:2}: oracle {got[i]} ms, header {want[i]} ms")
    for i in range(LAPS):
        ok = laps[i] == want_laps[i]
        bad += not ok
        print(f"  lap {i + 1}: oracle {laps[i]} ms, header {want_laps[i]} ms {'ok' if ok else 'DIFFERS'}")
    ok = min(laps) == want_best
    bad += not ok
    print(f"  best lap: oracle {min(laps)} ms, header {want_best} ms {'ok' if ok else 'DIFFERS'}")
    print(f"gate 1: {n - sum(g != w for g, w in zip(got, want))}/{n} sectors equal, "
          f"{'MET' if not bad else 'NOT MET'}")
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())
