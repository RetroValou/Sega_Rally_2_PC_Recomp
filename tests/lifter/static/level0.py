#!/usr/bin/env python3
"""level0.py — the static checks of docs/testing/recomp-tests.md level 0 on
the target (needs the game, so local only; rules.md #27).

    extern/venv/bin/python tests/lifter/static/level0.py [--determinism] [--show N]
    extern/venv/bin/python tests/lifter/static/level0.py --module MUSASHI/MGAudio.dll
    extern/venv/bin/python tests/lifter/static/level0.py --all-modules

Checks 2 to 5 run on the exe, on one DLL (--module, its catalog
analysis/<name>/functions.txt), or on the exe and every DLL with a catalog
(--all-modules); check 1 covers every module each time.

1. importer: every module of analysis/modules.toml is present with its size,
   MD5 (the original, and the patched file where manifest/builds.toml lists
   one), image base, relocation flag and timestamp; sections inside the
   image and not overlapping;
2. catalog (analysis/<module>/functions.txt): functions do not overlap,
   every seed of analysis/<module>/seeds.txt is a function start, every
   start is an instruction start of pcrecomp's decode;
3. direct calls: the target of every `call rel32` inside a catalogued
   function is a catalogued function (verified or candidate); a get-EIP
   (`call` to the next instruction, a `pop`: sr2-patcher's `.sr2` code)
   is not a call and is counted apart;
4. decoder consensus: pcrecomp's decoder (capstone) against two independent
   ones, Ghidra (study/ghidra/InstrList.py, ghidra_instr.txt beside the
   module's recoveries in generated/pcrecomp/) and GNU objdump (linear
   sweep of the .text section), on every address
   both decoded: the instruction length must agree; mnemonics are compared
   as pairs, since each tool names some instructions its own way;
5. with --determinism: pcrecomp's translator run twice on the module gives
   byte-identical C.

Prints counts and addresses only (rules.md #9). Exit 1 when a check fails.
Inputs it makes itself go to generated/level0/ (the exe's) and
generated/level0/<name>/ (a DLL's).
"""
from __future__ import annotations

import argparse
import bisect
import dataclasses
import hashlib
import json
import os
import re
import subprocess
import sys
import tomllib
from collections import Counter
from pathlib import Path

import pefile

ROOT = Path(__file__).resolve().parents[3]
GAME = ROOT / "games" / "Raw_Comparison"
EXE = GAME / "SEGA RALLY 2.exe"
PC = ROOT / "extern" / "pcrecomp"
OUT = ROOT / "generated" / "level0"
PY = sys.executable
# Names the decoders give the same instruction (capstone first). Anything
# else that differs is listed for a look; only a length difference fails.
ALIASES = {("je", "jz"), ("jne", "jnz"), ("jb", "jc"), ("jae", "jnc"), ("sete", "setz"), ("setne", "setnz"),
           ("setb", "setc"), ("setae", "setnc"), ("cmovb", "cmovc"), ("cmovae", "cmovnc"), ("cmove", "cmovz"),
           ("cmovne", "cmovnz"), ("wait", "fwait"), ("pushal", "pushad"), ("popal", "popad")}
STRING_OPS = ("movs", "stos", "lods", "scas", "cmps")    # capstone movsd = objdump movs with dword operands

failures: list[str] = []


@dataclasses.dataclass
class Module:
    """where a module's inputs and outputs are"""
    path: Path                  # the patched file
    ana: Path                   # analysis/<name>/
    cand: Path                  # study/candidates/<name>.txt
    out: Path                   # what this tool makes
    ghidra: Path                # Ghidra's instruction list (study/ghidra/InstrList.py)
    reloc: str | None           # the translator's --reloc-symbol (PCR-13), a DLL's


def module(rel: str | None) -> Module:
    if rel is None:
        return Module(EXE, ROOT / "analysis" / "exe", ROOT / "study" / "candidates" / "exe.txt", OUT,
                      ROOT / "generated" / "pcrecomp" / "ghidra_instr.txt", None)
    stem = Path(rel).stem
    return Module(GAME / rel, ROOT / "analysis" / stem, ROOT / "study" / "candidates" / f"{stem}.txt",
                  OUT / stem, ROOT / "generated" / "pcrecomp" / stem / "ghidra_instr.txt", f"BASE_{stem}")


def catalogued() -> list[str]:
    """every DLL with a catalog, as a path relative to the game folder"""
    out = []
    for d in sorted((ROOT / "analysis").iterdir()):
        if d.name != "exe" and (d / "functions.txt").exists():
            rel = next((r for r in (f"{d.name}.dll", f"MUSASHI/{d.name}.dll") if (GAME / r).exists()), None)
            if rel:
                out.append(rel)
    return out


def seeds_of(m: Module) -> list[str]:
    s = m.ana / "seeds.txt"
    return [w for w in (l.split("#", 1)[0].strip() for l in s.open()) if w] if s.exists() else []


def fail(msg: str) -> None:
    failures.append(msg)
    print(f"  FAIL {msg}")


def md5(p: Path) -> str:
    return hashlib.md5(p.read_bytes()).hexdigest()


def check_importer() -> None:
    mods = tomllib.loads((ROOT / "analysis" / "modules.toml").read_text())["module"]
    patched = tomllib.loads((ROOT / "manifest" / "builds.toml").read_text())["build"]["eu-p3"]["patched"]["md5"]
    for name, m in mods.items():
        f = GAME / m["file"].replace("\\", "/")
        orig = f.with_name(f.name + ".bak") if f.with_name(f.name + ".bak").exists() else f
        if not f.exists():
            fail(f"{m['file']}: missing")
            continue
        if orig.stat().st_size != m["size"] or md5(orig) != m["md5"]:
            fail(f"{m['file']}: original size/MD5 differ from analysis/modules.toml")
        want = patched.get(m["file"])
        if want and md5(f) != want:
            fail(f"{m['file']}: patched MD5 differs from manifest/builds.toml")
        if bool(want) != ("patched_md5" in m and m["patched_md5"] == want) and "patched_md5" in m:
            fail(f"{m['file']}: patched_md5 of modules.toml and builds.toml disagree")
        pe = pefile.PE(str(f), fast_load=True)
        oh, fh = pe.OPTIONAL_HEADER, pe.FILE_HEADER
        relocs = oh.DATA_DIRECTORY[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_BASERELOC"]].Size > 0
        if oh.ImageBase != m["image_base"] or relocs != m["relocations"] or fh.TimeDateStamp != m["timestamp"]:
            fail(f"{m['file']}: base/relocations/timestamp differ from analysis/modules.toml")
        secs = sorted((s.VirtualAddress, s.VirtualAddress + max(s.Misc_VirtualSize, s.SizeOfRawData)) for s in pe.sections)
        if any(a[1] > b[0] for a, b in zip(secs, secs[1:])) or (secs and secs[-1][1] > oh.SizeOfImage):
            fail(f"{m['file']}: sections overlap or exceed SizeOfImage")
    print(f"1. importer: {len(mods)} modules checked")


def pcrecomp_decode(m: Module) -> dict[int, tuple[int, str]]:
    """address -> (length, mnemonic) of every instruction pcrecomp decoded"""
    m.out.mkdir(parents=True, exist_ok=True)
    (m.out / "seeds.json").write_text(json.dumps(seeds_of(m)))
    full = m.out / "functions_full.json"
    subprocess.run([PY, str(PC / "tools" / "disasm" / "disasm32.py"), str(m.path), "-o", str(full), "--full",
                    "--seed-functions", str(m.out / "seeds.json")], check=True, capture_output=True)
    ins = {}
    for f in json.loads(full.read_text())["functions"]:
        for b in f.get("blocks", []):
            for i in b["instructions"]:
                ins[i["address"]] = (len(i["bytes"]) // 2, i["mnemonic"], i["op_str"])
    return ins


def check_catalog(m: Module, ins: dict) -> list[tuple[int, int]]:
    rows = [l.split() for l in (m.ana / "functions.txt").read_text().splitlines()
            if l and not l.startswith("#")]
    funcs = sorted((int(r[0], 16), int(r[1], 16)) for r in rows)
    over = [(a, b) for a, b in zip(funcs, funcs[1:]) if a[1] >= b[0]]
    for a, b in over[:5]:
        fail(f"functions 0x{a[0]:08x} and 0x{b[0]:08x} overlap")
    starts = {a for a, _ in funcs}
    seeds = {int(w, 16) for w in seeds_of(m)}
    if seeds - starts:
        fail(f"{len(seeds - starts)} seeds are not function starts, e.g. 0x{min(seeds - starts):08x}")
    not_ins = sorted(starts - set(ins))
    if not_ins:
        fail(f"{len(not_ins)} function starts are not instruction starts, e.g. 0x{not_ins[0]:08x}")
    print(f"2. catalog: {len(funcs)} functions, {len(over)} overlaps, {len(seeds)} seeds, "
          f"{len(not_ins)} starts outside the decode")
    return funcs


def check_calls(m: Module, ins: dict, funcs: list[tuple[int, int]], show: int) -> None:
    # 🔶 starts: known, not yet proven
    known = {a for a, _ in funcs} | {int(l.split()[0], 16) for l in m.cand.read_text().splitlines()
                                    if l and not l.startswith("#")}
    st = [a for a, _ in funcs]
    unknown, n, geteip = Counter(), 0, 0
    for a, (ln, mn, op) in ins.items():
        k = bisect.bisect_right(st, a) - 1
        if mn != "call" or ln != 5 or k < 0 or a > funcs[k][1] or not re.fullmatch(r"0x[0-9a-f]+", op):
            continue
        t = int(op, 16)
        if t == a + 5 and ins.get(t, (0, ""))[1] == "pop":
            geteip += 1
            continue
        n += 1
        if t not in known:
            unknown[t] += 1
    if unknown:
        fail(f"{len(unknown)} call targets are no catalogued function ({sum(unknown.values())} calls)")
        for t, c in unknown.most_common(show):
            print(f"       0x{t:08x}  {c} call(s)")
    print(f"3. direct calls: {n} inside catalogued functions, {len(unknown)} unknown targets, {geteip} get-EIP")


def objdump_decode(m: Module) -> dict[int, tuple[int, str]]:
    out = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", "-j", ".text", str(m.path)],
                         capture_output=True, text=True, check=True, env={**os.environ, "LC_ALL": "C"}).stdout
    addrs = []
    for line in out.splitlines():
        # 8-digit addresses (a DLL at 0x10000000) start the line, shorter ones are indented
        m = re.match(r"\s*([0-9a-f]+):\s+(\S+)", line)
        if m:
            mn = m.group(2)
            if mn in ("rep", "repz", "repnz", "repe", "repne", "lock", "data16", "addr16"):
                rest = line.split(None, 2)[-1].split()
                mn = rest[0] if rest else mn
            addrs.append((int(m.group(1), 16), mn))
    return {a: (b[0] - a, mn) for (a, mn), b in zip(addrs, addrs[1:])}


def ghidra_decode(m: Module) -> dict[int, tuple[int, str]]:
    p = m.ghidra
    if not p.exists():
        p.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(ROOT / "study" / "ghidra" / "run.sh"), str(m.path), "InstrList.py", str(p)],
                       cwd=ROOT, check=True, capture_output=True)
    out = {}
    for line in p.read_text().splitlines():
        a, ln, mn = line.split()
        out[int(a, 16)] = (int(ln), mn.split(".")[0])
    return out


def norm(mn: str) -> str:
    mn = mn.lower().split()[-1]                      # drop rep/repe/repne written into the mnemonic
    return mn[:-1] if len(mn) == 5 and mn[:4] in STRING_OPS else mn      # movsd -> movs: size is in the operands


def fused_wait(ins: dict, a: int, other: tuple) -> bool:
    """capstone decodes 9B D9 7D.. as `wait` + `fnstcw`; Ghidra and objdump
    as one `fstcw` (the waiting form), and objdump also folds a run of
    waits, or a wait before `fldcw`, into the next instruction: the same
    bytes, the same effect."""
    k = 0
    while ins.get(a + k, (0, ""))[1] == "wait":
        k += 1
    nxt = ins.get(a + k)
    return k > 0 and nxt is not None and other[0] == k + nxt[0] and other[1] in (nxt[1], "f" + nxt[1][2:])


def check_consensus(m: Module, ins: dict, show: int) -> None:
    for name, other in (("Ghidra", ghidra_decode(m)), ("objdump", objdump_decode(m))):
        common = set(ins) & set(other)
        fused = {a for a in common if fused_wait(ins, a, other[a])}
        bad_len = sorted(a for a in common - fused if ins[a][0] != other[a][0])
        pairs = Counter((norm(ins[a][1]), norm(other[a][1])) for a in common - fused
                        if norm(ins[a][1]) != norm(other[a][1]) and (norm(ins[a][1]), norm(other[a][1])) not in ALIASES)
        if bad_len:
            fail(f"{name}: {len(bad_len)} instructions decoded with another length")
            for a in bad_len[:show]:
                print(f"       0x{a:08x}  pcrecomp {ins[a][0]} {ins[a][1]} / {name} {other[a][0]} {other[a][1]}")
        print(f"4. consensus with {name}: {len(common)} common addresses ({len(fused)} fused wait), "
              f"{len(bad_len)} length differences, "
              f"{sum(pairs.values())} mnemonic differences in {len(pairs)} pairs")
        for (x, y), c in pairs.most_common(show):
            print(f"       {x:10} / {y:10} {c}")


def check_determinism(m: Module) -> None:
    digests = []
    extra = (["--seed-functions", str(m.ana / "seeds.txt")] if (m.ana / "seeds.txt").exists() else []) \
        + (["--reloc-symbol", m.reloc] if m.reloc else [])
    for k in (1, 2):
        d = m.out / f"lift{k}"
        subprocess.run([PY, str(PC / "tools" / "lift" / "translator.py"), str(m.path), "--all", "-o", str(d), "--split", "250",
                        *extra], check=True, capture_output=True)
        h = hashlib.sha256()
        for f in sorted(d.glob("*")):
            h.update(f.name.encode() + b"\0" + f.read_bytes())
        digests.append(h.hexdigest())
    if digests[0] != digests[1]:
        fail("the translator's output differs between two runs")
    print(f"5. determinism: two lifts {'identical' if digests[0] == digests[1] else 'DIFFERENT'}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--determinism", action="store_true", help="also lift twice (~1 min)")
    ap.add_argument("--show", type=int, default=8)
    ap.add_argument("--module", help="a DLL, relative to games/Raw_Comparison (default: the exe)")
    ap.add_argument("--all-modules", action="store_true", help="the exe and every DLL with a catalog")
    args = ap.parse_args()
    check_importer()
    mods = [None, *catalogued()] if args.all_modules else [args.module]
    failed = []
    for rel in mods:
        m, before = module(rel), len(failures)
        print(f"== {m.path.name}")
        ins = pcrecomp_decode(m)
        funcs = check_catalog(m, ins)
        check_calls(m, ins, funcs, args.show)
        check_consensus(m, ins, args.show)
        if args.determinism:
            check_determinism(m)
        if len(failures) > before:
            failed.append(m.path.name)
    if len(mods) > 1:
        print(f"{len(mods)} modules, {len(mods) - len(failed)} pass" + (f"; failing: {', '.join(failed)}" if failed else ""))
    print(f"level 0: {'PASS' if not failures else f'{len(failures)} check(s) failed'}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
