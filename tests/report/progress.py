#!/usr/bin/env python3
"""progress.py — the progress report (docs/testing/recomp-tests.md, tooling):
for every function of analysis/exe/functions.txt, the highest test level it
passes, written as JSON and compared with a stored base.

    tests/report/progress.py                  report + diff against the base
    tests/report/progress.py --write-base     store the current report as the base (commit it)

Levels (recomp-tests.md), each one requiring the one below:
  0  catalogued with a proof (analysis/), lifted by pcrecomp, its generated
     file compiles (generated/pcrecomp/lift, obj/: study/tools/pcrecomp_eval.py)
  1  every instruction form it uses matches the real CPU
     (generated/pcrecomp/forms_by_function.json, forms_report_cpu.json:
     study/tools/forms_difftest.py --reference cpu). A form whose difference
     is explained and harmless for the game (KNOWN) does not block it; the
     function lists it under "known"
  2  equal to the original under Unicorn on captured inputs
  3  substituted into the game under Wine, baselines still met
  4  in the native build, baselines still met
Levels 2-4 are read from generated/report/level<N>.txt (one address per
line, written by their tools) when the file exists; level 3 by
tests/oracle/subst.py (the functions that ran lifted in a run equal to its
baseline). A function's level is the highest it passed; a lower level not
run for it is listed (levels_not_run), not required.

Output: generated/report/progress.json (game-derived inputs, not committed);
the base, tests/report/progress_base.json, holds addresses and levels only
(rules.md #9) and is committed. Exit 1 when a function went down a level.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "analysis" / "exe" / "functions.txt"
GEN = ROOT / "generated" / "pcrecomp"
OUT = ROOT / "generated" / "report"
BASE = Path(__file__).parent / "progress_base.json"
# Forms that differ from the CPU for an explained reason that does not reach
# the game (patches/modification_pc_recomp.md, "differences that are not bugs")
KNOWN = {
    "fnstsw r16": "status word without TOP; the game only tests C0/C2/C3 after a compare, which match",
    "fnstsw m16": "same as fnstsw r16",
    "fyl2x ": "libm log2 against the CPU's microcode: last-bit differences (CRT pow/log)",
    "f2xm1 ": "libm exp2 against the CPU's microcode: last-bit differences (CRT pow/exp)",
    "fisttp m32": "SSE3, absent from a Pentium III: data decoded as code",
    "rcpss xmm,m32": "lifted as the exact 1/x, the CPU gives its estimate; the rcp helper's result is unused (x87.md)",
}


def catalog() -> dict[int, str]:
    out = {}
    for line in CATALOG.read_text().splitlines():
        w = line.split()
        if w and not line.startswith("#"):
            out[int(w[0], 16)] = w[2]
    return out


def lifted() -> dict[int, bool]:
    """function -> its generated file compiled (object newer than the source)"""
    out = {}
    for c in sorted((GEN / "lift").glob("recomp_*.c")):
        obj = GEN / "obj" / (c.stem + ".o")
        ok = obj.exists() and obj.stat().st_mtime >= c.stat().st_mtime
        for m in re.finditer(r"^void sub_([0-9A-Fa-f]{8})\(", c.read_text(), re.M):
            out[int(m.group(1), 16)] = ok
    return out


def level_file(n: int) -> set[int]:
    p = OUT / f"level{n}.txt"
    if not p.exists():
        return set()
    return {int(w, 0) for w in (l.split("#", 1)[0].strip() for l in p.read_text().splitlines()) if w}


def report() -> dict:
    cat, lift = catalog(), lifted()
    forms = json.loads((GEN / "forms_by_function.json").read_text())
    l1 = json.loads((GEN / "forms_report_cpu.json").read_text())
    failing = set(l1["failing_forms"])
    untested = set(l1["skipped_esp"]) | set(l1["not_assembled"])    # covered by whole-function levels
    higher = {n: level_file(n) for n in (2, 3, 4)}
    funcs = {}
    for a, proof in sorted(cat.items()):
        e: dict = {"proof": proof}
        if a not in lift:
            e.update(level=-1, why="not lifted by pcrecomp")
        elif not lift[a]:
            e.update(level=-1, why="its generated file does not compile")
        else:
            mine = set(forms.get(f"0x{a:08x}", []))
            bad = sorted(mine & failing - set(KNOWN))
            known = sorted(mine & failing & set(KNOWN))
            if known:
                e["known"] = known
            if bad:
                e.update(level=0, why="forms differ from the CPU: " + ", ".join(bad))
            else:
                e["level"] = 1
                # the highest level passed; a level between it and 1 that has no
                # result yet (level 2 needs its Unicorn tool) is listed, not required
                passed = [n for n in (2, 3, 4) if a in higher[n]]
                if passed:
                    e["level"] = max(passed)
                    gaps = [n for n in range(2, max(passed)) if n not in passed]
                    if gaps:
                        e["levels_not_run"] = gaps
            if mine & untested:
                e["untested_forms"] = sorted(mine & untested)
        funcs[f"0x{a:08x}"] = e
    levels = Counter(e["level"] for e in funcs.values())
    return {"module": "exe", "functions": len(funcs),
            "levels": {str(k): levels.get(k, 0) for k in (-1, 0, 1, 2, 3, 4)},
            "known_forms": KNOWN, "by_function": funcs}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--write-base", action="store_true")
    ap.add_argument("--show", type=int, default=10, help="changed functions listed per kind")
    args = ap.parse_args()
    r = report()
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "progress.json").write_text(json.dumps(r, indent=1) + "\n")
    print(f"exe: {r['functions']} functions; by highest level passed: "
          + ", ".join(f"{k}: {v}" for k, v in r["levels"].items()) + "  (-1 = not even level 0)")
    if args.write_base:
        base = {"module": r["module"], "levels": r["levels"],
                "by_function": {a: e["level"] for a, e in r["by_function"].items()}}
        BASE.write_text(json.dumps(base, indent=0, sort_keys=True) + "\n")
        print(f"base written: {BASE.relative_to(ROOT)}")
        return 0
    if not BASE.exists():
        print("no base yet: --write-base")
        return 0
    base = json.loads(BASE.read_text())["by_function"]
    now = {a: e["level"] for a, e in r["by_function"].items()}
    up = sorted(a for a in now if a in base and now[a] > base[a])
    down = sorted(a for a in now if a in base and now[a] < base[a])
    new, gone = sorted(set(now) - set(base)), sorted(set(base) - set(now))
    print(f"against the base: {len(up)} up, {len(down)} down, {len(new)} new, {len(gone)} removed")
    for name, lst in (("down", down), ("up", up), ("new", new), ("removed", gone)):
        for a in lst[:args.show]:
            print(f"  {name:7} {a}  {base.get(a, '-')} -> {now.get(a, '-')}  {r['by_function'].get(a, {}).get('why', '')}")
    return 1 if down else 0


if __name__ == "__main__":
    sys.exit(main())
