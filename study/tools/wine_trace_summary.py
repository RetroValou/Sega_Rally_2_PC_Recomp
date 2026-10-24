#!/usr/bin/env python3
"""Summarize a Wine/Proton trace log: which DirectX methods the game really calls.

Run the game with Steam launch options:
    WINEDEBUG=+ddraw,+dsound,+dinput,+dplay PROTON_LOG=1 %command%
then:  python3 tools/wine_trace_summary.py ~/steam-3526892719.log
Each Wine API entry point logs "trace:<channel>:<function> ...", e.g.
"trace:ddraw:d3d_device3_DrawPrimitive"; we count unique functions per channel.
"""
import collections
import re
import sys

pat = re.compile(r'trace:(ddraw|dsound|dinput|dplay|dplayx):(\w+)')
calls = collections.defaultdict(collections.Counter)
with open(sys.argv[1], errors='replace') as f:
    for line in f:
        m = pat.search(line)
        if m:
            calls[m.group(1)][m.group(2)] += 1
for chan, cnt in sorted(calls.items()):
    print('== %s : %d fonctions distinctes' % (chan, len(cnt)))
    for name, n in cnt.most_common():
        print('   %10d  %s' % (n, name))
