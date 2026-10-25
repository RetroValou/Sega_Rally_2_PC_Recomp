#!/usr/bin/env python3
"""integrity.py — code integrity (TODO M2a): the exe's code sections late in a
run equal the file, but for the hook's own int3 sites. A difference is code
the game writes at run time, which a static lift cannot know.

    tests/oracle/integrity.py probe [replay_salu ...]

Per scenario: a copy that dumps every executable section one step before its
`quit` (traces/integrity/<scenario>.txt), run into traces/integrity/<scenario>/
(all at once, run.py's slots), then each dump compared with the file. The
int3 sites (the step, the frame, the scenario's counters, logcalls, fp and
cover sites) are left out. Prints addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "traces" / "integrity"
sys.path.insert(0, str(ROOT / "scripts"))
from patch_game import EXE  # noqa: E402
import pefile  # noqa: E402

FIXED_SITES = {0x470fd0, 0x4280a0}       # tests/oracle/hook/sr2hook.c STEP_ADDR, FRAME_ADDR


def sections() -> list[tuple[str, int, bytes]]:
    pe = pefile.PE(str(ROOT / "games" / "Raw_Comparison" / EXE))
    base = pe.OPTIONAL_HEADER.ImageBase
    return [(s.Name.rstrip(b"\0").decode(), base + s.VirtualAddress, s.get_data()[:s.Misc_VirtualSize])
            for s in pe.sections if s.Characteristics & 0x20000000]


def scenario_copy(stem: str, secs) -> tuple[Path, set[int]]:
    src = HERE / "scenarios" / f"{stem}.txt"
    lines, sites, quit_at = [], set(FIXED_SITES), None
    for line in src.read_text().splitlines():
        w = line.split("#", 1)[0].split()
        if len(w) == 2 and w[0] == "include" and not w[1].startswith("/"):
            line = f"include {os.path.relpath(src.parent / w[1], OUT)}"
        if w and w[0] in ("count", "logcalls", "cover") and len(w) >= 2:
            sites.add(int(w[-1] if w[0] == "cover" else w[2], 16))
        if w and w[0] == "fpsite" and len(w) >= 4:
            sites.add(int(w[3], 16))
        m = re.match(r"^(\d+)\s+quit\b", line)
        if m:
            quit_at = int(m.group(1))
        lines.append(line)
    if quit_at is None:
        raise SystemExit(f"{stem}: no quit step")
    lines += [f"{quit_at - 1} dump code_{name.strip('.')} 0x{va:x} 0x{len(data):x}" for name, va, data in secs]
    dest = OUT / f"{stem}.txt"
    dest.write_text(f"# integrity.py: {src.relative_to(ROOT)} with the code sections dumped\n" + "\n".join(lines) + "\n")
    return dest, sites


def main() -> int:
    stems = sys.argv[1:] or ["probe"]
    OUT.mkdir(parents=True, exist_ok=True)
    secs = sections()
    runs = {}
    for stem in stems:
        scen, sites = scenario_copy(stem, secs)
        runs[stem] = (sites, subprocess.Popen([sys.executable, str(HERE / "run.py"), str(scen), "--out", str(OUT / stem)],
                                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    bad = 0
    for stem, (sites, p) in runs.items():
        p.wait()
        for name, va, data in secs:
            dumps = sorted((OUT / stem).glob(f"dump_code_{name.strip('.')}_*.bin"))
            if not dumps:
                print(f"[integrity] {stem} {name}: no dump (the run did not reach it)")
                bad += 1
                continue
            run = dumps[-1].read_bytes()
            diff = [va + i for i in range(min(len(run), len(data))) if run[i] != data[i] and va + i not in sites]
            print(f"[integrity] {stem} {name}: {len(data)} bytes, {len(diff)} written at run time"
                  + (": " + " ".join(f"0x{a:08x}" for a in diff[:12]) if diff else ""))
            bad += bool(diff)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
