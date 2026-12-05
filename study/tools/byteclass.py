#!/usr/bin/env python3
"""byteclass.py — what every byte of the exe's .text is (TODO M2a: byte
classification of the code sections).

    extern/venv/bin/python study/tools/byteclass.py      -> analysis/exe/byteclass.txt

Classes, first match wins:
  verified   an instruction of a function of analysis/exe/functions.txt
  candidate  an instruction of another function pcrecomp decoded (🔶)
  table      a jump table (analysis/exe/jumptables.txt, the "ok" ones)
  padding    a run of 0xCC, 0x90 or 0x00 between the above
  unknown    the rest: data in the code section, or code nobody decoded;
             its ranges of 16 bytes or more are listed, the places to look
             for missed functions.
Inputs: generated/level0/functions_full.json (tests/lifter/static/level0.py,
pcrecomp's full decode) and analysis/. Counts and addresses only (rules.md #9).
"""
from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FULL = ROOT / "generated" / "level0" / "functions_full.json"
OUT = ROOT / "analysis" / "exe" / "byteclass.txt"
sys.path.insert(0, str(ROOT / "scripts"))
from patch_game import EXE  # noqa: E402
import pefile  # noqa: E402

PAD = (0xCC, 0x90, 0x00)


def main() -> int:
    if not FULL.exists():
        raise SystemExit(f"missing {FULL.relative_to(ROOT)}: run tests/lifter/static/level0.py")
    pe = pefile.PE(str(ROOT / "games" / "Raw_Comparison" / EXE))
    base = pe.OPTIONAL_HEADER.ImageBase
    text = [s for s in pe.sections if s.Name.rstrip(b"\0") == b".text"][0]
    lo, data = base + text.VirtualAddress, text.get_data()[:text.Misc_VirtualSize]
    cls = bytearray(len(data))                        # 0 unknown, 1 verified, 2 candidate, 3 table, 4 padding
    verified = {int(l.split()[0], 16) for l in (ROOT / "analysis" / "exe" / "functions.txt").read_text().splitlines()
                if l.startswith("0x")}
    for f in json.loads(FULL.read_text())["functions"]:
        mark = 1 if f["address"] in verified else 2
        for b in f.get("blocks", []):
            for i in b["instructions"]:
                for k in range(i["address"] - lo, i["address"] - lo + len(i["bytes"]) // 2):
                    if 0 <= k < len(cls) and (cls[k] == 0 or cls[k] > mark):
                        cls[k] = mark
    for line in (ROOT / "analysis" / "exe" / "jumptables.txt").read_text().splitlines():
        w = line.split()
        if line.startswith("0x") and w[5] == "ok":
            t, n = int(w[0], 16) - lo, int(w[3])
            for k in range(t, min(t + 4 * n, len(cls))):
                if cls[k] == 0:
                    cls[k] = 3
    for k, b in enumerate(data):
        if cls[k] == 0 and b in PAD:
            cls[k] = 4
    names = {0: "unknown", 1: "verified", 2: "candidate", 3: "table", 4: "padding"}
    count = Counter(cls)
    ranges, k = [], 0
    while k < len(cls):
        if cls[k] == 0:
            e = k
            while e < len(cls) and cls[e] == 0:
                e += 1
            if e - k >= 16:
                ranges.append((lo + k, e - k))
            k = e
        else:
            k += 1
    head = ["# Every byte of the exe's .text (study/tools/byteclass.py): " + ", ".join(
        f"{names[c]} {count.get(c, 0)} ({100 * count.get(c, 0) / len(cls):.1f} %)" for c in range(5)),
        "# unknown ranges of 16 bytes or more: start  length"]
    OUT.write_text("\n".join(head) + "\n" + "".join(f"0x{a:08x} {n}\n" for a, n in ranges))
    print(head[0][2:])
    print(f"[byteclass] {len(ranges)} unknown ranges of 16+ bytes, {sum(n for _, n in ranges)} bytes "
          f"-> {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
