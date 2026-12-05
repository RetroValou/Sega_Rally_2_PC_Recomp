#!/usr/bin/env python3
"""Unit test of tests/oracle/replay_metrics.py on synthetic traces (no game
data): the first difference, completion, position and speed gaps."""
from __future__ import annotations

import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "tests" / "oracle" / "replay_metrics.py"


def f32(x: float) -> str:
    return "%08x" % struct.unpack("<I", struct.pack("<f", x))[0]


def trace(folder: Path, steps: int, shift_from: int | None) -> None:
    folder.mkdir()
    lines = ["# sr2trace 8 target=original every=1 regions=rng:0x4cdc20:0x4"]
    for n in range(steps):
        d = 0.5 if shift_from is not None and n >= shift_from else 0.0
        lines.append(f"{n} rng={n:08x} pos_x={f32(n + d)} pos_y={f32(0)} pos_z={f32(0)} "
                     f"vel_x={f32(1 + d)} vel_y={f32(0)} vel_z={f32(0)} repread={n}")
    (folder / "trace.txt").write_text("\n".join(lines) + "\n")


def run(a: Path, b: Path) -> tuple[int, str]:
    p = subprocess.run([sys.executable, str(SCRIPT), str(a), str(b)], capture_output=True, text=True)
    return p.returncode, p.stdout


def main() -> int:
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        trace(d / "ref", 10, None)
        trace(d / "same", 10, None)
        trace(d / "moved", 10, 3)
        trace(d / "short", 6, None)
        checks = []
        rc, out = run(d / "ref", d / "same")
        checks.append(("equal runs", rc == 0 and "equal over the 10 common steps" in out and "completed" in out))
        rc, out = run(d / "ref", d / "moved")
        checks.append(("divergence", rc == 1 and "first difference at step 3: pos_x, vel_x" in out))
        checks.append(("position gap", "position: max gap 0.5 at step 3" in out))
        checks.append(("speed gap", "speed: max gap 0.5 per step at step 3" in out))
        rc, out = run(d / "ref", d / "short")
        checks.append(("not completed", rc == 1 and "NOT completed (last step 5 of 9, repread 5 of 9)" in out))
    bad = [name for name, ok in checks if not ok]
    for name, ok in checks:
        print(f"{'ok  ' if ok else 'FAIL'} {name}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
