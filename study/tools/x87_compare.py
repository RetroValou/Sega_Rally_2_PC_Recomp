#!/usr/bin/env python3
"""x87_compare.py — Test 2 of docs/game/x87.md: for every recorded execution
of an FP site (tests/oracle/hook, fp_<name>.bin), what ordinary C would have
computed instead, on this machine's libm (glibc, x86-64, SSE2).

    extern/venv/bin/python study/tools/x87_compare.py traces/x87/<run> [--json out.json]

x87 sites: the exact 80-bit inputs and outputs are read; the reference is the
libm function in double on the inputs (converted to double: exact when the
input has at most 53 significant bits, which the 53-bit precision control
guarantees for anything but transcendental results). Both are then rounded
to float (what the game stores) and to double. Reported per site: records,
mismatches after rounding to float, the largest distance in float ulps,
mismatches in double, and how often round-to-double(x87) equals the libm
double (when always, replacing the x87 result by its double rounding, Test 3,
is exactly what C would do on these inputs).

SSE estimate sites (rcpss, rsqrtps...): the estimate against the exact
float 1/x or 1/sqrt(x); reported: lanes, lanes that differ, largest relative
error. Prints counts and ulps only, never values (rules.md #9).
"""
from __future__ import annotations

import argparse
import collections
import json
import math
import os
import re
import struct
import sys
from fractions import Fraction

# 80 bytes, tests/oracle/hook/sr2hook.c fp_record (trace format v3):
# step cw kind modified mxcsr in0 in1 out0 out1 wr phase ncallers callers[3] caller_mod[3] pad
REC = struct.Struct("<IHBBI10s10s10s10s10sBB3I3Bx")
assert REC.size == 80
PHASES = {0: "outside step", 1: "in step", 2: "other thread"}


def f80(b: bytes) -> Fraction | float:
    mant = int.from_bytes(b[:8], "little")
    se = int.from_bytes(b[8:10], "little")
    sign, e = -1 if se & 0x8000 else 1, se & 0x7FFF
    if e == 0x7FFF:
        return math.copysign(math.inf if mant << 1 == 0 else math.nan, sign)
    if e == 0:
        e = 1
    return sign * Fraction(mant) * Fraction(2) ** (e - 16383 - 63)


def to_f32(q) -> float:
    """correctly rounded float32 of an exact value"""
    if not isinstance(q, Fraction):
        return struct.unpack("<f", struct.pack("<f", q))[0] if math.isfinite(q) or math.isnan(q) else q
    d = float(q)
    try:
        c = struct.unpack("<f", struct.pack("<f", d))[0]
    except OverflowError:
        return math.copysign(math.inf, d)
    best = c
    for n in (nextf(c, -1), nextf(c, 1)):
        if math.isfinite(n) and (abs(Fraction(n) - q) < abs(Fraction(best) - q) or
                                 (abs(Fraction(n) - q) == abs(Fraction(best) - q) and f32bits(n) % 2 == 0)):
            best = n
    return best


def f32bits(x: float) -> int:
    return struct.unpack("<I", struct.pack("<f", x))[0]


def nextf(x: float, d: int) -> float:
    b = f32bits(x)
    if x == 0:
        b = 1 if d > 0 else 0x80000001
    elif (x > 0) == (d > 0):
        b += 1
    else:
        b -= 1
    return struct.unpack("<f", struct.pack("<I", b & 0xFFFFFFFF))[0]


def ordered(bits: int, width: int) -> int:
    sign = 1 << (width - 1)
    return (sign - (bits & (sign - 1))) if bits & sign else bits + sign


def ulps32(a: float, b: float) -> int:
    if math.isnan(a) or math.isnan(b):
        return 0 if math.isnan(a) and math.isnan(b) else 1 << 31
    return abs(ordered(f32bits(a), 32) - ordered(f32bits(b), 32))


def ulps64(a: float, b: float) -> int:
    if math.isnan(a) or math.isnan(b):
        return 0 if math.isnan(a) and math.isnan(b) else 1 << 62
    bits = lambda x: struct.unpack("<Q", struct.pack("<d", x))[0]
    return abs(ordered(bits(a), 64) - ordered(bits(b), 64))


def libm(mn: str, a: float, b: float) -> tuple[list[int], list[float]]:
    """(which outputs, values): outputs as x87 registers after the instruction"""
    if mn == "fsin":
        return [0], [math.sin(a)]
    if mn == "fcos":
        return [0], [math.cos(a)]
    if mn == "fsincos":
        return [0, 1], [math.cos(a), math.sin(a)]
    if mn == "fptan":
        return [1], [math.tan(a)]
    if mn == "fpatan":
        return [0], [math.atan2(b, a)]
    if mn == "fyl2x":
        return [0], [b * math.log2(a)] if a > 0 else [math.nan]
    if mn == "f2xm1":
        return [0], [math.exp2(a) - 1.0]
    if mn == "fscale":
        return [0], [math.ldexp(a, int(b))] if math.isfinite(b) else [math.nan]
    raise ValueError(mn)


def as_double(q) -> float:
    return float(q) if isinstance(q, Fraction) else q


def analyse(run: str) -> dict:
    execs, mods = {}, {}
    ev = os.path.join(run, "events.txt")
    for line in open(ev) if os.path.exists(ev) else []:
        m = re.search(r"fpmod (\d+) (.+) base", line)
        if m:
            mods[int(m.group(1))] = m.group(2)
        m = re.search(r"fpsite (\S+) executions (\d+) recorded (\d+)", line)
        if m:
            execs[m.group(1)] = (int(m.group(2)), int(m.group(3)))
    out = {}
    for name, (n, rec) in sorted(execs.items()):
        path = os.path.join(run, f"fp_{name}.bin")
        mn = name.split("_")[0]
        r = {"executions": n, "recorded": rec}
        out[name] = r
        if not n or not os.path.exists(path):
            continue
        data = open(path, "rb").read()
        cws = collections.Counter()
        phases, callers = collections.Counter(), collections.Counter()
        for off in range(0, len(data) - REC.size + 1, REC.size):
            f = REC.unpack_from(data, off)
            phases[PHASES.get(f[10], "?")] += 1
            if f[11]:
                callers[(mods.get(f[15], "?"), f[12])] += 1
        r["phase"] = dict(phases)
        r["top_callers"] = [f"{m} {a:#x} x{n}" for (m, a), n in callers.most_common(6)]
        if mn in ("rcpss", "rcpps", "rsqrtss", "rsqrtps"):
            lanes = 1 if mn.endswith("ss") else 4
            diff = total = 0
            worst = 0.0
            for off in range(0, len(data) - REC.size + 1, REC.size):
                f = REC.unpack_from(data, off)
                cws[f[1]] += 1
                xin = struct.unpack("<4f", (f[5] + f[6])[:16])
                est = struct.unpack("<4f", (f[7] + f[8])[:16])
                for i in range(lanes):
                    x = xin[i]
                    if not math.isfinite(x) or x == 0 or (mn.startswith("rsqrt") and x < 0):
                        continue
                    exact = to_f32(1 / Fraction(x) if mn.startswith("rcp") else Fraction(1) / Fraction(math.sqrt(x)))
                    total += 1
                    if est[i] != exact:
                        diff += 1
                        worst = max(worst, abs(est[i] - exact) / abs(exact))
            r.update(lanes=total, differ=diff, max_rel_error=worst)
        else:
            stats = collections.Counter()
            worst32 = worst64 = 0
            inexact_in = 0
            for off in range(0, len(data) - REC.size + 1, REC.size):
                f = REC.unpack_from(data, off)
                cws[f[1]] += 1
                a, b = f80(f[5]), f80(f[6])
                da, db = as_double(a), as_double(b)
                if isinstance(a, Fraction) and Fraction(da) != a:
                    inexact_in += 1
                try:
                    which, refs = libm(mn, da, db)
                except (ValueError, OverflowError):
                    stats["libm error"] += 1
                    continue
                for k, w in enumerate(which):
                    ref = refs[k]
                    x87 = f80(f[7 + w])
                    stats["outputs"] += 1
                    x32, r32 = to_f32(x87), to_f32(Fraction(ref) if math.isfinite(ref) else ref)
                    u = ulps32(x32, r32)
                    if u:
                        stats["float mismatches"] += 1
                        worst32 = max(worst32, u)
                    x64 = as_double(x87)
                    u64 = ulps64(x64, ref)
                    if u64:
                        stats["double mismatches"] += 1
                        worst64 = max(worst64, u64)
            r.update(outputs=stats["outputs"], float_mismatches=stats["float mismatches"], max_ulp_float=worst32,
                     double_mismatches=stats["double mismatches"], max_ulp_double=worst64,
                     round53_equals_libm=stats["outputs"] - stats["double mismatches"],
                     inputs_not_double=inexact_in, libm_errors=stats["libm error"])
        r["cw_before"] = {f"{k:04x}": v for k, v in cws.items()}
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("run")
    ap.add_argument("--json")
    args = ap.parse_args()
    res = analyse(args.run)
    for name, r in res.items():
        if not r["executions"]:
            continue
        if "lanes" in r:
            print(f"{name:32} exec {r['executions']:>8}  lanes {r['lanes']:>8}  differ from exact {r['differ']:>8}"
                  f"  max rel err {r['max_rel_error']:.2e}  cw {r['cw_before']}")
        elif "outputs" in r:
            print(f"{name:32} exec {r['executions']:>8}  rec {r['recorded']:>7}  float mism {r['float_mismatches']:>6}"
                  f" (max {r['max_ulp_float']} ulp)  double mism {r['double_mismatches']:>7} (max {r['max_ulp_double']} ulp)"
                  f"  round53==libm {r['round53_equals_libm']}/{r['outputs']}  in>53b {r['inputs_not_double']}  cw {r['cw_before']}")
    for name, r in res.items():
        if r.get("phase"):
            print(f"  {name:30} phase {r['phase']}  callers {', '.join(r['top_callers'])}")
    never = [n for n, r in res.items() if not r["executions"]]
    print(f"never executed ({len(never)}): {' '.join(never)}")
    if args.json:
        json.dump(res, open(args.json, "w"), indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
