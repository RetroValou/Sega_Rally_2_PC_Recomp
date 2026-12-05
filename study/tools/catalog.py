#!/usr/bin/env python3
"""catalog.py — the function catalog of the patched exe or of one of its
DLLs, with a proof per entry (rules.md #13; docs/testing/recomp-tests.md
level 0).

    . extern/env.sh && extern/venv/bin/python study/tools/catalog.py
    . extern/env.sh && extern/venv/bin/python study/tools/catalog.py --module VendorLogo.dll

A DLL (M2b): its two recoveries are made here when missing (pcrecomp's
disassembler and Ghidra's ListFunctions.py, with analysis/<name>/seeds.txt),
into generated/pcrecomp/<name>/; its exports are entries too (proof
"export"); the exe-only sources (x87 runs, vtables, coverage) are read from
analysis/<name>/ when they exist. Output analysis/<name>/functions.txt and
study/candidates/<name>.txt.

Sources (run study/tools/pcrecomp_eval.py first; it writes the first two):
- pcrecomp's recovery: generated/pcrecomp/functions.json (starts, ends);
- Ghidra's: generated/pcrecomp/ghidra_functions.json (starts, ranges, names);
- execution: the callers the hook found on the stack in the x87 runs
  (traces/x87v3/*/fp_*.bin): a return address inside a function proves the
  function ran;
- coverage: analysis/exe/executed.txt (study/tools/cover.py), candidate
  starts whose one-shot breakpoint fired in a run that still matched its
  baseline: proof "ran" as well;
- vtables: analysis/<module>/vtables.txt (study/tools/vtables.py), the entries
  of a table a constructor stores as an object's vptr: proof "vtable";
- direct calls: a start that a verified function calls (`call rel32`, from
  pcrecomp's calls_to) is a function too; applied until nothing changes;
- get-EIP: the target of a `call` to the very next instruction, when that
  instruction is a `pop`, is not an entry (the code reads where it is:
  sr2-patcher's `.sr2` code in ReplayGallery and MGAudio). pcrecomp's
  recovery reports it as a called start; it is left out, listed as a
  candidate "get-eip".
- thread starts: analysis/<module>/thread_starts.txt (study/tools/taken.py),
  the immediate pushed as CreateThread's start routine: proof "thread-start";
- the exception tables: analysis/exe/seeds.txt (study/tools/crt_tag.py),
  entry points read from the C++ FuncInfo structures. Both recoveries are
  given them as seeds, so finding them is no evidence: their proof is the
  table.

Writes:
- analysis/exe/functions.txt — the verified functions (✅): a start found by
  both tools, or a function that ran. One per line: start, end, proof, and
  a Ghidra library name (the statically linked MSVC CRT, recognised by
  FunctionID) when there is one;
- study/candidates/exe.txt — starts found by one tool only (🔶).
Addresses and names only (rules.md #9).
"""
from __future__ import annotations

import bisect
import argparse
import collections
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(__file__))
from pcrecomp_eval import executed_callers  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "generated", "pcrecomp")


def module_sources(module: str) -> tuple[str, str, set[int]]:
    """(generated folder, analysis folder, exports) of a DLL; its two
    recoveries made when missing"""
    import pefile
    stem = os.path.splitext(os.path.basename(module))[0]
    src, ana = os.path.join(OUT, stem), os.path.join(ROOT, "analysis", stem)
    path = os.path.join(ROOT, "games", "Raw_Comparison", module)
    os.makedirs(src, exist_ok=True)
    seeds = os.path.join(ana, "seeds.txt")
    pc_json = os.path.join(src, "functions.json")
    if not os.path.exists(pc_json):
        sj = os.path.join(src, "seeds.json")
        json.dump([w for w in (l.split("#", 1)[0].strip() for l in open(seeds)) if w] if os.path.exists(seeds) else [],
                  open(sj, "w"))
        subprocess.run([sys.executable, os.path.join(ROOT, "extern", "pcrecomp", "tools", "disasm", "disasm32.py"),
                        path, "-o", pc_json, "--seed-functions", sj], check=True, capture_output=True)
    gh_json = os.path.join(src, "ghidra_functions.json")
    if not os.path.exists(gh_json):
        subprocess.run([os.path.join(ROOT, "study", "ghidra", "run.sh"), path, "ListFunctions.py", gh_json]
                       + ([seeds] if os.path.exists(seeds) else []), check=True, capture_output=True)
    pe = pefile.PE(path)
    base = pe.OPTIONAL_HEADER.ImageBase
    exports = {base + e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols} if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") else set()
    return src, ana, exports


def get_eip_targets(path: str, starts) -> set[int]:
    """starts t reached only as `call t` from t - 5 with a `pop` at t"""
    import pefile
    pe = pefile.PE(path, fast_load=True)
    base, img = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()
    out = set()
    for t in starts:
        r = t - base
        if 5 <= r < len(img) and img[r - 5] == 0xE8 and img[r - 4:r] == b"\0\0\0\0" and 0x58 <= img[r] <= 0x5F:
            out.add(t)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--module", help="a DLL, relative to games/Raw_Comparison (default: the exe)")
    args = ap.parse_args()
    if args.module:
        src, ana, exports = module_sources(args.module)
        stem, title = os.path.basename(ana), os.path.basename(args.module)
    else:
        src, ana, exports, stem, title = OUT, os.path.join(ROOT, "analysis", "exe"), set(), "exe", "SEGA RALLY 2.exe"
    pc = [f for f in json.load(open(os.path.join(src, "functions.json")))["functions"] if f.get("entry_kind") == "start"]
    gh = [f for f in json.load(open(os.path.join(src, "ghidra_functions.json")))["functions"] if not f["thunk"]]
    pc_by = {f["address"]: f for f in pc}
    gh_by = {f["entry"]: f for f in gh}
    starts = sorted(set(pc_by) | set(gh_by))
    geteip = get_eip_targets(os.path.join(ROOT, "games", "Raw_Comparison", args.module or title), starts)
    # ends as last bytes: pcrecomp's "end" is exclusive (its last block's end), Ghidra's inclusive
    ranges = sorted((f["address"], f["end"] - 1) for f in pc)
    rstarts = [a for a, _ in ranges]
    ran = collections.Counter()
    for site in (executed_callers() if not args.module else ()):
        i = bisect.bisect_right(rstarts, site) - 1
        if i >= 0 and ranges[i][0] <= site <= ranges[i][1]:
            ran[ranges[i][0]] += 1
    executed = os.path.join(ana, "executed.txt")
    if os.path.exists(executed):
        for line in open(executed):
            if line.strip() and not line.startswith("#"):
                ran[int(line.split()[0], 16)] += 1
    seeds = {int(w, 16) for w in (line.split("#", 1)[0].strip()
                                   for line in open(os.path.join(ana, "seeds.txt"))) if w} \
        if os.path.exists(os.path.join(ana, "seeds.txt")) else set()
    icall = set()                                  # called through a pointer at run time: entries
    ic_path = os.path.join(ana, "icall_targets.txt")
    if os.path.exists(ic_path):
        icall = {int(line.split()[0], 16) for line in open(ic_path) if line.startswith("0x")}
    ts_path = os.path.join(ana, "thread_starts.txt")
    if os.path.exists(ts_path):                    # CreateThread start routines (taken.py)
        thread = {int(line.split()[0], 16) for line in open(ts_path) if line.startswith("0x")}
    else:
        thread = set()
    vt = set()
    vt_path = os.path.join(ana, "vtables.txt")
    if os.path.exists(vt_path):
        for line in open(vt_path):
            if line.strip() and not line.startswith("#"):
                vt |= {int(x, 16) for x in line.split()[3:]}
    first = {}
    for a in starts:
        p, g = pc_by.get(a), gh_by.get(a)
        first[a] = ((["eh-table"] if a in seeds and a not in icall | thread else ["pcrecomp+ghidra"] if p and g and a not in seeds else []) + (["ran"] if a in ran else [])
                    + (["vtable"] if a in vt else []) + (["icall"] if a in icall else [])
                    + (["thread-start"] if a in thread else [])
                    + (["export"] if a in exports else []))
    # "ran" shows the code runs, not that the start is an entry: a jump target
    # inside a function runs too (0x444468, entered by a jump inside its
    # function, was "verified" by it, 2026-10-25). It is kept as information
    # and proves nothing alone.
    strong = {a: [x for x in first[a] if x != "ran"] for a in starts}
    called = set()
    while True:                                   # callees of verified functions, to a fixed point
        more = {t for a in starts if strong[a] or a in called for t in (pc_by.get(a) or {}).get("calls_to", [])
                if t in first and not strong[t] and t not in called and t not in geteip}
        if not more:
            break
        called |= more
    verified, candidates = [], []
    for a in starts:
        p, g = pc_by.get(a), gh_by.get(a)
        end = p["end"] - 1 if p else g["end"]
        proof = []
        if a in seeds and a not in icall | thread:   # a seed with another proof is not from an EH table
            proof.append("eh-table")
        elif p and g and a not in seeds:            # seeded starts are found by both: no evidence
            proof.append("pcrecomp+ghidra")
        if a in ran:
            proof.append("ran")
        if a in vt:
            proof.append("vtable")
        if a in icall:
            proof.append("icall")
        if a in thread:
            proof.append("thread-start")
        if a in exports:
            proof.append("export")
        if a in called:
            proof.append("called")
        # FUN_ and Unwind@/Catch@ are Ghidra's automatic labels, not FunctionID matches
        lib = g["name"] if g and not g["name"].startswith(("FUN_", "Unwind@", "Catch@")) else ""
        if a in geteip:
            candidates.append((a, end, "get-eip", lib))
            continue
        line = (a, end, ",".join(proof) or ("pcrecomp-only" if p else "ghidra-only"), lib)
        (verified if [x for x in proof if x != "ran"] else candidates).append(line)
    head = (f"# Functions of the patched {title} (eu-p3 patched, design D1).\n"
            "# Generated by study/tools/catalog.py; addresses and names only (rules.md #9).\n"
            "# Proof: pcrecomp+ghidra = the same start found by both recoveries;\n"
            "#        ran = a return address inside it was seen on the stack at run time (hook),\n"
            "#              or its first byte executed (analysis/exe/executed.txt): information only,\n"
            "#              never a proof alone (a jump target inside a function runs too);\n"
            "#        eh-table = an entry point listed by a C++ exception table (analysis/exe/seeds.txt);\n"
            "#        vtable = an entry of a C++ vtable stored by a constructor (analysis/exe/vtables.txt);\n"
            "#        called = the target of a direct call from a verified function;\n"
            "#        icall = called through a pointer at run time (icall_targets.txt);\n"
            "#        thread-start = a CreateThread start routine (thread_starts.txt);\n"
            "#        export = in the module's export table.\n"
            "# Library names are Ghidra FunctionID matches (statically linked MSVC CRT).\n"
            "# start      end (last byte) proof            library\n")
    os.makedirs(ana, exist_ok=True)
    with open(os.path.join(ana, "functions.txt"), "w") as f:
        f.write(head)
        for a, e, pr, lib in verified:
            f.write(f"0x{a:08x} 0x{e:08x} {pr:21} {lib}".rstrip() + "\n")
    with open(os.path.join(ROOT, "study", "candidates", f"{stem}.txt"), "w") as f:
        f.write("# Function starts found by ONE recovery only (🔶, not in analysis/): to be\n"
                "# confirmed by execution (the hook) or by reading. Generated by study/tools/catalog.py.\n"
                "# get-eip: the target of a call to the next instruction, a pop: not an entry.\n"
                "# start      end (last byte) found by\n")
        for a, e, pr, _ in candidates:
            f.write(f"0x{a:08x} 0x{e:08x} {pr}\n")
    libs = sum(1 for v in verified if v[3])
    print(f"verified {len(verified)} (both tools {sum('pcrecomp+ghidra' in v[2] for v in verified)}, "
          f"exception tables {sum('eh-table' in v[2] for v in verified)}, vtable {sum('vtable' in v[2] for v in verified)}, called {len(called)}, "
          f"icall {sum('icall' in v[2] for v in verified)}, export {sum('export' in v[2] for v in verified)}, ran {sum('ran' in v[2] for v in verified)}, library-named {libs}); "
          f"candidates {len(candidates)} (pcrecomp only {sum(c[2] == 'pcrecomp-only' for c in candidates)}, "
          f"Ghidra only {sum(c[2] == 'ghidra-only' for c in candidates)}, get-EIP targets {len(geteip)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
