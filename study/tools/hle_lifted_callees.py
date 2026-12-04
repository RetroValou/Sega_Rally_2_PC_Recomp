#!/usr/bin/env python3
"""hle_lifted_callees.py — which lifted functions the Game HLE routines still call: a probe
build's calls by caller and callee (scripts/build_hotprobe.py --fast --edges, its
hotprobe_edges.txt), read against analysis/hle/registry.toml.

    extern/venv/bin/python study/tools/hle_lifted_callees.py EDGES FRAMES [HOT WINDOWS FRAME_MS] [N]
    e.g. traces/ed_champ10_1/hotprobe_edges.txt 24212
         traces/ed_champ10_1/hotprobe_edges.txt 24212 traces/vita_card_2026-11-19/hotprobe_run75.txt 42-43 13.46

A routine entered through its lifted entry is on the shadow stack, so an edge « HLE routine →
lifted function » is a call made by native code into the lift (each one pays the lifted
entry, its register and flag traffic, and leaves the routine's native code). An edge « HLE →
HLE » is a routine reached through its lifted entry instead of directly (a2.2). With a console
hot probe (HOT, its WINDOWS and the bench's FRAME_MS for them, as hot_now.py), each lifted
callee's own time a frame there is shown beside its calls. Addresses and counts only.
"""
from __future__ import annotations

import sys
import tomllib
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).parent))


def main() -> None:
    edges, frames = Path(sys.argv[1]), int(sys.argv[2])
    rest = sys.argv[3:]
    cost = {}
    if len(rest) >= 3:
        import hot_report as H
        per, _hosts, tot = H.read_hot(Path(rest[0]), rest[1])
        gate = per[("exe", 0x4287F0)][0]
        k = float(rest[2]) / (tot["samples"] - gate - tot["idle"])
        cost = {key: v[0] * k for key, v in per.items()}
        rest = rest[3:]
    n = int(rest[0]) if rest else 60
    reg = {}
    for r in tomllib.load(open(ROOT / "analysis" / "hle" / "registry.toml", "rb"))["routine"]:
        va = r["va"] if isinstance(r["va"], int) else int(r["va"], 16)
        reg[(r["module"], va)] = r.get("name") or ""
    lifted = defaultdict(lambda: [0, defaultdict(int)])     # callee: calls, {caller: calls}
    via_entry = defaultdict(int)                            # (caller, callee) HLE -> HLE
    callers_seen = set()
    for line in edges.read_text().splitlines():
        f = line.split()
        if not f or f[0] != "E":
            continue
        p, c, cnt = (f[1], int(f[2], 16)), (f[3], int(f[4], 16)), int(f[5])
        # since 2026-11-19 (performance-facts §4l) a routine's native code has a record of its own,
        # « n:<module> »: the caller is that routine; a native callee was reached directly (no lifted
        # entry), and an edge « lifted entry -> its own native » is the entry itself, not a call
        native_caller = p[0].startswith("n:")
        if native_caller:
            p = (p[0][2:], p[1])
        if c[0].startswith("n:"):
            continue
        if p not in reg:
            continue
        callers_seen.add(p)
        if c in reg:
            via_entry[(p, c)] += cnt
        else:
            lifted[c][0] += cnt
            lifted[c][1][p] += cnt
    name = lambda k: f"{k[0]}:0x{k[1]:08x}" + (f" {reg[k]}" if reg.get(k) else "")
    print(f"# {len(reg)} routines in the registry, {len(callers_seen)} seen calling something; "
          f"{len(lifted)} lifted functions called from them; {frames} frames")
    tot_calls = sum(v[0] for v in lifted.values())
    print(f"# lifted calls from HLE routines: {tot_calls / frames:.0f} a frame")
    hdr = "| calls/frame | console own ms/frame | lifted callee | its HLE callers (calls/frame) |"
    print(hdr + "\n|--:|--:|---|---|")
    key = (lambda kv: -cost.get(kv[0], 0)) if cost else (lambda kv: -kv[1][0])
    for c, (cnt, by) in sorted(lifted.items(), key=key)[:n]:
        who = ", ".join(f"{name(p)} {v / frames:.1f}" for p, v in sorted(by.items(), key=lambda kv: -kv[1])[:4])
        own = f"{cost[c]:.3f}" if c in cost else ""
        print(f"| {cnt / frames:.1f} | {own} | {c[0]}:0x{c[1]:08x} | {who} |")
    print("\n# HLE routines reached through their lifted entry from another HLE routine")
    print("| calls/frame | caller | callee |\n|--:|---|---|")
    for (p, c), cnt in sorted(via_entry.items(), key=lambda kv: -kv[1])[:n]:
        print(f"| {cnt / frames:.1f} | {name(p)} | {name(c)} |")


if __name__ == "__main__":
    main()
