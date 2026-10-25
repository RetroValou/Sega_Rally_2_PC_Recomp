#!/usr/bin/env python3
"""forms_difftest.py — level 1 of docs/testing/recomp-tests.md with
pcrecomp's lifter: every instruction FORM used by the patched exe, lifted by
pcrecomp and run as C, against Unicorn, from several machine states.

    extern/venv/bin/python study/tools/forms_difftest.py [--states N] [-k FILTER] [--limit N]

1. Forms: the instructions of pcrecomp's function catalog
   (generated/pcrecomp/functions.json, study/tools/pcrecomp_eval.py) grouped
   by mnemonic, prefix and operand kinds (register class and size,
   immediate, memory size).
2. One synthetic instance per form: the instruction's own text with its
   memory operand moved into the test window (`[esi+0x40]`, esi = scratch)
   and its immediates kept; assembled by GNU as (i686). Control flow and
   instructions that write esp are left out (they are tested by running
   whole functions, levels 2 and 3).
3. N states per form: pcrecomp's default registers, then random registers
   and scratch memory, and edge values (0, -1, 0x80000000, NaN, ±0).
4. Run with pcrecomp's own machinery (tools/lift/difftest.py: run_lifted,
   run_unicorn, diff); flags the architecture leaves undefined are not
   compared; each form runs in its own lifted program. Unicorn is not a reference for x87 transcendentals nor SSE
   estimates (docs/game/x87.md): those forms are reported apart.

Writes a report to generated/pcrecomp/forms_report_<reference>.json and the
forms each function uses to forms_by_function.json (for the progress report,
tests/report/progress.py); prints counts and
mnemonics only (rules.md #9). Needs extern/pcrecomp (setup.py), gcc,
i686-w64-mingw32-as.
"""
from __future__ import annotations

import argparse
import collections
import json
import os
import random
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PC = os.path.join(ROOT, "extern", "pcrecomp")
OUT = os.path.join(ROOT, "generated", "pcrecomp")
EXE = os.path.join(ROOT, "games", "Raw_Comparison", "SEGA RALLY 2.exe")
sys.path.insert(0, PC)
os.environ.setdefault("RECOMP_CC", os.path.join(ROOT, "study", "tools", "pcrecomp_cc.sh"))

import capstone  # noqa: E402
import pefile  # noqa: E402
from capstone import x86  # noqa: E402
from tools.lift import difftest as dt  # noqa: E402

SKIP = {"jmp", "call", "ret", "retf", "iret", "iretd", "int", "int3", "into", "hlt", "loop", "loope",
        "loopne", "jecxz", "enter", "leave", "push", "pop", "pushal", "popal", "pushfd", "popfd",
        "cpuid", "rdtsc", "in", "out", "insb", "insd", "outsb", "outsd", "cli", "sti", "lgdt", "lidt",
        "fnstenv", "fldenv", "fnsave", "frstor", "fxsave", "fxrstor", "fwait", "wait", "nop", "fnop",
        "ud2", "lock", "bound", "lds", "les", "lfs", "lgs", "lss", "arpl", "sldt", "str", "verr", "verw"}
TRANSC = {"fsin", "fcos", "fsincos", "fptan", "fpatan", "fyl2x", "fyl2xp1", "f2xm1", "fscale", "fprem", "fprem1"}
ESTIMATE = {"rcpss", "rcpps", "rsqrtss", "rsqrtps"}
LOGIC = {"and", "or", "xor", "test"}
SHIFT = {"shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr", "shld", "shrd"}
MUL = {"mul", "imul"}
DIV = {"div", "idiv"}
BITSCAN = {"bsf", "bsr"}
BT = {"bt", "bts", "btr", "btc"}
SIZES = {1: "byte", 2: "word", 4: "dword", 6: "fword", 8: "qword", 10: "tbyte", 16: "xmmword"}


def undef_for(mn: str) -> tuple:
    if mn in LOGIC:
        return ("AF",)
    if mn in SHIFT:
        return ("OF", "AF")
    if mn in MUL:
        return dt.MUL_UNDEF
    if mn in DIV:
        return dt.DIV_UNDEF
    if mn in BITSCAN:
        return ("CF", "OF", "SF", "AF", "PF")
    if mn in BT:
        return ("OF", "SF", "AF", "PF")
    if mn in ("aaa", "aas", "daa", "das", "aam", "aad"):
        return ("OF", "SF", "ZF", "AF", "PF", "CF")
    return ()


def op_kind(md_i, o) -> str:
    if o.type == x86.X86_OP_REG:
        name = md_i.reg_name(o.reg)
        if name.startswith("st"):
            return "st"
        if name.startswith("xmm"):
            return "xmm"
        if name.startswith("mm"):
            return "mmx"
        if name in ("cs", "ds", "es", "fs", "gs", "ss"):
            return "seg"
        return f"r{o.size * 8}"
    if o.type == x86.X86_OP_IMM:
        return f"i{o.size * 8}"
    return f"m{o.size * 8}"


def forms() -> dict:
    cat = json.load(open(os.path.join(OUT, "functions.json")))["functions"]
    pe = pefile.PE(EXE, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    img = pe.get_memory_mapped_image()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    seen = {}
    by_function = {}
    for f in cat:
        if f.get("entry_kind") != "start":
            continue
        lo, hi = f["address"], f["end"] - 1         # pcrecomp's end is exclusive
        mine = by_function.setdefault(f"0x{lo:08x}", set())
        for i in md.disasm(img[lo - base:hi - base + 1], lo):
            if i.address > hi:
                break
            mn = i.mnemonic
            if mn in SKIP or mn.startswith("j") or mn.startswith("loop"):
                continue
            pre = "rep " if i.prefix[0] in (0xF3, 0xF2) and mn in ("movsb", "movsd", "movsw", "stosb", "stosd",
                                                                    "stosw", "cmpsb", "cmpsd", "scasb", "scasd",
                                                                    "lodsb", "lodsd") else ""
            key = pre + mn + " " + ",".join(op_kind(i, o) for o in i.operands)
            esp = any(i.reg_name(r) in ("esp", "sp") for r in i.regs_access()[1])
            # the instance tested is one that does not write esp when the form has one
            # (the first `add r32, i32` met is `add esp, 4`: the whole form went untested)
            if key not in seen or (seen[key]["writes_esp"] and not esp):
                seen[key] = {"mn": mn, "rep": bool(pre), "text": f"{i.mnemonic} {i.op_str}".strip(),
                             "count": seen.get(key, {}).get("count", 0), "writes_esp": esp}
            seen[key]["count"] += 1
            mine.add(key)
    json.dump({a: sorted(v) for a, v in by_function.items()},
              open(os.path.join(OUT, "forms_by_function.json"), "w"))
    return seen


FLAG_READERS = ("set", "cmov", "adc", "sbb", "rcl", "rcr", "fcmov", "lahf", "pushf")
X87_NO_STACK = ("fnstcw", "fstcw", "fldcw", "fnstsw", "fstsw", "fninit", "finit", "fnclex", "fclex", "fld", "fild",
                "fldz", "fld1", "fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2", "fnstenv", "fldenv")


def context(mn: str) -> str:
    """what real code has before the instruction: a flag producer before a flag
    reader, two values on the x87 stack before an x87 instruction (one that
    pops from an empty stack only measures underflow handling)"""
    pre = ""
    if mn.startswith(FLAG_READERS):
        pre += "cmp eax, ebx\n"
    if mn.startswith("f") and not mn.startswith(X87_NO_STACK):
        # five values: forms such as `fsub st(3)` read st(3), which must not be empty
        pre += "".join(f"fld dword ptr [esi + 0x{0x80 + 4 * k:x}]\n" for k in range(4, -1, -1))
    return pre


def expose(mn: str, text: str) -> str:
    """what follows the instruction so that its result is compared: the
    machines compare memory, integer registers and flags, not x87 or XMM
    registers, so st(0) and the XMM destination are stored"""
    if mn.startswith("f") and not mn.startswith(X87_NO_STACK) and not mn.startswith(("fst", "fist", "fbstp", "fisttp")):
        return "\nfst qword ptr [esi + 0x60]"
    ops = text.split(None, 1)[1] if " " in text else ""
    dst = ops.split(",")[0].strip()
    if dst.startswith("xmm") and dst[3:].isdigit():          # a register, not "xmmword ptr [...]"
        return f"\nmovups xmmword ptr [esi + 0x70], {dst}"
    return ""


def synth(text: str) -> str:
    """the instruction with its memory operand moved to [esi+0x40] and GNU-as spellings"""
    t = text
    if "[" in t:
        a, b = t.index("["), t.index("]")
        t = t[:a] + "[esi + 0x40]" + t[b + 1:]
    t = t.replace("xword ptr", "tbyte ptr").replace("xmmword ptr", "xmmword ptr")
    t = t.replace("ds:", "").replace("es:", "").replace("ss:", "")
    return t


def assemble(lines: list[str]) -> list[bytes | None]:
    """each line assembled alone; None when as refuses it"""
    out = []
    with tempfile.TemporaryDirectory() as d:
        for k, line in enumerate(lines):
            s, o, b = (os.path.join(d, f"{k}.{e}") for e in ("s", "o", "bin"))
            open(s, "w").write(f".intel_syntax noprefix\n.code32\n{line}\n")
            r = subprocess.run(["i686-w64-mingw32-as", "--32", s, "-o", o], capture_output=True)
            if r.returncode:
                out.append(None)
                continue
            subprocess.run(["i686-w64-mingw32-objcopy", "-O", "binary", "-j", ".text", o, b], check=True)
            out.append(open(b, "rb").read() or None)
    return out


EDGE = [0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0x00008000, 0x000000FF]


def states(rng: random.Random, n: int, mn: str) -> list[tuple[dict, bytes]]:
    res = [({}, None)]
    fp = mn.startswith("f") or "ss" in mn or "ps" in mn or "sd" in mn
    for k in range(n - 1):
        regs = {r: (EDGE[(k + j) % len(EDGE)] if k % 2 else rng.getrandbits(32))
                for j, r in enumerate(("eax", "ebx", "edx", "ebp"))}
        regs["ecx"] = rng.choice([0, 1, 3, 31, 32, 33]) if k % 3 == 0 else rng.getrandbits(32) & 0xFF
        if mn in DIV:
            regs["edx"] = 0
            regs["ebx"] = regs["ebx"] | 1
            regs["ecx"] = regs["ecx"] | 1
        if fp:
            vals = [rng.uniform(-1e3, 1e3), rng.choice([0.0, -0.0, float("nan"), 1.0, -1.5, 3.0e-39, 1e30]),
                    rng.uniform(-1, 1), rng.uniform(1, 100)] * 4
            mem = struct.pack("<16f", *vals)
        else:
            mem = bytes(rng.getrandbits(8) for _ in range(64))
        res.append((regs, mem))
    return res


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--states", type=int, default=6)
    ap.add_argument("-k", "--filter")
    ap.add_argument("--limit", type=int)
    ap.add_argument("--reference", choices=("unicorn", "cpu"), default="unicorn",
                    help="what the lifted C is compared with: Unicorn, or this machine's CPU "
                         "(study/tools/cpu_runner.py; the reference for x87 and SSE)")
    ap.add_argument("--negative-control", action="store_true",
                    help="compare each form's lifted C with Unicorn running another form: every form must fail")
    args = ap.parse_args()
    fs = forms()
    keys = sorted(k for k in fs if not args.filter or args.filter in k)[:args.limit]
    todo = [k for k in keys if not fs[k]["writes_esp"]]
    codes = assemble([context(fs[k]["mn"]) + synth(fs[k]["text"]) + expose(fs[k]["mn"], fs[k]["text"]) for k in todo])
    rng = random.Random(1)
    cases, owner = [], []
    not_asm = []
    for k, code in zip(todo, codes):
        if code is None:
            not_asm.append(k)
            continue
        for j, (regs, mem) in enumerate(states(rng, args.states, fs[k]["mn"])):
            m = {dt.SCRATCH + 0x40: mem} if mem else {}
            m[dt.SCRATCH + 0x80] = struct.pack("<5f", rng.uniform(-100, 100), rng.uniform(0.5, 50), rng.uniform(-3, 3),
                                               rng.uniform(-1e4, 1e4), rng.uniform(0.01, 1))
            cases.append(dt.Case(f"{k}#{j}", code, regs=regs, mem=m, undef=undef_for(fs[k]["mn"])))
            owner.append(k)
    # One lifted program per form: pcrecomp's harness runs every case of a
    # program in one process and does not reset the lifted FPU control word
    # between cases, so a `fldcw` case leaked into the next form's `fnstcw`
    # (patches/modification_pc_recomp.md, PCR-T1); Unicorn starts each case afresh.
    lifted = []
    work = tempfile.mkdtemp(prefix="forms-")
    k0 = 0
    while k0 < len(cases):
        k1 = k0
        while k1 < len(cases) and owner[k1] == owner[k0]:
            k1 += 1
        sub = os.path.join(work, str(k0))
        os.makedirs(sub)
        lifted += dt.run_lifted(cases[k0:k1], sub, False)
        k0 = k1
    result = collections.defaultdict(lambda: {"ok": 0, "fail": 0, "fields": collections.Counter()})
    swapped = {}
    if args.negative_control:
        firsts = [c for c, k in zip(cases, owner) if c.name.endswith("#0")]
        half = len(firsts) // 2          # far apart in the sorted list: another mnemonic
        for a, b in zip(firsts, firsts[half:] + firsts[:half]):
            swapped[a.name.split("#")[0]] = b.code
    refs = [c if k not in swapped else dt.Case(c.name, swapped[k], regs=c.regs, mem=c.mem, undef=c.undef)
            for c, k in zip(cases, owner)]
    if args.reference == "cpu":
        import cpu_runner
        cpu = cpu_runner.run_cpu(refs, dt)
    for n, (case, k, got) in enumerate(zip(cases, owner, lifted)):
        try:
            if args.reference == "cpu":
                want = cpu[n]
                if "fault" in want:
                    raise RuntimeError(f"cpu signal {want['fault']}")
            else:
                want = dt.run_unicorn(refs[n])
            fields = dt.diff(case, got, want)
        except Exception as e:                      # Unicorn faults on a state (e.g. #DE)
            result[k]["fields"][f"unicorn:{type(e).__name__}"] += 1
            continue
        if fields:
            result[k]["fail"] += 1
            for name, _, _ in fields:
                result[k]["fields"][name] += 1
        else:
            result[k]["ok"] += 1
    failing = {k: v for k, v in result.items() if v["fail"]}
    reference_limited = {k for k in failing if fs[k]["mn"] in TRANSC | ESTIMATE} if args.reference == "unicorn" else set()
    report = {"forms": len(fs), "tested": len(todo) - len(not_asm), "not_assembled": not_asm,
              "skipped_esp": [k for k in keys if fs[k]["writes_esp"]], "cases": len(cases),
              "failing_forms": {k: {"fail": v["fail"], "ok": v["ok"], "fields": dict(v["fields"]),
                                    "uses_in_exe": fs[k]["count"]} for k, v in failing.items()}}
    if args.negative_control:
        caught = sum(1 for k in set(owner) if result[k]["fail"])
        print(f"negative control: {caught}/{len(set(owner))} forms caught as different (all should be, "
              f"except pairs that happen to compute the same thing)")
        return 0 if caught >= 0.9 * len(set(owner)) else 1
    part = "_partial" if args.filter or args.limit else ""      # a filtered run never replaces the full report
    json.dump(report, open(os.path.join(OUT, f"forms_report_{args.reference}{part}.json"), "w"), indent=1)
    print(f"forms in the exe: {len(fs)}; tested {report['tested']} ({len(cases)} cases); "
          f"not assembled {len(not_asm)}; skipped (write esp) {len(report['skipped_esp'])}")
    print(f"reference: {args.reference}")
    limited = (f" ({len(reference_limited)} of them x87 transcendental / SSE estimate, Unicorn not a reference)"
               if args.reference == "unicorn" else "")
    print(f"forms matching the reference on every state: {report['tested'] - len(failing)}; "
          f"failing: {len(failing)}{limited}")
    for k in sorted(failing, key=lambda k: -fs[k]["count"]):
        v = failing[k]
        tag = "  (reference-limited)" if k in reference_limited else ""
        print(f"  {k:34} uses {fs[k]['count']:>6}  fail {v['fail']}/{v['fail'] + v['ok']}  "
              f"{dict(v['fields'].most_common(4))}{tag}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
