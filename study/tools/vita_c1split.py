#!/usr/bin/env python3
"""vita_c1split.py — core 1's time by part, from a diagnostics bench run with options.txt `c1split=N`.

The render thread times one list in N by part (platform/gl/gfx_gl.h SR2_DS_*, src/hal/work.h r_ds_*):
our draw code (src/dx6 draw_exec), the backend's batching, vitaGL's state calls, vitaGL's draw calls
(client arrays: it copies the vertices; GPU buffers), uploads, the swap, the jobs. What the parts leave
out of r_busy_ns is « other » (clears, textures, the present's blit, the list's walk).

    extern/venv/bin/python study/tools/vita_c1split.py RUN_DIR [--from STEP --to STEP]

Prints, for the timed lines, the mean per frame of each part by stretch (the races of champ10_1, the
podium, everything) and for the frames whose core 1 is over 16.67 ms; then core 1's mean on the timed
and the untimed lines (the split's own cost).
"""
import argparse
import csv
import statistics as st

PARTS = ["r_ds_our", "r_ds_batch", "r_ds_state", "r_ds_call_cl", "r_ds_call_vb", "r_ds_upload", "r_ds_swap", "r_ds_job"]
NAMES = ["our draw code", "batching", "vitaGL state", "vitaGL draw (client)", "vitaGL draw (buffers)", "uploads",
         "swap", "jobs (own)"]
STRETCHES = [("course 1", 1629, 5789), ("course 2", 6204, 11351), ("course 3", 11750, 16173),
             ("course 4", 16495, 22000), ("podium", 22000, 10 ** 9)]


def table(title, rows):
    if not rows:
        return
    busy = st.mean(int(r["r_busy_ns"]) for r in rows) / 1e6
    print(f"\n{title}: {len(rows)} timed frames, core 1 busy {busy:.2f} ms")
    tot = 0.0
    for p, n in zip(PARTS, NAMES):
        v = st.mean(int(r[p]) for r in rows) / 1e6
        tot += v
        print(f"  {n:24s} {v:6.2f} ms  {100 * v / busy if busy else 0:5.1f} %")
    print(f"  {'other':24s} {busy - tot:6.2f} ms  {100 * (busy - tot) / busy if busy else 0:5.1f} %")
    calls = st.mean(int(r["r_ds_calls"]) for r in rows)
    draws = st.mean(int(r["draws"]) for r in rows)
    print(f"  vitaGL draw calls {calls:.0f} a frame (the game's draws {draws:.0f})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run")
    ap.add_argument("--from", dest="lo", type=int, default=0)
    ap.add_argument("--to", dest="hi", type=int, default=10 ** 9)
    a = ap.parse_args()
    rows = [r for r in csv.DictReader(open(a.run + "/bench.csv"))
            if r["diag"] == "0" and a.lo <= int(r["step"]) < a.hi]
    if "r_ds_on" not in rows[0]:
        raise SystemExit("no r_ds_* columns: not a c1split build")
    on = [r for r in rows if int(r["r_ds_on"]) > 0]
    off = [r for r in rows if int(r["r_ds_on"]) == 0]
    if not on:
        raise SystemExit("no timed line: options.txt c1split=0?")
    table("all", on)
    for name, lo, hi in STRETCHES:
        table(name, [r for r in on if lo <= int(r["step"]) < hi])
    table("core 1 over 16.67 ms", [r for r in on if int(r["r_busy_ns"]) > 16_670_000])
    if off:
        print(f"\ncore 1 busy: timed lines {st.mean(int(r['r_busy_ns']) for r in on) / 1e6:.2f} ms, "
              f"untimed {st.mean(int(r['r_busy_ns']) for r in off) / 1e6:.2f} ms (the split's cost)")


if __name__ == "__main__":
    main()
