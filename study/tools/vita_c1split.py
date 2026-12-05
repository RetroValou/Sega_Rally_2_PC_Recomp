#!/usr/bin/env python3
"""vita_c1split.py — core 1's time by part, from a diagnostics bench run with options.txt `c1split=N`.

The render thread times one list in N by part (platform/gl/gfx_gl.h SR2_DS_*, src/hal/work.h r_ds_*):
our draw code (src/dx6 draw_exec, and inside it the generated vertices, fades, the frozen check, the CPU
lighting, the matrix products, the state set-up, the vertex conversion), the backend's batching,
vitaGL's state calls, vitaGL's draw calls (client arrays: it copies the vertices; GPU buffers), uploads,
the swap, the jobs. What the parts leave out of r_busy_ns is « other » (clears, textures, the present's
blit, the list's walk).

The clock is a system call (~0.8 µs in a loop, ~2 µs in place): the timed lists are slower. With the
r_dn_* columns (region counts, 2026-12-04 second package) the cost of a read is measured in place,
(busy of the timed lines − busy of the untimed) / reads, and each part loses two reads a region: the
corrected parts add up to the untimed lines' busy (a read
charged half to its region and half to the region around it: PARENT). Run H's package had no counts: raw only.

    extern/venv/bin/python study/tools/vita_c1split.py RUN_DIR [--from STEP --to STEP]
"""
import argparse
import csv
import statistics as st

PARTS = [("our", "our draw code (rest)"), ("gen", "  generated vertices"), ("fade", "  fades in the copy"),
         ("fz", "  frozen check"), ("light", "  CPU lighting"), ("prod", "  matrix products"),
         ("setup", "  state, kept conversion"), ("conv", "  vertex conversion"),
         ("batch", "batching"), ("state", "vitaGL state"), ("call_cl", "vitaGL draw (client)"),
         ("call_vb", "vitaGL draw (buffers)"), ("upload", "uploads"), ("swap", "swap"), ("job", "jobs (own)")]
# a region's two reads: about one lands in the region, one in the region around it (the nesting of
# d3d.c draw_exec > gfx_gl.c gfxgl_draw > draw_now > the draw call; the swap and the jobs at the top)
PARENT = {"gen": "our", "fade": "our", "fz": "our", "light": "our", "prod": "our", "setup": "our",
          "conv": "our", "batch": "our", "state": "batch", "call_cl": "state", "call_vb": "state",
          "upload": "batch"}
STRETCHES = [("course 1", 1629, 5789), ("course 2", 6204, 11351), ("course 3", 11750, 16173),
             ("course 4", 16495, 22000), ("podium", 22000, 10 ** 9)]


def mean(rows, col):
    return st.mean(int(r[col]) for r in rows) if col in rows[0] else 0.0


def table(title, rows, read_ns, counts):
    if not rows:
        return
    busy = mean(rows, "r_busy_ns")
    reads = 2 * sum(mean(rows, "r_dn_" + p) for p, _ in PARTS) if counts else 0
    real = busy - read_ns * reads
    print(f"\n{title}: {len(rows)} timed frames, core 1 busy {busy / 1e6:.2f} ms timed"
          + (f", {real / 1e6:.2f} ms without the clock ({read_ns:.0f} ns a read)" if counts else ""))
    tot = 0.0
    ours = 0.0
    for i, (p, n) in enumerate(PARTS):
        if "r_ds_" + p not in rows[0]:
            continue
        v = mean(rows, "r_ds_" + p)
        if counts:
            v -= read_ns * (mean(rows, "r_dn_" + p) + sum(mean(rows, "r_dn_" + c) for c, q in PARENT.items() if q == p))
        tot += v
        if i < 8:
            ours += v
        print(f"  {n:26s} {v / 1e6:6.2f} ms  {100 * v / real if real else 0:5.1f} %")
        if i == 7:
            print(f"  {'= all our draw code':26s} {ours / 1e6:6.2f} ms  {100 * ours / real if real else 0:5.1f} %")
    print(f"  {'other':26s} {(real - tot) / 1e6:6.2f} ms  {100 * (real - tot) / real if real else 0:5.1f} %")
    if counts:
        calls = mean(rows, "r_dn_call_cl") + mean(rows, "r_dn_call_vb")
    else:
        calls = mean(rows, "r_ds_calls")
    print(f"  vitaGL draw calls {calls:.0f} a frame (the game's draws {mean(rows, 'draws'):.0f})")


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
    counts = "r_dn_our" in rows[0]
    read_ns = 0.0
    if counts and off:
        reads = 2 * sum(mean(on, "r_dn_" + p) for p, _ in PARTS)
        read_ns = (mean(on, "r_busy_ns") - mean(off, "r_busy_ns")) / reads if reads else 0.0
    table("all", on, read_ns, counts)
    for name, lo, hi in STRETCHES:
        table(name, [r for r in on if lo <= int(r["step"]) < hi], read_ns, counts)
    table("core 1 over 16.67 ms (timed)", [r for r in on if int(r["r_busy_ns"]) > 16_670_000], read_ns, counts)
    if off:
        print(f"\ncore 1 busy: timed lines {mean(on, 'r_busy_ns') / 1e6:.2f} ms, "
              f"untimed {mean(off, 'r_busy_ns') / 1e6:.2f} ms (the split's cost)")


if __name__ == "__main__":
    main()
