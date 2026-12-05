#!/usr/bin/env python3
"""Code pointers stored in .rdata/.data that are not Ghidra function entries.

These are entry points a static recompiler must add (vtable methods, callbacks).
  missing_entries.py <binary> <ghidra DumpAll .c> [out.txt]
'likely' = byte before is padding/ret (0x90/0xCC/0xC3, or C2 xx xx): almost surely a function start.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import pe  # noqa: E402

binp, dump = sys.argv[1], sys.argv[2]
d, base, secs = pe.load(binp)
lo, hi = pe.text_range(base, secs)
funcs = pe.ghidra_functions(dump)
text = [s for s in secs if s[0] == '.text'][0]


def off(va):
    return text[4] + va - (base + text[2])


ptrs = set(v for _, _, v in pe.data_dwords(d, secs) if lo <= v < hi)
miss = sorted(p for p in ptrs if p not in funcs)
likely = [a for a in miss if d[off(a) - 1] in (0x90, 0xcc, 0xc3) or d[off(a) - 3] == 0xc2]
print('ghidra functions %d | code pointers in data %d | not a known entry %d | likely functions %d'
      % (len(funcs), len(ptrs), len(miss), len(likely)))
if len(sys.argv) > 3:
    open(sys.argv[3], 'w').write(''.join('%08x\n' % a for a in likely))
