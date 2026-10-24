#!/usr/bin/env python3
"""Rough vtable census: runs of >= 3 consecutive .rdata dwords pointing into .text.

Adjacent tables merge into one run, so sizes are upper bounds.
  vtables.py <binary>...
"""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import pe  # noqa: E402

for path in sys.argv[1:]:
    d, base, secs = pe.load(path)
    lo, hi = pe.text_range(base, secs)
    runs, run = [], 0
    for _, _, v in pe.data_dwords(d, secs, ('.rdata',)):
        if lo <= v < hi:
            run += 1
            continue
        if run >= 3:
            runs.append(run)
        run = 0
    print('%-24s tables~%4d methods~%5d largest %s'
          % (os.path.basename(path), len(runs), sum(runs), sorted(runs)[-5:]))
