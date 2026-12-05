#!/usr/bin/env python3
"""jumptables.py — the exe's jump tables as pcrecomp lifted them, checked
against the exe's bytes (TODO M2a: jump tables with bounds, level 0 check).

    extern/venv/bin/python study/tools/jumptables.py      -> analysis/exe/jumptables.txt

Read from the lift (tools/lifter/lift.py): each `jmp dword ptr [reg*4 + T]`
becomes `switch (_jt)` with one `case` per target pcrecomp found; its bound
is the `cmp reg, N` / `ja` the compiler put before it (N + 1 entries). For
every table the N + 1 dwords at T are read from the patched exe and must
each be a `case` of that switch and lie inside the function: a target the
lift lacks would go to the switch's default, a jump through dispatch, i.e.
real code (or nothing, natively). MSVC's two-level switches load the index
from a byte table first (`mov dl, byte ptr [ecx + B]`): the bound is then
the byte table's, and the dword table has max(bytes) + 1 entries. A switch
lifted twice (two catalog functions sharing the code) is listed once.
Writes addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIFT = ROOT / "generated" / "pcrecomp" / "lift"
OUT = ROOT / "analysis" / "exe" / "jumptables.txt"
sys.path.insert(0, str(ROOT / "scripts"))
from patch_game import EXE  # noqa: E402
import pefile  # noqa: E402

HEAD = re.compile(r"^void sub_([0-9A-F]{8})\(void\) \{$")
JMP = re.compile(r"_jt = MEM32\((\w+) \* 4 \+ 0x([0-9A-F]+)\); /\* 0x([0-9A-F]+): jmp")
CASE = re.compile(r"^\s*case 0x([0-9A-F]+)u:")
CMP = re.compile(r"/\* 0x[0-9A-F]+: cmp (\w+), (0x[0-9a-f]+|\d+) \*/")
BYTE = re.compile(r"/\* 0x[0-9A-F]+: (?:mov|movzx) (\w+), byte ptr \[(\w+) \+ (0x[0-9a-f]+)\] \*/")
WIDE = {"al": "eax", "bl": "ebx", "cl": "ecx", "dl": "edx"}
TEXT = (0x401000, 0x4946ca)             # the exe's .text


def main() -> int:
    pe = pefile.PE(str(ROOT / "games" / "Raw_Comparison" / EXE))
    base = pe.OPTIONAL_HEADER.ImageBase
    image = pe.get_memory_mapped_image()
    tables, bad = [], 0
    for f in sorted(LIFT.glob("recomp_[0-9]*.c")):
        func, last_cmp, cur = None, {}, None
        for line in f.read_text().splitlines():
            m = HEAD.match(line)
            if m:
                func, last_cmp, byte_idx = int(m.group(1), 16), {}, {}
                continue
            m = BYTE.search(line)
            if m:                                 # dest register <- byte table [index register]
                byte_idx[WIDE.get(m.group(1), m.group(1))] = (m.group(2), int(m.group(3), 16))
            m = CMP.search(line)
            if m:
                last_cmp[m.group(1)] = int(m.group(2), 0)
            m = JMP.search(line)
            if m:
                reg, table, site = m.group(1), int(m.group(2), 16), int(m.group(3), 16)
                two = byte_idx.get(reg)
                cur = {"func": func, "site": site, "table": table, "cases": set(),
                       "bound": last_cmp.get(two[0] if two else reg), "bytes": two[1] if two else None}
                tables.append(cur)
                continue
            m = CASE.match(line)
            if m and cur is not None:
                cur["cases"].add(int(m.group(1), 16))
            elif cur is not None and "default:" in line:
                cur = None
    lines, seen = [], set()
    for t in tables:
        if t["site"] in seen:                     # the same switch lifted in two functions
            continue
        seen.add(t["site"])
        if t["bytes"] is not None and t["bound"] is not None:
            idx = image[t["bytes"] - base:t["bytes"] - base + t["bound"] + 1]
            n, how = max(idx) + 1, "bytes"
        elif t["bound"] is not None:
            n, how = t["bound"] + 1, "bound"
        else:
            n, how = len(t["cases"]), "cases"
        entries = [struct.unpack_from("<I", image, t["table"] - base + 4 * k)[0] for k in range(n)]
        missing = sorted({e for e in entries if e not in t["cases"]})
        # a missing code address near the function is a target the lift lacks
        # (a gap); a value that is no code (nop padding, the next table's
        # bytes) means the size was overestimated, not the lift
        gaps = [e for e in missing if TEXT[0] <= e < TEXT[1] and abs(e - t["site"]) < 0x2000]
        state = "gap" if gaps else "size?" if missing else "ok"
        bad += state == "gap"
        lines.append(f"0x{t['table']:08x} 0x{t['func']:08x} 0x{t['site']:08x} {n:4d} {how} {state}"
                     + (f" missing {' '.join(f'0x{a:08x}' for a in missing[:6])}" if missing else ""))
    sizes = sum(1 for l in lines if " size? " in l or l.endswith(" size?") or " size? missing" in l)
    OUT.write_text("# The exe's jump tables as pcrecomp lifts them (study/tools/jumptables.py), checked against the\n"
                   "# exe's bytes: every entry a case of the lifted switch.\n"
                   "# table      function   jmp site   entries  size-from  state\n" + "".join(l + "\n" for l in lines))
    print(f"[jumptables] {len(lines)} tables ({len(tables)} lifted switches), "
          f"{sum(1 for l in lines if ' cases ' in l)} without a bound (size from the cases), "
          f"{sum(1 for l in lines if ' bytes ' in l)} two-level; {bad} with a gap (a target the lift lacks), "
          f"{sizes} whose size is overestimated -> {OUT.relative_to(ROOT)}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
