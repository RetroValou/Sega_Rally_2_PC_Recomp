#!/usr/bin/env python3
"""DirectX GUIDs actually referenced by code (not just linked from dxguid.lib).

A GUID counts when its address appears as a symbol (DAT_xxx / IID_xxx) in the
Ghidra DumpAll output.
  dx_guid_refs.py <binary> <ghidra DumpAll .c> [iids.txt]
"""
import os
import re
import sys
import uuid

sys.path.insert(0, os.path.dirname(__file__))
import pe  # noqa: E402

binp, dump = sys.argv[1], sys.argv[2]
iids_txt = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(__file__), 'dx_iids.txt')
iids = dict(x.split('=') for x in open(iids_txt).read().split())
d, base, secs = pe.load(binp)
c = open(dump, encoding='latin1').read()
used = set()
for name, g in iids.items():
    b = uuid.UUID(g).bytes_le
    i = d.find(b)
    while i >= 0:
        for n, vs, va, rs, ro in secs:
            if ro <= i < ro + rs and re.search(r'_%08x\b' % (base + va + i - ro), c):
                used.add(name)
        i = d.find(b, i + 1)
print(os.path.basename(binp), sorted(used))
