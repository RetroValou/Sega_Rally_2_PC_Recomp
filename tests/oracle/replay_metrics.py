#!/usr/bin/env python3
"""replay_metrics.py — how far a run is from a reference run (design D10:
the portable mode is judged "close", by these numbers; the parity mode by
the bit-exact gates).

    tests/oracle/replay_metrics.py <reference run> <run> [--replay games/Replays/SALU.SR2] [--every 1000]

Reads each folder's trace.txt (docs/testing/trace-format.md) and, when
present, the race-end `.data` dump (dump_data_*.bin). Prints:

- the first step whose trace line differs, and which fields differ;
- whether the run completed the replay: it reached the reference's last
  step, and its `repread` counter (the replay reader 0x483790) ended equal;
- the gap in position and speed over time, from 4-byte value regions named
  pos_x pos_y pos_z and vel_x vel_y vel_z (floats; car+0x24 and car+0x2c4,
  docs/game/runtime.md). A scenario traces them with
      trace pos_x *0x4d64bc+0x24 4      (and +0x28 pos_y, +0x2c pos_z)
      trace vel_x *0x4d64bc+0x2c4 4     (and +0x2c8 vel_y, +0x2cc vel_z)
  without them only the divergence and completion are measured;
- the sector and lap times of each run against the replay's header (as
  gate_salu.py reads them: 0x4fda28 in the dump, LAPS x 8 dwords in ms).

Prints only numbers, never game bytes. Exit 0 = the two runs are equal.
"""
from __future__ import annotations

import argparse
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gate_salu import DATA_BASE, H_LAPS, H_SECTORS, PER_LAP, SECTORS  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
POS, VEL = ("pos_x", "pos_y", "pos_z"), ("vel_x", "vel_y", "vel_z")


def read_trace(path: Path) -> dict[int, dict[str, str]]:
    steps = {}
    for line in path.read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        n, *fields = line.split()
        steps[int(n)] = dict(f.split("=", 1) for f in fields if "=" in f)
    return steps


def as_float(v: str | None) -> float | None:
    if v is None or v in ("-", "?"):
        return None
    try:
        return struct.unpack("<f", struct.pack("<I", int(v, 16)))[0]
    except (ValueError, struct.error):
        return None


def vec(fields: dict[str, str], names: tuple[str, ...]) -> tuple[float, ...] | None:
    v = tuple(as_float(fields.get(n)) for n in names)
    return None if any(x is None for x in v) else v


def gap(a: tuple[float, ...], b: tuple[float, ...]) -> float:
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def first_divergence(ref: dict, run: dict) -> tuple[int, list[str]] | None:
    for n in sorted(set(ref) & set(run)):
        if ref[n] != run[n]:
            keys = sorted(set(ref[n]) | set(run[n]))
            return n, [k for k in keys if ref[n].get(k) != run[n].get(k)]
    return None


def times(folder: Path, laps: int) -> list[int] | None:
    dumps = sorted(folder.glob("dump_data_*.bin"), key=lambda p: int(p.stem.rsplit("_", 1)[1]))
    if not dumps:
        return None
    data = dumps[-1].read_bytes()
    off = SECTORS - DATA_BASE
    if len(data) < off + 4 * laps * PER_LAP:
        return None
    return list(struct.unpack_from(f"<{laps * PER_LAP}I", data, off))


def report_times(name: str, got: list[int] | None, head: bytes | None, laps: int) -> None:
    if got is None:
        print(f"times {name}: no race-end dump (dump_data_*.bin)")
        return
    lap = [sum(got[i * PER_LAP:(i + 1) * PER_LAP]) for i in range(laps)]
    if head is None:
        print(f"times {name}: laps {lap} ms (no replay header given)")
        return
    want = struct.unpack_from(f"<{laps * PER_LAP}I", head, H_SECTORS)
    want_lap = struct.unpack_from(f"<{laps}I", head, H_LAPS)
    ds = [g - w for g, w in zip(got, want)]
    dl = [g - w for g, w in zip(lap, want_lap)]
    print(f"times {name}: {sum(d == 0 for d in ds)}/{len(ds)} sectors equal to the header, "
          f"max |gap| {max(abs(d) for d in ds)} ms; lap gaps {dl} ms (total {sum(lap) - sum(want_lap):+d} ms)")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ref", type=Path, help="reference run folder (the oracle's)")
    ap.add_argument("run", type=Path, help="run folder to measure")
    ap.add_argument("--replay", type=Path, help="the .SR2 whose header holds the times (e.g. games/Replays/SALU.SR2)")
    ap.add_argument("--laps", type=int, default=3)
    ap.add_argument("--every", type=int, default=1000, help="steps between rows of the gap table")
    args = ap.parse_args()
    ref, run = read_trace(args.ref / "trace.txt"), read_trace(args.run / "trace.txt")
    if not ref or not run:
        sys.exit("an empty trace")

    last_ref, last_run = max(ref), max(run)
    div = first_divergence(ref, run)
    if div is None:
        print(f"trace: equal over the {len(set(ref) & set(run))} common steps")
    else:
        print(f"trace: first difference at step {div[0]}: {', '.join(div[1])}")
    rr, rn = ref[last_ref].get("repread"), run[last_run].get("repread")
    complete = last_run >= last_ref and (rr is None or rr == rn)
    print(f"replay: {'completed' if complete else 'NOT completed'} (last step {last_run} of {last_ref}"
          + (f", repread {rn} of {rr}" if rr is not None else "") + ")")

    common = sorted(set(ref) & set(run))
    rows = []
    for n in common:
        pa, pb, va, vb = vec(ref[n], POS), vec(run[n], POS), vec(ref[n], VEL), vec(run[n], VEL)
        if pa and pb:
            rows.append((n, gap(pa, pb), gap(va, vb) if va and vb else None))
    if rows:
        worst = max(rows, key=lambda r: r[1])
        print(f"position: max gap {worst[1]:.6g} at step {worst[0]}; final {rows[-1][1]:.6g}")
        vs = [r for r in rows if r[2] is not None]
        if vs:
            w = max(vs, key=lambda r: r[2])
            print(f"speed: max gap {w[2]:.6g} per step at step {w[0]}; final {vs[-1][2]:.6g}")
        print("  step   |dpos|        |dvel|")
        for n, dp, dv in rows:
            if n % args.every == 0 or n == rows[-1][0]:
                print(f"  {n:6} {dp:12.6g}  " + (f"{dv:12.6g}" if dv is not None else "-"))
    else:
        print("position/speed: not traced (scenario lines in this script's help)")

    head = args.replay.read_bytes()[:0x100] if args.replay else None
    report_times("reference", times(args.ref, args.laps), head, args.laps)
    report_times("run", times(args.run, args.laps), head, args.laps)
    return 0 if div is None and last_run == last_ref else 1


if __name__ == "__main__":
    sys.exit(main())
