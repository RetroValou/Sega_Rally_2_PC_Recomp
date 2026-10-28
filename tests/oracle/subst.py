#!/usr/bin/env python3
"""subst.py — recomp-tests.md level 3: scenarios played with functions of the
exe replaced by pcrecomp's lift of them (hook directive `substitute`), each
compared with the plain scenario's baseline.

    tests/oracle/subst.py 0x46b5f0 --scenario probe --scenario replay_salu
    tests/oracle/subst.py 0x46b5f0 --scenario probe --fault     # must FAIL

Per scenario: a copy with the `substitute` lines (traces/subst/<name>.txt),
run into traces/subst/<name>/ (every run started at once, run.py queues
them on its slots) with --early-stop (the run ends at the first step that
differs from the baseline; --full to go on), then baseline.py check. A run passes when
it reached `quit`, every substituted address was called at least once, and
nothing but `made_with.*` differs from the baseline. --fault sets
SR2SUB_FAULT=1 (eax + 1 after every substituted call): a check that does
not fail then tests nothing (before-you-start.md §5).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "traces" / "subst"        # traces/subst_fault with --fault
PY = sys.executable


def scenario_copy(stem: str, addrs: list[str], out: Path, listed: Path | None) -> Path:
    src = HERE / "scenarios" / f"{stem}.txt"
    lines = []
    for line in src.read_text().splitlines():          # relative includes rebased to traces/subst/
        w = line.split("#", 1)[0].split()
        if len(w) == 2 and w[0] == "include" and not w[1].startswith("/"):
            line = f"include {os.path.relpath(src.parent / w[1], out)}"
        lines.append(line)
    dest = out / f"{Path(stem).name}.txt"
    subs = [f"substitute @{listed}"] if listed else [f"substitute {a}" for a in addrs]
    dest.write_text("\n".join([f"# subst.py: {src.relative_to(ROOT)} with {len(addrs)} substituted", *lines,
                               *subs]) + "\n")
    return dest


REPORT = ROOT / "generated" / "report"


def add_level3(run: Path) -> None:
    """The functions that ran lifted in a run equal to its baseline: level 3
    of tests/report/progress.py, a union per module: generated/report/
    level3.txt for the exe (lifted_hits.txt), generated/report/<module>/
    level3.txt for a DLL (lifted_hits_<module>.txt)."""
    for hits in sorted(run.glob("lifted_hits*.txt")):
        stem = hits.stem[len("lifted_hits_"):] if hits.stem != "lifted_hits" else ""
        level3 = (REPORT / stem if stem else REPORT) / "level3.txt"
        have = set(level3.read_text().split()) if level3.exists() else set()
        new = set(hits.read_text().split()) - have
        if new:
            level3.parent.mkdir(parents=True, exist_ok=True)
            level3.write_text("".join(f"{a}\n" for a in sorted(have | new, key=lambda a: int(a, 16))))
        print(f"[subst] level 3 {stem or 'exe'}: {len(new)} new, {len(have | new)} in all ({level3.relative_to(ROOT)})")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("addr", nargs="*")
    ap.add_argument("--list", type=Path, help="addresses from a file (one per line, # comments): list mode")
    ap.add_argument("--scenario", action="append", help="scenario stem with a baseline (default probe; car/alpine for scenarios/car/alpine.txt)")
    ap.add_argument("--fault", action="store_true", help="deliberate fault: the runs must differ")
    # parity runs use the host's estimate, which the oracle's CPU computes
    # (docs/game/x87.md): exact values diverge (probe at step 1854)
    ap.add_argument("--estimate", choices=("exact", "host"), default="host",
                    help="SSE rcp/rsqrt: the host CPU's own instruction (parity, default) or exact values "
                         "(pcrecomp's portable ones, not parity)")
    ap.add_argument("--timeout", type=float, default=7200)
    ap.add_argument("--cflags", default="-O2", help="the lifted code's compiler options (lifted-C hygiene: -O0, "
                    "-O2 -fsanitize=undefined -fsanitize-undefined-trap-on-error)")
    ap.add_argument("--full", action="store_true", help="run to the end even after a difference (no --early-stop)")
    ap.add_argument("--out", type=Path, help="output folder (default traces/subst, traces/subst_fault)")
    args = ap.parse_args()
    out = (args.out or (OUT.with_name("subst_fault") if args.fault else OUT)).resolve()
    out.mkdir(parents=True, exist_ok=True)
    raw = []                            # list lines as given: `0x<addr>` or `<Module.dll> 0x<addr>`
    if args.list:
        raw = [" ".join(l.split("#", 1)[0].split()) for l in args.list.read_text().splitlines()
               if l.split("#", 1)[0].strip()]
        args.addr += [l.split()[-1] for l in raw]
    if not args.addr:
        ap.error("no address")
    # more than a few: list mode, the DLL of the whole exe told the list (run.py);
    # every address is then not checked for calls (most never run in a scenario)
    listed = None
    if args.list or len(args.addr) > 16:
        listed = out / "substitute.list"
        listed.write_text("".join(f"{a}\n" for a in (raw or args.addr)))
    env = {**os.environ, "SR2SUB_ESTIMATE": args.estimate, "SR2SUB_CFLAGS": args.cflags, **({"SR2SUB_FAULT": "1"} if args.fault else {})}
    procs = {}
    for path in args.scenario or ["probe"]:
        stem = Path(path).name          # car/alpine: scenarios/car/alpine.txt, baseline expected/alpine
        procs[stem] = subprocess.Popen([PY, str(HERE / "run.py"), str(scenario_copy(path, args.addr, out, listed)),
                                        "--out", str(out / stem), "--timeout", str(args.timeout)]
                                       + ([] if args.full else ["--early-stop", stem]),
                                       env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    failed = 0
    for stem, p in procs.items():
        p.wait()
        run = out / stem
        meta = json.loads((run / "run.json").read_text()) if (run / "run.json").exists() else {}
        events = (run / "events.txt").read_text() if (run / "events.txt").exists() else ""
        calls = {m.group(1): int(m.group(2)) for m in re.finditer(r"substitute (0x[0-9a-f]+) calls (\d+)", events)}
        errors = [l for l in events.splitlines() if "ERROR" in l]
        check = subprocess.run([PY, str(HERE / "baseline.py"), "check", str(run), "--scenario", stem],
                               capture_output=True, text=True).stdout
        diff = re.search(r"differs from its baseline: (.*)", check)
        behaviour = [k for k in (diff.group(1).split(", ") if diff else []) if not k.startswith("made_with.")]
        if diff and "made_with.env_sha256" in diff.group(1):
            # not the baseline's environment: heap pointers and heap-dependent bytes move (docs/issues.md)
            behaviour.append("ENVIRONMENT (not the baseline's: not comparable)")
        end = str(meta.get("end"))
        if end.startswith("diverged"):          # stopped early: no call counts, the step says it all
            print(f"[subst] {stem}: {end} ({meta.get('seconds')} s) -> FAIL")
            failed += 1
            continue
        uncalled = [] if listed else [a for a in args.addr if calls.get(f"0x{int(a, 16):08x}", 0) == 0]
        totals = re.search(r"substitute list: (\d+) installed, (\d+) left real", events)
        tot = re.search(r"substitute totals: (\d+) on, (\d+) entered from real code, (\d+) entries, (\d+) calls out", events)
        if listed:
            calls = {"installed": int(totals.group(1)) if totals else 0,
                     "blocked": int(totals.group(2)) if totals else 0,
                     "ran": int(tot.group(2)) if tot else 0, "entries": int(tot.group(3)) if tot else 0,
                     "out to real": int(tot.group(4)) if tot else 0}
        ok = end == "quit" and not errors and not uncalled and not behaviour
        print(f"[subst] {stem}: end {meta.get('end')}, {meta.get('seconds')} s, calls "
              f"{', '.join(f'{a} {n}' for a, n in calls.items()) or 'none'}"
              f"{', errors ' + '; '.join(errors) if errors else ''}"
              f"{', never called ' + ' '.join(uncalled) if uncalled else ''}: "
              f"{'EQUAL to the baseline' if not behaviour else 'differs: ' + ', '.join(behaviour)}"
              f" -> {'PASS' if ok else 'FAIL'}")
        failed += not ok
        # one totals line per substitution DLL that a module loaded (the hook's report at exit)
        for name, on, ran, entries in re.findall(r"substitute totals (\S+): (\d+) on, (\d+) entered from real "
                                                 r"code, (\d+) entries", events):
            print(f"[subst] {stem}: module {name.rstrip(':')}: {on} installed, {ran} entered from real code, "
                  f"{entries} entries")
        if ok and not args.fault:
            add_level3(run)
    if args.fault:
        print(f"[subst] deliberate fault: {'caught' if failed == len(procs) else 'NOT caught by every scenario'}")
        return 0 if failed == len(procs) else 1
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
