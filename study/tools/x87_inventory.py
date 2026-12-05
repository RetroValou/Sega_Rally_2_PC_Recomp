#!/usr/bin/env python3
"""x87_inventory.py — floating-point instructions that a C translation may not
reproduce bit for bit, in every PE module of games/Raw_Comparison (the
PATCHED files, the recompilation target, rules.md #12).

    extern/venv/bin/python study/tools/x87_inventory.py [--toml out.toml] [game folder]

Prints the instruction text on the terminal; the TOML holds addresses and
mnemonics only. Lists, per module: transcendentals (fsin fcos fsincos fptan fpatan fyl2x
fyl2xp1 f2xm1 fscale), fldcw (with the loaded value when the operand is a
constant address: its initial value in the image), fnstcw/fstcw, fist/fistp/
fisttp, fprem/fprem1, frndint, 80-bit loads and stores (fld/fstp tbyte),
and the SSE estimates rcpps/rcpss/rsqrtps/rsqrtss (their result differs
between CPU vendors). Prints addresses, mnemonics and operands of the
instruction itself only, never code bytes (rules.md #9).

Linear sweep: a hit can be data decoded as code. Each hit is marked
"aligned" when a linear decode from the 16-byte-aligned function start
estimate before it (the first address after padding: int3, nop or ret)
lands on it; the hook marks the ones it sees executed (docs/game/x87.md).
The enclosing function is that estimate, or a name from analysis/exe/.
"""
from __future__ import annotations

import argparse
import collections
import os
import sys
import tomllib

try:
    import capstone
    import pefile
    from capstone import x86
except ImportError:
    sys.exit("needs the project venv: extern/venv/bin/python study/tools/x87_inventory.py")

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TRANSC = {"fsin", "fcos", "fsincos", "fptan", "fpatan", "fyl2x", "fyl2xp1", "f2xm1", "fscale"}
CTRL = {"fldcw", "fnstcw", "fstcw"}
INTCONV = {"fist", "fistp", "fisttp"}
OTHER = {"fprem", "fprem1", "frndint"}
SSE_EST = {"rcpps", "rcpss", "rsqrtps", "rsqrtss"}
TBYTE = {"fld", "fstp"}          # only with a 10-byte memory operand
SKIP = {"MUSASHI/dinput.dll"}    # the test hook, not the game


def group(m: str) -> str | None:
    if m in TRANSC:
        return "transcendental"
    if m in CTRL:
        return "control"
    if m in INTCONV:
        return "int-conversion"
    if m in OTHER:
        return "other"
    if m in SSE_EST:
        return "sse-estimate"
    return None


def func_start(img: bytes, base: int, addr: int, lo: int) -> int:
    a = addr & ~0xF
    while a > lo:
        prev = img[a - base - 1]
        if prev in (0xCC, 0x90, 0xC3) and img[a - base] not in (0xCC, 0x90):
            return a
        a -= 0x10
    return lo


def symbols() -> dict[int, str]:
    p = os.path.join(ROOT, "analysis", "exe", "symbols.toml")
    try:
        return {s["addr"]: s["name"] for s in tomllib.load(open(p, "rb"))["symbol"] if s["kind"] == "function"}
    except OSError:
        return {}


def scan(path: str, rel: str, syms: dict[int, str]) -> list[dict]:
    pe = pefile.PE(path, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    img = pe.get_memory_mapped_image()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    md.skipdata = True
    hits = []
    for s in pe.sections:
        if not s.Characteristics & 0x20000000:      # IMAGE_SCN_MEM_EXECUTE
            continue
        lo = base + s.VirtualAddress
        data = img[s.VirtualAddress:s.VirtualAddress + s.Misc_VirtualSize]
        for i in md.disasm(data, lo):
            if not i.id:
                continue
            g = group(i.mnemonic)
            if g is None and i.mnemonic in TBYTE and i.operands and i.operands[0].type == x86.X86_OP_MEM \
                    and i.operands[0].size == 10:
                g = "80-bit"
            if g is None:
                continue
            h = {"module": rel, "addr": i.address, "mnemonic": i.mnemonic, "group": g,
                 "_text": f"{i.mnemonic} {i.op_str}".strip()}
            if g == "sse-estimate":
                # what the hook needs (fpsse): destination register, source register or base+disp
                ops = i.op_str.replace(" ", "").split(",", 1)
                src = ops[1].split("[", 1)[1].rstrip("]") if "[" in ops[1] else ops[1]
                h["sse_dst"], h["sse_src"] = ops[0], "none" if src.startswith("0x") else src
            if i.mnemonic == "fldcw":
                op = i.operands[0]
                if op.mem.base == 0 and op.mem.index == 0 and lo - s.VirtualAddress <= op.mem.disp - base < len(img):
                    off = op.mem.disp - base
                    h["value"] = f"{img[off] | img[off + 1] << 8:#06x}"
                else:
                    h["value"] = "computed"
            fs = func_start(img, base, i.address, lo)
            h["function"] = syms.get(fs, f"{fs:#x}?") if rel == "SEGA RALLY 2.exe" else f"{fs:#x}?"
            # aligned: a linear decode from the estimate reaches this address
            at = fs
            for j in md.disasm(img[fs - base:i.address - base + 16], fs):
                if j.address >= i.address:
                    at = j.address
                    break
            h["aligned"] = at == i.address
            hits.append(h)
    return hits


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("game", nargs="?", default=os.path.join(ROOT, "games", "Raw_Comparison"))
    ap.add_argument("--toml", help="write the inventory (addresses only) to this file")
    args = ap.parse_args()
    syms = symbols()
    files = []
    for d, _, fs in os.walk(args.game):
        if ".pristine" in d:
            continue
        for f in fs:
            if f.lower().endswith((".dll", ".exe")):
                rel = os.path.relpath(os.path.join(d, f), args.game).replace(os.sep, "/")
                if rel not in SKIP:
                    files.append(rel)
    allhits = []
    for rel in sorted(files):
        allhits += scan(os.path.join(args.game, rel), rel, syms)
    by_mod = collections.defaultdict(collections.Counter)
    for h in allhits:
        by_mod[h["module"]][h["group"]] += 1
    print(f"{len(files)} modules scanned (patched files)")
    for mod in sorted(by_mod):
        print(f"  {mod:26} " + ", ".join(f"{g} {n}" for g, n in sorted(by_mod[mod].items())))
    print()
    for h in allhits:
        if h["group"] in ("transcendental", "sse-estimate", "80-bit", "other") or h["mnemonic"] == "fldcw":
            print(f"  {h['module']:26} {h['addr']:#010x}  {h['_text']:34} {h['group']:15} "
                  f"fn {h['function']:12} {'aligned' if h['aligned'] else 'NOT aligned'}"
                  + (f"  value {h['value']}" if "value" in h else ""))
    if args.toml:
        with open(args.toml, "w") as f:
            f.write("# Generated by study/tools/x87_inventory.py on the patched files of\n"
                    "# games/Raw_Comparison. Addresses and mnemonics only, no operands except\n"
                    "# the register names fpsse needs (rules.md #9). 'aligned' is a weak check:\n"
                    "# the 14 fisttp of the exe (SSE3, absent on a Pentium III) pass it.\n")
            for h in allhits:
                f.write("\n[[site]]\n")
                for k in ("module", "addr", "mnemonic", "group", "function", "aligned", "value", "sse_dst", "sse_src"):
                    if k in h:
                        v = h[k]
                        f.write(f"{k} = {v:#x}\n" if k == "addr" else
                                f"{k} = {'true' if v else 'false'}\n" if isinstance(v, bool) else
                                f'{k} = "{v}"\n')
    return 0


if __name__ == "__main__":
    sys.exit(main())
