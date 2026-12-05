#!/usr/bin/env python3
"""build_vita.py — the PS Vita package in one command, by kind of build.

    extern/venv/bin/python scripts/build_vita.py                     # normal: build/vita/sr2.vpk
    extern/venv/bin/python scripts/build_vita.py --diagnostics       # the profiling build, its own app
    extern/venv/bin/python scripts/build_vita.py --release           # the fastest: no probe, LTO
    extern/venv/bin/python scripts/build_vita.py --fast-inaccuracy   # speed over exactness (to play)
    extern/venv/bin/python scripts/build_vita.py --release --enhanced
                                                                     # the fastest, with the picture's enhancements
    extern/venv/bin/python scripts/build_vita.py --fast-inaccuracy --diagnostics --bench
                                                                     # the same, replaying a scenario alone, timed
    extern/venv/bin/python scripts/build_vita.py --bench             # a scenario replayed and timed (also with
                                                                     # --release, --diagnostics, --hotprobe)

Needs VitaSDK and scripts/setup_vita.py's vitaGL (else VitaSDK's packages).
Lifts what is missing first (tools/lifter/lift.py, as scripts/build.py),
then makes platform/vita with the kind's variables. Each kind has its own
output folder under build/ (its objects kept apart), but there are three apps
on the console (owner, 2026-11-03: two; 2026-11-13: a third, the enhanced
diagnostics, to compare both builds' load side by side), so a new build
replaces the old one of its app instead of installing beside it:

  release      SRCH00002  "SEGA Rally 2"                build/vita_pkg/sr2.vpk
               normal, --release, --fast-inaccuracy without a probe or bench
  diagnostics  SRCH90002  "SEGA Rally 2 (diagnostics)"  build/vita_pkg/sr2_diag.vpk
               anything that measures: --diagnostics, --hotprobe, --bench,
               --gpu-profile
  diagnostics, SRCH90003  "SEGA Rally 2 (diag enhanced)"  build/vita_pkg/sr2_diag_enh.vpk
  enhanced     the same with --enhanced
  drawbench    SRCH90011  "SR2 draw bench"              build/vita_pkg/sr2_drawbench.vpk
               --drawbench (owner, 2026-11-27): no game, src/dx6's drawing replayed from a
               PC capture (study/vita_drawbench/README.md)
The apps share ux0:data/sr2 and its port/options.txt (a line set there wins in
every app).

The kind itself is in sr2.log's first line ("[sr2] PS Vita build <kind>, ...").
The kinds and their folders:

  normal            build/vita              the lift at -O2, registers as locals, plain
                                            memory (the Makefile's defaults, parity
                                            checked on Linux)
  --release         build/vita_release      the fastest: no probe, link-time
                                            optimisation (LTO=1; a long link, much host
                                            memory; not the DLL lifts)
  --diagnostics     build/vita_diag         + the performance probe (PROF=1): "[prof]"
                                            lines in ux0:data/sr2/port/sr2.log
  --fast-inaccuracy build/vita_fast         + SR2_FAST_INACCURACY in every file: speed
                                            paths that give up exactness (design D10's
                                            portable mode, the game HLE)
  both              build/vita_fast_diag
  --enhanced        <folder>_enh            + the picture's enhancements on by default
                                            (ENHANCED=1, SR2_ENH in src/hal/hal.h): mipmaps
                                            trilinear, msaa 4x, anisotropic filtering, the
                                            scenery and the cars drawn farther (draw_far 140,
                                            view_far 140, lod_far, course_lod 150); each set by
                                            options.txt. Implies --fast-inaccuracy (the
                                            enhancements live in the fast builds); slower
  --hotprobe        build/vita_hot          --diagnostics + every lifted function counted
                                            and sampled with its callees (HOTPROBE=1,
                                            platform/common/hotprobe.h): hotprobe.txt
  --bench           <folder>_bench          + the bench mode (BENCH=1, platform/vita/measure/bench.c):
                                            the scenario study/tools/vita_bench.py pack puts
                                            in ux0:data/sr2/port/bench/ replayed in lockstep, each
                                            frame timed; vita_bench.py report reads it back
  --drawbench       build/vita_drawbench    the release, enhanced (LTO, fast, the same code and
                                            options as the game's) with the draw bench in place of
                                            the game (DRAWBENCH=1, src/dx6/d3d/drawcap.c): the
                                            capture ux0:data/sr2/port/drawbench/cap.bin replayed
  --gpu-profile     <folder>_gpu            with --diagnostics: vitaGL built with its profile
                                            (setup_vita.py --profile gpuprof,
                                            extern/vitagl/install-gpuprof), "[vgl]" lines

--diagnostics and --release exclude each other; --fast-inaccuracy goes
with either. Installing: the .vpk with VitaShell, or its eboot.bin over
ux0:app/<TITLE_ID>/eboot.bin; the game's files in ux0:data/sr2 must be
games/Raw_Comparison's (platform/vita/README.md).

The package holds the lifted game code, game-derived (rules.md #8): it is
for the owner's own console, never published (platform/vita/README.md).
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "games" / "Raw_Comparison"
sys.path.insert(0, str(ROOT / "scripts"))
import build  # noqa: E402  (scripts/build.py: the modules and the lift)

KINDS = {  # the output folder under build/ (each kind's objects kept apart)
    "normal": "vita",
    "release": "vita_release",
    "fast_release": "vita_fast_release",
    "diagnostics": "vita_diag",
    "fast": "vita_fast",
    "fast_diagnostics": "vita_fast_diag",
    "hotprobe": "vita_hot",
    "fast_hotprobe": "vita_fast_hot",
}
BENCH_KINDS = ("normal", "hotprobe", "fast_hotprobe", "diagnostics", "fast_diagnostics", "release", "fast_release")   # fast_release: the release at the player's speed, no probe (2026-12-04)
NAME = "SEGA Rally 2"
# the apps on the console (owner, 2026-11-03; the third 2026-11-13): (title ID, title, package name)
APP_RELEASE = ("SRCH00002", NAME, "sr2.vpk")
APP_DIAGNOSTICS = ("SRCH90002", f"{NAME} (diagnostics)", "sr2_diag.vpk")
APP_DIAG_ENHANCED = ("SRCH90003", f"{NAME} (diag enhanced)", "sr2_diag_enh.vpk")
APP_DRAWBENCH = ("SRCH90011", "SR2 draw bench", "sr2_drawbench.vpk")   # owner, 2026-11-27


def run(cmd: list, **kw) -> None:
    print("+ " + " ".join(map(str, cmd)), flush=True)
    subprocess.run(list(map(str, cmd)), check=True, **kw)


def lift(relift: bool) -> None:
    for name, dll in build.modules():
        if build.lifted(name) and not relift:
            continue
        cmd = [build.PYTHON, ROOT / "tools" / "lifter" / "lift.py", "--no-compile"] + (["--module", dll] if dll else [])
        print(f"[build_vita] lift {dll or 'the exe'}", flush=True)
        run(cmd, cwd=ROOT)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    kind = ap.add_mutually_exclusive_group()
    kind.add_argument("--diagnostics", action="store_true", help="the performance probe and its log (PROF=1)")
    kind.add_argument("--release", action="store_true", help="the fastest build: no probe, link-time optimisation (LTO=1)")
    kind.add_argument("--hotprobe", action="store_true", help="--diagnostics + the time of every lifted function (HOTPROBE=1)")
    ap.add_argument("--fast-inaccuracy", action="store_true",
                    help="SR2_FAST_INACCURACY everywhere: speed paths that give up exactness (opaque draws sorted by texture)")
    ap.add_argument("--enhanced", action="store_true",
                    help="the picture's enhancements on by default: mipmaps, msaa 4x, anisotropic filtering, "
                         "objects and cars drawn farther (implies --fast-inaccuracy)")
    ap.add_argument("--bench", action="store_true",
                    help="the bench mode: a scenario from ux0:data/sr2/port/bench/ replayed in lockstep and timed")
    ap.add_argument("--drawbench", action="store_true",
                    help="the draw bench (study/vita_drawbench): the release, enhanced, replaying a PC capture of "
                         "src/dx6's drawing instead of running the game; its own app")
    ap.add_argument("--gpu-profile", action="store_true",
                    help="with --diagnostics: vitaGL's own profile (HAVE_PROFILING) in sr2.log as [vgl] lines; "
                         "its own folder (_gpu)")
    ap.add_argument("--freeze-audit", action="store_true",
                    help="with --fast-inaccuracy: every change the freeze's check finds logged as [audit] lines in sr2.log (AUDIT=1)")
    ap.add_argument("--corrected", action=argparse.BooleanOptionalAction, default=True,
                    help="the fixes of the original game's own bugs and shortcomings, on by default "
                         "(SR2_CORRECTED, docs/issues.md « Corrections »: the smooth catch-up); --no-corrected the original's")
    ap.add_argument("--no-setup", action="store_true", help="do not run scripts/setup_vita.py first")
    ap.add_argument("--relift", action="store_true", help="lift every module again")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--vitasdk", type=Path, default=Path(os.environ.get("VITASDK", "/usr/local/vitasdk")))
    args = ap.parse_args()
    if not (args.vitasdk / "bin" / "arm-vita-eabi-gcc").is_file():
        sys.exit(f"[build_vita] no VitaSDK in {args.vitasdk} (--vitasdk or $VITASDK)")
    if not GAME.is_dir() or not build.PYTHON.exists():
        sys.exit("[build_vita] no games/Raw_Comparison or extern/venv: run scripts/setup.py first")

    if args.drawbench:
        if args.diagnostics or args.hotprobe or args.bench or args.gpu_profile or args.freeze_audit:
            sys.exit("[build_vita] --drawbench is a release of its own (no probe, no bench)")
        args.release = args.enhanced = args.fast_inaccuracy = True
    if args.enhanced and not args.fast_inaccuracy:
        print("[build_vita] --enhanced: --fast-inaccuracy too (the enhancements are in the fast builds)", flush=True)
        args.fast_inaccuracy = True
    kind = ("fast_" if args.fast_inaccuracy else "") + ("diagnostics" if args.diagnostics else "release" if args.release else "")
    kind = kind.rstrip("_") or "normal"
    if args.hotprobe:                       # with --fast-inaccuracy: the game HLE's routines timed too
        kind = "fast_hotprobe" if args.fast_inaccuracy else "hotprobe"
    folder = KINDS[kind]
    if args.bench:
        if kind not in BENCH_KINDS:
            sys.exit(f"[build_vita] --bench goes with the normal build, --release, --diagnostics (also with --fast-inaccuracy) or --hotprobe, not {kind}")
        folder, kind = folder + "_bench", kind + " bench"
    if args.gpu_profile:
        if not args.diagnostics:
            sys.exit("[build_vita] --gpu-profile goes with --diagnostics")
        folder, kind = folder + "_gpu", kind + " gpu"
    if args.enhanced:
        folder, kind = folder + "_enh", kind + " enhanced"
    if args.freeze_audit:
        if not args.fast_inaccuracy:
            sys.exit("[build_vita] --freeze-audit goes with --fast-inaccuracy (the freeze is a fast build's)")
        folder, kind = folder + "_audit", kind + " audit"
    if args.drawbench:
        folder, kind = "vita_drawbench", "drawbench"
    out = ROOT / "build" / folder
    measures = args.diagnostics or args.hotprobe or args.bench or args.gpu_profile or args.freeze_audit
    app = ("enhanced diagnostics" if args.enhanced else "diagnostics") if measures else "release"
    title_id, title, vpk_name = (APP_DIAG_ENHANCED if args.enhanced else APP_DIAGNOSTICS) if measures else APP_RELEASE
    if args.drawbench:
        app, (title_id, title, vpk_name) = "draw bench", APP_DRAWBENCH

    t0 = time.time()
    # vitaGL and its libraries at their pinned commits (a quick check when up to date)
    if not args.no_setup:
        run([sys.executable, ROOT / "scripts" / "setup_vita.py", "--vitasdk", args.vitasdk, "-j", str(args.jobs)]
            + (["--profile", "gpuprof"] if args.gpu_profile else []))
    lift(args.relift)
    make = ["make", "-C", ROOT / "platform" / "vita", f"-j{args.jobs}", f"VITASDK={args.vitasdk}",
            f"OUT={out}", f"TITLE_ID={title_id}", f"TITLE={title}", f"KIND={kind}",
            f"PROF={1 if args.diagnostics or args.hotprobe else 0}", f"FAST={1 if args.fast_inaccuracy else 0}",
            f"HOTPROBE={1 if args.hotprobe else 0}", f"BENCH={1 if args.bench else 0}", f"AUDIT={1 if args.freeze_audit else 0}",
            f"LTO={1 if args.release else 0}", f"GPUPROF={1 if args.gpu_profile else 0}",
            f"ENHANCED={1 if args.enhanced else 0}", f"CORRECTED={1 if args.corrected else 0}",
            f"DRAWBENCH={1 if args.drawbench else 0}"]
    run(make)
    pkg = ROOT / "build" / "vita_pkg"
    pkg.mkdir(exist_ok=True)
    shutil.copy2(out / "sr2.vpk", pkg / vpk_name)
    print(f"\n[build_vita] {kind} build, {time.time() - t0:.0f} s\n"
          f"  package   {pkg / vpk_name} (the {app} app; built in {out})\n"
          f"  title ID  {title_id} ({title})\n"
          f"  lift      -O2, registers as locals, plain memory, 32-bit divisions (PCR-27)\n"
          f"  probe     {'on: [prof] and [hot] lines in sr2.log, ux0:data/sr2/port/hotprobe.txt' if args.hotprobe else 'on: [prof] and [sample] lines in ux0:data/sr2/port/sr2.log' if args.diagnostics else 'off'}\n"
          f"  bench     {'on: ux0:data/sr2/port/bench/bench.txt replayed, results in its out folder' if args.bench else 'off'}\n"
          f"  vitaGL    {'extern/vitagl/install-gpuprof: [vgl] profile lines every 30 frames' if args.gpu_profile else 'extern/vitagl/install (scripts/setup_vita.py)' if (ROOT / 'extern/vitagl/install/lib/libvitaGL.a').is_file() else 'VitaSDK packages'}\n"
          f"  LTO       {'on (not the DLL lifts)' if args.release else 'off'}\n"
          f"  corrected {'on: the original\'s bugs fixed (docs/issues.md « Corrections »)' if args.corrected else 'off: the original\'s behaviour'}\n"
          f"  accuracy  {'SR2_FAST_INACCURACY: opaque draws sorted by texture (gfx_gl.c)' if args.fast_inaccuracy else 'exact lift (portable float mode, D10)'}\n"
          f"  picture   {'enhanced: mipmaps (bias -1.5), msaa 4x, anisotropic filtering, draw_far 140, view_far 140, lod_far 150, course_lod 150 (options.txt overrides)' if args.enhanced else 'the game\'s (enhancements off unless set in options.txt)'}\n"
          f"  cores     the game on 0, the render thread (every vitaGL call, the vertex transform) on 1, others on 2\n"
          f"  game data ux0:data/sr2: games/Raw_Comparison's files")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as error:
        sys.exit(f"[build_vita] failed: {error}")
