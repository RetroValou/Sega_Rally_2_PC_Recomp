#!/usr/bin/env python3
"""extract.py — the C of the functions to substitute (recomp-tests.md level 3),
taken from pcrecomp's lift of the exe (generated/pcrecomp/lift, written by
study/tools/pcrecomp_eval.py).

    tests/oracle/sub/extract.py 0x46b5f0 [more addresses]      -> build/sub/one/
    tests/oracle/sub/extract.py --all                          -> build/sub/all/
    tests/oracle/sub/extract.py --module VendorLogo.dll 0x10001000 ...

--module takes a DLL's lift (tools/lifter/lift.py --module, PCR-13: its
relocated addresses are BASE_<name> + offset) and makes the substitution
DLL of that module: BASE_<name> defined (the hook sets it where the game
loaded the module), the callees that run real reached at BASE + offset.

Output (game-derived, git-ignored, rules.md #9): sub_gen_NN.c files,
sub_decl.h and sub_roots.c, compiled into sr2sub.dll with sub_rt.c by the
Makefile.

Each lifted body is renamed lifted_X; the name the lifted code calls,
sub_X, becomes a switch: the lifted body when that entry is on, the real
function otherwise (sr2sub_call_real). An entry is on when the hook
installed it (sr2sub_enable), so the set of substituted functions is the
only dial, whatever else the DLL holds (pcrecomp's HYBRID.md, "the bisect
that lied"). Callees with no lifted body here run real.

Without --all: the requested functions (and with --closure their direct
callees, recursively, always on). With --all: every verified function of
analysis/exe/functions.txt that pcrecomp lifted and that is at least 5
bytes long (the hook's jmp rel32); which of them a run substitutes is the
list given at run time (SR2SUB_LIST, run.py). Every other function pcrecomp
lifted (the catalog's candidates) is in the DLL too, always on but never
installed: lifted code that calls one (a call proves an entry) runs its
lifted body, real code that jumps into one stays real. Calls through a pointer go
to the switch of a lifted function, or to real code (imports included).
--estimate host makes rcpss/rsqrtps run the host's own instruction
(pcrecomp patch PCR-8) instead of the exact value.
"""
from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LIFT = ROOT / "generated" / "pcrecomp" / "lift"
CATALOG = ROOT / "analysis" / "exe" / "functions.txt"
HEAD = re.compile(r"^void (sub_[0-9A-F]{8})\(void\) \{$", re.M)
CALLEE = re.compile(r"\bsub_[0-9A-F]{8}\b")
FILES = 16                                      # sub_gen_NN.c, compiled in parallel


def bodies(lift: Path) -> dict[str, str]:
    found = {}
    for f in sorted(lift.glob("recomp_[0-9]*.c")):
        text = f.read_text()
        for m in HEAD.finditer(text):
            end = text.index("\n}\n", m.end()) + 3
            found[m.group(1)] = text[m.start():end]
    return found


def addr(name: str) -> int:
    return int(name[4:], 16)


def module_info(module: str | None) -> dict:
    """name, preferred base, image size and base symbol of the module"""
    path = ROOT / "games" / "Raw_Comparison" / (module or "SEGA RALLY 2.exe")
    head = path.read_bytes()[:4096]
    pe = struct.unpack_from("<I", head, 0x3C)[0]
    base, size = struct.unpack_from("<I", head, pe + 24 + 28)[0], struct.unpack_from("<I", head, pe + 24 + 56)[0]
    stem = Path(module).stem if module else "exe"
    return {"name": Path(module).name if module else "", "base": base, "size": size, "symbol": f"BASE_{stem}"}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("addr", nargs="*", help="entry addresses (hex)")
    ap.add_argument("--all", action="store_true", help="every verified function (the list comes at run time)")
    ap.add_argument("-o", "--out", type=Path, help="output folder (default build/sub/one or build/sub/all)")
    ap.add_argument("--lift", type=Path, default=LIFT)
    ap.add_argument("--closure", action="store_true", help="lift the direct callees too, always on")
    ap.add_argument("--module", help="a DLL (relative to games/Raw_Comparison), default the exe")
    ap.add_argument("--estimate", choices=("exact", "host"), default="exact",
                    help="SSE rcp/rsqrt estimates: exact values (portable) or the host CPU's")
    args = ap.parse_args()
    catalog = CATALOG
    if args.module:
        name = Path(args.module).stem
        args.lift = ROOT / "generated" / "pcrecomp" / name / "lift"
        catalog = ROOT / "analysis" / name / "functions.txt"
        if args.all and not catalog.exists():
            ap.error(f"--all needs {catalog.relative_to(ROOT)} (the module's catalog)")
    if not args.lift.is_dir():
        raise SystemExit(f"no lift in {args.lift}: run tools/lifter/lift.py"
                         + (f" --module {args.module}" if args.module else ""))
    if bool(args.addr) == args.all:
        ap.error("addresses or --all")
    out = args.out or ROOT / "build" / "sub" / ("all" if args.all else "one")
    module = module_info(args.module)
    code = bodies(args.lift)
    skipped = {"not lifted": 0, "shorter than 5 bytes": 0}
    always_on: list[str] = []
    if args.all:
        roots = []
        for line in catalog.read_text().splitlines():
            if not line.startswith("0x"):
                continue
            start, end = (int(x, 16) for x in line.split()[:2])
            name = f"sub_{start:08X}"
            if name not in code:
                skipped["not lifted"] += 1
            elif end - start + 1 < 5:
                skipped["shorter than 5 bytes"] += 1
            else:
                roots.append(name)
        listed = set(roots) | {f"sub_{int(l.split()[0], 16):08X}" for l in catalog.read_text().splitlines()
                               if l.startswith("0x")}
        always_on = sorted(n for n in code if n not in listed)
    else:
        roots = list(dict.fromkeys(f"sub_{int(a, 16):08X}" for a in args.addr))
        missing = [r for r in roots if r not in code]
        if missing and not args.module:
            raise SystemExit(f"not functions of the lift: {' '.join(missing)}")
        # a module's list comes from its catalog, whose recoveries are not the
        # translator's own: a function it did not lift stays real, counted
        skipped["not lifted"] = len(missing)
        roots = [r for r in roots if r in code]
        if args.closure:
            todo, seen = list(roots), set(roots)
            while todo:
                for c in CALLEE.findall(code[todo.pop()]):
                    if c not in seen and c in code:
                        seen.add(c)
                        todo.append(c)
                        always_on.append(c)
    lifted = sorted(set(roots) | set(always_on), key=addr)
    index = {n: i for i, n in enumerate(lifted)}
    called = set()
    for n in lifted:
        called.update(CALLEE.findall(code[n]))
    real = sorted(called - set(lifted), key=addr)

    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("sub_gen_*.c"):
        old.unlink()
    head = ["/* Generated by tests/oracle/sub/extract.py from pcrecomp's lift: game-derived, never committed. */",
            *(["#define RECOMP_SSE_ESTIMATE_HOST"] if args.estimate == "host" else []),
            "#define RECOMP_GENERATED_CODE", "#define RECOMP_TRACK_CALL_SITES", '#include "recomp_types.h"', "#include <math.h>", "#include <string.h>",
            '#include "sr2sub.h"', '#include "sub_decl.h"', ""]
    (out / "sub_decl.h").write_text("\n".join(
        ["/* Generated by tests/oracle/sub/extract.py. */", "#pragma once",
         f"extern uint32_t {module['symbol']};"]
        + [f"void {n}(void);" for n in sorted(called | set(lifted), key=addr)]
        + [f"void lifted_{n[4:]}(void);" for n in lifted]) + "\n")
    per = max(1, -(-len(lifted) // FILES))
    nfiles = 0
    for k in range(0, len(lifted), per):
        text = head[:]
        for n in lifted[k:k + per]:
            body = code[n].replace(f"void {n}(void) {{", f"void lifted_{n[4:]}(void) {{", 1)
            text += [body,
                     # g_call_site is consumed here (the call reached its callee), so a later
                     # jump through a pointer, which sets none, is not taken for a call
                     f"void {n}(void) {{ if (sr2sub_on[{index[n]}]) {{ if (!sr2sub_hit[{index[n]}]) sr2sub_first_hit({index[n]}); "
                     f"g_call_site = 0; lifted_{n[4:]}(); }} "
                     f"else sr2sub_call_real(SR2SUB_AT(0x{addr(n):08x}u)); }}", ""]
        (out / f"sub_gen_{nfiles:02d}.c").write_text("\n".join(text))
        nfiles += 1
    roots_c = head + ["/* callees with no lifted body here: they run real */"]
    roots_c += [f"void {n}(void) {{ sr2sub_call_real(SR2SUB_AT(0x{addr(n):08x}u)); }}" for n in real] + [""]
    # the module this DLL substitutes: its name (the substitution list's lines
    # name it), preferred base, size, and where it is (set by the hook)
    roots_c += [f'const char SR2SUB_MODULE[] = "{module["name"]}";',
                f"const uint32_t SR2SUB_PREFERRED = 0x{module['base']:08x}u, SR2SUB_SIZE = 0x{module['size']:x}u;",
                f"uint32_t {module['symbol']} = 0x{module['base']:08x}u;",
                f"uint32_t *const SR2SUB_BASE = &{module['symbol']};", ""]
    roots_c.append("const sr2sub_root SR2SUB_ROOTS[] = {")
    roots_c += [f"    {{0x{addr(n):08x}u, {n}, {int(n in always_on)}}}," for n in lifted]
    roots_c += ["};", f"const int SR2SUB_NROOTS = {len(lifted)};",
                f"unsigned char sr2sub_on[{max(1, len(lifted))}];",
                f"unsigned char sr2sub_hit[{max(1, len(lifted))}];", ""]
    (out / "sub_roots.c").write_text("\n".join(roots_c))
    print(f"[extract] {len(roots)} entr{'y' if len(roots) == 1 else 'ies'}, {len(lifted)} lifted "
          f"({len(always_on)} always on), "
          f"{len(real)} callees real, {nfiles} files -> {out}"
          + "".join(f"; {v} skipped ({k})" for k, v in skipped.items() if v))
    return 0


if __name__ == "__main__":
    sys.exit(main())
