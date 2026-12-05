#!/usr/bin/env python3
"""patch_sites.py — the entry points sr2-patcher's code jumps back to.

    extern/venv/bin/python study/tools/patch_sites.py            # print
    extern/venv/bin/python study/tools/patch_sites.py --write    # analysis/<module>/seeds.txt

A patched site in a module's code is a run of bytes that differ from the
module's .bak and starts with a jump into the patcher's own section (.sr2).
The patcher's code ends by jumping back to the first original instruction
after the bytes it overwrote, and in a DLL it computes that address at run
time (call/pop, then `jmp eax`), so the lift sees a computed jump to an
address that is no function's: a fallback miss (MGInput 0x10007106,
2026-11-01). That instruction is listed here as a seed. Found on the
patched file of games/Raw_Comparison (the target) against its .bak:
the differing runs of .text, the patched jump's target in .sr2, then the
first instruction boundary of the original code at or after the run's end
(capstone over the .bak from the run's start).

Also seeded, each reached only through a pointer or a computed jump:
the jumps that open each .sr2 section (its entry table); the patcher's
functions in .sr2 (a linear sweep: after each `ret`, and direct call
targets but `call $+5`); the original entry point and exports when the
patcher moved them into .sr2 (its code jumps back to them). A `ret` to a
continuation written over the return address is the lifter's business
(pcrecomp PCR-25, `--computed-ret`).

--write replaces the block between the markers below in each module's
seeds.txt (study/tools/patch_sites.py), leaving the rest of the file alone.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import capstone
import re
import pefile

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "games" / "Raw_Comparison"
BEGIN = "# --- sr2-patcher continuations (study/tools/patch_sites.py) ---"
END = "# --- end of sr2-patcher continuations ---"


def section(pe: pefile.PE, name: bytes):
    for s in pe.sections:
        if s.Name.rstrip(b"\0") == name:
            return s
    return None


def continuations(path: Path) -> list[tuple[int, int, int]]:
    """(site, its jump's target, the continuation), preferred addresses"""
    new, old = pefile.PE(str(path)), pefile.PE(str(path) + ".bak")
    base = new.OPTIONAL_HEADER.ImageBase
    text, sr2 = section(new, b".text"), section(new, b".sr2")
    if not text or not sr2:
        return []
    a, b = new.get_memory_mapped_image(), old.get_memory_mapped_image()
    lo, hi = text.VirtualAddress, text.VirtualAddress + text.Misc_VirtualSize
    s_lo, s_hi = base + sr2.VirtualAddress, base + sr2.VirtualAddress + sr2.Misc_VirtualSize
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = []
    rva = lo
    while rva < hi:
        if a[rva] == b[rva]:
            rva += 1
            continue
        end = rva
        while end < hi and a[end] != b[end]:
            end += 1
        # the patched instruction at the run's start (or just before it: a
        # jump whose opcode byte was already E9 differs only in its operand)
        for start in (rva, rva - 1):
            ins = next(md.disasm(a[start:start + 16], base + start), None)
            if ins and ins.mnemonic in ("jmp", "call") and ins.op_str.startswith("0x"):
                tgt = int(ins.op_str, 16)
                if s_lo <= tgt < s_hi and ins.mnemonic == "jmp":
                    # the jump and the nops after it: a byte of the jump's operand
                    # can equal the original's and cut the differing run short
                    # (MGameD3D 0x10004d50, 2026-11-01)
                    span_end = max(end, start + ins.size)
                    while span_end < hi and a[span_end] == 0x90 and b[span_end] != 0x90:
                        span_end += 1
                    # first boundary of the original code at or after the patched bytes
                    cont = None
                    for o in md.disasm(b[start:start + 64], base + start):
                        if o.address >= base + span_end:
                            cont = o.address
                            break
                    if cont is not None:
                        out.append((base + start, tgt, cont))
                break
        rva = end
    return out


def sr2_table(path: Path) -> list[int]:
    """the jumps that open a module's .sr2 section: its entry table, which
    other code reaches through pointers (the exe's patch code calls
    MGInput's 0x10018019, 2026-11-01)"""
    pe = pefile.PE(str(path))
    sr2 = section(pe, b".sr2")
    if not sr2:
        return []
    base = pe.OPTIONAL_HEADER.ImageBase
    data = pe.get_memory_mapped_image()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = []
    for ins in md.disasm(data[sr2.VirtualAddress:sr2.VirtualAddress + 0x100], base + sr2.VirtualAddress):
        if ins.mnemonic != "jmp":
            break
        out.append(ins.address)
    return out


def sr2_functions(path: Path) -> list[int]:
    """the patcher's functions in .sr2 that code may reach through a pointer:
    the patches swap vtable entries for their own (MGameD3D 0x1001757c,
    2026-11-01). A linear sweep: every address after a ret (padding skipped) whose code decodes cleanly up to its next ret within 4 KB, and
    every direct call's target in .sr2 but a call to the next instruction
    (get-EIP)"""
    pe = pefile.PE(str(path))
    sr2 = section(pe, b".sr2")
    if not sr2:
        return []
    base = pe.OPTIONAL_HEADER.ImageBase
    data = pe.get_memory_mapped_image()
    lo, hi = sr2.VirtualAddress, sr2.VirtualAddress + sr2.Misc_VirtualSize
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.skipdata = True

    def clean(at: int) -> bool:
        for ins in md.disasm(data[at - base:min(hi, at - base + 0x1000)], at):
            if ins.mnemonic in (".byte", "int3") or ins.id == 0:
                return False
            if ins.mnemonic in ("ret", "retf"):
                return True
        return False

    starts, calls = set(), set()
    after = True
    for ins in md.disasm(data[lo:hi], base + lo):
        if ins.mnemonic in ("int3", "nop") or (ins.mnemonic == "add" and ins.bytes == b"\0\0"):
            continue
        if after and ins.mnemonic != ".byte" and clean(ins.address):
            starts.add(ins.address)
        # after a ret only: what follows a jmp is often the same function's
        # next block, and a seed there splits it (the exe crashed, 2026-11-01)
        after = ins.mnemonic in ("ret", "retf")
        if ins.mnemonic == "call" and ins.op_str.startswith("0x"):
            tgt = int(ins.op_str, 16)
            # not `call $+5; pop`: get-EIP, which the lift knows as an idiom
            # only while its target is no function (the exe's 0x63ba04, 2026-11-01)
            if base + lo <= tgt < base + hi and tgt != ins.address + ins.size:
                calls.add(tgt)
    return sorted(starts | calls)


def base_relative(path: Path) -> list[int]:
    """the original code the patcher's code reaches by an address made from
    the module's base: `lea r, [ebx + rva]` (ebx the base, from call/pop),
    then `jmp r` or `call r` (Options.dll 0x1015192c `jmp eax` to
    0x10003cd6, the Controls page: a fallback miss on the Vita, 2026-11-02).
    A linear sweep of .sr2 tracking the last such lea of each register; any
    other write of the register, a ret or a jmp forgets it. Kept: the targets
    in the module's own code outside .sr2."""
    pe = pefile.PE(str(path))
    sr2 = section(pe, b".sr2")
    if not sr2:
        return []
    base = pe.OPTIONAL_HEADER.ImageBase
    data = pe.get_memory_mapped_image()
    lo, hi = sr2.VirtualAddress, sr2.VirtualAddress + sr2.Misc_VirtualSize
    code = [s for s in pe.sections if s.Characteristics & 0x20000000 and s is not sr2]   # executable
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.skipdata = True
    lea = re.compile(r"^(e[a-d]x|e[sd]i|ebp), \[ebx \+ (0x[0-9a-f]+)\]$")
    known: dict[str, int] = {}
    out = set()
    for ins in md.disasm(data[lo:hi], base + lo):
        ops = ins.op_str
        m = lea.match(ops) if ins.mnemonic == "lea" else None
        if m:
            known[m.group(1)] = int(m.group(2), 16)
            continue
        if ins.mnemonic in ("jmp", "call") and ops in known:
            rva = known[ops]
            if any(c.VirtualAddress <= rva < c.VirtualAddress + c.Misc_VirtualSize for c in code):
                out.add(base + rva)
        if ins.mnemonic in ("ret", "retf", "jmp"):
            known.clear()
        elif ops:
            first = ops.split(",")[0].strip()
            known.pop(first, None)
    return sorted(out)


def old_entries(path: Path) -> list[int]:
    """the module's original entry point and exports when the patcher moved
    them into .sr2: the new code does its part, then jumps to the old one
    (Title.dll's _TitleExec@4, 0x101317b0 -> 0x100012c0, 2026-11-01), which
    the lift no longer finds as an entry point"""
    new, old = pefile.PE(str(path)), pefile.PE(str(path) + ".bak")
    base = new.OPTIONAL_HEADER.ImageBase
    out = []
    a, b = new.OPTIONAL_HEADER.AddressOfEntryPoint, old.OPTIONAL_HEADER.AddressOfEntryPoint
    if a != b:
        out.append(base + b)

    def exports(pe):
        d = getattr(pe, "DIRECTORY_ENTRY_EXPORT", None)
        return {e.ordinal: e.address for e in d.symbols} if d else {}
    now = exports(new)
    out += [base + rva for o, rva in exports(old).items() if now.get(o) != rva]
    return out


def modules() -> list[tuple[str, Path]]:
    out = []
    for p in sorted(list(GAME.glob("*.exe")) + list(GAME.glob("*.dll")) + list(GAME.glob("MUSASHI/*.dll"))):
        if Path(str(p) + ".bak").exists():
            out.append(("exe" if p.suffix.lower() == ".exe" else p.stem, p))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--write", action="store_true")
    args = ap.parse_args()
    for name, path in modules():
        found = continuations(path)
        table = sr2_table(path)
        funcs = sr2_functions(path) + old_entries(path)
        based = base_relative(path)
        print(f"{name}: {len(found)} patched jump site(s), .sr2 entry table {len(table)}, .sr2 functions {len(funcs)}, "
              f"base-relative targets {len(based)}")
        for site, tgt, cont in found:
            print(f"  site 0x{site:08x} -> 0x{tgt:08x}, back at 0x{cont:08x}")
        if not args.write:
            continue
        seeds = ROOT / "analysis" / name / "seeds.txt"
        text = seeds.read_text() if seeds.exists() else ""
        if BEGIN in text:
            text = text[:text.index(BEGIN)] + text[text.index(END) + len(END):].lstrip("\n")
        if found or table or funcs or based:
            lines = [BEGIN, "# the first original instruction after a patched jump into .sr2 (eu-p3, the target's",
                     "# patched file against its .bak): the patcher's code returns there by a computed jump;",
                     "# the jumps opening .sr2, its entry table, reached through pointers; and the",
                     "# patcher's functions in .sr2 (a linear sweep: after ret, call targets), and the",
                     "# original entry point and exports the patcher moved into .sr2; and the original",
                     "# code it reaches by lea r, [ebx + rva] then jmp r / call r"]
            lines += [f"0x{a:08x}" for a in sorted({c for _, _, c in found} | set(table) | set(funcs) | set(based))]
            lines.append(END)
            text = text.rstrip("\n") + ("\n" if text.strip() else "") + "\n".join(lines) + "\n"
        seeds.write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
