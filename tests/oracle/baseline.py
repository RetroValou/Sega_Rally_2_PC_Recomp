#!/usr/bin/env python3
"""baseline.py — the committed form of a reference run: hashes only, never
the trace or the images (rules.md #9, #23).

    tests/oracle/baseline.py write traces/<scenario>/<run>     -> tests/oracle/expected/<scenario>.toml
    tests/oracle/baseline.py check traces/<scenario>/<run>     exit 0 if the run matches its baseline

A baseline holds what the run was made with (exe, hook, scenario, Wine), the
last step, a SHA-256 per trace region over all steps, a cumulative SHA-256 of
the trace every 1000 steps (so a mismatch is located to within 1000 steps
without the raw trace), the events and the pixel hash of each screenshot.
Events are filtered as in compare.py (pointers and wall-clock details out).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from compare import read_events, read_trace  # noqa: E402

EXPECTED = Path(__file__).parent / "expected"
CHECKPOINT = 1000


def step_hash(fields: dict[str, str]) -> str:
    """The per-step checkpoint: 32 bits of the sha256 of the step's masked
    trace line (its regions sorted). <scenario>.steps holds one per step,
    line i for step i; run.py --early-stop computes the same while a run
    goes and stops it at the first difference."""
    line = " ".join(f"{k}={v}" for k, v in sorted(fields.items()))
    return hashlib.sha256(line.encode()).hexdigest()[:8]


def read_steps(scenario: str) -> list[str] | None:
    path = EXPECTED / f"{scenario}.steps"
    if not path.exists():
        return None
    return [l for l in path.read_text().splitlines() if l and not l.startswith("#")]


def summarize(run: Path) -> dict:
    meta = json.loads((run / "run.json").read_text())
    _, rows = read_trace(run / "trace.txt")
    steps = sorted(rows)
    regions: dict[str, "hashlib._Hash"] = {}
    whole = hashlib.sha256()
    checkpoints = {}
    for step in steps:
        line = " ".join(f"{k}={v}" for k, v in sorted(rows[step].items()))
        whole.update(f"{step} {line}\n".encode())
        for k, v in rows[step].items():
            regions.setdefault(k, hashlib.sha256()).update(f"{step} {v}\n".encode())
        if step % CHECKPOINT == 0:
            checkpoints[str(step)] = whole.copy().hexdigest()
    events = "\n".join(read_events(run / "events.txt")) + "\n"
    shots = {f"{name}@{info['frame']}": info["pixels"] for name, info in sorted(meta.get("shots", {}).items())}
    made_with = {k: meta[k] for k in ("exe_md5", "hook_md5", "scenario_sha256", "wine", "env_sha256") if k in meta}
    if meta.get("includes"):        # files pulled in by 'include' (the noise masks): one hash for all
        made_with["includes_sha256"] = hashlib.sha256("".join(
            f"{Path(k).name} {v}\n" for k, v in sorted(meta["includes"].items())).encode()).hexdigest()
    return {
        "made_with": made_with,
        "last_step": steps[-1] if steps else -1,
        "trace_sha256": whole.hexdigest(),
        "events_sha256": hashlib.sha256(events.encode()).hexdigest(),
        "regions": {k: h.hexdigest() for k, h in sorted(regions.items())},
        "checkpoints": checkpoints,
        "shots": shots,
        "steps": [step_hash(rows[s]) for s in steps] if steps == list(range(len(steps))) else None,
    }


def to_toml(scenario: str, s: dict) -> str:
    out = [f"# Baseline of tests/oracle/scenarios/{scenario}.txt (tests/oracle/baseline.py).",
           "# Hashes only (rules.md #23). Regenerate after re-qualifying the oracle (rules.md #20).", ""]
    for k in ("last_step", "trace_sha256", "events_sha256"):
        out.append(f"{k} = {json.dumps(s[k])}")
    for table in ("made_with", "regions", "checkpoints", "shots"):
        out += ["", f"[{table}]"]
        for k, v in s[table].items():
            out.append(f"{json.dumps(k)} = {json.dumps(v)}")
    return "\n".join(out) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=("write", "check"))
    ap.add_argument("run", type=Path)
    ap.add_argument("--scenario", help="baseline name (default: the run's parent folder name)")
    args = ap.parse_args()
    scenario = args.scenario or Path(json.loads((args.run / "run.json").read_text())["scenario"]).stem
    path = EXPECTED / f"{scenario}.toml"
    s = summarize(args.run)
    if args.mode == "write":
        path.write_text(to_toml(scenario, s))
        print(f"wrote {path.relative_to(Path.cwd()) if path.is_relative_to(Path.cwd()) else path}")
        if s["steps"] is not None:
            steps_path = EXPECTED / f"{scenario}.steps"
            steps_path.write_text(f"# {scenario}: per-step checkpoints, line i = step i (baseline.py step_hash)\n"
                                  + "\n".join(s["steps"]) + "\n")
            print(f"wrote {steps_path.name} ({len(s['steps'])} steps)")
        return 0
    want = tomllib.loads(path.read_text())
    # a native run (--target recomp) is judged on the state: its events are worded by
    # platform/common/harness.c, it has no picture yet, no hook, no Wine, no Wine environment
    native = json.loads((args.run / "run.json").read_text()).get("target") == "recomp"
    skip = {"events_sha256", "made_with.hook_md5", "made_with.wine", "made_with.env_sha256"} if native else set()
    bad = [k for k in ("last_step", "trace_sha256", "events_sha256") if want[k] != s[k]]
    bad += [f"made_with.{k}" for k, v in want["made_with"].items() if s["made_with"].get(k) != v]
    bad += [f"region {k}" for k, v in want["regions"].items() if s["regions"].get(k) != v]
    bad += [f"shot {k}" for k, v in want["shots"].items() if s["shots"].get(k) != v]
    if native:
        ignored = [k for k in bad if k in skip or k.startswith("shot ")]
        bad = [k for k in bad if k not in ignored]
        if ignored:
            print(f"{scenario}: native run, not compared: events, screenshots, hook, Wine, environment")
    first = next((int(k) for k, v in sorted(want["checkpoints"].items(), key=lambda kv: int(kv[0]))
                  if s["checkpoints"].get(k) != v), None)
    if not bad:
        print(f"{scenario}: matches its baseline ({s['last_step'] + 1} steps)")
        return 0
    print(f"{scenario}: differs from its baseline: {', '.join(bad)}")
    if "made_with.env_sha256" in bad:
        print("  WARNING: the game's environment is not the baseline's: the heap differs, so do heap pointers and "
              "the heap-dependent bytes (docs/issues.md); run it through tests/oracle/run.py as the baseline was")
    want_steps = read_steps(scenario)
    exact = None
    if want_steps is not None and s["steps"] is not None:
        exact = next((i for i, (a, b) in enumerate(zip(want_steps, s["steps"])) if a != b), None)
        if exact is None and len(want_steps) != len(s["steps"]):
            exact = min(len(want_steps), len(s["steps"]))
    if exact is not None:
        print(f"  first differing step: {exact}")
    elif first is not None:
        print(f"  first differing checkpoint: step {first} (divergence within the {CHECKPOINT} steps before it)")
    return 1


if __name__ == "__main__":
    sys.exit(main())
