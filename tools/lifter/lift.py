#!/usr/bin/env python3
"""lift.py — lifts the patched exe to C with pcrecomp (design D9: pcrecomp,
pinned by scripts/setup.py, with our patches from patches/pcrecomp/).

    extern/venv/bin/python tools/lifter/lift.py [--no-compile]

Input: games/Raw_Comparison/SEGA RALLY 2.exe (the recompilation target,
rules.md #12) and analysis/exe/ only (rules.md #29):
  - seeds.txt: entry points the scans cannot find (C++ exception tables);
  - functions.txt: the verified function entries; a jump to one of them is
    lifted as a tail call of its body (pcrecomp PCR-9), so each function
    runs as its one body.
Output: generated/pcrecomp/lift/ (recomp_NNNN.c, recomp_funcs.h,
recomp_dispatch.c) and generated/pcrecomp/lift.log; then every file compiled
with mingw i686 -O2 into generated/pcrecomp/obj/ (level 0: the lift compiles;
tests/report/progress.py reads it). Game-derived, never committed (rules.md #9). The lift depends on functions.txt: rerun it
after study/tools/catalog.py changes the catalog.
"""
from __future__ import annotations

import concurrent.futures
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from patch_game import EXE  # noqa: E402

PC = ROOT / "extern" / "pcrecomp"
OUT = ROOT / "generated" / "pcrecomp"
TARGET = ROOT / "games" / "Raw_Comparison" / EXE
SEEDS = ROOT / "analysis" / "exe" / "seeds.txt"
CATALOG = ROOT / "analysis" / "exe" / "functions.txt"


def main() -> int:
    for p, hint in ((TARGET, "scripts/setup.py builds the game"), (PC / "tools" / "lift" / "translator.py",
                    "scripts/setup.py --only pcrecomp"), (SEEDS, "analysis/"), (CATALOG, "analysis/")):
        if not p.exists():
            raise SystemExit(f"missing {p.relative_to(ROOT)}: {hint}")
    (OUT / "lift").mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    with open(OUT / "lift.log", "w") as log:
        r = subprocess.run([sys.executable, str(PC / "tools" / "lift" / "translator.py"), str(TARGET), "--all",
                            "-o", str(OUT / "lift"), "--split", "250", "--seed-functions", str(SEEDS),
                            "--tail-call-starts", str(CATALOG)], stdout=log, stderr=subprocess.STDOUT, cwd=ROOT)
    if r.returncode:
        raise SystemExit(f"translator.py failed: {OUT / 'lift.log'}")
    srcs = sorted((OUT / "lift").glob("*.c"))
    lines = sum(sum(1 for _ in open(f)) for f in srcs)
    print(f"[lift] {time.time() - t0:.0f} s, {len(srcs)} files, {lines} lines of C -> {(OUT / 'lift').relative_to(ROOT)}")
    if "--no-compile" in sys.argv:
        return 0
    (OUT / "obj").mkdir(exist_ok=True)
    t0 = time.time()

    def compile_one(c: Path) -> bool:
        return subprocess.run(["i686-w64-mingw32-gcc", "-std=gnu11", "-O2", "-w", "-c",
                               "-I" + str(PC / "runtime" / "recomp32"), "-I" + str(OUT / "lift"),
                               str(c), "-o", str(OUT / "obj" / (c.stem + ".o"))], capture_output=True).returncode == 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        ok = list(pool.map(compile_one, srcs))
    print(f"[lift] mingw i686 -O2: {sum(ok)}/{len(srcs)} files compile, {time.time() - t0:.0f} s")
    return 0 if all(ok) else 1


if __name__ == "__main__":
    sys.exit(main())
