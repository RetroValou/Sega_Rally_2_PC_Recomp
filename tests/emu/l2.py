#!/usr/bin/env python3
"""l2.py — recomp-tests.md level 2: one game function, the original under
Unicorn against the lifted C, from the same captured memory and registers.

    extern/venv/bin/python tests/emu/l2.py original <run>/capture <name> <k>
    extern/venv/bin/python tests/emu/l2.py lifted <run>/capture <name> <k> --entry 0x46b5f0
    extern/venv/bin/python tests/emu/l2.py check <run>/capture     every capture of the folder

Captures come from the hook's `capture <name> <addr> <N>` directive (trace
format v8, tests/oracle/hook/sr2hook_capture.c): the CONTEXT at the
function's first instruction, every readable page of the process (stored
once per content), the loaded modules. Game data: they stay in traces/.

`original` maps the pages in Unicorn, loads the registers (general, x87,
SSE, the thread's fs: base) and runs from the entry until the function
returns to the address at [esp]. A fetch outside the game's modules (the
exe and the DLLs of its folder) ends the run: the function calls the
system, it is "not pure" and level 2 does not judge it. The result, as
JSON on stdout: the registers at the return, every byte written (last
value), the instructions executed, or why the run stopped.
"""
from __future__ import annotations

import argparse
import ctypes
import json
import struct
import subprocess
import sys
from pathlib import Path

from unicorn import (UC_ARCH_X86, UC_HOOK_CODE, UC_HOOK_MEM_UNMAPPED, UC_HOOK_MEM_WRITE, UC_MODE_32,
                     UC_PROT_ALL, Uc, UcError)
from unicorn import x86_const as X

PAGE = 4096
# CONTEXT (i386, winnt.h): offsets of what level 2 uses
CTX_FLOATSAVE, CTX_EDI, CTX_ESP, CTX_EXT = 0x1c, 0x9c, 0xc4, 0xcc
CTX_SIZE = 0x2cc
GPR = ("edi", "esi", "ebx", "edx", "ecx", "eax", "ebp", "eip", "cs", "eflags", "esp", "ss")
UC_GPR = {"eax": X.UC_X86_REG_EAX, "ecx": X.UC_X86_REG_ECX, "edx": X.UC_X86_REG_EDX, "ebx": X.UC_X86_REG_EBX,
          "esp": X.UC_X86_REG_ESP, "ebp": X.UC_X86_REG_EBP, "esi": X.UC_X86_REG_ESI, "edi": X.UC_X86_REG_EDI}


class Capture:
    """One captured entry: registers, pages, modules"""

    def __init__(self, folder: Path, name: str, k: int):
        raw = (folder / f"{name}_{k}.ctx").read_bytes()
        self.ctx = raw[:CTX_SIZE]
        self.teb, self.step = struct.unpack_from("<II", raw, CTX_SIZE)
        vals = struct.unpack_from("<12I", self.ctx, CTX_EDI)
        self.regs = dict(zip(GPR, vals))
        self.floatsave = self.ctx[CTX_FLOATSAVE:CTX_FLOATSAVE + 112]
        self.fxsave = self.ctx[CTX_EXT:CTX_EXT + 512]
        offsets = {}
        for line in (folder / "pages.idx").read_text().splitlines():
            h, off = line.split()
            offsets[h] = int(off)
        self.pack = folder / "pages.pack"
        self.pages = []                                   # (address, offset in the pack, protection)
        for line in (folder / f"{name}_{k}.map").read_text().splitlines():
            a, h, prot = line.split()
            self.pages.append((int(a, 16), offsets[h], int(prot, 16)))
        self.modules = []
        for line in (folder / f"{name}_{k}.mods").read_text().splitlines():
            base, size, mod = line.split(None, 2)
            self.modules.append((int(base, 16), int(size, 16), mod))

    def game_ranges(self, game_names: set[str]) -> list[tuple[int, int, str]]:
        return [(b, b + s, m) for b, s, m in self.modules if m.lower() in game_names]


def game_module_names(root: Path) -> set[str]:
    game = root / "games" / "Raw_Comparison"
    return {p.name.lower() for p in [*game.glob("*.exe"), *game.glob("*.dll"), *(game / "MUSASHI").glob("*.dll")]
            if p.name.lower() != "dinput.dll"}


# Pages for the machine's own set-up, above anything a 32-bit Windows process
# maps (the capture stops at 0x7fff0000): a GDT whose fs: segment has the
# TEB as base (Unicorn ignores a write of FS_BASE in 32-bit mode), and the
# FXSAVE image with a stub that loads it (Unicorn's x87 register writes do
# not take: `fxrstor` loads the x87 stack, tags, MXCSR and xmm0-7 as the CPU
# saved them).
SETUP, GDT, FX = 0xfff00000, 0xfff01000, 0xfff02000
DATA_SEL, FS_SEL = 1 << 3, 3 << 3                  # GDT entries 1 and 3, RPL 0


def descriptor(base: int, limit: int, access: int, flags: int = 0xC) -> bytes:
    """an x86 segment descriptor"""
    return struct.pack("<HHBBBB", limit & 0xffff, base & 0xffff, (base >> 16) & 0xff, access,
                       ((flags & 0xf) << 4) | ((limit >> 16) & 0xf), (base >> 24) & 0xff)


def setup_machine(uc: Uc, cap: Capture) -> None:
    uc.mem_map(SETUP, 0x3000, UC_PROT_ALL)
    # entry 1: flat 32-bit data (base 0, 4 GB, page granular) for ss, ds, es:
    # with a GDT loaded, Unicorn takes the stack segment from it, and without
    # this one the stack was 16-bit (esp truncated); entry 3: fs: the TEB
    gdt = bytes(8) + descriptor(0, 0xfffff, 0x93, 0xC) + bytes(8) + descriptor(cap.teb, 0xfff, 0x93, 0x4)
    uc.mem_write(GDT, gdt)
    uc.reg_write(X.UC_X86_REG_GDTR, (0, GDT, len(gdt) - 1, 0))
    for seg in (X.UC_X86_REG_SS, X.UC_X86_REG_DS, X.UC_X86_REG_ES):
        uc.reg_write(seg, DATA_SEL)
    uc.reg_write(X.UC_X86_REG_FS, FS_SEL)
    uc.mem_write(FX, cap.fxsave)
    stub = b"\x0f\xae\x0d" + struct.pack("<I", FX)                 # fxrstor [FX]
    uc.mem_write(SETUP, stub)
    uc.emu_start(SETUP, SETUP + len(stub))


ESTIMATES = ("rsqrtps", "rcpps", "rsqrtss", "rcpss")
_est_lib = None


def estimate_sites(module: str) -> list[tuple[int, int, str]]:
    """(address at the preferred base, size, mnemonic) of every SSE estimate in
    the module's catalogued functions (analysis/<module>/functions.txt),
    decoded by capstone; cached in build/emu/"""
    import capstone
    import pefile
    stem = "exe" if module.lower().endswith(".exe") else Path(module).stem
    catalog = ROOT / "analysis" / stem / "functions.txt"
    cache = ROOT / "build" / "emu" / f"estimates_{stem}.json"
    if not catalog.exists():
        return []
    if cache.exists() and cache.stat().st_mtime >= catalog.stat().st_mtime:
        return [tuple(x) for x in json.loads(cache.read_text())]
    path = next(p for p in [ROOT / "games" / "Raw_Comparison" / module, ROOT / "games" / "Raw_Comparison" / "MUSASHI" / module]
                if p.exists())
    pe = pefile.PE(str(path), fast_load=True)
    base, img = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    sites = []
    for line in catalog.read_text().splitlines():
        if line.startswith("0x"):
            lo, hi = (int(x, 16) for x in line.split()[:2])
            sites += [(i.address, i.size, i.mnemonic) for i in md.disasm(img[lo - base:hi - base + 1], lo)
                      if i.mnemonic in ESTIMATES]
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps(sites))
    return sites


def hook_estimates(uc: Uc, cap: Capture, game: set[str]) -> None:
    """each SSE estimate of the game's code computed by the host CPU
    (build/emu/sse_est.so), as the game and the lifted code compute it"""
    import capstone
    from capstone import x86 as CX
    global _est_lib
    if _est_lib is None:
        so = ROOT / "build" / "emu" / "sse_est.so"
        if not so.exists():
            subprocess.run(["make", "-s", "-C", str(ROOT / "tests" / "emu"), str(so)], check=True)
        _est_lib = ctypes.CDLL(str(so))
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    reg_ids = {CX.X86_REG_EAX: X.UC_X86_REG_EAX, CX.X86_REG_ECX: X.UC_X86_REG_ECX, CX.X86_REG_EDX: X.UC_X86_REG_EDX,
               CX.X86_REG_EBX: X.UC_X86_REG_EBX, CX.X86_REG_ESP: X.UC_X86_REG_ESP, CX.X86_REG_EBP: X.UC_X86_REG_EBP,
               CX.X86_REG_ESI: X.UC_X86_REG_ESI, CX.X86_REG_EDI: X.UC_X86_REG_EDI}

    def xmm_of(capstone_reg: int) -> int:
        return getattr(X, f"UC_X86_REG_{md.reg_name(capstone_reg).upper()}")

    def on_estimate(uc, addr, size, _):
        ins = next(md.disasm(bytes(uc.mem_read(addr, size)), addr))
        dst, src = ins.operands
        if src.type == CX.X86_OP_REG:
            s = uc.reg_read(xmm_of(src.reg)).to_bytes(16, "little")
        else:
            m = src.mem
            ea = m.disp + (uc.reg_read(reg_ids[m.base]) if m.base else 0) + \
                (uc.reg_read(reg_ids[m.index]) * m.scale if m.index else 0)
            s = bytes(uc.mem_read(ea & 0xffffffff, 16 if ins.mnemonic.endswith("ps") else 4)).ljust(16, b"\0")
        d = uc.reg_read(xmm_of(dst.reg)).to_bytes(16, "little")
        fin, fdst, fout = (ctypes.c_float * 4).from_buffer_copy(s), (ctypes.c_float * 4).from_buffer_copy(d), (ctypes.c_float * 4)()
        if ins.mnemonic.endswith("ps"):
            getattr(_est_lib, f"est_{ins.mnemonic}")(fin, fout)
        else:
            getattr(_est_lib, f"est_{ins.mnemonic}")(fdst, fin, fout)
        uc.reg_write(xmm_of(dst.reg), int.from_bytes(bytes(fout), "little"))
        uc.reg_write(X.UC_X86_REG_EIP, addr + size)

    for base, size, mod in cap.modules:
        if mod.lower() not in game:
            continue
        path = next((p for p in [ROOT / "games" / "Raw_Comparison" / mod, ROOT / "games" / "Raw_Comparison" / "MUSASHI" / mod]
                     if p.exists()), None)
        if path is None:
            continue
        import pefile
        preferred = pefile.PE(str(path), fast_load=True).OPTIONAL_HEADER.ImageBase
        for a, n, _m in estimate_sites(path.name):
            at = a - preferred + base
            uc.hook_add(UC_HOOK_CODE, on_estimate, begin=at, end=at)


def run_original(cap: Capture, entry: int, game: set[str], limit: int = 50_000_000) -> dict:
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    # contiguous pages as one region: Unicorn slows down badly with
    # thousands of separate mappings (more than 5 min for 14 000 pages)
    with open(cap.pack, "rb") as pack:
        start, chunks = None, []
        for addr, off, _prot in sorted(cap.pages) + [(None, None, None)]:
            if start is not None and addr != start + PAGE * len(chunks):
                uc.mem_map(start, PAGE * len(chunks), UC_PROT_ALL)
                uc.mem_write(start, b"".join(chunks))
                start, chunks = None, []
            if addr is None:
                break
            if start is None:
                start = addr
            pack.seek(off)
            chunks.append(pack.read(PAGE))
    setup_machine(uc, cap)
    for name, reg in UC_GPR.items():
        uc.reg_write(reg, cap.regs[name])
    uc.reg_write(X.UC_X86_REG_EFLAGS, cap.regs["eflags"])

    hook_estimates(uc, cap, game)
    ranges = cap.game_ranges(game)
    ret = struct.unpack("<I", uc.mem_read(cap.regs["esp"], 4))[0]
    written: dict[int, int] = {}
    state = {"count": 0, "stop": None}

    def on_code(uc, addr, size, _):
        state["count"] += 1
        if not any(lo <= addr < hi for lo, hi, _m in ranges):
            mod = next((m for b, s, m in cap.modules if b <= addr < b + s), "?")
            state["stop"] = f"not pure: a call into {mod} at 0x{addr:08x}"
            uc.emu_stop()

    def on_write(uc, _access, addr, size, value, _):
        for i in range(size):
            written[addr + i] = (value >> (8 * i)) & 0xff

    def on_unmapped(uc, _access, addr, _size, _value, _):
        state["stop"] = f"unmapped memory at 0x{addr:08x}"
        return False

    uc.hook_add(UC_HOOK_CODE, on_code)
    uc.hook_add(UC_HOOK_MEM_WRITE, on_write)
    uc.hook_add(UC_HOOK_MEM_UNMAPPED, on_unmapped)
    try:
        uc.emu_start(entry, ret, count=limit)
    except UcError as e:
        state["stop"] = state["stop"] or f"unicorn: {e}"
    pc = uc.reg_read(X.UC_X86_REG_EIP)
    if state["stop"] is None and pc != ret:
        state["stop"] = f"instruction limit ({limit}) at 0x{pc:08x}"
    out = {"entry": f"0x{entry:08x}", "return_to": f"0x{ret:08x}", "step": cap.step,
           "instructions": state["count"], "stop": state["stop"],
           "regs": {n: f"0x{uc.reg_read(r):08x}" for n, r in UC_GPR.items()}}
    tags = uc.reg_read(X.UC_X86_REG_FPTAG)
    out["fpu_depth"] = sum(((tags >> (2 * i)) & 3) != 3 for i in range(8))
    # the bytes whose final value differs from the capture: what the lifted
    # side can see too (a write of the value already there changes nothing)
    changed = {a: v for a, v in written.items() if uc_orig(cap, a) != v}
    out["changed"] = ranges_of(changed)
    return out


_page_cache: dict[int, bytes] = {}             # pack offset -> content (a content, not an address:
                                                # the same address holds other bytes in another capture)


def uc_orig(cap: Capture, addr: int) -> int:
    """the captured byte at addr (before the run)"""
    base = addr & ~(PAGE - 1)
    if not hasattr(cap, "offset_of"):
        cap.offset_of = {a: o for a, o, _p in cap.pages}
    off = cap.offset_of.get(base)
    if off is None:
        return -1
    if off not in _page_cache:
        with open(cap.pack, "rb") as f:
            f.seek(off)
            _page_cache[off] = f.read(PAGE)
    return _page_cache[off][addr - base]


def ranges_of(written: dict[int, int]) -> list[list]:
    """the written bytes as [address, hex bytes] runs"""
    runs, cur = [], None
    for a in sorted(written):
        if cur and a == cur[0] + len(cur[1]):
            cur[1].append(written[a])
        else:
            cur = [a, [written[a]]]
            runs.append(cur)
    return [[f"0x{a:08x}", bytes(v).hex()] for a, v in runs]


ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / "build" / "emu" / "exe" / "l2host"
LEVEL2 = ROOT / "generated" / "report" / "level2.txt"


def run_lifted(folder: Path, name: str, k: int, entry: int) -> dict:
    """the lifted function under tests/emu/l2host (make -C tests/emu builds it)"""
    if not HOST.exists():
        subprocess.run(["make", "-s", "-j8", "-C", str(ROOT / "tests" / "emu")], check=True)
    r = subprocess.run([str(HOST), str(folder), name, str(k), f"0x{entry:08x}"], capture_output=True, text=True)
    if r.returncode:
        return {"stop": f"l2host failed: {r.stderr.strip()[-200:]}"}
    return json.loads(r.stdout)


def bytes_of(changed: list) -> dict[int, int]:
    out = {}
    for addr, hexbytes in changed:
        for i, v in enumerate(bytes.fromhex(hexbytes)):
            out[int(addr, 16) + i] = v
    return out


def differences(a: dict, b: dict, dead: tuple[int, int]) -> list[str]:
    """what the original (a) and the lifted function (b) disagree on. The
    stack below the final esp (dead: [limit, esp)) is left out: callees'
    frames, where the original left real return addresses and the lifted
    code RECOMP_RETADDR (by design)."""
    if a.get("stop") or b.get("stop"):
        return [f"stopped: original {a.get('stop')!r}, lifted {b.get('stop')!r}"]
    out = [f"{r}: original {a['regs'][r]}, lifted {b['regs'][r]}" for r in a["regs"] if a["regs"][r] != b["regs"].get(r)]
    if a.get("fpu_depth") != b.get("fpu_depth"):
        out.append(f"x87 depth: original {a.get('fpu_depth')}, lifted {b.get('fpu_depth')}")
    ca, cb = bytes_of(a["changed"]), bytes_of(b["changed"])
    bad = sorted(x for x in set(ca) | set(cb) if ca.get(x) != cb.get(x) and not dead[0] <= x < dead[1])
    run = []
    for x in bad + [None]:
        if run and (x is None or x != run[-1] + 1):
            lo = run[0]
            out.append(f"memory 0x{lo:08x}+{len(run)}: original "
                       f"{''.join(f'{ca[i]:02x}' if i in ca else '..' for i in run)}, lifted "
                       f"{''.join(f'{cb[i]:02x}' if i in cb else '..' for i in run)}")
            run = []
        if x is not None:
            run.append(x)
    return out


def check(folder: Path) -> int:
    """every capture of the folder, both sides; level2.txt gets the functions
    whose every capture agrees"""
    game = game_module_names(ROOT)
    entries = {}                                          # name -> entry address
    for ctx in sorted(folder.glob("*.ctx")):
        name, k = ctx.stem.rsplit("_", 1)
        entries.setdefault(name, []).append(int(k))
    passed, results = set(), {}
    for name, ks in sorted(entries.items()):
        verdicts = []
        for k in sorted(ks):
            cap = Capture(folder, name, k)
            entry = cap.regs["eip"]
            a, b = run_original(cap, entry, game), run_lifted(folder, name, k, entry)
            limit = struct.unpack("<I", bytes(uc_orig(cap, cap.teb + 8 + i) for i in range(4)))[0]  # TEB StackLimit
            final_esp = int(a["regs"]["esp"], 16) if a.get("regs") else cap.regs["esp"]
            diff = differences(a, b, (limit, final_esp))
            pure = not (a.get("stop") or "").startswith("not pure")
            verdict = "pass" if not diff else "not pure" if not pure else "FAIL"
            verdicts.append(verdict)
            print(f"[l2] {name} #{k} (0x{entry:08x}, step {cap.step}, {a.get('instructions')} instructions): {verdict}")
            for d in diff[:6]:
                print(f"       {d}")
        results[name] = verdicts
        if verdicts and all(v == "pass" for v in verdicts):
            passed.add(f"0x{Capture(folder, name, min(ks)).regs['eip']:08x}")
    if passed:
        have = set(LEVEL2.read_text().split()) if LEVEL2.exists() else set()
        LEVEL2.parent.mkdir(parents=True, exist_ok=True)
        LEVEL2.write_text("".join(f"{a}\n" for a in sorted(have | passed, key=lambda a: int(a, 16))))
    fails = sum(v.count("FAIL") for v in results.values())
    print(f"[l2] {len(results)} functions: {len(passed)} pass, "
          f"{sum(1 for v in results.values() if 'FAIL' in v)} fail, "
          f"{sum(1 for v in results.values() if 'not pure' in v and 'FAIL' not in v)} not pure")
    return 1 if fails else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    o = sub.add_parser("original", help="the original function under Unicorn")
    o.add_argument("capture", type=Path, help="<run>/capture")
    o.add_argument("name")
    o.add_argument("k", type=int)
    o.add_argument("--entry", type=lambda s: int(s, 0), help="entry address (default: the context's eip)")
    li = sub.add_parser("lifted", help="the lifted function under tests/emu/l2host")
    li.add_argument("capture", type=Path)
    li.add_argument("name")
    li.add_argument("k", type=int)
    li.add_argument("--entry", type=lambda s: int(s, 0))
    c = sub.add_parser("check", help="both sides on every capture of a folder")
    c.add_argument("capture", type=Path)
    args = ap.parse_args()
    if args.cmd == "check":
        return check(args.capture)
    cap = Capture(args.capture, args.name, args.k)
    entry = args.entry if args.entry is not None else cap.regs["eip"]
    res = (run_original(cap, entry, game_module_names(ROOT)) if args.cmd == "original"
           else run_lifted(args.capture, args.name, args.k, entry))
    json.dump(res, sys.stdout, indent=1)
    print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
