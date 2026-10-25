#!/usr/bin/env python3
"""pcrecomp_eval.py — evaluates pcrecomp (extern/pcrecomp, MIT, pinned by
setup.py) as the lifter for the patched exe (docs/prior-art.md, design D9).

    . extern/env.sh && extern/venv/bin/python study/tools/pcrecomp_eval.py [--skip-build]

Steps, all output in generated/pcrecomp/ (game-derived, never committed):
1. pcrecomp's disassembler (function catalog) and translator (C, split 250),
   both given the entry points of analysis/exe/seeds.txt (reached only
   through the C++ exception tables, study/tools/crt_tag.py);
2. the generated C compiled with mingw i686 at -O2 (compile only: the
   native32 host is MSVC-only for now);
3. the catalog against Ghidra's (study/ghidra/ListFunctions.py): starts in
   both, in one only;
4. ground truth from execution: the callers the hook found on the stack in
   x87 runs (traces/x87v3/log_*/fp_*.bin) are executed code; how many lie
   in a function of each catalog;
5. instructions the translator left unimplemented, by mnemonic.
Prints counts only (rules.md #9).
"""
from __future__ import annotations

import glob
import json
import os
import re
import struct
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PC = os.path.join(ROOT, "extern", "pcrecomp")
OUT = os.path.join(ROOT, "generated", "pcrecomp")
EXE = os.path.join(ROOT, "games", "Raw_Comparison", "SEGA RALLY 2.exe")
SEEDS = os.path.join(ROOT, "analysis", "exe", "seeds.txt")
# verified entries: a jump to one is lifted as a tail call (pcrecomp PCR-9)
CATALOG = os.path.join(ROOT, "analysis", "exe", "functions.txt")
PY = sys.executable


def run(cmd: list[str], log: str) -> float:
    t0 = time.time()
    with open(os.path.join(OUT, log), "w") as f:
        r = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, cwd=ROOT)
    if r.returncode:
        sys.exit(f"failed ({log}): {' '.join(cmd)}")
    return time.time() - t0


def ranges(funcs: list[tuple[int, int]]):
    funcs = sorted(funcs)
    starts = [s for s, _ in funcs]

    def inside(a: int) -> bool:
        import bisect
        i = bisect.bisect_right(starts, a) - 1
        return i >= 0 and funcs[i][0] <= a <= funcs[i][1]
    return inside


def executed_callers() -> set[int]:
    seen = set()
    for path in glob.glob(os.path.join(ROOT, "traces", "x87v3", "*", "fp_*.bin")):
        events = os.path.join(os.path.dirname(path), "events.txt")
        exe_ids = {int(m.group(1)) for m in re.finditer(r"fpmod (\d+) SEGA RALLY 2\.exe base", open(events).read())}
        data = open(path, "rb").read()
        for off in range(0, len(data) - 79, 80):
            n = data[off + 63]
            callers = struct.unpack_from("<3I", data, off + 64)
            mods = data[off + 76:off + 79]
            for k in range(n):
                if mods[k] in exe_ids:
                    seen.add(callers[k] - 1)     # the call instruction's last byte: inside the caller
    return seen


def main() -> int:
    os.makedirs(os.path.join(OUT, "obj"), exist_ok=True)
    seeds = [w for w in (line.split("#", 1)[0].strip() for line in open(SEEDS)) if w]
    seeds_json = os.path.join(OUT, "seeds_exe.json")       # disasm32 takes a JSON list
    json.dump(seeds, open(seeds_json, "w"))
    t = run([PY, os.path.join(PC, "tools", "disasm", "disasm32.py"), EXE, "-o", os.path.join(OUT, "functions.json"),
             "--seed-functions", seeds_json], "disasm.log")
    print(f"1. disassembly: {t:.0f} s")
    t = run([PY, os.path.join(PC, "tools", "lift", "translator.py"), EXE, "--all", "-o", os.path.join(OUT, "lift"),
             "--split", "250", "--seed-functions", SEEDS, "--tail-call-starts", CATALOG], "lift.log")
    srcs = sorted(glob.glob(os.path.join(OUT, "lift", "*.c")))
    lines = sum(sum(1 for _ in open(f)) for f in srcs)
    print(f"   lift: {t:.0f} s, {len(srcs)} files, {lines} lines of C")
    if "--skip-build" not in sys.argv:
        t0, fails = time.time(), 0
        for f in srcs:
            o = os.path.join(OUT, "obj", os.path.basename(f)[:-2] + ".o")
            r = subprocess.run(["i686-w64-mingw32-gcc", "-std=gnu11", "-O2", "-w", "-c",
                                "-I" + os.path.join(PC, "runtime", "recomp32"), "-I" + os.path.join(OUT, "lift"),
                                f, "-o", o], capture_output=True, text=True)
            fails += r.returncode != 0
        print(f"2. mingw i686 -O2: {len(srcs) - fails}/{len(srcs)} files compile, {time.time() - t0:.0f} s")
    cat = json.load(open(os.path.join(OUT, "functions.json")))["functions"]
    pc_starts = {f["address"] for f in cat if f.get("entry_kind") == "start"}
    pc_inside = ranges([(f["address"], f["end"] - 1) for f in cat])     # pcrecomp's end is exclusive
    gh_path = os.path.join(OUT, "ghidra_functions.json")
    if not os.path.exists(gh_path) or "seeded" not in json.load(open(gh_path)):
        subprocess.run([os.path.join(ROOT, "study", "ghidra", "run.sh"), EXE, "ListFunctions.py", gh_path, SEEDS],
                       cwd=ROOT, capture_output=True)
    gh = json.load(open(gh_path))["functions"]
    gh_starts = {f["entry"] for f in gh if not f["thunk"]}
    gh_inside = ranges([(f["start"], f["end"]) for f in gh])
    print(f"3. catalogs: pcrecomp {len(pc_starts)} starts (+{len(cat) - len(pc_starts)} aliases), "
          f"Ghidra {len(gh_starts)}; both {len(pc_starts & gh_starts)}, "
          f"pcrecomp only {len(pc_starts - gh_starts)}, Ghidra only {len(gh_starts - pc_starts)}")
    ex = executed_callers()
    if ex:
        print(f"4. executed caller sites (hook, x87 runs): {len(ex)}; inside a pcrecomp function "
              f"{sum(map(pc_inside, ex))}, inside a Ghidra function {sum(map(gh_inside, ex))}")
    else:
        print("4. no x87v3 run with callers: skipped")
    unimpl = {}
    for f in srcs:
        for m in re.finditer(r"UNIMPLEMENTED: (\w+)", open(f).read()):
            unimpl[m.group(1)] = unimpl.get(m.group(1), 0) + 1
    print(f"5. unimplemented instructions: {sum(unimpl.values())} {dict(sorted(unimpl.items()))}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
