#!/usr/bin/env python3
"""Group COM-style indirect calls (**(code **)(*OBJ + off))(OBJ, ...) by object expression.

Prints, per object expression, the vtable indices called (offset / 4). Object names
like piVar1 are per-function locals, so they are grouped per function.
  com_calls.py <ghidra DumpAll .c> [object-name-regex]
"""
import collections
import re
import sys

pat = re.compile(r'\(\*\*\(code \*\*\)\((\*.+?) \+ (0x[0-9a-f]+|\d+)\)\)')
src = open(sys.argv[1], encoding='latin1').read()
want = re.compile(sys.argv[2]) if len(sys.argv) > 2 else None
groups = collections.defaultdict(set)
for f in re.split(r'\n/\* ===== ', src)[1:]:
    fname = f.split(' ', 1)[0]
    for m in pat.finditer(f):
        obj = m.group(1)[1:]
        key = obj if obj.startswith('DAT_') else '%s:%s' % (fname, obj)
        if want is None or want.search(obj):
            groups[key].add(int(m.group(2), 0) // 4)
for k, v in sorted(groups.items(), key=lambda kv: -len(kv[1])):
    print('%-55s %s' % (k[:55], sorted(v)))
