#!/usr/bin/env python3
"""crt_tag.py — the statically linked MSVC run-time library in each module of
the patched game, and the C++ exception funclets (TODO "CRT tagging").

    extern/venv/bin/python study/tools/crt_tag.py            # report
    extern/venv/bin/python study/tools/crt_tag.py --write    # analysis/<module>/library.txt,
                                                             # regions.toml, seeds.txt

1. The exe's library region, from the call graph. A linear capstone sweep
   of .text gives every direct `call rel32`. The linker puts the game's
   objects first and the library after them, and library code never calls
   the game directly (only through pointers), except the CRT entry calling
   WinMain. A call s -> t with t < s spans every address in (t, s]; the
   library starts at the lowest call target above .text's start that no
   such call spans (the entry's calls excluded). This does not work for the
   screen DLLs, whose small game part leaves unspanned addresses inside it.

2. C++ exception funclets (.text$x), which MSVC places after the library at
   the end of .text: unwind actions, catch blocks and one handler stub per
   function (`mov eax, <FuncInfo>; jmp __CxxFrameHandler`). They call the
   game, so step 1 runs below them. Each stub's FuncInfo (magic 0x19930520)
   lists unwind actions and catch handlers: entry points reached only
   through these tables, written as seeds.

3. Library functions of every module, by byte signature: the first 64 bytes
   of each exe library function (up to the next function), with 32-bit
   immediates, displacements and branch targets zeroed, at least 32 bytes
   long and equal to no exe game function's. A module function with the
   same signature is library code, and so is everything a library function
   calls directly (the entry function excluded: it calls WinMain/DllMain).
   Functions = targets of direct calls. Library code that matches no exe
   function and is not called by matched code stays untagged (conservative).

Addresses only (rules.md #9).
"""
from __future__ import annotations

import argparse
import bisect
import collections
import hashlib
import os
import struct
import sys
import tomllib

import capstone
import pefile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GAME = os.path.join(ROOT, "games", "Raw_Comparison")
EXE = "SEGA RALLY 2"
FUNCINFO_MAGIC = 0x19930520
SIG_BYTES, SIG_MIN = 64, 32
MIN_RUN = 20


class Module:
    def __init__(self, name: str, path: str):
        self.name, self.path = name, path
        self.folder = "exe" if name == EXE else name
        self.pe = pefile.PE(path, fast_load=True)
        self.base = self.pe.OPTIONAL_HEADER.ImageBase
        self.img = self.pe.get_memory_mapped_image()
        text = next(s for s in self.pe.sections if s.Name.rstrip(b"\0") == b".text")
        lo = self.base + text.VirtualAddress
        data = text.get_data()[: text.Misc_VirtualSize]
        self.text = (lo, lo + len(data))
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        md.skipdata = True
        self.ins = list(md.disasm_lite(data, lo))
        self.calls = [(a, int(op, 16)) for a, size, mnem, op in self.ins
                      if mnem == "call" and size == 5 and data[a - lo] == 0xE8 and lo <= int(op, 16) < lo + len(data)]
        self.funcs = sorted({t for _, t in self.calls})
        self.ep = self.base + self.pe.OPTIONAL_HEADER.AddressOfEntryPoint
        above = [f for f in self.funcs if f > self.ep]
        self.entry = (self.ep, above[0] if above else self.text[1])     # the CRT entry function

    def owner(self, a: int) -> int | None:
        i = bisect.bisect_right(self.funcs, a) - 1
        return self.funcs[i] if i >= 0 else None

    def dword(self, a: int) -> int:
        """0 outside the image"""
        o = a - self.base
        return struct.unpack_from("<I", self.img, o)[0] if 0 <= o <= len(self.img) - 4 else 0


def modules() -> list[Module]:
    mods = tomllib.load(open(os.path.join(ROOT, "analysis", "modules.toml"), "rb"))["module"]
    out = []
    for name, m in mods.items():
        rel = m["file"].replace("\\", "/")      # modules.toml writes MUSASHI\X.dll, Windows-style
        for cand in (os.path.join(GAME, rel), os.path.join(GAME, "MUSASHI", rel)):
            if os.path.exists(cand):
                out.append(Module(name, cand))
                break
    return out


def eh_tail(m: Module):
    """(tail start, handler, stubs, stubs with a FuncInfo, seeds), or None
    when no stub points at a FuncInfo."""
    pairs = [(a[0], int(b[3], 16), int(a[3].split(", ")[1], 16)) for a, b in zip(m.ins, m.ins[1:])
             if a[2] == "mov" and a[1] == 5 and a[3].startswith("eax, 0x") and b[2] == "jmp" and b[1] == 5]
    if not pairs:
        return None
    handler = collections.Counter(t for _, t, _ in pairs).most_common(1)[0][0]
    stubs = sorted((a, fi) for a, t, fi in pairs if t == handler)
    start = stubs[0][0]                       # back to the padding before the lowest stub
    while start > m.text[0] and m.img[start - 1 - m.base] not in (0xCC, 0x90):
        start -= 1
    seeds, good = set(), []
    for stub, fi in stubs:
        if m.dword(fi) != FUNCINFO_MAGIC:
            continue
        seeds.add(stub)
        good.append(stub)
        max_state, unwind, ntry, trymap = (m.dword(fi + k) for k in (4, 8, 12, 16))
        for k in range(max_state):
            if m.dword(unwind + 8 * k + 4):
                seeds.add(m.dword(unwind + 8 * k + 4))
        for k in range(ntry):
            ncatch, handlers = m.dword(trymap + 20 * k + 12), m.dword(trymap + 20 * k + 16)
            for j in range(ncatch):
                seeds.add(m.dword(handlers + 16 * j + 12))
    if not good:
        return None
    return start, handler, stubs, good, sorted(seeds)


def call_boundary(m: Module, top: int) -> tuple[int | None, list[int]]:
    """Step 1: the lowest call target above .text's start that no downward
    call made below `top` spans; and what the entry calls below it."""
    spans = sorted((t, s) for s, t in m.calls if t < s < top and not m.entry[0] <= s < m.entry[1])
    i, reach = 0, -1
    for L in m.funcs:
        while i < len(spans) and spans[i][0] < L:
            reach = max(reach, spans[i][1])
            i += 1
        if reach < L and L > m.text[0]:
            return L, sorted({t for s, t in m.calls if L <= s < top and t < L})
    return None, []


def signatures(m: Module, lo: int = 0, hi: int = 1 << 32) -> dict[int, str]:
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    out = {}
    for i, a in enumerate(m.funcs):
        if not lo <= a < hi:
            continue
        end = min(m.funcs[i + 1] if i + 1 < len(m.funcs) else m.text[1], a + SIG_BYTES)
        b = bytearray(m.img[a - m.base:end - m.base])
        for x in md.disasm(bytes(b), a):
            o = x.address - a
            if x.imm_size == 4 and x.imm_offset:
                b[o + x.imm_offset:o + x.imm_offset + 4] = bytes(4)
            if x.disp_size == 4 and x.disp_offset:
                b[o + x.disp_offset:o + x.disp_offset + 4] = bytes(4)
            if x.size >= 5 and (x.mnemonic == "call" or x.mnemonic.startswith("j")):
                b[o + x.size - 4:o + x.size] = bytes(4)
        b = bytes(b).rstrip(b"\xcc\x90")
        if len(b) >= SIG_MIN:
            out[a] = hashlib.md5(b).hexdigest()
    return out


def dense_start(m: Module, anchors: set[int], gap: int = 8) -> int | None:
    """Start of the longest run of functions in which signature matches are
    at most `gap` functions apart; None when it holds fewer than MIN_RUN
    matches. Matches outside it are template instantiations or helpers that
    happen to equal a library function inside the game's code."""
    best, run, last, count = (0, None), None, -10, 0
    for i, a in enumerate(m.funcs):
        if a not in anchors:
            continue
        if i - last > gap + 1:
            run, count = a, 0
        count += 1
        last = i
        if count > best[0]:
            best = (count, run)
    return best[1] if best[0] >= MIN_RUN else None


def tag_library(m: Module, lib_sigs: set[str]) -> tuple[dict[int, str], int | None]:
    """({function: "sig" | "called"}, start of the dense block). Only the
    matches of the dense block count, and only callees at or above its start
    are followed."""
    anchors = {a for a, h in signatures(m).items() if h in lib_sigs}
    start = dense_start(m, anchors)
    if start is None:
        return {}, None
    tags = {a: "sig" for a in anchors if a >= start}
    callees = collections.defaultdict(set)
    for s, t in m.calls:
        o = m.owner(s)
        if not m.entry[0] <= s < m.entry[1] and t >= start:
            callees[o].add(t)
    stack = list(tags)
    while stack:
        for t in callees[stack.pop()]:
            if t not in tags:
                tags[t] = "called"
                stack.append(t)
    return tags, start


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--write", action="store_true")
    args = ap.parse_args()
    mods = modules()
    exe = next(m for m in mods if m.name == EXE)
    ehs = {m.name: eh_tail(m) for m in mods}
    top = ehs[EXE][0] if ehs[EXE] else exe.text[1]
    L, downs = call_boundary(exe, top)
    print(f"exe .text {exe.text[0]:#x}-{exe.text[1]:#x}: library {L:#x}-{top:#x} ({top - L} bytes), "
          f"the entry {exe.ep:#x} calls below it: {', '.join(map(hex, downs)) or 'nothing'}")
    lib_sigs = set(signatures(exe, L, top).values()) - set(signatures(exe, exe.text[0], L).values())
    print(f"{len(lib_sigs)} library signatures\n")
    tagged = {}
    for m in mods:
        tags, start = tag_library(m, lib_sigs)
        tagged[m.name] = tags
        n = len(m.funcs)
        size = sum((m.funcs[i + 1] if i + 1 < n else m.text[1]) - a for i, a in enumerate(m.funcs) if a in tags)
        extra = f", outside the call-graph region: {sum(1 for a in tags if not L <= a < top)}" if m is exe else ""
        eh = ehs[m.name]
        ehs_txt = f"; EH funclets from {eh[0]:#x}: {len(eh[3])} FuncInfo, {len(eh[4])} entry points" if eh else ""
        print(f"{m.name:14} {n:5} functions, library {len(tags):4} ({sum(v == 'sig' for v in tags.values()):3} by "
              f"signature), {100 * size / (m.text[1] - m.text[0]):3.0f}% of .text, from "
              f"{start if start is None else hex(start)}{extra}{ehs_txt}")
    if not args.write:
        return 0
    for m in mods:
        d = os.path.join(ROOT, "analysis", m.folder)
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, "library.txt"), "w") as f:
            f.write(f"# Statically linked MSVC library functions of {os.path.basename(m.path)} (patched target).\n"
                    "# Written by study/tools/crt_tag.py. Proof per entry: sig = same masked bytes as a\n"
                    "# function of the exe's library region (analysis/exe/regions.toml); called = called\n"
                    "# directly by a library function. Untagged code may still be library (conservative).\n"
                    "# start      proof\n")
            f.write("".join(f"{a:#010x} {p}\n" for a, p in sorted(tagged[m.name].items())))
        regions = []
        if m is exe:
            regions.append(f"[[region]]\nstart = {L:#x}\nend = {top:#x}\nkind = \"library\"\n"
                           "what = \"statically linked MSVC run-time and C++ library\"\n"
                           f"proof = \"crt_tag.py: capstone sweep of .text; no direct call from [start, end) lands "
                           f"below start except the entry {exe.ep:#x} calling {', '.join(map(hex, downs))}; "
                           "the 30 FunctionID names of functions.txt are inside\"\n")
        eh = ehs[m.name]
        if eh:
            start, handler, stubs, good, seeds = eh
            regions.append(f"[[region]]\nstart = {start:#x}\nend = {m.text[1]:#x}\nkind = \"eh_funclets\"\n"
                           "what = \"C++ exception funclets of the game (.text$x): unwind actions, catch blocks, "
                           "handler stubs; reached only through the FuncInfo tables\"\n"
                           f"proof = \"crt_tag.py: {len(good)} stubs mov eax, FuncInfo; jmp {handler:#x} with "
                           "FuncInfo magic 0x19930520\"\n")
            with open(os.path.join(d, "seeds.txt"), "w") as f:
                f.write(f"# Entry points of {os.path.basename(m.path)} reached only through C++ exception tables\n"
                        f"# (eu-p3 patched): the handler stubs (mov eax, FuncInfo; jmp __CxxFrameHandler {handler:#x})\n"
                        "# and the unwind actions and catch handlers their FuncInfo (magic 0x19930520)\n"
                        "# lists. Found by study/tools/crt_tag.py.\n")
                f.write("".join(f"{a:#010x}\n" for a in seeds))
        if regions:
            with open(os.path.join(d, "regions.toml"), "w") as f:
                f.write(f"# Code regions of {os.path.basename(m.path)} (patched target). Written by "
                        "study/tools/crt_tag.py.\n# Only verified entries (rules.md #13).\n\n" + "\n".join(regions))
    print("\nwritten: analysis/<module>/library.txt, regions.toml, seeds.txt")
    return 0


if __name__ == "__main__":
    sys.exit(main())
