#!/usr/bin/env python3
"""dead_readers.py — the globals that code which runs writes and only code which never runs
reads (study/graphics-vs-logic.md « Read only by code that never runs »).

    python3 study/tools/dead_readers.py > out.txt

Reads the lift's instruction comments (generated/pcrecomp/<module>/lift, ignored: the game's
code) for every absolute [address] access, by function; « ran » is a function with an F line
in the effects probe's runs (traces/fxall/*/fx.txt, exact build, arcade and champ10_1). A
reader is a function that reads the address without writing it (a read-modify-write in a
writer is the writer's own). Prints addresses only (rules.md #9). Its readers include the
lift's split chunks (addresses inside a function, never entered as such): check each hit
against analysis/<module>/functions.txt.
"""
import collections
import glob
import re
import sys
ran=set()
for f in glob.glob('traces/fxall/*/fx.txt'):
    for line in open(f):
        p=line.split()
        if len(p)>3 and p[0]=='F': ran.add((p[2],int(p[3],16)))
def scan(mod,path):
    W=collections.defaultdict(set); R=collections.defaultdict(set)
    seen=set()
    for f in sorted(glob.glob(path)):
        fn=None
        for line in open(f,errors='replace'):
            m=re.match(r'\s*(?:static\s+)?void\s+sub_([0-9A-F]+)\s*\(',line)
            if m: fn=int(m.group(1),16)
            c=re.search(r'/\* (0x[0-9A-F]+): (.*) \*/',line)
            if not c or fn is None: continue
            k=(fn,c.group(1))
            if k in seen: continue
            seen.add(k)
            ins=c.group(2).lower()
            mm=re.search(r'dword ptr \[(0x[0-9a-f]+)\]|word ptr \[(0x[0-9a-f]+)\]|byte ptr \[(0x[0-9a-f]+)\]',ins)
            if not mm: continue
            a=int([g for g in mm.groups() if g][0],16)
            op=ins.split()[0]
            dst=ins.split(',')[0]
            if '[' in dst and op in ('mov','fstp','fst','movss','movaps','movups','add','sub','inc','dec','or','and','xor','fistp','movq','movd'):
                W[a].add(fn)
                if op in ('add','sub','inc','dec','or','and','xor'): R[a].add(fn)
            else: R[a].add(fn)
    out=[]
    for a,ws in W.items():
        if not any((mod,w) in ran for w in ws): continue
        readers=R[a]-ws
        if readers and not any((mod,r) in ran for r in readers):
            out.append((a,sorted(ws),sorted(readers)))
    for a,ws,rs in sorted(out):
        print(mod,hex(a),'writers',' '.join(hex(w) for w in ws if (mod,w) in ran)[:60],'| readers never run:',' '.join(hex(r) for r in rs)[:80])
    print(mod,len(out),'globals', file=sys.stderr)
scan('MGameD3D','generated/pcrecomp/MGameD3D/lift/recomp_*.c')
scan('MGameGL','generated/pcrecomp/MGameGL/lift/recomp_*.c')
scan('exe','generated/pcrecomp/lift/recomp_*.c')
