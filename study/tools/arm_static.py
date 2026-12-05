#!/usr/bin/env python3
"""arm_static.py — what the PS Vita build's ARM code does in chosen lifted
functions, counted from its objects (no console): a quick check that a
change of the lift (a pcrecomp patch, an option) changed the code as meant,
before a bench on the console (study/tools/vita_bench.py).

    extern/venv/bin/python study/tools/arm_static.py exe:0x478390 MGameGL:0x1000db40
    extern/venv/bin/python study/tools/arm_static.py --hot traces/vita_hot_2026-11-02/hotprobe.txt --top 20
    ... --build build/vita --against build/vita_O1     (the second build's counts and the change)

Columns, per function (the C function sub_<va> of the module's lift):
  insn    ARM instructions          ldst   integer loads and stores
  bl      calls made                vls    VFP loads and stores
  mmove   calls of memmove (the x87 stack shifted, pcrecomp's fp_push / fp_pop)
  st      references to g_st and g_st_i64 (the x87 stack in global memory)
  regs    references to g_eax... and the g_flag_* globals (registers written
          back around calls and returns)
  icall   references to g_icall_* (the indirect-call trace ring, every RECOMP_ICALL)
  f64 f32 VFP arithmetic in double and in single precision
A count is static: a loop's body counts once. The weight of a function is the
hot probe's (--hot: its own samples). Objects: <build>/obj/lift/ (the exe) and
<build>/obj/mods/<module>/ (each DLL), disassembled with VitaSDK's objdump.
"""
from __future__ import annotations

import argparse
import collections
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).parent))
VITASDK = Path(os.environ.get("VITASDK", "/usr/local/vitasdk"))
OBJDUMP = VITASDK / "bin" / "arm-vita-eabi-objdump"
COLS = ("insn", "bl", "mmove", "st", "regs", "icall", "ldst", "vls", "f64", "f32")

HEAD = re.compile(r"^[0-9a-f]+ <(sub_[0-9A-Fa-f]{8})>:$")
INSN = re.compile(r"^\s+[0-9a-f]+:\s+(\S+)\s*(.*)$")
RELOC = re.compile(r"^\s+[0-9a-f]+: R_ARM_\S+\s+(\S+)$")
REGS = re.compile(r"^g_(e[a-ds][xip]|e[sd]i|flag_\w+)$")


def objects(build: Path, module: str) -> list[Path]:
    d = build / "obj" / ("lift" if module == "exe" else f"mods/{module}")
    return sorted(d.glob("recomp_*.o"))


_cache: dict[Path, dict[str, collections.Counter]] = {}


def count_object(obj: Path) -> dict[str, collections.Counter]:
    """every sub_ function of the object -> its counts"""
    if obj in _cache:
        return _cache[obj]
    out = subprocess.run([str(OBJDUMP), "-dr", "--no-show-raw-insn", str(obj)], capture_output=True,
                         text=True, check=True).stdout
    funcs: dict[str, collections.Counter] = {}
    cur = None
    for line in out.splitlines():
        m = HEAD.match(line)
        if m:
            cur = funcs.setdefault(m.group(1).lower(), collections.Counter())
            continue
        if cur is None:
            continue
        m = RELOC.match(line)
        if m:
            sym = m.group(1)
            if sym == "memmove":
                cur["mmove"] += 1
            elif sym in ("g_st", "g_st_i64"):
                cur["st"] += 1
            elif sym.startswith("g_icall_"):
                cur["icall"] += 1
            elif REGS.match(sym):
                cur["regs"] += 1
            continue
        m = INSN.match(line)
        if not m:
            continue
        op = m.group(1).split(".")[0]
        cur["insn"] += 1
        if op in ("bl", "blx"):
            cur["bl"] += 1
        elif re.match(r"^(ldr|str|ldm|stm|push|pop)", op):
            cur["ldst"] += 1
        elif re.match(r"^(vldr|vstr|vldm|vstm|vpush|vpop|vld1|vst1)", op):
            cur["vls"] += 1
        elif re.match(r"^v(add|sub|mul|div|sqrt|neg|abs|cmp|cvt|mla|mls|nmul)", op):
            cur["f64" if ".f64" in m.group(1) else "f32"] += 1
    _cache[obj] = funcs
    return funcs


def counts(build: Path, module: str, va: int) -> collections.Counter | None:
    name = f"sub_{va:08x}"
    for obj in objects(build, module):
        f = count_object(obj)
        if name in f:
            return f[name]
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("funcs", nargs="*", help="module:0xVA (exe:0x478390, MGameGL:0x1000db40)")
    ap.add_argument("--hot", type=Path, help="a hotprobe.txt: its hottest functions by own samples")
    ap.add_argument("--windows", help="the hotprobe windows to sum (N-M)")
    ap.add_argument("--top", type=int, default=20)
    ap.add_argument("--build", type=Path, default=ROOT / "build" / "vita")
    ap.add_argument("--against", type=Path, help="a second build: its counts and the change")
    args = ap.parse_args()
    if not OBJDUMP.exists():
        sys.exit(f"no {OBJDUMP} ($VITASDK)")

    todo: list[tuple[str, int, float]] = []
    for f in args.funcs:
        mod, _, va = f.partition(":")
        todo.append((mod, int(va, 16), 0.0))
    if args.hot:
        from hot_report import read_hot
        per, _, tot = read_hot(args.hot, args.windows)
        busy = max(1, tot["samples"] - tot["idle"])
        for (mod, va), (own, _, _) in sorted(per.items(), key=lambda kv: -kv[1][0])[:args.top]:
            todo.append((mod, va, 100.0 * own / busy))

    builds = [args.build] + ([args.against] if args.against else [])
    print(f"build {args.build}" + (f"   against {args.against} (shown: B, then B - A)" if args.against else ""))
    print(f"{'function':<22}{'own %':>7} " + "".join(f"{c:>7}" for c in COLS))
    total = [collections.Counter() for _ in builds]
    for mod, va, pct in todo:
        cs = [counts(b, mod, va) for b in builds]
        label = f"{mod}:0x{va:08x}"
        if cs[0] is None:
            print(f"{label:<22}{pct:>7.2f}  not in {args.build}'s objects (not lifted, or another module)")
            continue
        for t, c in zip(total, cs):
            if c:
                t.update(c)
        print(f"{label:<22}{pct:>7.2f} " + "".join(f"{cs[0][c]:>7}" for c in COLS))
        if args.against:
            if cs[1] is None:
                print(f"{'':<30}not in {args.against}")
            else:
                print(f"{'  B':<22}{'':>7} " + "".join(f"{cs[1][c]:>7}" for c in COLS))
                print(f"{'  B - A':<22}{'':>7} " + "".join(f"{cs[1][c] - cs[0][c]:>+7}" for c in COLS))
    print(f"{'total':<22}{'':>7} " + "".join(f"{total[0][c]:>7}" for c in COLS))
    if args.against:
        print(f"{'total B':<22}{'':>7} " + "".join(f"{total[1][c]:>7}" for c in COLS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
