#!/usr/bin/env python3
"""l2.py — recomp-tests.md level 2: one game function, the original under
Unicorn against the lifted C, from the same captured memory and registers.

    extern/venv/bin/python tests/emu/l2.py original <run>/capture <name> <k>
    extern/venv/bin/python tests/emu/l2.py lifted <run>/capture <name> <k> --entry 0x46b5f0
    extern/venv/bin/python tests/emu/l2.py check <run>/capture     every capture of the folder

Captures come from the hook (trace format v8, tests/oracle/hook/
sr2hook_capture.c): `capture <name> <addr> <N>` (a counter's first N
entries) or `capture @<list>` (each listed function's first entry; exe
addresses, and `<Module.dll> 0x<preferred>` lines for DLL functions): the
CONTEXT at the function's first instruction, every readable page of the
process (stored once per content, each map a delta on the previous
capture: order.txt), the loaded modules. Game data: they stay in traces/.

`original`: the pages in Unicorn, the registers (general; x87, SSE and
MXCSR by an fxrstor stub; fs: through a GDT), the SSE estimates computed
by the host CPU; it runs until the function returns (the return address
with the entry's stack popped). A fetch outside the game's modules ends
the run: the function calls the system, it is "not pure".
`lifted`: tests/emu/l2host, every module's lift natively (x86-64 Linux).
`check`: both on every capture of a folder, in parallel; verdicts pass,
pass (known: fnstsw) (a documented difference, narrowly checked), not
pure, FAIL, capture broken; passing functions go to
generated/report/[<module>/]level2.txt (tests/report/progress.py).
`L2_FAULT=1` in the environment adds 1 to the lifted side's eax: every
pure function must then fail.
"""
from __future__ import annotations

import argparse
import ctypes
import tempfile
import json
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

from unicorn import (UC_ARCH_X86, UC_HOOK_CODE, UC_HOOK_MEM_UNMAPPED, UC_HOOK_MEM_WRITE, UC_MODE_32,
                     UC_PROT_ALL, Uc, UcError)
from unicorn import x86_const as X

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / "build" / "emu" / "l2host"
LEVEL2 = ROOT / "generated" / "report" / "level2.txt"
PAGE = 4096
# CONTEXT (i386, winnt.h): offsets of what level 2 uses
CTX_EDI, CTX_EXT = 0x9c, 0xcc                  # the registers, the FXSAVE area (x87, MXCSR, xmm)
CTX_SIZE = 0x2cc
GPR = ("edi", "esi", "ebx", "edx", "ecx", "eax", "ebp", "eip", "cs", "eflags", "esp", "ss")
UC_GPR = {"eax": X.UC_X86_REG_EAX, "ecx": X.UC_X86_REG_ECX, "edx": X.UC_X86_REG_EDX, "ebx": X.UC_X86_REG_EBX,
          "esp": X.UC_X86_REG_ESP, "ebp": X.UC_X86_REG_EBP, "esi": X.UC_X86_REG_ESI, "edi": X.UC_X86_REG_EDI}


class Pages:
    """A capture folder's pages: where each content is in the pack, and the
    captures in order (order.txt), each map a delta on the previous one"""

    def __init__(self, folder: Path):
        self.folder, self.pack = folder, folder / "pages.pack"
        self.offsets = {}
        for line in (folder / "pages.idx").read_text().splitlines():
            h, off = line.split()
            self.offsets[h] = int(off)
        order = folder / "order.txt"
        self.order = [(n, int(k)) for n, k in (l.split() for l in order.read_text().splitlines())] if order.exists() \
            else sorted((c.stem.rsplit("_", 1)[0], int(c.stem.rsplit("_", 1)[1])) for c in folder.glob("*.ctx"))

    def maps(self, upto: int | None = None):
        """(name, k, {address: (hash, protection)}) for each capture in order;
        the dict is updated in place from one capture to the next"""
        m: dict[int, tuple[str, int]] = {}
        for i, (name, k) in enumerate(self.order):
            if upto is not None and i > upto:
                return
            for line in (self.folder / f"{name}_{k}.map").read_text().splitlines():
                a, h, prot = line.split()
                if h == "0":
                    m.pop(int(a, 16), None)
                else:
                    m[int(a, 16)] = (h, int(prot, 16))
            yield name, k, m

    def map_of(self, name: str, k: int) -> dict[int, tuple[str, int]]:
        for n, kk, m in self.maps():
            if (n, kk) == (name, k):
                return dict(m)
        raise SystemExit(f"{name} {k}: not a capture of {self.folder}")


class Capture:
    """One captured entry: registers, pages, modules"""

    def __init__(self, folder: Path, name: str, k: int, pages: Pages | None = None,
                 pagemap: dict[int, tuple[str, int]] | None = None):
        raw = (folder / f"{name}_{k}.ctx").read_bytes()
        self.ctx = raw[:CTX_SIZE]
        self.teb, self.step = struct.unpack_from("<II", raw, CTX_SIZE)
        vals = struct.unpack_from("<12I", self.ctx, CTX_EDI)
        self.regs = dict(zip(GPR, vals))
        self.fxsave = self.ctx[CTX_EXT:CTX_EXT + 512]
        pages = pages or Pages(folder)
        pagemap = pagemap if pagemap is not None else pages.map_of(name, k)
        self.pack = pages.pack
        self.hashes = pagemap
        # (address, offset in the pack, protection)
        self.pages = [(a, pages.offsets[h], prot) for a, (h, prot) in sorted(pagemap.items())]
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
    """(address at the preferred base, size, mnemonic) of every SSE estimate
    the module's lift translates (its comments name each instruction):
    exactly the sites the lifted side computes with the host CPU. Read from
    the lift, not the catalog: an estimate in a candidate function (MGameGL
    0x10003aec) is lifted too, and the catalog found 3 of MGameGL's 14.
    Cached in build/emu/."""
    import capstone
    import pefile
    stem = "exe" if module.lower().endswith(".exe") else Path(module).stem
    lift = ROOT / "generated" / "pcrecomp" / ("lift" if stem == "exe" else f"{stem}/lift")
    cache = ROOT / "build" / "emu" / f"estimates_{stem}.json"
    files = sorted(lift.glob("recomp_[0-9]*.c"))
    if not files:
        return []
    if cache.exists() and cache.stat().st_mtime >= max(f.stat().st_mtime for f in files):
        return [tuple(x) for x in json.loads(cache.read_text())]
    pat = re.compile(r"/\* 0x([0-9A-F]{8}): (" + "|".join(ESTIMATES) + r") ")
    addrs = sorted({int(m.group(1), 16) for f in files for m in pat.finditer(f.read_text())})
    path = next(p for p in [ROOT / "games" / "Raw_Comparison" / module, ROOT / "games" / "Raw_Comparison" / "MUSASHI" / module]
                if p.exists())
    pe = pefile.PE(str(path), fast_load=True)
    base, img = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    sites = []
    for a in addrs:
        i = next(md.disasm(img[a - base:a - base + 16], a))
        sites.append((i.address, i.size, i.mnemonic))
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
    # the return: the return address with the entry's stack popped. The
    # address alone is not enough: a callback can come back through the same
    # call site from deeper in the stack (0x417bd0, a virtual method)
    done_esp = cap.regs["esp"] + 4
    state["returned"] = False

    def on_return(uc, addr, size, _):
        if uc.reg_read(X.UC_X86_REG_ESP) >= done_esp:
            state["returned"] = True
            uc.emu_stop()

    uc.hook_add(UC_HOOK_CODE, on_return, begin=ret, end=ret)
    try:
        uc.emu_start(entry, 0, count=limit)
    except UcError as e:
        state["stop"] = state["stop"] or f"unicorn: {e}"
    pc = uc.reg_read(X.UC_X86_REG_EIP)
    if state["stop"] is None and not state["returned"]:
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


_preferred: dict[str, int] = {}


def module_lines(cap: "Capture") -> list[str]:
    """the capture's lifted modules for l2host: .so, base, preferred base, size"""
    import pefile
    mods = {p.stem.lower(): p for p in (ROOT / "build" / "emu" / "mods").glob("*.so")}
    out = []
    for base, size, name in cap.modules:
        stem = "exe" if name.lower().endswith(".exe") else Path(name).stem.lower()
        so = mods.get(stem)
        if so is None:
            continue
        if name not in _preferred:
            path = next((p for p in (ROOT / "games" / "Raw_Comparison" / name,
                                     ROOT / "games" / "Raw_Comparison" / "MUSASHI" / name) if p.exists()), None)
            if path is None:                         # the case on disk may differ from the loaded name
                path = next(p for p in (ROOT / "games" / "Raw_Comparison").rglob("*")
                            if p.name.lower() == name.lower())
            _preferred[name] = pefile.PE(str(path), fast_load=True).OPTIONAL_HEADER.ImageBase
        out.append(f"{so} {base:x} {_preferred[name]:x} {size:x}")
    return out


def run_lifted(cap: "Capture", folder: Path, name: str, k: int, entry: int, mapfile: Path) -> dict:
    """the lifted function under tests/emu/l2host (make -C tests/emu builds
    it and every module), given the capture's whole map and its modules"""
    if not HOST.exists():
        subprocess.run(["make", "-s", "-j8", "-C", str(ROOT / "tests" / "emu")], check=True)
    mapfile.write_text("".join(f"{a:08x} {h} {p:x}\n" for a, (h, p) in sorted(cap.hashes.items())))
    modfile = mapfile.with_suffix(".mods")
    modfile.write_text("\n".join(module_lines(cap)) + "\n")
    r = subprocess.run([str(HOST), str(folder), name, str(k), f"0x{entry:08x}", str(mapfile), str(modfile)],
                       capture_output=True, text=True)
    if r.returncode:
        return {"stop": f"l2host failed: {r.stderr.strip()[-200:]}"}
    return json.loads(r.stdout)


_lift_graphs: dict[str, dict[int, tuple[set[int], bool]]] = {}


def lift_graph(stem: str) -> dict[int, tuple[set[int], bool]]:
    """a module's lift ("exe" or a DLL's name): each function's direct
    callees (preferred addresses), and whether its body stores the x87
    status word in ax (fnstsw/fstsw ax)"""
    if stem not in _lift_graphs:
        head = re.compile(r"^void sub_([0-9A-F]{8})\(void\) \{$", re.M)
        graph = {}
        lift = ROOT / "generated" / "pcrecomp" / ("lift" if stem == "exe" else f"{stem}/lift")
        for f in lift.glob("recomp_[0-9]*.c"):
            text = f.read_text()
            for m in head.finditer(text):
                body = text[m.end():text.find("\n}\n", m.end())]
                callees = {int(x, 16) for x in re.findall(r"\bsub_([0-9A-F]{8})\b", body)}
                graph[int(m.group(1), 16)] = (callees, bool(re.search(r"f(n)?stsw ax", body)))
        _lift_graphs[stem] = graph
    return _lift_graphs[stem]


def module_of(cap: "Capture", entry: int) -> tuple[str, int]:
    """the lift ("exe" or a DLL's folder name under generated/pcrecomp/) and
    the preferred address of an actual address of the capture"""
    for base, size, name in cap.modules:
        if base <= entry < base + size and not name.lower().endswith(".exe"):
            folder = next((d.name for d in (ROOT / "generated" / "pcrecomp").iterdir()
                           if d.name.lower() == Path(name).stem.lower()), Path(name).stem)
            module_lines(cap)                     # fills _preferred
            return folder, entry - base + _preferred.get(name, base)
    return "exe", entry


def stores_status_word(stem: str, entry: int) -> bool:
    """fnstsw ax in the function or in a function it calls directly in its
    module, transitively"""
    graph, seen, todo = lift_graph(stem), set(), [entry]
    while todo:
        f = todo.pop()
        if f in seen or f not in graph:
            continue
        seen.add(f)
        callees, fnstsw = graph[f]
        if fnstsw:
            return True
        todo += callees
    return False


def known_difference(diff: list[str], stem: str, entry: int) -> str | None:
    """A difference documented as harmless (patches/modification_pc_recomp.md):
    only eax, after an `fnstsw ax` in the call tree, where the lifted status
    word holds nothing but C0/C2/C3 (pcrecomp models no TOP, no exception
    flags) and those three equal the original's (the game tests nothing
    else). Anything else in ax, a bit outside C0/C2/C3 on the lifted side
    (an injected eax + 1 is one), is a failure."""
    COND = 0x4500                                   # C3, C2, C0
    if len(diff) == 1 and diff[0].startswith("eax: "):
        a, b = (int(x, 16) for x in re.findall(r"0x([0-9a-f]+)", diff[0]))
        if ((a ^ b) >> 16 == 0 and b & 0xffff & ~COND == 0 and (a ^ b) & COND == 0
                and stores_status_word(stem, entry)):
            return "pass (known: fnstsw)"
    return None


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


def check_chunk(args: tuple[Path, int, int]) -> list[tuple[str, int, int, int, str, list[str], int]]:
    """captures lo..hi-1 of the folder's order: (name, k, entry, step,
    verdict, differences, instructions) each"""
    import tempfile
    folder, lo, hi = args
    game = game_module_names(ROOT)
    pages = Pages(folder)
    # a folder of this process's own for the files handed to l2host: shared
    # names (map_<lo>) let two checks read each other's map (2026-10-26)
    tmpdir = tempfile.TemporaryDirectory(prefix="l2_")
    tmp = Path(tmpdir.name) / "map.txt"
    out = []
    for i, (name, k, m) in enumerate(pages.maps(upto=hi - 1)):
        if i < lo:
            continue
        cap = Capture(folder, name, k, pages, m)
        entry = cap.regs["eip"]
        try:
            a = run_original(cap, entry, game)
        except UcError as e:                # the capture itself is unusable: said, not hidden
            out.append((name, k, entry, cap.step, "capture broken", [f"Unicorn: {e}"], 0))
            continue
        b = run_lifted(cap, folder, name, k, entry, tmp)
        limit = struct.unpack("<I", bytes(uc_orig(cap, cap.teb + 8 + j) for j in range(4)))[0]  # TEB StackLimit
        final_esp = int(a["regs"]["esp"], 16) if a.get("regs") else cap.regs["esp"]
        diff = differences(a, b, (limit, final_esp))
        pure = not (a.get("stop") or "").startswith("not pure")
        verdict = ("pass" if not diff else "not pure" if not pure
                   else known_difference(diff, *module_of(cap, entry)) or "FAIL")
        out.append((name, k, entry, cap.step, verdict, diff, a.get("instructions")))
    tmpdir.cleanup()
    return out


def check(folder: Path, jobs: int) -> int:
    """every capture of the folder, both sides, in parallel; level2.txt gets
    the functions whose every capture agrees"""
    import concurrent.futures
    n = len(Pages(folder).order)
    step = max(1, -(-n // (jobs * 4)))
    chunks = [(folder, lo, min(n, lo + step)) for lo in range(0, n, step)]
    rows = []
    with concurrent.futures.ProcessPoolExecutor(max_workers=jobs) as pool:
        for part in pool.map(check_chunk, chunks):
            rows += part
    # a function: the exe's by its address; a DLL's ("<Module.dll>_<preferred>",
    # capture @list) by its module and preferred address
    by_entry: dict[tuple[str, int], list[str]] = {}
    for name, k, entry, stepno, verdict, diff, count in rows:
        m = re.fullmatch(r"(.+)\.dll_([0-9a-f]{8})", name, re.I)
        key = (Path(m.group(1)).stem, int(m.group(2), 16)) if m else ("exe", entry)
        by_entry.setdefault(key, []).append(verdict)
        if not verdict.startswith("pass") or n <= 30:
            print(f"[l2] {name} #{k} (0x{entry:08x}, step {stepno}, {count} instructions): {verdict}")
            for d in diff[:6]:
                print(f"       {d}")
    passed = {e for e, v in by_entry.items() if all(x.startswith("pass") for x in v)}
    known = {e for e, v in by_entry.items() if any(x.startswith("pass (known") for x in v)}
    failed = {e for e, v in by_entry.items() if "FAIL" in v}
    impure = {e for e, v in by_entry.items() if "not pure" in v and e not in failed}
    broken = {e for e, v in by_entry.items() if "capture broken" in v}
    for module in sorted({mod for mod, _ in passed}):
        # generated/report/level2.txt for the exe, <module>/level2.txt for a DLL
        # (tests/report/progress.py reads them; a DLL's folder as its catalog's)
        folder = next((d.name for d in (ROOT / "analysis").iterdir() if d.name.lower() == module.lower()), module)
        path = LEVEL2 if module == "exe" else LEVEL2.parent / folder / "level2.txt"
        have = set(path.read_text().split()) if path.exists() else set()
        new = {f"0x{a:08x}" for mod, a in passed if mod == module}
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("".join(f"{a}\n" for a in sorted(have | new, key=lambda a: int(a, 16))))
    print(f"[l2] {len(rows)} captures, {len(by_entry)} functions: {len(passed)} pass "
          f"({len(known)} of them with the known fnstsw difference), {len(failed)} fail, "
          f"{len(impure)} not pure, {len(broken)} with a broken capture")
    return 1 if failed or broken else 0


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
    c.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()
    if args.cmd == "check":
        return check(args.capture, args.jobs)
    cap = Capture(args.capture, args.name, args.k)
    entry = args.entry if args.entry is not None else cap.regs["eip"]
    res = (run_original(cap, entry, game_module_names(ROOT)) if args.cmd == "original"
           else run_lifted(cap, args.capture, args.name, args.k, entry,
                           Path(tempfile.mkdtemp(prefix="l2_")) / "map.txt"))
    json.dump(res, sys.stdout, indent=1)
    print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
