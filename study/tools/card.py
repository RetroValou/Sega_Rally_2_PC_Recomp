#!/usr/bin/env python3
"""card.py — the function card of docs/testing/before-you-start.md: the
static answers (⚙) about one or more addresses of a module, in one call.

    extern/venv/bin/python study/tools/card.py exe 0x46b5a0 0x4797c7
    extern/venv/bin/python study/tools/card.py MUSASHI/MGameGL.dll 0x100042b8

Module: "exe" or a path relative to games/Raw_Comparison. Gathers:
- from Ghidra (study/ghidra/FuncCard.py, project in generated/ghidra-projects,
  imported and analysed on first use): the function holding the address,
  size, library name, callers, pointer references, callees, indirect calls
  and jumps, FP and other special instructions, fs: uses;
- from the files: the bytes of the function changed by sr2-patcher (patched
  file vs .bak), and the FP sites of study/x87_sites.toml inside it;
- from analysis/<module>/symbols.toml: known names.
Prints addresses, names and counts only (rules.md #9). Needs extern/env.sh.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import tomllib

try:
    import pefile
except ImportError:
    sys.exit("needs the project venv: extern/venv/bin/python study/tools/card.py")

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GAME = os.path.join(ROOT, "games", "Raw_Comparison")


def module_path(mod: str) -> tuple[str, str]:
    rel = "SEGA RALLY 2.exe" if mod == "exe" else mod
    return rel, os.path.join(GAME, rel)


def ghidra_cards(path: str, addrs: list[int]) -> dict:
    env = dict(os.environ)
    if "GHIDRA_HOME" not in env:
        sys.exit("source extern/env.sh first (GHIDRA_HOME, JAVA_HOME)")
    env.setdefault("GHIDRA_PROJ", os.path.join(ROOT, "generated", "ghidra-projects"))
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False, dir=os.path.join(ROOT, "generated")) as t:
        out = t.name
    cmd = [os.path.join(ROOT, "study", "ghidra", "run.sh"), path, "FuncCard.py", out] + [hex(a) for a in addrs]
    r = subprocess.run(cmd, env=env, capture_output=True, text=True, cwd=ROOT)
    if r.returncode or not os.path.getsize(out):
        sys.exit("Ghidra failed:\n" + (r.stdout + r.stderr)[-2000:])
    data = json.load(open(out))
    os.unlink(out)
    return data


def patched_bytes(path: str, start: int, end: int) -> int | None:
    bak = path + ".bak"
    if not os.path.exists(bak):
        return 0
    a, b = pefile.PE(bak, fast_load=True), pefile.PE(path, fast_load=True)
    base = a.OPTIONAL_HEADER.ImageBase
    ia, ib = a.get_memory_mapped_image(), b.get_memory_mapped_image()
    lo, hi = start - base, end - base + 1
    return sum(x != y for x, y in zip(ia[lo:hi], ib[lo:hi]))


def symbols(rel: str) -> dict[int, str]:
    name = "exe" if rel == "SEGA RALLY 2.exe" else os.path.splitext(os.path.basename(rel))[0]
    p = os.path.join(ROOT, "analysis", name, "symbols.toml")
    if not os.path.exists(p):
        return {}
    return {s["addr"]: s["name"] for s in tomllib.load(open(p, "rb")).get("symbol", [])}


def main() -> int:
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    rel, path = module_path(sys.argv[1])
    addrs = [int(a, 16) for a in sys.argv[2:]]
    syms = symbols(rel)
    sites = [s for s in tomllib.load(open(os.path.join(ROOT, "study", "x87_sites.toml"), "rb"))["site"]
             if s["module"] == rel]
    data = ghidra_cards(path, addrs)
    h = lambda xs: " ".join(f"{x:#x}" + (f"({syms[x]})" if x in syms else "") for x in xs) or "-"
    for c in data["cards"]:
        print(f"== {rel} {c['addr']:#x}")
        if c["function"] is None:
            print("   no function at this address in Ghidra (data, or code Ghidra did not find: a seed candidate)")
            continue
        fp = [f"{s['addr']:#x} {s['mnemonic']}" for s in sites if c["start"] <= s["addr"] <= c["end"]
              and s["group"] in ("transcendental", "sse-estimate")]
        print(f"   function {c['function']:#x} {c['name']}{' (library name)' if c['library_name'] else ''}"
              f"{' thunk' if c['thunk'] else ''}, {c['size']} bytes [{c['start']:#x}-{c['end']:#x}]"
              + (f", known as {syms[c['function']]}" if c['function'] in syms else ""))
        print(f"   callers ({len(c['callers'])}): {h(c['callers'])}")
        print(f"   pointer references ({len(c['pointer_refs'])}): {h(c['pointer_refs'])}"
              + ("  <- called through a pointer (vtable/callback)" if c['pointer_refs'] and not c['callers'] else ""))
        print(f"   callees ({len(c['callees'])}): {h(c['callees'])}")
        print(f"   indirect calls {c['indirect_calls']}, indirect jumps {c['indirect_jumps']}, fs: uses {c['fs_uses']}")
        print(f"   FP instructions {c['fp_instructions']}; special: {c['special'] or '-'}; inventory sites: {', '.join(fp) or '-'}")
        n = patched_bytes(path, c["start"], c["end"])
        print(f"   bytes changed by sr2-patcher: {n}" + ("  <- the recompiled code is the patched one (D1, D8)" if n else ""))
    print("Not static (run them, docs/testing/before-you-start.md §3-4): executed? in a step? real callers? comparable regions?")
    return 0


if __name__ == "__main__":
    sys.exit(main())
