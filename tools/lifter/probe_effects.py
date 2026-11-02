#!/usr/bin/env python3
"""probe_effects.py — a copy of the lift whose every guest access is noted, for
the effects probe (platform/common/hotprobe.h, SR2FX).

    tools/lifter/probe_effects.py generated/pcrecomp build/linux_fx/gen

MEMn(x) is an lvalue, so the host cannot tell a read from a write: this tells
them apart from the text. The address of each access gets wrapped, nothing
else changes: `MEM32(a) = MEM32(b)` becomes
`MEM32(sr2fx_nw(a, 4)) = MEM32(sr2fx_nr(b, 4))`. The copy is a build product
(rules.md: generated code is never hand-edited; this writes a new one). An
access in a form this does not know stops the script rather than go unseen.
The stack's push and pop are macros (PUSH32...) and stay unnoted: the probe
only needs what leaves a frame, and those never do.
"""
from __future__ import annotations

import re
import shutil
import sys
from pathlib import Path

MEM_SIZE = {"8": 1, "16": 2, "32": 4, "64": 8, "F": 4, "D": 8}
TOKEN = re.compile(r"\b(MEM(?:8|16|32|64|F|D)|ADDR|MEMSET32|MEMSET16|memset|xmm_ld|xmm_st|recomp_rep_movs)\(")
ASSIGN = re.compile(r"\s*(=(?!=)|\+=|-=|\*=|/=|%=|&=|\|=|\^=|<<=|>>=|\+\+|--)")
SET_SUB = re.compile(r"\b(?:SET_LO8|SET_HI8|SET_LO16)\(\s*$")
POP_DEST = re.compile(r"\bPOP(?:32|16)\(\s*[^,()]*,\s*$")
ADDR_PREFIX = re.compile(r"(\*\((float|double)\*\)|\(\s*(const )?uint8_t\*\))\s*$")


def close_paren(s: str, i: int) -> int:
    """the index after the parenthesis matching the one opened just before i"""
    depth = 1
    while depth:
        c = s[i]
        depth += (c == "(") - (c == ")")
        i += 1
    return i


def split_args(s: str) -> list[str]:
    args, depth, cur = [], 0, ""
    for c in s:
        if c == "," and not depth:
            args.append(cur)
            cur = ""
            continue
        depth += (c == "(") - (c == ")")
        cur += c
    return args + [cur]


class Unknown(Exception):
    pass


def rewrite(s: str, stats: dict) -> str:
    out, pos = [], 0
    while True:
        m = TOKEN.search(s, pos)
        if not m:
            out.append(s[pos:])
            return "".join(out)
        name = m.group(1)
        out.append(s[pos:m.start()])
        end = close_paren(s, m.end())
        inner = s[m.end():end - 1]
        before = s[max(0, m.start() - 80):m.start()]
        after = ASSIGN.match(s, end)
        if name.startswith("MEM") and name in ("MEM8", "MEM16", "MEM32", "MEM64", "MEMF", "MEMD"):
            n = MEM_SIZE[name[3:]]
            is_write = bool(after) or SET_SUB.search(before) or POP_DEST.search(before)
            compound = (after and after.group(1) != "=") or SET_SUB.search(before)
            fn = "sr2fx_nrw" if compound else "sr2fx_nw" if is_write else "sr2fx_nr"
            stats[fn] = stats.get(fn, 0) + 1
            out.append(f"{name}({fn}({rewrite(inner, stats)}, {n}))")
        elif name == "ADDR":
            p = ADDR_PREFIX.search(before)
            if not p:
                raise Unknown(f"ADDR in an unknown form: ...{before[-40:]}ADDR({inner})")
            if p.group(2):                     # *(float*)ADDR(x), read or written
                n = 4 if p.group(2) == "float" else 8
                fn = ("sr2fx_nrw" if after.group(1) != "=" else "sr2fx_nw") if after else "sr2fx_nr"
            else:                              # fp_st80 / fp_ld80: the x87's 10 bytes
                n, fn = 10, "sr2fx_nr" if p.group(3) else "sr2fx_nw"
            stats[fn] = stats.get(fn, 0) + 1
            out.append(f"ADDR({fn}({rewrite(inner, stats)}, {n}))")
        elif name in ("MEMSET32", "MEMSET16", "memset"):
            dst, val, count = split_args(inner)
            d = re.fullmatch(r"\s*\(void\*\)ADDR\((.*)\)\s*", dst, re.S)
            if not d:
                raise Unknown(f"{name} in an unknown form: {inner}")
            size = {"MEMSET32": 4, "MEMSET16": 2, "memset": 1}[name]
            count = rewrite(count, stats)
            stats["range"] = stats.get("range", 0) + 1
            out.append(f"{name}((void*)ADDR(sr2fx_nw({rewrite(d.group(1), stats)}, ({count}) * {size}u)),{rewrite(val, stats)},{count})")
        elif name == "xmm_ld":
            stats["sr2fx_nr"] = stats.get("sr2fx_nr", 0) + 1
            out.append(f"xmm_ld(sr2fx_nr({rewrite(inner, stats)}, 16))")
        elif name == "xmm_st":
            a, v = split_args(inner)
            stats["sr2fx_nw"] = stats.get("sr2fx_nw", 0) + 1
            out.append(f"xmm_st(sr2fx_nw({rewrite(a, stats)}, 16),{rewrite(v, stats)})")
        else:                                  # recomp_rep_movs
            stats["range"] = stats.get("range", 0) + 1
            out.append(f"sr2fx_rep_movs({rewrite(inner, stats)})")
        pos = end


COMMENT = re.compile(r"(/\*.*?\*/)", re.S)


def rewrite_file(text: str, stats: dict) -> str:
    return "".join(p if i % 2 else rewrite(p, stats) for i, p in enumerate(COMMENT.split(text)))


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    stats: dict = {}
    n = 0
    for lift in [src / "lift"] + sorted(src.glob("*/lift")):
        target = dst / lift.relative_to(src)
        target.mkdir(parents=True, exist_ok=True)
        for f in lift.iterdir():
            if f.is_dir():
                continue
            out = target / f.name
            if f.suffix == ".c" and f.name.startswith("recomp_"):
                text = f.read_text(errors="replace")
                try:
                    new = rewrite_file(text, stats)
                except Unknown as e:
                    print(f"{f}: {e}", file=sys.stderr)
                    return 1
                if not out.exists() or out.read_text(errors="replace") != new:
                    out.write_text(new)
                n += 1
            elif not out.exists() or out.read_bytes() != f.read_bytes():
                shutil.copy2(f, out)
    print(f"[probe_effects] {n} files; accesses wrapped: {stats}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
