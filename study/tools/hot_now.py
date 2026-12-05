#!/usr/bin/env python3
"""hot_now.py — a console hotprobe of the bench (one run's part of hotprobe.txt),
per lockstep frame: each function's own time in ms, its calls per frame. The
frame gate 0x4287f0's own samples are the bench harness's work (the trace's
line, bench.txt's "harness"), outside the bench's frame time: taken out, the
rest is scaled to that frame time. Addresses and counts only (rules.md #9).

    extern/venv/bin/python study/tools/hot_now.py HOT WINDOWS FRAME_MS [N]
    e.g. traces/vita_hot_2026-11-03/hotprobe_run7.txt 9-58 25.655 40
"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import hot_report as H

hot, win, frame_ms = Path(sys.argv[1]), sys.argv[2], float(sys.argv[3])
n = int(sys.argv[4]) if len(sys.argv) > 4 else 40
per, hosts, tot = H.read_hot(hot, win)
gate = per[("exe", 0x4287F0)][0]
game = tot["samples"] - gate - tot["idle"]
frames = per[("exe", 0x4287F0)][2]
k = frame_ms / game
print(f"# {tot['windows']} windows, {frames} frames; harness (gate's own) {gate / tot['samples'] * 100:.1f}% of samples, "
      f"left out; the rest = {frame_ms} ms a frame")
print("| ms/frame | incl ms | calls/frame | function |\n|--:|--:|--:|---|")
for (mod, va), (s, i, c) in sorted(per.items(), key=lambda kv: -kv[1][0])[:n + 1]:
    if (mod, va) == ("exe", 0x4287F0):
        continue
    print(f"| {s * k:.2f} | {i * k:.2f} | {c / frames:.1f} | {mod}:0x{va:08x} |")
print("\nnative imports (ms/frame):", ", ".join(f"{h} {c * k:.2f}" for h, c in hosts.most_common(8)))
