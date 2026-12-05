"""Minimal PE32 reader shared by the analysis scripts (no external dependency)."""
import re
import struct


def load(path):
    """Return (data, image_base, sections); section = (name, vsize, va, rawsize, rawoff)."""
    d = open(path, 'rb').read()
    o = struct.unpack_from('<I', d, 0x3c)[0]
    ns = struct.unpack_from('<H', d, o + 6)[0]
    osz = struct.unpack_from('<H', d, o + 20)[0]
    base = struct.unpack_from('<I', d, o + 24 + 28)[0]
    secs = []
    for i in range(ns):
        s = o + 24 + osz + 40 * i
        secs.append((d[s:s + 8].rstrip(b'\0').decode(),) + struct.unpack_from('<4I', d, s + 8))
    return d, base, secs


def text_range(base, secs):
    return [(base + va, base + va + vs) for n, vs, va, rs, ro in secs if n == '.text'][0]


def data_dwords(d, secs, names=('.rdata', '.data')):
    """Yield (section, index, value) for every aligned dword of the given sections."""
    for n, vs, va, rs, ro in secs:
        if n in names:
            for i in range(min(vs, rs) // 4):
                yield n, i, struct.unpack_from('<I', d, ro + 4 * i)[0]


def ghidra_functions(dump_c):
    """Entry addresses from a DumpAll.py output ('/* ===== NAME @ addr ===== */')."""
    src = open(dump_c, encoding='latin1').read()
    return set(int(m, 16) for m in re.findall(r'^/\* ===== \S+ @ ([0-9a-f]+) =====', src, re.M))
