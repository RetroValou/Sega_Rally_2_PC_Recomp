#!/usr/bin/env python3
"""census.py — the run-time censuses of every module (TODO.md: indirect-call
sampling and the import census), from runs with functions substituted.

    extern/venv/bin/python study/tools/census.py traces/m2_census traces/m2_car [more run folders...]
        -> analysis/<module>/icall_targets.txt, analysis/<module>/imports_used.txt

Source: what sr2sub.dll writes in a run folder (tests/oracle/sub/sub_diag.c),
fallbacks.txt / imports.txt for the exe, fallbacks_<module>.txt /
imports_<module>.txt for a DLL (addresses at the module's preferred base):
- a fallback hit is a call through a pointer to the module's own code with no
  lifted body, marked "call" (an indirect call, which sets PCR-10's call
  site) or "jump" (an indirect jump, which proves nothing: it may land inside
  a function). "call" targets are function entries: catalog proof "icall"
  (study/tools/catalog.py);
- an import line is the first call of a Win32 import from lifted code.
Only runs that equal their scenario's whole baseline count (a wrong lift could
call a wrong address), ended on `quit`, or on `exit` for the recordings that end
with the game quitting itself (arcade, champ10_1). Entries already in a file are kept
(a proof does not expire); a line entered by hand (a note after the address,
not a scenario list) is kept as written. Addresses and names only (rules.md #9).
"""
from __future__ import annotations

import json
import re
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ANA = ROOT / "analysis"
GAME = ROOT / "games" / "Raw_Comparison"
PY = sys.executable


def module_file(stem: str) -> Path:
    mods = tomllib.loads((ANA / "modules.toml").read_text())["module"]
    for name, m in mods.items():
        if name == stem or (stem == "exe" and m["file"].endswith(".exe")):
            return GAME / m["file"].replace("\\", "/")
    raise SystemExit(f"census: {stem} is not in analysis/modules.toml")


def import_count(stem: str) -> int:
    import pefile
    pe = pefile.PE(str(module_file(stem)), fast_load=True)
    pe.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
    return sum(len(d.imports) for d in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []))


def equal_runs(folders: list[Path]):
    for meta_path in sorted(p for f in folders for p in f.rglob("run.json")):
        run = meta_path.parent
        meta = json.loads(meta_path.read_text())
        stem = Path(meta["scenario"]).stem
        label = "car" if (ROOT / "tests" / "oracle" / "scenarios" / "car" / f"{stem}.txt").exists() else stem
        check = subprocess.run([PY, str(ROOT / "tests" / "oracle" / "baseline.py"), "check", str(run),
                                "--scenario", stem], capture_output=True, text=True).stdout
        diff = re.search(r"differs from its baseline: (.*)", check)
        behaviour = [k for k in (diff.group(1).split(", ") if diff else []) if not k.startswith("made_with.")]
        if meta.get("end") not in ("quit", "exit") or behaviour or "matches" not in check and not diff:
            print(f"[census] {run}: skipped (end {meta.get('end')}, differs: {', '.join(behaviour) or check.strip()[:80]})")
            continue
        yield run, label


def module_of(path: Path, kind: str) -> str:
    return path.stem[len(kind) + 1:] if path.stem != kind else "exe"


def merge(out: Path, found: dict[str, set[str]], head: str) -> int:
    """found: key -> scenarios; earlier lines kept, hand-entered notes as written"""
    notes = {}
    if out.exists():
        for line in out.read_text().splitlines():
            if line.strip() and not line.startswith("#"):
                key, *rest = line.split(None, 1)
                rest = rest[0].strip() if rest else ""
                if rest and re.fullmatch(r"[\w,]+", rest):
                    found.setdefault(key, set()).update(rest.split(","))
                    found[key] = {"car" if (ROOT / "tests" / "oracle" / "scenarios" / "car" / f"{x}.txt").exists()
                                  else x for x in found[key]}
                else:
                    notes[key] = rest
    keys = sorted(set(found) | set(notes), key=lambda k: (int(k, 16), k) if k.startswith("0x") else (0, k.lower()))
    lines = [f"{k:<10} {notes[k]}" if k in notes else f"{k} {','.join(sorted(found[k]))}" for k in keys]
    out.write_text(head + "".join(f"{l}\n" for l in lines))
    return len(keys)


def main() -> int:
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    icall: dict[str, dict[str, set[str]]] = {}
    imports: dict[str, dict[str, set[str]]] = {}
    runs = 0
    for run, stem in equal_runs([Path(a) for a in sys.argv[1:]]):
        runs += 1
        for f in run.glob("fallbacks*.txt"):
            for line in f.read_text().splitlines():
                w = line.split()
                if len(w) >= 2 and w[1] == "call":
                    icall.setdefault(module_of(f, "fallbacks"), {}).setdefault(f"0x{int(w[0], 16):08x}", set()).add(stem)
        for f in run.glob("imports*.txt"):
            for line in f.read_text().splitlines():
                if line.split():
                    imports.setdefault(module_of(f, "imports"), {}).setdefault(line.split()[0], set()).add(stem)
    print(f"[census] {runs} runs equal to their baseline")
    for mod in sorted(set(icall) | {p.parent.name for p in ANA.glob("*/icall_targets.txt")}):
        out = ANA / mod / "icall_targets.txt"
        n = merge(out, icall.get(mod, {}),
                  f"# {module_file(mod).name}: addresses called through a pointer at run time (sr2sub.dll\n"
                  "# fallback hits, kind \"call\", in runs equal to their baseline; addresses at the\n"
                  "# preferred base): function entries (catalog proof icall).\n"
                  "# Generated by study/tools/census.py; a line with a note was entered by hand.\n"
                  "# start      scenarios (or how it was seen)\n")
        print(f"[census] {mod}: {n} call targets -> {out.relative_to(ROOT)}")
    for mod in sorted(set(imports) | {p.parent.name for p in ANA.glob("*/imports_used.txt")}):
        out = ANA / mod / "imports_used.txt"
        total = import_count(mod)
        found = imports.get(mod, {})
        n = merge(out, found, "")
        out.write_text(f"# Win32 imports of {module_file(mod).name} called by lifted code (sr2sub.dll import\n"
                       f"# census, every verified function substituted; runs equal to their baseline): {n} of\n"
                       f"# its {total} imports. Start-up code and the hook's instruments run real and are not\n"
                       "# seen. Generated by study/tools/census.py. dll!function  scenarios\n" + out.read_text())
        print(f"[census] {mod}: {n} of {total} imports -> {out.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
