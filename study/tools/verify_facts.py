#!/usr/bin/env python3
"""verify_facts.py — re-checks, on the original binaries, the facts that
docs/game/ marks ✅ with "proof: verify_facts". Prints one line per fact,
OK or FAIL; exit status 1 if any fails. Prints no game bytes: only
addresses, sizes, hashes, counts and decoded meanings.

    extern/venv/bin/python study/tools/verify_facts.py [--patched] [game folder]

Default game folder: games/Raw_Comparison. The MD5 checks always read the
*.bak files (they identify the source build). The other facts are read on
the *.bak originals by default, or with --patched on the patched files,
which are the recompilation target (rules.md #12, #13).
"""
from __future__ import annotations

import glob
import hashlib
import os
import struct
import sys

try:
    import capstone
    import pefile
except ImportError:
    sys.exit("needs the project venv: extern/venv/bin/python study/tools/verify_facts.py")

sys.path.insert(0, os.path.dirname(__file__))
import sr2replay  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PATCHED = "--patched" in sys.argv[1:]
_args = [a for a in sys.argv[1:] if a != "--patched"]
GAME = _args[0] if _args else os.path.join(ROOT, "games", "Raw_Comparison")
FAILS = 0

# docs/game/overview.md, "Files of the target build"
EXPECTED_MD5 = {
    "SEGA RALLY 2.exe": "51b3da97c3c73611d3516b65bb684cb5",
    "MUSASHI/MGameD3D.dll": "201a9cc68096231eebcd602a65b7af6e",
    "MUSASHI/MGameGL.dll": "3d095385ece996088381dd77a0f5f954",
    "MUSASHI/MGLBackground.dll": "e7cc2a9f084a39c6f119fa1a1d769e30",
    "MUSASHI/MGAudio.dll": "b05b9c8e84e8a5b051045e48ea9d6bab",
    "MUSASHI/MGSound.dll": "a9698c1d866a34cd632c8d6e7e8f5fbb",
    "MUSASHI/MGInput.dll": "7aa0b3aede10fd247835ad346c2ecee8",
    "MUSASHI/MGNetWk.dll": "0a9f86f51aa5b864bb56340cacd2b4a5",
    "Options.dll": "25c523277608e7cf2491ee8c67dd7fce",
    "Title.dll": "b1c6ea70b15cc41752c630ae0fb0cf0c",
    "ReplayGallery.dll": "f0db027aa72f43d146859eaef51d74f0",
    "Record.dll": "55c64552367b99ad246b7b3b3dbd5fa1",
    "AdvTelop.dll": "977dd8801a281e987c4503c9fb2f8778",
    "Champagn.dll": "b8dbfe718eef561f12c99223ba7b9ec4",
    "MSelect.dll": "1e6f713c39efb1558c79b795754d6e3a",
}


def check(ok: bool, label: str, detail: str = "") -> None:
    global FAILS
    FAILS += 0 if ok else 1
    print(f"{'OK  ' if ok else 'FAIL'} {label}" + (f"  ({detail})" if detail else ""))


def orig(rel: str) -> str:
    p = os.path.join(GAME, rel)
    return p + ".bak" if os.path.exists(p + ".bak") else p


def code(rel: str) -> str:
    """The file the facts are read on: the patched target with --patched."""
    return os.path.join(GAME, rel) if PATCHED else orig(rel)


def md5(path: str) -> str:
    return hashlib.md5(open(path, "rb").read()).hexdigest()


def direct_calls(img: bytes, text_va: int, size: int, base: int, target: int) -> list[int]:
    t = img[text_va - base:text_va - base + size]
    return [text_va + i for i in range(len(t) - 5)
            if t[i] == 0xE8 and (text_va + i + 5 + struct.unpack_from("<i", t, i + 1)[0]) & 0xFFFFFFFF == target]


def main() -> int:
    print(f"game folder: {GAME}")
    for rel, want in EXPECTED_MD5.items():
        check(md5(orig(rel)) == want, f"MD5 {rel}", want)

    exe = pefile.PE(code("SEGA RALLY 2.exe"))
    oh = exe.OPTIONAL_HEADER
    base = oh.ImageBase
    img = exe.get_memory_mapped_image()
    check(base == 0x400000 and base + oh.AddressOfEntryPoint == 0x488B46, "exe base 0x400000, entry 0x488b46")
    check(oh.DATA_DIRECTORY[5].Size == 0, "exe has no relocations")
    check(exe.FILE_HEADER.TimeDateStamp == 0x380E75FB, "exe link timestamp 0x380e75fb (1999-10-21)")
    secs = {s.Name.rstrip(b"\0").decode(): (base + s.VirtualAddress, s.Misc_VirtualSize) for s in exe.sections}
    want = {".text": (0x401000, 0x936CA), ".rdata": (0x495000, 0x12DF0), ".data": (0x4A8000, 0xF91BC),
            "STATUSDA": (0x5A2000, 0xAAD), "METERDAT": (0x5A3000, 0x10323), "MYDATA": (0x5B4000, 0x3FAF),
            "ALIGN16D": (0x5B8000, 0x15A6), "MGAMEMAT": (0x5BA000, 0x80000), ".rsrc": (0x63A000, 0x980)}
    if PATCHED:
        # sr2-patcher appends its code as one section; its size depends on the patch list
        sr2 = secs.pop(".sr2", None)
        check(sr2 is not None and sr2[0] == 0x63B000, "patched exe: sr2-patcher section .sr2 at 0x63b000",
              f"size {sr2[1]:#x}" if sr2 else "missing")
    check(secs == want, "exe sections (VA, virtual size) as documented")
    imports = {e.dll.decode().upper() for e in exe.DIRECTORY_ENTRY_IMPORT}
    check(not imports & {"DDRAW.DLL", "DINPUT.DLL", "DSOUND.DLL", "DPLAYX.DLL"},
          "exe imports no DirectX", ",".join(sorted(imports)))

    text_va, text_size = secs[".text"]
    iat = {i.address: i.name.decode() for e in exe.DIRECTORY_ENTRY_IMPORT for i in e.imports if i.name}
    cci = next(a for a, n in iat.items() if n == "CoCreateInstance")
    t = img[text_va - base:text_va - base + text_size]
    sites = [text_va + i for i in range(len(t) - 6)
             if t[i] == 0xFF and t[i + 1] == 0x15 and struct.unpack_from("<I", t, i + 2)[0] == cci]
    check(len(sites) == 9 and sites[0] == 0x421399 and sites[-1] == 0x484B84,
          "9 CoCreateInstance sites, 0x421399..0x484b84", " ".join(hex(s) for s in sites))

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    rng = list(md.disasm(img[0x46B5F0 - base:0x46B5F0 - base + 0x1E], 0x46B5F0))
    ops = " ; ".join(f"{i.mnemonic} {i.op_str}" for i in rng)
    check("0x4cdc20" in ops and "0x41c64e6d" in ops and "0x3039" in ops,
          "RNG 0x46b5f0: x = x*0x41C64E6D + 0x3039, state at 0x4cdc20")
    check(struct.unpack_from("<I", img, 0x4CDC20 - base)[0] == 1, "RNG initial state = 1 (.data)")
    n_i = len(direct_calls(img, text_va, text_size, base, 0x46B5F0))
    n_f = len(direct_calls(img, text_va, text_size, base, 0x46B610))
    check((n_i, n_f) == (44, 18), "RNG call sites: 44 to 0x46b5f0 (int), 18 to 0x46b610 (float)", f"{n_i}, {n_f}")

    step = direct_calls(img, text_va, text_size, base, 0x470FD0)
    check(step == [0x417DA2, 0x417DD5, 0x428805, 0x428820, 0x428888, 0x4288CA],
          "0x470fd0 (scene-tree update) called 4x from the gate 0x4287f0, 2x from 0x417d.. (race, nested)")
    gate = " ; ".join(f"{i.mnemonic} {i.op_str}" for i in md.disasm(img[0x4288B0 - base:0x4288B6 - base], 0x4288B0))
    check("cmp ebx, 5" in gate, "gate: at most 4 catch-up steps per drawn frame (cmp ebx, 5 at 0x4288b0)")
    check(direct_calls(img, text_va, text_size, base, 0x4287F0) == [0x4280B4], "gate 0x4287f0 called once, from 0x4280a0")
    vt = struct.unpack_from("<I", img, 0x49B9D4 - base)[0]
    check(vt == 0x444340, "pad update 0x444340 is a virtual method (pointer at 0x49b9d4)")
    vt = struct.unpack_from("<I", img, 0x49B4E0 - base)[0]
    check(vt == 0x424E90, "particle update 0x424e90 is a virtual method (pointer at 0x49b4e0)")

    mods = sorted(glob.glob(os.path.join(GAME, "*.dll")) + glob.glob(os.path.join(GAME, "MUSASHI", "*.dll")))
    bad = []
    for m in mods:
        if m.endswith("dinput.dll"):
            continue                    # the test hook, not a game file
        p = pefile.PE(code(os.path.relpath(m, GAME)), fast_load=True)
        if p.OPTIONAL_HEADER.ImageBase != 0x10000000 or p.OPTIONAL_HEADER.DATA_DIRECTORY[5].Size == 0:
            bad.append(os.path.basename(m))
    check(not bad, f"all {len(mods) - 1} game DLLs: base 0x10000000 with relocations", ",".join(bad))

    mainmode = pefile.PE(code("MainMode.dll"))
    names = [e.name.decode() for e in mainmode.DIRECTORY_ENTRY_EXPORT.symbols]
    check(names == ["_MainModeDraw@4", "_MainModeEnd@4", "_MainModeExec@4", "_MainModeInit@4"],
          "MainMode.dll exports _MainModeInit/Exec/Draw/End@4")

    reps = glob.glob(os.path.join(GAME, "BINDATA", "**", "*.[Rr][Ee][Pp]"), recursive=True)
    car = [r for r in reps if os.sep + "CAR" + os.sep in r.upper()]
    check(len(reps) == 31 and len(car) == 19, "31 .REP demos, 19 in BINDATA/CAR", f"{len(reps)}, {len(car)}")
    nfiles = sum(len(f) for _, _, f in os.walk(os.path.join(GAME, "BINDATA")))
    # 3554 stock; a patched install has 3583 (25 .bak + 4 lobby BMPs added by sr2-patcher)
    check(nfiles == 3554, "BINDATA: 3554 files in a stock full install", str(nfiles))

    salu = os.path.join(ROOT, "games", "Replays", "SALU.SR2")
    if os.path.exists(salu):
        info, s = sr2replay.parse(salu)
        lens = {len(v) for v in s.values()}
        check(lens == {10335}, "SALU.SR2: 5 channels of 10335 frames")
        check(info["laps_ms"] == (59892, 54509, 55326), "SALU.SR2 laps 59892/54509/55326 ms")
        check([sum(x) for x in info["sectors_ms"]] == list(info["laps_ms"]), "SALU.SR2: 8 sectors sum to each lap")
        check(info["setup"][0] == 28, "SALU.SR2: car 28")
    else:
        print("skip SALU.SR2 checks: games/Replays/SALU.SR2 not present")
    print(f"{FAILS} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
