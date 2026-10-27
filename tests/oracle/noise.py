#!/usr/bin/env python3
"""noise.py — the noise map: which bytes of the traced memory differ between
oracle runs that should agree, so every comparison can leave them out
(study/questions.md #11, #13; TODO "Noise map").

    tests/oracle/noise.py run tests/oracle/scenarios/probe.txt --dump-at 1800,2100
    tests/oracle/noise.py run tests/oracle/scenarios/replay_salu.txt --dump-at 3000,6000,9000 --quit-at 9010
    tests/oracle/noise.py analyse traces/noise/probe traces/noise/replay_salu [--write]

`run` plays the base scenario (its inputs, its quit) in six variants, each
dumping the same memory at the same steps:

    base1, base2  unchanged: what differs here is not deterministic at all
    hook          the hook much busier (counters on hot functions: more
                  breakpoint exceptions, so different stack garbage)
    heapA, heapB  the game's heap moved: at step 1 the hook calls the exe's
                  own malloc and leaks the block (two sizes per variant, one
                  small, one large, different in A and B), so every later
                  allocation lands elsewhere
    heapP         the other allocators moved: the process heap (Wine's, the
                  DLLs') and fresh pages (VirtualAlloc)
    heapE         a large environment (~480 KB): moves what is allocated
                  before step 1, which the step directives cannot
The recompiled build has its own memory, so a field that follows any of the
heap variants is a pointer (or derived from one) and can never match.

`analyse` compares the dumps byte by byte, widens each differing byte to its
aligned dword, and classes each dword by the first variant that moves it:
run (base1 vs base2), hook, heap. It also compares the state traces of the
runs (rng, car hashes...): run with `--include tests/oracle/noise/*.txt`,
the masks apply in the hook and the traces of every variant must be equal
(the check that the map is complete); a heap shift that changes the game
shows there instead of being masked. With --write it writes the masks as
scenario 'mask' lines to tests/oracle/noise/, which scenarios pull in with
'include ../noise/<file>'.

Dumped memory: the exe's writable sections (0x4a8000-0x63a000) and the first
car objects through the car table 0x4d64bc (0x800 bytes each).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from common import ROOT, TRACES  # noqa: E402

NOISE_DIR = ROOT / "tests" / "oracle" / "noise"
DATA = (0x4a8000, 0x63a000 - 0x4a8000)        # .data .. MGAMEMAT: every writable section of the exe
CARTAB = 0x4d64bc                             # car table: pointers to the car objects
NCARS = 4
CAR_LEN = 0x800
# functions called many times per step: the RNG, the atan2 / rcp / rsqrt helpers,
# the three rotation builders (docs/game/x87.md)
HOT = [0x46b5f0, 0x46b560, 0x46b5a0, 0x46b770, 0x4797b0, 0x479850, 0x4798f0]
VARIANTS = {
    "base1": [],
    "base2": [],
    "hook": [f"count hot{i} {a:#x}" for i, a in enumerate(HOT)],
    "heapA": ["1 alloc 40", "1 alloc 70000"],
    "heapB": ["1 alloc 1000", "1 alloc 300000"],
    "heapP": ["1 palloc 3000", "1 palloc 200000", "1 valloc 0x400000"],
    "heapE": [],
}
# environment given to the game in a variant: a large environment is copied into
# the process before the exe starts, so it also moves what is allocated before
# step 1 (the CRT heap, start-up allocations), which no step directive can
VARIANT_ENV = {"heapE": {f"SR2_NOISE_PAD{i}": "x" * 120000 for i in range(4)}}
ORDER = ["run", "hook", "heap"]               # class = first comparison that moves the dword
MASK_SPARE = 256                              # mask lines left for a scenario's own


def max_masks() -> int:
    """SR2T_MAX_MASKS: the hook and the native harness refuse a scenario with more."""
    h = (ROOT / "src" / "trace" / "sr2trace.h").read_text()
    return int(re.search(r"#define SR2T_MAX_MASKS (\d+)", h)[1])


def dump_lines(steps: list[int]) -> list[str]:
    out = []
    for s in steps:
        out.append(f"{s} dump data {DATA[0]:#x} {DATA[1]:#x}")
        for c in range(NCARS):
            out.append(f"{s} dump car{c} *{CARTAB + 4 * c:#x}+0 {CAR_LEN:#x}")
    return out


def cmd_run(args) -> int:
    base = args.scenario.resolve()
    steps = [int(x) for x in args.dump_at.split(",")]
    out = (args.out or TRACES / "noise" / base.stem).resolve()
    out.mkdir(parents=True, exist_ok=True)
    text = base.read_text()
    if args.quit_at:                              # end early: the base's quit replaced
        text = re.sub(r"^\d+\s+quit\b.*$", "", text, flags=re.M) + f"\n{args.quit_at} quit\n"
    quit_at = [int(m.group(1)) for m in re.finditer(r"^(\d+)\s+quit\b", text, re.M)]
    if quit_at and max(steps) >= min(quit_at):
        raise SystemExit(f"dump steps must come before the scenario's quit (step {min(quit_at)})")
    procs = {}
    for name in args.variants.split(","):
        scen = out / f"{name}.txt"
        # the copy lives in traces/, so relative includes and puts of the base are rebased
        lines = []
        for line in text.splitlines():
            words = line.split("#", 1)[0].split()
            if len(words) == 2 and words[0] == "include" and not words[1].startswith("/"):
                line = f"include {os.path.relpath(base.parent / words[1], out)}"   # relative: valid for Wine too
            lines.append(line)
        includes = [f"include {os.path.relpath(p.resolve(), out)}" for p in args.include]
        scen.write_text("\n".join([f"# noise.py variant {name} of {base.relative_to(ROOT)}", *lines, *includes,
                                   *VARIANTS[name], *dump_lines(steps)]) + "\n")
        print(f"[noise] {name}", flush=True)
        # all started at once: run.py queues them on its slots
        # run.py gives the game a fixed environment; a variant's extra variables go through --env
        extra = [a for k, v in VARIANT_ENV.get(name, {}).items() for a in ("--env", f"{k}={v}")]
        procs[name] = subprocess.Popen([sys.executable, str(ROOT / "tests" / "oracle" / "run.py"), str(scen),
                                        "--out", str(out / name), "--timeout", str(args.timeout), "--no-masks", *extra])
    failed = [name for name, p in procs.items() if p.wait()]
    if failed:
        print(f"[noise] failed runs: {', '.join(failed)}")
    return 1 if failed else 0


def read_trace(path: Path) -> dict[int, dict[str, str]]:
    rows = {}
    for line in path.read_text().splitlines():
        if line[:1].isdigit():
            w = line.split()
            rows[int(w[0])] = dict(kv.split("=", 1) for kv in w[1:])
    return rows


def dumps_of(run: Path) -> dict[tuple[str, int], bytes]:
    found = {}
    for f in run.glob("dump_*_*.bin"):
        m = re.fullmatch(r"dump_(.+)_(\d+)\.bin", f.name)
        found[(m.group(1), int(m.group(2)))] = f.read_bytes()
    return found


def classify(runs: dict[str, dict]) -> dict[str, dict[int, str]]:
    """{dump name: {dword offset: class}} over every dump step."""
    pairs = {"run": [("base1", "base2")], "hook": [("base1", "hook")],
             "heap": [("base1", "heapA"), ("base1", "heapB"), ("heapA", "heapB"), ("base1", "heapP"), ("base1", "heapE")]}
    classes: dict[str, dict[int, str]] = defaultdict(dict)
    keys = set.intersection(*(set(r) for r in runs.values()))
    for (name, step) in sorted(keys):
        for cls in ORDER:
            for a, b in pairs[cls]:
                if a not in runs or b not in runs:
                    continue
                x, y = runs[a][(name, step)], runs[b][(name, step)]
                n = min(len(x), len(y))
                for i in range(n):
                    if x[i] != y[i]:
                        off = i & ~3
                        if off not in classes[name] or ORDER.index(cls) < ORDER.index(classes[name][off]):
                            classes[name][off] = cls
    return classes


def ranges(offsets: list[int]) -> list[tuple[int, int]]:
    """Sorted dword offsets -> merged (start, length) runs."""
    out: list[list[int]] = []
    for o in sorted(offsets):
        if out and out[-1][0] + out[-1][1] == o:
            out[-1][1] += 4
        else:
            out.append([o, 4])
    return [(a, n) for a, n in out]


def mask_lines(classes: dict[str, dict[int, str]]) -> dict[str, list[str]]:
    """Mask files: exe_data.txt (absolute addresses), car.txt (offsets, for
    every car slot of the table, since the objects share one layout)."""
    files: dict[str, list[str]] = {}
    data = classes.get("data", {})
    lines = []
    for cls in ORDER:
        offs = [o for o, c in data.items() if c == cls]
        for start, n in ranges(offs):
            lines.append(f"mask {DATA[0] + start:#x} {n:#x}   # {cls}")
    files["exe_data.txt"] = lines
    car: dict[int, str] = {}
    for c in range(NCARS):
        for o, cls in classes.get(f"car{c}", {}).items():
            if o not in car or ORDER.index(cls) < ORDER.index(car[o]):
                car[o] = cls
    lines = []
    for slot in range(8):                        # the table holds 8 car pointers
        for cls in ORDER:
            for start, n in ranges([o for o, c in car.items() if c == cls]):
                lines.append(f"mask *{CARTAB + 4 * slot:#x}+{start:#x} {n:#x}   # {cls}")
    files["car.txt"] = lines
    return files


def merge(into: dict[str, dict[int, str]], more: dict[str, dict[int, str]]) -> None:
    for name, offs in more.items():
        for o, cls in offs.items():
            if o not in into[name] or ORDER.index(cls) < ORDER.index(into[name][o]):
                into[name][o] = cls


def cmd_analyse(args) -> int:
    """One noise map from the variant runs of one or more scenarios (union)."""
    classes: dict[str, dict[int, str]] = defaultdict(dict)
    roots = [f.resolve() for f in args.folder]
    for root in roots:
        runs = {d.name: dumps_of(d) for d in sorted(root.iterdir()) if d.is_dir() and (d / "trace.txt").exists()}
        for name in runs:       # a run cut by its timeout lacks its last dumps (2026-10-25)
            end = json.loads((root / name / "run.json").read_text()).get("end") if (root / name / "run.json").exists() else None
            if end != "quit":
                raise SystemExit(f"{root.relative_to(ROOT)}/{name} ended on {end!r}, not 'quit': rerun it")
        if "base1" not in runs:
            raise SystemExit(f"no base1 run under {root}")
        print(f"== {root.relative_to(ROOT)}: " + ", ".join(f"{n} {len(r)} dumps" for n, r in runs.items()))
        mine = classify(runs)
        print("differing dwords per dump and class:")
        for name in sorted(mine):
            cnt = Counter(mine[name].values())
            print(f"  {name:6} " + "  ".join(f"{c}={cnt.get(c, 0)}" for c in ORDER))
        merge(classes, mine)
        # trace check: the state regions of every run agree once the noise is masked?
        traces = {n: read_trace(root / n / "trace.txt") for n in runs}
        ref = traces["base1"]
        print("state trace against base1 (the masks of the run applied, if any):")
        for n, rows in traces.items():
            if n == "base1":
                continue
            first = {}
            for s in sorted(set(ref) & set(rows)):
                for k, v in ref[s].items():
                    if k in rows[s] and rows[s][k] != v and k not in first and not k.startswith("hot"):
                        first[k] = s
            print(f"  {n:6} " + (", ".join(f"{k} from step {s}" for k, s in sorted(first.items(), key=lambda x: x[1]))
                                  or "identical"))
    files = mask_lines(classes)
    for fname, lines in files.items():
        print(f"\n{fname}: {len(lines)} mask lines")
        for line in lines[: args.show]:
            print("  " + line)
    total, limit = sum(len(v) for v in files.values()), max_masks()
    if total + MASK_SPARE > limit:
        print(f"\n{total} masks: more than the trace library takes ({limit} - {MASK_SPARE} for the "
              f"scenario's own, SR2T_MAX_MASKS in src/trace/sr2trace.h); nothing written")
        return 1
    if args.write:
        NOISE_DIR.mkdir(exist_ok=True)
        src = ", ".join(str(r.relative_to(ROOT)) for r in roots)
        for fname, lines in files.items():
            (NOISE_DIR / fname).write_text(
                f"# Noise map ({fname}): written by tests/oracle/noise.py analyse --write\n"
                f"# from the variants of: {src}. Class = the first comparison that moves the dword:\n"
                f"# run (two identical runs), hook (busier hook), heap (heap moved).\n"
                + "\n".join(lines) + "\n")
        print(f"\nwritten to {NOISE_DIR.relative_to(ROOT)}/")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run", help="run the variants of a scenario with dumps")
    r.add_argument("scenario", type=Path)
    r.add_argument("--dump-at", required=True, help="comma-separated steps")
    r.add_argument("--out", type=Path)
    r.add_argument("--variants", default=",".join(VARIANTS))
    r.add_argument("--include", type=Path, nargs="*", default=[],
                   help="mask files to apply in the hook (to check the map: traces must then agree)")
    r.add_argument("--quit-at", type=int, help="end every variant at this step instead of the scenario's quit")
    r.add_argument("--timeout", type=float, default=900)
    a = sub.add_parser("analyse", help="classify the differing bytes, write the masks")
    a.add_argument("folder", type=Path, nargs="+", help="variant folders (traces/noise/<scenario>): one map for all")
    a.add_argument("--write", action="store_true")
    a.add_argument("--show", type=int, default=20)
    args = ap.parse_args()
    return cmd_run(args) if args.cmd == "run" else cmd_analyse(args)


if __name__ == "__main__":
    sys.exit(main())
