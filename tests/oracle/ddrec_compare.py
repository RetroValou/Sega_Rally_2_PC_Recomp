#!/usr/bin/env python3
"""ddrec_compare.py — the DirectDraw / Direct3D calls of two runs side by
side (docs/testing/ddraw-record.md): the oracle's record (ddrec.c, a proxy
ddraw.dll under Wine) against the native build's (src/dx6/dxrec.c), or any
two records.

    tests/oracle/ddrec_compare.py traces/ddrec_a traces/gl_probe1 [--context 5]

Only the calls that carry what the game asks are compared, step by step:
surfaces made, colour keys, loads, render states, transforms, viewports,
clears, lights, textures set and the draws with their vertex and index
hashes. Object ids are left out (Wine makes more objects than the facade:
separate interfaces), so are AddRef / Release / QueryInterface and the
methods recorded without arguments. Lock / Unlock are compared by name, and
by pixel hash with --pixels (both records must have them: ddrec 2). Draws
are compared without D3DLVERTEX's reserved dword when both records are
version 3 (the game leaves heap garbage there). Prints the first step that
differs and its lines; exit status 0 when the records agree.
"""
from __future__ import annotations

import argparse
import collections
import re
import sys
from pathlib import Path

CONTENT = {"CreateSurface", "SetColorKey", "Load", "Lock", "Unlock", "Blt", "BltFast", "Flip", "SetRenderState",
           "SetLightState", "SetTransform", "DrawPrimitive", "DrawIndexedPrimitive", "SetTexture",
           "SetTextureStageState", "SetViewport2", "Clear2", "SetLight", "SetMaterial", "SetCurrentViewport",
           "CreateDevice", "SetCooperativeLevel", "SetDisplayMode"}
ID = re.compile(r"#(-1|[1-9]\d*)")    # an object; #0 (null) is kept: null and not null differ


PIXELS = False
VR_ONLY = False                             # set when both records are version 3


def norm(text: str) -> str | None:
    head, _, rest = text.partition(" ")
    method = head.rsplit(".", 1)[-1]
    if method not in CONTENT:
        return None
    if method in ("Lock", "Unlock"):
        m = re.search(r"pixels=([0-9a-f]+)", rest)
        return f"{method} {m.group(1)}" if m and PIXELS else method
    if method == "Blt":                     # the window's position on the desktop differs
        rest = re.sub(r"dst=\S+ ", "", rest)
    rest = re.sub(r" -> [0-9a-f]+( #-?\d+)?$", "", rest)
    # ddrec 3 hashes the vertices twice: v= whole, vr= without RESERVED1's
    # dword (heap garbage the game leaves); vr= when both records have it
    rest = re.sub(r" v=[0-9a-f]+", "", rest) if VR_ONLY else re.sub(r" vr=[0-9a-f]+", "", rest)
    return f"{method} {ID.sub('#', rest)}".rstrip()


def version(path: Path) -> int:
    f = path / "ddraw.txt" if path.is_dir() else path
    with open(f) as fh:
        m = re.match(r"# ddrec (\d+)", fh.readline())
    return int(m.group(1)) if m else 1


def load(path: Path) -> dict[int, list[str]]:
    f = path / "ddraw.txt" if path.is_dir() else path
    steps: dict[int, list[str]] = collections.defaultdict(list)
    with open(f) as fh:
        for line in fh:
            if line.startswith("#"):
                continue
            step, _, rest = line.rstrip("\n").split(" ", 2)
            n = norm(rest)
            if n is not None:
                steps[int(step)].append(n)
    return steps


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a", type=Path, help="a run folder or ddraw.txt (the reference)")
    ap.add_argument("b", type=Path)
    ap.add_argument("--context", type=int, default=6, help="lines shown around the first difference")
    ap.add_argument("--all", action="store_true", help="list every differing step, not only the first")
    ap.add_argument("--pixels", action="store_true", help="compare the pixel hashes of whole-surface locks")
    args = ap.parse_args()
    global PIXELS
    PIXELS = args.pixels
    global VR_ONLY
    VR_ONLY = all(version(x) >= 3 for x in (args.a, args.b))
    a, b = load(args.a), load(args.b)
    last = min(max(a, default=0), max(b, default=0))
    differing = 0
    for step in range(last + 1):
        la, lb = a.get(step, []), b.get(step, [])
        if la == lb:
            continue
        differing += 1
        i = next((k for k in range(min(len(la), len(lb))) if la[k] != lb[k]), min(len(la), len(lb)))
        if differing == 1 or args.all:
            print(f"step {step}: {len(la)} vs {len(lb)} calls, first difference at call {i}")
            if differing == 1:
                for k in range(max(0, i - args.context), i + args.context):
                    x = la[k] if k < len(la) else "-"
                    y = lb[k] if k < len(lb) else "-"
                    print(f"  {'=' if x == y else '!'} {x[:110]}\n    {'' if x == y else y[:110]}")
    calls = sum(len(a.get(s, [])) for s in range(last + 1))
    print(f"{last + 1} steps, {calls} calls in {args.a}; {differing} step(s) differ")
    return 1 if differing else 0


if __name__ == "__main__":
    sys.exit(main())
