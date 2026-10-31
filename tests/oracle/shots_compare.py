#!/usr/bin/env python3
"""shots_compare.py — a run's screenshots against the oracle's (rules.md #23:
by value, with a stated tolerance; docs/testing/recomp-tests.md level 4).

    tests/oracle/shots_compare.py traces/gl_native1/menus [--scenario menus] [--reference traces/menus_x]
    tests/oracle/shots_compare.py traces/gl_native1/menus --tolerance 0.01

The reference is an oracle run (target original) of the same scenario whose
shots have the pixel hashes of tests/oracle/expected/<scenario>.toml; without
--reference the newest such run under traces/ is taken. Shots are PNG
captures, never committed (rules.md #9); this prints, per shot, the pixels
that differ and the RMSE (0..1, ImageMagick's `compare -metric RMSE`), and
fails a shot whose RMSE is above the tolerance. Exit status 0 when every
shot is within it.

Checked with a fault on purpose (2026-10-31): a native run with
`--env SR2_GFX_FAULT=notex` (platform/gl/gfx_gl.c draws nothing textured)
fails all 7 shots of probe, RMSE 0.05 to 0.97.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def expected_shots(scenario: str) -> dict[str, str]:
    toml = ROOT / "tests" / "oracle" / "expected" / f"{Path(scenario).name}.toml"
    shots = tomllib.loads(toml.read_text()).get("shots", {}) if toml.exists() else {}
    return {k.split("@")[0]: v for k, v in shots.items()}


def reference(scenario: str, want: dict[str, str]) -> Path | None:
    stem = Path(scenario).name
    found = []
    for meta in (ROOT / "traces").rglob("run.json"):
        try:
            m = json.loads(meta.read_text())
        except (OSError, ValueError):
            continue
        if m.get("target") != "original" or Path(m.get("scenario", "")).stem != stem:
            continue
        got = {k: v.get("pixels") for k, v in m.get("shots", {}).items()}
        if want and all(got.get(k) == v for k, v in want.items()) and (meta.parent / "shots").is_dir():
            found.append((m.get("date", ""), meta.parent))
    return max(found)[1] if found else None


def measure(a: Path, b: Path) -> tuple[int, float]:
    ae = subprocess.run(["compare", "-metric", "AE", str(a), str(b), "null:"], capture_output=True, text=True)
    rmse = subprocess.run(["compare", "-metric", "RMSE", str(a), str(b), "null:"], capture_output=True, text=True)
    pixels = int(float(ae.stderr.split()[0]))
    return pixels, float(rmse.stderr.split("(")[1].split(")")[0])


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("run", type=Path)
    ap.add_argument("--scenario", help="the scenario stem (default: the run's)")
    ap.add_argument("--reference", type=Path, help="the oracle run to compare with")
    ap.add_argument("--tolerance", type=float, default=0.01, help="largest RMSE (0..1) a shot may have")
    args = ap.parse_args()
    scenario = args.scenario or Path(json.loads((args.run / "run.json").read_text())["scenario"]).stem
    ref = args.reference or reference(scenario, expected_shots(scenario))
    if ref is None:
        print(f"shots: no oracle run of {scenario} with the baseline's shots under traces/")
        return 2
    print(f"shots of {args.run} against {ref.relative_to(ROOT) if ref.is_relative_to(ROOT) else ref}"
          f" (tolerance RMSE {args.tolerance})")
    bad = 0
    for png in sorted((args.run / "shots").glob("*.png")):
        other = ref / "shots" / png.name
        if not other.exists():
            print(f"  {png.stem:<20} no reference shot")
            bad += 1
            continue
        pixels, rmse = measure(png, other)
        ok = rmse <= args.tolerance
        bad += not ok
        print(f"  {png.stem:<20} {pixels:>7} px differ  RMSE {rmse:.4f}  {'ok' if ok else 'FAIL'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
