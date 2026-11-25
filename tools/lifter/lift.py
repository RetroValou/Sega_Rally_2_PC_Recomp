#!/usr/bin/env python3
"""lift.py — lifts a module of the patched game to C with pcrecomp (design D9:
pcrecomp, pinned by scripts/setup.py, with our patches from patches/pcrecomp/).

    extern/venv/bin/python tools/lifter/lift.py [--no-compile]                         the exe
    extern/venv/bin/python tools/lifter/lift.py --module VendorLogo.dll [--no-compile]  a DLL
    extern/venv/bin/python tools/lifter/lift.py --module MUSASHI/SR2.dll

Input: the module in games/Raw_Comparison/ (the recompilation target,
rules.md #12) and analysis/<module>/ only (rules.md #29):
  - seeds.txt: entry points the scans cannot find (C++ exception tables);
  - patch_sites.txt: imm32 fields the port writes at run time, read from memory;
  - functions.txt, when the module has one: the verified function entries;
    a jump to one of them is lifted as a tail call of its body (PCR-9).
A DLL is lifted with `--reloc-symbol BASE_<name>` (PCR-13, design D12):
every address of its relocation table is written relative to where the
module really is.
Output: generated/pcrecomp/lift/ for the exe, generated/pcrecomp/<name>/lift/
for a DLL (recomp_NNNN.c, recomp_funcs.h, recomp_dispatch.c, lift.log); then
every file compiled with mingw i686 -O2 into obj/ beside it (level 0: the
lift compiles; tests/report/progress.py reads the exe's). Game-derived, never
committed (rules.md #9). Rerun after study/tools/catalog.py changes a catalog.
"""
from __future__ import annotations

import argparse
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
GAME = ROOT / "games" / "Raw_Comparison"


def module_name(module: str) -> str:
    """'MUSASHI/SR2.dll' -> 'SR2': the analysis/ folder and the C symbol's name"""
    return Path(module).stem


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--module", help="a DLL, relative to games/Raw_Comparison (default: the exe)")
    ap.add_argument("--no-compile", action="store_true")
    args = ap.parse_args()
    if args.module:
        name = module_name(args.module)
        target, out, ana = GAME / args.module, ROOT / "generated" / "pcrecomp" / name, ROOT / "analysis" / name
        extra = ["--reloc-symbol", f"BASE_{name}"]
    else:
        target, out, ana = GAME / EXE, ROOT / "generated" / "pcrecomp", ROOT / "analysis" / "exe"
        extra = []
    seeds, catalog = ana / "seeds.txt", ana / "functions.txt"
    for p, hint in ((target, "scripts/setup.py builds the game"),
                    (PC / "tools" / "lift" / "translator.py", "scripts/setup.py --only pcrecomp")):
        if not p.exists():
            raise SystemExit(f"missing {p.relative_to(ROOT)}: {hint}")
    # sr2-patcher's code returns to its continuation by writing it over its
    # return address and executing ret (MGameD3D 0x10017273, 2026-11-01)
    extra += ["--computed-ret"]
    if seeds.exists():
        extra += ["--seed-functions", str(seeds)]
    if catalog.exists():
        extra += ["--tail-call-starts", str(catalog)]
    tails = ana / "tail_starts.txt"            # jump-entered continuations made tail calls (2026-11-25)
    if tails.exists():
        extra += ["--tail-call-starts", str(tails)]
    patch_sites = ana / "patch_sites.txt"      # immediates the port writes at run time (PCR-40)
    if patch_sites.exists():
        extra += ["--patch-sites", str(patch_sites)]
    (out / "lift").mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    with open(out / "lift.log", "w") as log:
        r = subprocess.run([sys.executable, str(PC / "tools" / "lift" / "translator.py"), str(target), "--all",
                            "-o", str(out / "lift"), "--split", "250", *extra], stdout=log, stderr=subprocess.STDOUT,
                           cwd=ROOT)
    if r.returncode:
        raise SystemExit(f"translator.py failed: {out / 'lift.log'}")
    srcs = sorted((out / "lift").glob("*.c"))
    lines = sum(sum(1 for _ in open(f)) for f in srcs)
    # the translator writes a comment instead of a function it fails to lift
    errors = sum(open(f).read().count("/* ERROR lifting") for f in srcs)
    if errors:
        raise SystemExit(f"[lift] {errors} functions failed to lift (\"/* ERROR lifting\" in {out / 'lift'})")
    print(f"[lift] {target.name}: {time.time() - t0:.0f} s, {len(srcs)} files, {lines} lines of C "
          f"-> {(out / 'lift').relative_to(ROOT)}")
    if args.no_compile:
        return 0
    (out / "obj").mkdir(exist_ok=True)
    t0 = time.time()
    defines = [f"-DBASE_{module_name(args.module)}=0x10000000u"] if args.module else []   # compile check only

    def compile_one(c: Path) -> bool:
        return subprocess.run(["i686-w64-mingw32-gcc", "-std=gnu11", "-O2", "-w", "-c", *defines,
                               "-I" + str(PC / "runtime" / "recomp32"), "-I" + str(out / "lift"),
                               str(c), "-o", str(out / "obj" / (c.stem + ".o"))], capture_output=True).returncode == 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        ok = list(pool.map(compile_one, srcs))
    print(f"[lift] mingw i686 -O2: {sum(ok)}/{len(srcs)} files compile, {time.time() - t0:.0f} s")
    return 0 if all(ok) else 1


if __name__ == "__main__":
    sys.exit(main())
