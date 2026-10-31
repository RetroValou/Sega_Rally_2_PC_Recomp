#!/usr/bin/env python3
"""taken.py — the static indirect-target census of the DLLs (TODO.md): every
code address a module holds as an absolute pointer, checked against the
function table of its lift.

    extern/venv/bin/python study/tools/taken.py            -> study/candidates/taken.txt

A DLL has a base relocation for every absolute address it holds, so the
relocated values that point into an executable section are all its taken code
addresses (computed ones, like sr2-patcher's get-EIP code, are not). Each is
classified:
- table:     the value is itself a relocated slot (a pointer to a table of
             pointers: a jump table's base, a vtable), not code;
- in table:  in the lift's dispatch table (generated/pcrecomp/<module>/lift/
             recomp_dispatch.c): an indirect call or jump there finds a body;
- byte/word table, jump-table base: the operand of a `mov dl, byte [r + t]`
             or a `jmp [r*4 + t]`: data in .text;
- case:      a slot of a jump table (next to other relocated slots in .text):
             a switch label, resolved inside the lifted function;
- gap:       anything else: a data pointer or an instruction's immediate that
             the dispatch table does not have. An indirect call or jump to it
             would be a fallback miss natively.
The exe has no relocations and is not covered (its run-time census:
study/tools/census.py). Gaps are leads (🔶): one may be data in .text; the
ones checked go to analysis/<module>/seeds.txt with their proof.

Thread starts, every module (the exe too): an immediate pushed as the third
argument of a `call [CreateThread]` (lpStartAddress) is a function entry,
whether or not a scenario starts the thread (MGAudio's sound threads never
run without an audio device) -> analysis/<module>/thread_starts.txt, catalog
proof "thread-start". A CreateThread called another way (through a register)
is printed to be looked at by hand.
Addresses only (rules.md #9).
"""
from __future__ import annotations

import collections
import re
import sys
import tomllib
from pathlib import Path

import capstone
import pefile

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "study" / "candidates" / "taken.txt"
MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def operand(img: bytes, base: int, site: int, value: int):
    """the instruction whose bytes hold `value` at `site`, if one decodes there"""
    for back in range(1, 8):
        for i in MD.disasm(img[site - back - base:site - back - base + 15], site - back):
            if i.address + i.size >= site + 4 and f"{value:x}" in i.op_str:
                return i
            break
    return None


def census(name: str, file: str):
    disp_c = ROOT / "generated" / "pcrecomp" / name / "lift" / "recomp_dispatch.c"
    if not disp_c.exists():
        return None, []
    disp = {int(x, 16) for x in re.findall(r"\{ 0x([0-9A-F]+)u", disp_c.read_text())}
    pe = pefile.PE(str(ROOT / "games" / "Raw_Comparison" / file.replace("\\", "/")))
    base, img = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()
    code = [(base + s.VirtualAddress, base + s.VirtualAddress + s.Misc_VirtualSize)
            for s in pe.sections if s.Characteristics & 0x20000000]
    incode = lambda v: any(lo <= v < hi for lo, hi in code)
    sites = [base + r.rva for e in getattr(pe, "DIRECTORY_ENTRY_BASERELOC", []) for r in e.entries if r.type == 3]
    slots = set(sites)
    count, gaps = collections.Counter(), []
    for s in sites:
        v = int.from_bytes(img[s - base:s - base + 4], "little")
        if not incode(v):
            continue
        if v in slots:
            count["table"] += 1
            continue
        if v in disp:
            count["in table"] += 1
            continue
        i = operand(img, base, s, v) if incode(s) else None
        if i is not None and ("byte ptr" in i.op_str or "word ptr" in i.op_str and "dword" not in i.op_str):
            count["byte/word table"] += 1
        elif i is not None and "[" in i.op_str and i.mnemonic.startswith("jmp"):
            count["jump-table base"] += 1
        elif incode(s) and i is None and (s - 4 in slots or s + 4 in slots):
            count["case"] += 1
        else:
            count["gap"] += 1
            how = f"{i.mnemonic} {i.op_str}" if i is not None else "data pointer"
            target = "; ".join(f"{t.mnemonic} {t.op_str}" for t in list(MD.disasm(img[v - base:v - base + 16], v))[:2])
            gaps.append((v, s, how, target))
    return count, gaps


def thread_starts(file: str):
    """(start, call site) for every `call [CreateThread]` whose lpStartAddress
    is an immediate; (None, call site) when it is not"""
    pe = pefile.PE(str(ROOT / "games" / "Raw_Comparison" / file.replace("\\", "/")))
    base, img = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()
    iat = [i.address for d in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []) for i in d.imports
           if d.dll.lower() == b"kernel32.dll" and i.name == b"CreateThread"]
    found = []
    for slot in iat:
        for s in pe.sections:
            if not s.Characteristics & 0x20000000:
                continue
            lo = s.VirtualAddress
            data = img[lo:lo + s.Misc_VirtualSize]
            needle = b"\xff\x15" + slot.to_bytes(4, "little")
            at = data.find(needle)
            while at >= 0:
                call = base + lo + at
                start = None
                for back in range(48, 0, -1):          # a decoding that ends exactly on the call
                    seq = list(MD.disasm(img[call - back - base:call - base], call - back))
                    if seq and seq[-1].address + seq[-1].size == call:
                        pushes = [i for i in seq if i.mnemonic == "push"]
                        if len(pushes) >= 3:
                            arg = pushes[-3].op_str
                            start = int(arg, 16) if arg.startswith("0x") else None
                            break
                found.append((start, call))
                at = data.find(needle, at + 1)
    return found


def main() -> int:
    mods = tomllib.loads((ROOT / "analysis" / "modules.toml").read_text())["module"]
    lines, total = [], collections.Counter()
    for name, m in mods.items():
        if not m.get("relocations"):
            continue
        count, gaps = census(name, m["file"])
        if count is None:
            print(f"[taken] {name}: no lift")
            continue
        total.update(count)
        print(f"[taken] {name}: " + ", ".join(f"{k} {v}" for k, v in sorted(count.items())))
        lines += [f"{name:<14} 0x{v:08x} at 0x{s:08x}  {how:<34} | {target}" for v, s, how, target in sorted(set(gaps))]
    OUT.write_text("# Taken code addresses of the DLLs missing from their lift's dispatch table (🔶 leads).\n"
                   "# Generated by study/tools/taken.py. module  target  at (the relocated slot)  how | target's first instructions\n"
                   + "".join(f"{l}\n" for l in lines))
    print(f"[taken] all: " + ", ".join(f"{k} {v}" for k, v in sorted(total.items())) + f" -> {OUT.relative_to(ROOT)}")
    for name, m in mods.items():
        stem = "exe" if m["file"].endswith(".exe") else name
        found = thread_starts(m["file"])
        for start, call in found:
            if start is None:
                print(f"[taken] {stem}: CreateThread at 0x{call:08x} without an immediate start: look by hand")
        starts = sorted({(a, c) for a, c in found if a is not None})
        out = ROOT / "analysis" / stem / "thread_starts.txt"
        if starts and out.parent.exists():
            out.write_text(f"# {Path(m['file'].replace(chr(92), '/')).name}: CreateThread start routines (lpStartAddress pushed as an\n"
                           "# immediate before `call [CreateThread]`): function entries, catalog proof\n"
                           "# thread-start. Generated by study/tools/taken.py. start  at (the call)\n"
                           + "".join(f"0x{a:08x} 0x{c:08x}\n" for a, c in starts))
            print(f"[taken] {stem}: {len(starts)} thread starts -> {out.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
