#!/usr/bin/env python3
"""pcrecomp_bugs.py — replays the pcrecomp lifter bugs we found
(patches/modification_pc_recomp.md) against a pcrecomp checkout, and says for each
one whether it is still there.

    extern/venv/bin/python study/tools/pcrecomp_bugs.py                     # extern/pcrecomp (patched by setup.py)
    extern/venv/bin/python study/tools/pcrecomp_bugs.py --pcrecomp DIR      # another checkout, e.g. a newer upstream

To check a new upstream version without our patches:
    git clone https://github.com/sp00nznet/pcrecomp /tmp/pc-new
    extern/venv/bin/python study/tools/pcrecomp_bugs.py --pcrecomp /tmp/pc-new

Each bug is one or more minimal cases (our own assembler text, never game
bytes), run by pcrecomp's own harness (tools/lift/difftest.py): the lifted C
against Unicorn. Exit status 0 when every bug is fixed in that checkout.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# id, title, [(asm, regs)], flags not compared. The ids are those of
# patches/modification_pc_recomp.md.
BUGS = [
    ("PCR-1", "imul with 2 or 3 operands leaves CF/OF unset on overflow",
     [("imul eax, ecx, 0x10000", {"ecx": 0x00030000}), ("imul eax, ecx", {"eax": 0x12345678, "ecx": 0x100}),
      ("imul eax, dword ptr [esi + 0x40]", {"eax": 0x7FFFFFFF})], ("SF", "ZF", "AF", "PF")),
    ("PCR-2", "PF of an 8- or 16-bit shift is always 1",
     [("shr al, 4", {"eax": 0x78}), ("shl al, 3", {"eax": 0x81}), ("shr ax, 3", {"eax": 0x1234})], ("OF", "AF")),
    ("PCR-3", "OF (and SF) of an 8-bit sbb computed at 32 bits",
     [("cmp eax, ebx\nsbb al, 0x7f", {"eax": 0x80, "ebx": 0x7f}), ("cmp eax, ebx\nsbb al, 0x7f", {"eax": 0x81, "ebx": 0x90})], ()),
    ("PCR-4", "SF of repne scasb / repe cmpsb computed on zero-extended bytes",
     # last pair compared: 0x90 against 0x10, whose 8-bit difference 0x80 is negative
     [("repne scasb", {"eax": 0x90, "ecx": 4}), ("repe cmpsb", {"ecx": 4}), ("scasb", {"eax": 0x90})], ()),
    ("PCR-5", "fsincos leaves sin on top of the x87 stack; the CPU leaves cos",
     [("fld dword ptr [esi + 0x40]\nfsincos\nfstp qword ptr [esi + 0x60]\nfstp qword ptr [esi + 0x68]", {})], ()),
    ("PCR-6", "fprem1 lifted as fmod (truncated quotient); it is the IEEE remainder (quotient rounded to nearest)",
     [("fld dword ptr [esi + 0x40]\nfld dword ptr [esi + 0x44]\nfprem1\nfstp qword ptr [esi + 0x60]\nfstp st(0)", {})], ()),
    ("PCR-15", "fdivp / fdivrp by zero return the dividend; the x87 (exception masked) gives an infinity",
     # [esi + 0x40] = 3.0, [esi + 0x44] = 0.0: 3 / 0 through each form
     [("fld dword ptr [esi + 0x40]\nfld dword ptr [esi + 0x44]\nfdivp st(1), st(0)\nfstp qword ptr [esi + 0x60]", {}),
      ("fld dword ptr [esi + 0x44]\nfld dword ptr [esi + 0x40]\nfdivrp st(1), st(0)\nfstp qword ptr [esi + 0x60]", {})],
     ()),
]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pcrecomp", default=os.path.join(ROOT, "extern", "pcrecomp"))
    args = ap.parse_args()
    pc = os.path.abspath(args.pcrecomp)
    sys.path.insert(0, pc)
    os.environ.setdefault("RECOMP_CC", os.path.join(ROOT, "study", "tools", "pcrecomp_cc.sh"))
    from tools.lift import difftest as dt      # the checkout's own harness

    head = subprocess.run(["git", "-C", pc, "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", pc, "status", "--porcelain", "--untracked-files=no"],
                           capture_output=True, text=True).stdout.strip()
    print(f"pcrecomp {pc} at {head or '?'}{' + local changes (our patches?)' if dirty else ''}")
    cases, owner = [], []
    with tempfile.TemporaryDirectory() as d:
        for bug, _, items, undef in BUGS:
            for k, (asm, regs) in enumerate(items):
                s, o, b = (os.path.join(d, f"{bug}{k}.{e}") for e in ("s", "o", "bin"))
                open(s, "w").write(f".intel_syntax noprefix\n.code32\n{asm}\n")
                subprocess.run(["i686-w64-mingw32-as", "--32", s, "-o", o], check=True)
                subprocess.run(["i686-w64-mingw32-objcopy", "-O", "binary", "-j", ".text", o, b], check=True)
                # esi -> 0x90 bytes, edi -> 0x10 bytes (pcrecomp's default esi, edi);
                # a dword at [esi + 0x40] for the memory form of imul
                mem = {dt.SCRATCH: bytes([0x90]) * 0x40, dt.SCRATCH + 0x40: {"PCR-5": struct.pack("<f", 0.5), "PCR-6": struct.pack("<ff", 3.0, 8.0),
                                                                    "PCR-15": struct.pack("<ff", 3.0, 0.0)}.get(bug, struct.pack("<I", 3)),
                       dt.SCRATCH + 0x100: bytes([0x10]) * 0x40}
                cases.append(dt.Case(f"{bug}#{k}", open(b, "rb").read(), regs=regs, mem=mem, undef=undef))
                owner.append(bug)
        lifted = dt.run_lifted(cases, d, False)
    present = {}
    for case, bug, got in zip(cases, owner, lifted):
        fields = dt.diff(case, got, dt.run_unicorn(case))
        if fields:
            present.setdefault(bug, []).extend(f"{n} lifted {a} cpu {c}" for n, a, c in fields)
    for bug, title, _, _ in BUGS:
        state = "PRESENT" if bug in present else "fixed"
        print(f"  {bug}  {state:8} {title}" + (f"  [{'; '.join(present[bug][:3])}]" if bug in present else ""))
    return 1 if present else 0


if __name__ == "__main__":
    sys.exit(main())
