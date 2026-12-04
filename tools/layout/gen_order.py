#!/usr/bin/env python3
"""gen_order.py — the PS Vita link's order of the hot code (platform/vita/layout/order.ld).

The console's frame times move by 0.1-0.2 ms when 1.7 KB of unrelated code shifts the rest
(platform/vita/docs/performance-facts.md §4r, run88): the race's hot code is placed first, together,
in a fixed order, so it no longer moves with other changes and fills fewer cache sets and pages.

Input: PC hot-probe runs of the race scenarios (tests/oracle/scenarios/study/layout_*.txt), each a
folder with hotprobe.txt (the probe's last run in it is taken). A probe window is a race's when
the race frame's draw exe 0x418b00 runs in at least 90 % of its frames (once a frame in a race,
never in the menus, the course map or the loading) and nothing of Champagn.dll runs (the
championship's podium, drawn by the same frame). The frame gate's running flag [0x4d6a3c],
traced by those scenarios, is 1 in the menus too: it does not tell them apart (2026-11-20). Per
function: its own samples and calls summed over the race windows of every scenario.

Output, a linker-script fragment for ld's --section-ordering-file (binutils 2.43+), each function
its own section (-ffunction-sections); --obj is a build without LTO (the diagnostics one): its
objects name the native functions, placed by name in the release's LTO link too:
  1. the native code every frame runs, whole objects: the exe's Game HLE, the frame gate, src/dx6,
     the console's GL backend and render thread, its HAL;
  2. the functions sampled in races, the hottest first: lifted ones by name (sub_<VA>, a DLL's in its
     module's object), Game HLE routines by their routine's name (the hle_table of src/hle/*_hle.c);
     a DLL's native helpers with its first routine (every function of its hle.o);
  3. the functions called in races but never sampled, the most called first.
Everything else follows in the default order. Only names and addresses are written (rules.md #9).

    extern/venv/bin/python tools/layout/gen_order.py --obj build/vita_fast_diag_bench/obj \\
        traces/lay_arcade traces/lay_arcade_v2 traces/lay_champ10_1 traces/lay_replay_salu traces/lay_attract
"""
from __future__ import annotations

import argparse
import collections
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NM = "/usr/local/vitasdk/bin/arm-vita-eabi-nm"
NATIVE_SRC = ("src/dx6/", "src/hle/exe_hle.c", "src/hle/exe/", "src/game/", "platform/vita/gfx_", "platform/vita/system/hal_vita.c",
              "platform/vita/speed/fastmem.c", "platform/vita/speed/fastdiv.c")
NATIVE_OBJS = ["exe_hle.o", "gate.o", "d3d.o", "dx6.o", "gfx_gl.o", "gfx_thread.o", "hal_vita.o", "fastmem.o", "fastdiv.o"]


def last_run(text: str) -> list[str]:
    lines = text.splitlines()
    starts = [i for i, l in enumerate(lines) if l.startswith("W 1 ")]
    return lines[starts[-1]:] if starts else lines


def is_race(calls: dict) -> bool:
    frames = calls.get(("exe", 0x4287F0), 0)
    draw = calls.get(("n:exe", 0x418B00), 0) + calls.get(("exe", 0x418B00), 0)
    podium = any(m in ("Champagn", "n:Champagn") for m, _ in calls)
    return frames > 0 and draw >= 0.9 * frames and not podium


def profile(folder: Path, agg: dict, stats: list):
    lines = last_run((folder / "hotprobe.txt").read_text(errors="replace"))
    windows, cur = [], None
    for line in lines:
        p = line.split(" ")
        if p[0] == "W":
            cur = {"T": [], "P": None}
            windows.append(cur)
        elif cur is not None and p[0] == "P":
            cur["P"] = (int(p[1]), int(p[2]))
        elif cur is not None and p[0] == "T":
            cur["T"].append((p[1], int(p[2], 16), int(p[3]), int(p[4])))
    used, steps = 0, 0
    for w in windows:
        if not w["P"] or not is_race({(m, va): c for m, va, c, _ in w["T"]}):
            continue
        used += 1
        steps += w["P"][1] - w["P"][0] + 1
        for mod, va, calls, own in w["T"]:
            r = agg[(mod, va)]
            r[0] += own
            r[1] += calls
    stats.append((folder.name, len(windows), used, steps))


def hle_names() -> dict:
    """(module, va) of each Game HLE routine -> its C function's name, from the hle_table lists"""
    out = {}
    for f in (ROOT / "src" / "hle").glob("*_hle.c"):
        mod = f.name[:-len("_hle.c")]
        for m in re.finditer(r"\{\s*0x([0-9A-Fa-f]+)u,\s*(\w+),\s*sub_[0-9A-Fa-f]+\s*\}", f.read_text()):
            out[(mod, int(m.group(1), 16))] = m.group(2)
    return out


def obj_funcs(path: Path) -> list[str]:
    r = subprocess.run([NM, "--defined-only", str(path)], capture_output=True, text=True)
    return [l.split()[2] for l in r.stdout.splitlines() if len(l.split()) == 3 and l.split()[1] in "tT"]


# Core 1's render path (2026-12-04, owner: « the core 1's hot code in the order »): the render thread
# never shows in the PC's profiles (llvmpipe holds its time), so its functions are listed by hand, in
# call order: the list's walk, src/dx6's draw on the render thread, the deferred lighting, the GL
# backend, and vitaGL's small draw-time objects (vitaGL is built without -ffunction-sections: whole
# objects). Core 1 took +0.24 ms with no code of its own changed (performance-facts §4z21): placement.
CORE1 = ["render_thread", "carry_out", "carry_out_op", "draw_run", "course_run", "draw_exec", "draw_exec_body",
         "draw_gen_body", "fd_apply", "light_job", "hal_gfx_draw", "hal_gfx_draw_static", "hal_gfx_vertex_space",
         "gfxgl_vertex_space", "gfxgl_draw", "gfxgl_draw_body", "gfxgl_draw_static", "gfxgl_draw_static_body",
         "flush_held", "flush_held_body", "draw_now", "draw_now_body", "current", "set_u", "program", "uniforms_of",
         "shader", "by_key", "by_texture"]
CORE1_OBJ = [("mods/MGameGL.o", "light_vertex"), ("mods/MGameGL.o", "light_to_gpu")]
CORE1_LIB = ["draw.o", "mem_utils.o", "buffers.o", "gxm.o", "blending.o", "tests.o"]


def core1_lines(have: set) -> list[str]:
    out = ["  /* core 1 (the render thread) */"]
    for f in CORE1:
        line = f"  *(.text.{f} .text.{f}.*)"
        if line not in have:
            out.append(line)
    for o, f in CORE1_OBJ:
        line = f"  *{o}(.text.{f})"
        if line not in have:
            out.append(line)
    for m in CORE1_LIB:
        out.append(f"  *libvitaGL.a:{m}(.text .text.*)")
    return out


def core1_into(path: Path):
    """--core1-into: the core-1 block put in an existing order.ld, before its lifted functions, the rest kept"""
    lines = path.read_text().splitlines()
    if any("/* core 1 (the render thread) */" in l for l in lines):
        sys.exit(f"{path}: already has the core-1 block")
    at = next(i for i, l in enumerate(lines) if "/* lifted functions and routines */" in l)
    blk = core1_lines(set(lines))
    lines[0] = lines[0].replace("do not edit.", "do not edit. Core-1 block by --core1-into.")
    path.write_text("\n".join(lines[:at] + blk + lines[at:]) + "\n")
    print(f"core1: {len(blk) - 1} lines put in {path}")


def slim(args, agg, seen_in, stats):
    """the slim order: few functions, each surely hot (owner, 2026-11-20)"""
    names = hle_names()
    nat = []                                    # (percent, dso, symbol) of our native code
    for line in args.slim.read_text(errors="replace").splitlines():
        p = line.split()
        if len(p) < 4 or not p[0].endswith("%") or p[2] != "[.]":
            continue
        pct, dso, sym = float(p[0][:-1]), p[1], p[3]
        if sym.startswith("sub_") or sym.startswith("0x") or dso.startswith("["):
            continue
        if dso != "sr2" and not dso.endswith(".so") or dso.startswith("lib"):
            continue
        nat.append((pct, dso, sym))
    nat.sort(reverse=True)
    total = sum(x[0] for x in nat) or 1.0
    lines = ["/* platform/vita/layout/order.ld — generated by tools/layout/gen_order.py --slim; do not edit.",
             " * Only the surely hot code first (owner, 2026-11-20; platform/vita/docs/performance-facts.md §4r): our",
             " * native functions by a race replay's perf samples (90 %), the lifted functions and routines by the",
             " * race probes' samples (90 %, seen in 4 of 5 scenarios). " +
             ", ".join(f"{n} {u}/{w} windows" for n, w, u, _ in stats) + " */", ".text : {", "  /* native */"]
    acc, seen = 0.0, set()
    for pct, dso, sym in nat:
        if acc >= 0.90 * total:
            break
        acc += pct
        line = (f"  *(.text.{sym} .text.{sym}.*)" if dso == "sr2"
                else f"  *mods/{dso[:-3]}.o(.text.{sym})")
        if line not in seen:
            seen.add(line), lines.append(line)
    lines += core1_lines(seen)
    nnat = len(seen)
    keys = sorted((k for k, v in agg.items() if v[0] > 0 and seen_in[k] >= 4), key=lambda k: -agg[k][0])
    tot = sum(agg[k][0] for k in keys) or 1
    lines.append("  /* lifted functions and routines */")
    acc2 = 0
    for k in keys:
        if acc2 >= 0.90 * tot:
            break
        acc2 += agg[k][0]
        mod, va = k
        if mod.startswith("n:"):
            m = mod[2:]
            fn = names.get((m, va))
            if not fn:
                continue
            line = f"  *(.text.{fn} .text.{fn}.*)" if m == "exe" else f"  *mods/{m}.o(.text.{fn})"
        else:
            line = f"  *(.text.sub_{va:08X})" if mod == "exe" else f"  *mods/{mod}.o(.text.sub_{va:08X})"
        if line not in seen:
            seen.add(line), lines.append(line)
    lines.append("}")
    args.out.write_text("\n".join(lines) + "\n")
    print(f"slim: {nnat} native functions, {len(seen) - nnat} lifted/routines -> {args.out}")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--core1-into":   # the core-1 block alone, into an existing order
        return core1_into(Path(sys.argv[2]))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("runs", nargs="+", type=Path)
    ap.add_argument("--obj", type=Path, required=True, help="the Vita build's obj folder (the DLLs' hle.o names)")
    ap.add_argument("--elf", type=Path, help="a release ELF (LTO): its functions from the native sources (DWARF), by name")
    ap.add_argument("--slim", type=Path, help="slim order (owner, 2026-11-20: only the surely hot): a perf report of our "
                    "code in a race replay (perf report --comms sr2 --sort dso,sym), natives by its 90 %% of samples; "
                    "lifted functions and routines by the probe's 90 %% of race samples, seen in 4 of the 5 scenarios")
    ap.add_argument("-o", "--out", type=Path, default=ROOT / "platform" / "vita" / "layout" / "order.ld")
    args = ap.parse_args()
    agg, stats = collections.defaultdict(lambda: [0, 0]), []
    seen_in = collections.Counter()
    for run in args.runs:
        before = {k: v[0] for k, v in agg.items()}
        profile(run, agg, stats)
        for k, v in agg.items():
            if v[0] > before.get(k, 0):
                seen_in[k] += 1
    if args.slim:
        return slim(args, agg, seen_in, stats)
    names = hle_names()
    lines = ["/* platform/vita/layout/order.ld — generated by tools/layout/gen_order.py; do not edit.",
             " * The race's hot code first (platform/vita/docs/performance-facts.md §4r). Profiles: " +
             ", ".join(f"{n} ({u} of {w} windows, {r} steps in races)" for n, w, u, r in stats) + " */",
             ".text : {", "  /* the native code every frame runs */"]
    for o in NATIVE_OBJS:
        lines.append(f"  *{o}(.text .text.*)")
        # the release links them through LTO, whose output objects have other names: each function
        # by its own section's name too (a static one may get an .lto_priv.N suffix)
        path = args.obj / o
        if path.exists():
            for f in obj_funcs(path):
                lines.append(f"  *(.text.{f} .text.{f}.*)")
    if args.elf:                                # LTO's own clones and kept statics, by their source file
        r = subprocess.run([NM, "-l", "--defined-only", str(args.elf)], capture_output=True, text=True)
        names_seen = set()
        for l in r.stdout.splitlines():
            p = l.split()
            if len(p) >= 4 and p[1] in "tT" and any(x in p[3] for x in NATIVE_SRC):
                n = p[2]
                if n not in names_seen:
                    names_seen.add(n)
                    lines.append(f"  *(.text.{n} .text.{n}.*)")
    done_mods, seen = set(), set()

    def sec(key):
        mod, va = key
        native = mod.startswith("n:")
        m = mod[2:] if native else mod
        out = []
        if native:
            fn = names.get((m, va))
            if not fn:
                return out
            if m == "exe":
                return out                        # exe_hle.o is placed whole above
            if m not in done_mods:              # the module's native code together, with its first routine
                done_mods.add(m)
                for f in obj_funcs(args.obj / "mods" / m / "hle.o"):
                    out.append(f"  *mods/{m}.o(.text.{f})")
            return out
        name = f"sub_{va:08X}"
        if m == "exe":
            out.append(f"  *(.text.{name})")
        else:
            out.append(f"  *mods/{m}.o(.text.{name})")
        return out

    hot = sorted((k for k, v in agg.items() if v[0] > 0), key=lambda k: -agg[k][0])
    warm = sorted((k for k, v in agg.items() if v[0] == 0 and v[1] > 0), key=lambda k: -agg[k][1])
    for title, keys in (("sampled in races, hottest first", hot), ("called in races, not sampled", warm)):
        lines.append(f"  /* {title}: {len(keys)} */")
        for k in keys:
            for s in sec(k):
                if s not in seen:
                    seen.add(s)
                    lines.append(s)
    lines.append("}")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text("\n".join(lines) + "\n")
    for n, w, u, r in stats:
        print(f"{n}: {u} of {w} probe windows in races, {r} steps")
    print(f"{len(hot)} functions sampled, {len(warm)} called only; {len(seen)} sections ordered -> {args.out}")


if __name__ == "__main__":
    sys.exit(main())
