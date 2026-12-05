#!/usr/bin/env python3
"""hot_split.py — the console hotprobe of a race (traces/vita_hot_2026-11-02, windows 5-18)
split between the drawing walk 0x63b9f5 and the step 0x470fd0 by the call counts of
the effects run's edges (traces/fx_arc_p/fx2.txt), each side scaled to the bench of
2026-11-03 (draw 22.23 -> 19.45, gate 12.92 -> 4.74 ms: PCR-32/33). A vague estimate
of each function's time now, per lockstep frame. Addresses and counts only (rules.md #9).

    extern/venv/bin/python study/tools/hot_split.py [N]
"""
import sys, collections
sys.path.insert(0, 'study/tools')
from pathlib import Path
import hot_report as H
funcs, edges, roots, esc = H.read_fx(Path('traces/fx_arc_p/fx2.txt'))
per, hosts, tot = H.read_hot(Path('traces/vita_hot_2026-11-02/hotprobe.txt'), '5-18')
byk = {(f.mod, f.va): f for f in funcs.values()}
DRAW=byk[('exe',0x63b9f5)].id; STEP=byk[('exe',0x470fd0)].id
# fraction of each function's calls that come from the draw walk
fd = {i: 0.0 for i in funcs}; fs = {i: 0.0 for i in funcs}
for it in range(60):
    nd, ns = {}, {}
    for i, f in funcs.items():
        if i == DRAW: nd[i], ns[i] = 1.0, 0.0; continue
        if i == STEP: nd[i], ns[i] = 0.0, 1.0; continue
        tot_in = sum(f.callers.values())
        if not tot_in: nd[i] = ns[i] = 0.0; continue
        nd[i] = sum(n * fd[c] for c, n in f.callers.items()) / tot_in
        ns[i] = sum(n * fs[c] for c, n in f.callers.items()) / tot_in
    fd, fs = nd, ns
S_=tot['samples']; secs=tot['seconds']; frames=1724; steps=per[('exe',0x417bd0)][2]
KD, KS = 19.45/22.23, 4.74/12.92   # bench: draw and gate, pcr32 run2 -> run5
sumd=sums=0
rows=[]
for k,(self_,incl,calls) in per.items():
    f = byk.get(k)
    a = fd[f.id] if f else 0; b = fs[f.id] if f else 0
    ms = self_/S_*secs*1000
    dn = ms*a/frames*KD; sn = ms*b/steps*KS
    sumd += dn; sums += sn
    rows.append((dn+sn, k, a, b, calls*a/frames + calls*b/steps, ms*1000/calls if calls else 0, self_/S_*100, incl/S_*100, dn, sn))
print(f"# old: {secs:.0f} s, {frames} frames, {steps} steps; estimated now per lockstep frame: draw-side {sumd:.1f} ms, step-side {sums:.1f} ms (bench: draw 19.45, gate 4.74)")
rows.sort(reverse=True)
for r in rows[:int(sys.argv[1]) if len(sys.argv)>1 else 40]:
    now,k,a,b,cpf,us,sp,ip,dn,sn = r
    print(f"{k[0]}:0x{k[1]:08x} draw{a*100:4.0f}% step{b*100:4.0f}% calls/lockstep-frame {cpf:8.1f} old_us/call {us:7.2f} self% {sp:5.2f} incl% {ip:5.2f} now_ms {now:5.2f} (d {dn:.2f} s {sn:.2f})")
