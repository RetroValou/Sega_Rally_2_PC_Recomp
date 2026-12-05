#!/usr/bin/env python3
"""integrity.py — code integrity (TODO M2): the code sections late in a run equal
the file, but for the hook's own int3 sites. A difference is code the game
writes at run time, which a static lift cannot know.

    tests/oracle/integrity.py probe [replay_salu ...] [--reuse]

Per scenario, two oracle runs (all scenarios at once, run.py's slots):
1. traces/integrity/<scenario>_map/, with `+loaddll`: where each game DLL lands.
   Kept for the next call, so a rerun only does step 2.
2. traces/integrity/<scenario>/: the copy dumps every executable section of the
   exe one step before `quit`, and of each DLL one step before its `free`
   (`load`/`free` events) or, for those COM loads and never frees, before `quit`.
Each dump is compared with the file, the DLLs relocated to their base. A byte
that changed inside a known function (analysis/, study/candidates/) is the failure;
one outside is data in an executable section (the patcher's variables). The int3
sites (the step, the frame, the scenario's counters, logcalls, fp and cover sites)
are left out. Prints addresses and counts only (rules.md #9).
"""
from __future__ import annotations

import os
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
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


def scenario_copy(stem: str, secs, extra: list[str] | None = None) -> tuple[Path, set[int], dict[str, set[int]], int]:
    """The scenario with its includes rebased and the dumps added. extra=None: no dump."""
    src = HERE / "scenarios" / f"{stem}.txt"
    lines, sites, quit_at, mod_sites = [], set(FIXED_SITES), None, {}
    for line in src.read_text().splitlines():
        w = line.split("#", 1)[0].split()
        if len(w) == 2 and w[0] == "include" and not w[1].startswith("/"):
            line = f"include {os.path.relpath(src.parent / w[1], OUT)}"
        if w and w[0] in ("count", "logcalls", "cover") and len(w) >= 2:
            sites.add(int(w[-1] if w[0] == "cover" else w[2], 16))
        if w and w[0] == "fpsite" and len(w) >= 4:
            sites.add(int(w[3], 16))
            mod_sites.setdefault(w[2].lower(), set()).add(int(w[3], 16))
        m = re.match(r"^(\d+)\s+quit\b", line)
        if m:
            quit_at = int(m.group(1))
        lines.append(line)
    if quit_at is None:
        raise SystemExit(f"{stem}: no quit step")
    if extra is None:
        dest = OUT / f"{stem}_map.txt"
    else:
        lines += [f"{quit_at - 1} dump code_{name.strip('.')} 0x{va:x} 0x{len(data):x}" for name, va, data in secs] + extra
        dest = OUT / f"{stem}.txt"
    dest.write_text(f"# integrity.py: {src.relative_to(ROOT)} with the code sections dumped\n" + "\n".join(lines) + "\n")
    return dest, sites, mod_sites, quit_at


def run(scen: Path, out: Path, *more: str) -> None:
    subprocess.run([sys.executable, str(HERE / "run.py"), str(scen), "--out", str(out), *more],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def game_dlls() -> dict[str, Path]:
    return {p.name.lower(): p for p in (ROOT / "games" / "Raw_Comparison").rglob("*")
            if p.suffix.lower() == ".dll" and p.name.lower() != "dinput.dll" and ".pristine" not in p.parts}


def lives(mapdir: Path, quit_at: int) -> list[tuple[str, int, int]]:
    """(dll, base, step to dump at) for each stay of a game DLL in memory."""
    dlls, out, open_at = game_dlls(), [], {}
    com = {}
    for m in re.finditer(r'Loaded L"([^"]+)" at ([0-9a-fA-F]+): native|Unloaded module L"([^"]+)"',
                         (mapdir / "wine.log").read_text(errors="replace")):
        name = (m.group(1) or m.group(3)).replace("\\\\", "\\").rsplit("\\", 1)[-1].lower()
        if name in dlls:
            if m.group(3):
                com.pop(name, None)      # gone before the hook, like miscdll
            else:
                com[name] = int(m.group(2), 16)
    for line in (mapdir / "events.txt").read_text(errors="replace").splitlines():
        w = line.split()
        if len(w) >= 4 and w[1] == "load" and w[2].lower() in dlls:
            open_at[w[2].lower()] = (int(w[0]), int(w[3], 16))
            com.pop(w[2].lower(), None)
        elif len(w) >= 3 and w[1] == "free" and w[2].lower() in open_at:
            step, base = open_at.pop(w[2].lower())
            if int(w[0]) - 1 > step:
                out.append((w[2].lower(), base, int(w[0]) - 1))
    out += [(n, b, quit_at - 1) for n, (_, b) in open_at.items()]
    out += [(n, b, quit_at - 1) for n, b in com.items()]
    return out


def dll_sections(path: Path, base: int) -> list[tuple[str, int, bytes]]:
    """Executable sections relocated by hand: pefile's relocate_image skips valid
    entries of the table (Options.dll: 5 570 of its 5 710), Wine applies them all."""
    pe = pefile.PE(str(path), fast_load=True)
    image = bytearray(pe.get_memory_mapped_image())
    d = pe.OPTIONAL_HEADER.DATA_DIRECTORY[5]
    delta = base - pe.OPTIONAL_HEADER.ImageBase
    i = d.VirtualAddress
    while i + 8 <= d.VirtualAddress + d.Size:
        page, size = struct.unpack_from("<II", image, i)
        if size < 8:
            break
        for k in range(8, size, 2):
            e = struct.unpack_from("<H", image, i + k)[0]
            if e >> 12 == 3:
                rva = page + (e & 0xfff)
                struct.pack_into("<I", image, rva, (struct.unpack_from("<I", image, rva)[0] + delta) & 0xffffffff)
        i += size
    return [(s.Name.rstrip(b"\0").decode().strip("."), s.VirtualAddress,
             bytes(image[s.VirtualAddress:s.VirtualAddress + s.Misc_VirtualSize]))
            for s in pe.sections if s.Characteristics & 0x20000000]


def code_ranges(stem: str) -> list[tuple[int, int]]:
    """The module's known code: analysis/ and the candidates, at preferred addresses."""
    want = {stem.lower()}
    rows = []
    for folder, pattern in ((ROOT / "analysis", "{}/functions.txt"), (ROOT / "study" / "candidates", "{}.txt")):
        for d in folder.iterdir():
            if d.stem.lower() in want:
                f = folder / pattern.format(d.stem)
                if f.exists():
                    for line in f.read_text().splitlines():
                        w = line.split()
                        if len(w) >= 2 and w[0].startswith("0x"):
                            rows.append((int(w[0], 16), int(w[1], 16)))
    return rows


def classify(addrs: list[int], code: list[tuple[int, int]]) -> tuple[list[int], int]:
    """(differing bytes inside known code, the others: data in an executable section)."""
    inside = [a for a in addrs if any(lo <= a <= hi for lo, hi in code)]
    return inside, len(addrs) - len(inside)


def line(label: str, size: int, addrs: list[int], code: list[tuple[int, int]]) -> tuple[str, int]:
    inside, data = classify(addrs, code)
    text = f"{label}: {size} bytes, {len(inside)} changed in code, {data} changed in data"
    return text + (" (preferred addresses): " + " ".join(f"0x{a:08x}" for a in inside[:12]) if inside else ""), bool(inside)


def one(stem: str, secs, reuse: bool) -> tuple[list[str], int]:
    mapdir = OUT / f"{stem}_map"
    scen, sites, mod_sites, quit_at = scenario_copy(stem, secs)
    if not (mapdir / "events.txt").exists():
        run(scen, mapdir, "--winedebug", "+loaddll")
    stays, dlls, extra = lives(mapdir, quit_at), game_dlls(), []
    for name, base, step in stays:
        for sec, rva, data in dll_sections(dlls[name], base):
            extra.append(f"{step} dump mod_{Path(name).stem}_{sec} 0x{base + rva:x} 0x{len(data):x}")
    scen, sites, mod_sites, quit_at = scenario_copy(stem, secs, extra)
    if not reuse:
        run(scen, OUT / stem)
    report, bad = [], 0
    exe_code = code_ranges("exe")
    for name, va, data in secs:
        dumps = sorted((OUT / stem).glob(f"dump_code_{name.strip('.')}_*.bin"))
        if not dumps:
            report.append(f"{stem} {name}: no dump (the run did not reach it)")
            bad += 1
            continue
        got = dumps[-1].read_bytes()
        diff = [va + i for i in range(min(len(got), len(data))) if got[i] != data[i] and va + i not in sites]
        text, b = line(f"{stem} {name}", len(data), diff, exe_code)
        report.append(text)
        bad += b
    for name, base, step in stays:
        pref = pefile.PE(str(dlls[name]), fast_load=True).OPTIONAL_HEADER.ImageBase
        code = code_ranges(Path(name).stem)
        for sec, rva, data in dll_sections(dlls[name], base):
            f = OUT / stem / f"dump_mod_{Path(name).stem}_{sec}_{step}.bin"
            if not f.exists():
                report.append(f"{stem} {name} {sec} step {step}: no dump (not at 0x{base:x} then?)")
                bad += 1
                continue
            got = f.read_bytes()
            skip = {a - pref for a in mod_sites.get(name, ())}
            diff = [pref + rva + i for i in range(min(len(got), len(data))) if got[i] != data[i] and rva + i not in skip]
            text, b = line(f"{stem} {name} {sec} at 0x{base:x} step {step}", len(data), diff, code)
            report.append(text)
            bad += b
    return report, bad


def main() -> int:
    reuse = "--reuse" in sys.argv         # compare the dumps of the last run again
    stems = [a for a in sys.argv[1:] if a != "--reuse"] or ["probe"]
    OUT.mkdir(parents=True, exist_ok=True)
    secs = sections()
    bad = 0
    with ThreadPoolExecutor(len(stems)) as pool:
        for report, n in pool.map(lambda stem: one(stem, secs, reuse), stems):
            for line in report:
                print(f"[integrity] {line}")
            bad += n
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
