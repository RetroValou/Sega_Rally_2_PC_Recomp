#!/usr/bin/env python3
"""hot_spikes.py — what the slow frames spend their time on, against the
average frame: a hot probe's slow frames' profile (platform/common/hotprobe.c,
the S/s/h lines of each window; frames over SR2HP_SPIKE_US, 16 667 us by
default) next to its whole profile (W/T/H lines). The sampler takes one
sample a millisecond, so samples are milliseconds.

    extern/venv/bin/python study/tools/hot_spikes.py HOT [WINDOWS] [N]
    e.g. traces/vita_probe_2026-11-05/hotprobe_run19.txt 6-39 30

HOT is one run's part of hotprobe.txt (from its last "W 1" line on).
WINDOWS a range of window numbers (default: all). For each function: its
own milliseconds in a slow frame, in an average frame, and the difference,
sorted by the difference: what grows when a frame is slow. Addresses and
counts only (rules.md #9).

Probes built from 2026-11-05 evening on also give: the frames in which a
diagnostic wrote (the [prof] report, a [freeze] line, the probe's own window
report), kept out of the slow frames and counted apart (the S line's fifth
field); and each function's calls in the slow frames (c lines), shown next
to its calls in an average frame (from the T lines): more calls says the
slow frame does more of it (more objects), the same calls with more time
says each call costs more.
"""
from __future__ import annotations

import sys
from collections import defaultdict
from pathlib import Path


def windows(arg: str | None) -> set[int] | None:
    if not arg:
        return None
    a, _, b = arg.partition("-")
    return set(range(int(a), int(b or a) + 1))


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    path = Path(sys.argv[1])
    want = windows(sys.argv[2] if len(sys.argv) > 2 else None)
    n = int(sys.argv[3]) if len(sys.argv) > 3 else 30
    on = False
    frames = slow = slow_samples = 0
    threshold = 0
    avg = defaultdict(lambda: [0, 0])           # (module, va) -> self, incl over every frame
    spk = defaultdict(lambda: [0, 0])           # the same over the slow frames
    host_all, host_slow = defaultdict(int), defaultdict(int)
    calls_all, calls_slow = defaultdict(int), defaultdict(int)
    diag = 0
    has_calls = False
    for line in path.read_text(errors="replace").splitlines():
        p = line.split()
        if not p:
            continue
        if p[0] == "W":
            on = want is None or int(p[1]) in want
        elif not on:
            continue
        elif p[0] == "T" and len(p) >= 6:
            k = (p[1], int(p[2], 16))
            avg[k][0] += int(p[4])
            avg[k][1] += int(p[5])
            calls_all[k] += int(p[3])
        elif p[0] == "H" and len(p) >= 3:
            host_all[p[2]] += int(p[1])
        elif p[0] == "S" and len(p) >= 5:
            frames += int(p[1])
            slow += int(p[2])
            threshold = int(p[3])
            slow_samples += int(p[4])
            if len(p) >= 6:
                diag += int(p[5])
        elif p[0] == "s" and len(p) >= 5:
            k = (p[1], int(p[2], 16))
            spk[k][0] += int(p[3])
            spk[k][1] += int(p[4])
        elif p[0] == "h" and len(p) >= 3:
            host_slow[p[2]] += int(p[1])
        elif p[0] == "c" and len(p) >= 4:
            calls_slow[(p[1], int(p[2], 16))] += int(p[3])
            has_calls = True
    if not frames:
        print("no S lines: a probe built before the slow frames' profile (2026-11-05)")
        return 1
    print(f"# {frames} frames, {slow} over {threshold} us ({100.0 * slow / frames:.1f} %); "
          f"{slow_samples / max(slow, 1):.1f} ms sampled in a slow frame"
          + (f"; {diag} frames with a diagnostic's writing kept out" if diag else ""))
    rows = []
    for k in set(avg) | set(spk):
        a = avg[k][0] / frames
        s = spk[k][0] / slow if slow else 0.0
        rows.append((s - a, s, a, spk[k][1] / slow if slow else 0.0, avg[k][1] / frames, k))
    rows.sort(key=lambda r: -r[0])
    if has_calls:
        print("| more in a slow frame (ms) | slow frame (ms own) | average frame | slow incl | average incl"
              " | calls, slow frame | calls, average frame | function |")
        print("|--:|--:|--:|--:|--:|--:|--:|---|")
    else:
        print("| more in a slow frame (ms) | slow frame (ms own) | average frame | slow incl | average incl | function |")
        print("|--:|--:|--:|--:|--:|---|")
    for d, s, a, si, ai, k in rows[:n]:
        mod, va = k
        if has_calls:
            cs = calls_slow[k] / slow if slow else 0.0
            ca = calls_all[k] / frames
            print(f"| {d:+.2f} | {s:.2f} | {a:.2f} | {si:.2f} | {ai:.2f} | {cs:.0f} | {ca:.0f} | {mod}:0x{va:08x} |")
        else:
            print(f"| {d:+.2f} | {s:.2f} | {a:.2f} | {si:.2f} | {ai:.2f} | {mod}:0x{va:08x} |")
    print("\nimports (ms own: slow frame / average frame):")
    hs = sorted(set(host_all) | set(host_slow),
                key=lambda h: -(host_slow[h] / max(slow, 1) - host_all[h] / frames))
    for h in hs[:12]:
        print(f"  {h}: {host_slow[h] / max(slow, 1):.2f} / {host_all[h] / frames:.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
