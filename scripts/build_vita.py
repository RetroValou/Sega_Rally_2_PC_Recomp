#!/usr/bin/env python3
"""build_vita.py — the PS Vita package in one command, by kind of build.

    extern/venv/bin/python scripts/build_vita.py                     # normal: build/vita/sr2.vpk
    extern/venv/bin/python scripts/build_vita.py --diagnostics       # the profiling build, its own app
    extern/venv/bin/python scripts/build_vita.py --release           # the fastest: no probe, LTO
    extern/venv/bin/python scripts/build_vita.py --fast-inaccuracy   # speed over exactness (to play)
    extern/venv/bin/python scripts/build_vita.py --fast-inaccuracy --diagnostics --bench
                                                                     # the same, replaying a scenario alone, timed
    extern/venv/bin/python scripts/build_vita.py --bench             # a scenario replayed and timed (also with
                                                                     # --release, --diagnostics, --hotprobe)

Needs VitaSDK and scripts/setup_vita.py's vitaGL (else VitaSDK's packages).
Lifts what is missing first (tools/lifter/lift.py, as scripts/build.py),
then makes platform/vita with the kind's variables. Each kind has its own
output folder and its own title ID, so they install side by side:

  normal           build/vita            SRCH00002  the lift at -O2, registers as
                                                    locals, plain memory (the Makefile's
                                                    defaults, parity checked on Linux)
  --release        build/vita_release    SRCH00002  the same app, the fastest: no probe,
                                                    link-time optimisation (LTO=1; a long
                                                    link, much host memory; not the DLL lifts)
  --diagnostics    build/vita_diag       SRCH90002  + the performance probe (PROF=1):
                                                    "[prof]" lines in ux0:data/sr2/sr2.log
  --fast-inaccuracy build/vita_fast     SRCH80002  + SR2_FAST_INACCURACY in every file:
                                                    for speed paths that give up exactness
                                                    (design D10's portable mode): opaque draws sorted by texture
  both             build/vita_fast_diag  SRCH70002
  --hotprobe       build/vita_hot        SRCH60002  --diagnostics + every lifted function
                                                    counted and sampled with its callees
                                                    (HOTPROBE=1, platform/common/hotprobe.h):
                                                    ux0:data/sr2/hotprobe.txt
  --bench          <kind's folder>_bench, title digit 5 (normal), 4 (--hotprobe),
                   3 (--diagnostics), 2 (--fast-inaccuracy --diagnostics), 1 (--release): + the bench mode (BENCH=1,
                   platform/vita/bench.c): the scenario that study/tools/vita_bench.py
                   pack puts in ux0:data/sr2/bench/ is replayed in lockstep, each
                   frame timed; read back with vita_bench.py report

--gpu-profile (with --diagnostics): vitaGL built with its profile
(setup_vita.py --profile gpuprof, extern/vitagl/install-gpuprof), the lines
in sr2.log as "[vgl]"; folder <kind>_gpu, title ID's last digit 3.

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
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "games" / "Raw_Comparison"
sys.path.insert(0, str(ROOT / "scripts"))
import build  # noqa: E402  (scripts/build.py: the modules and the lift)

KINDS = {  # (output folder, title ID's digit, name suffix)
    "normal": ("vita", "0", ""),
    "release": ("vita_release", "0", ""),
    "fast_release": ("vita_fast_release", "8", " (fast)"),
    "diagnostics": ("vita_diag", "9", " (diagnostics)"),
    "fast": ("vita_fast", "8", " (fast)"),
    "fast_diagnostics": ("vita_fast_diag", "7", " (fast, diagnostics)"),
    "hotprobe": ("vita_hot", "6", " (hot probe)"),
}
BENCH_DIGIT = {"normal": "5", "hotprobe": "4", "diagnostics": "3", "fast_diagnostics": "2", "release": "1"}
TITLE_ID = "SRCH00002"
NAME = "SEGA Rally 2"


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
    ap.add_argument("--bench", action="store_true",
                    help="the bench mode: a scenario from ux0:data/sr2/bench/ replayed in lockstep and timed")
    ap.add_argument("--gpu-profile", action="store_true",
                    help="with --diagnostics: vitaGL's own profile (HAVE_PROFILING) in sr2.log as [vgl] lines; "
                         "its own folder (_gpu) and title ID (last digit 3)")
    ap.add_argument("--no-setup", action="store_true", help="do not run scripts/setup_vita.py first")
    ap.add_argument("--relift", action="store_true", help="lift every module again")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--vitasdk", type=Path, default=Path(os.environ.get("VITASDK", "/usr/local/vitasdk")))
    args = ap.parse_args()
    if not (args.vitasdk / "bin" / "arm-vita-eabi-gcc").is_file():
        sys.exit(f"[build_vita] no VitaSDK in {args.vitasdk} (--vitasdk or $VITASDK)")
    if not GAME.is_dir() or not build.PYTHON.exists():
        sys.exit("[build_vita] no games/Raw_Comparison or extern/venv: run scripts/setup.py first")

    kind = ("fast_" if args.fast_inaccuracy else "") + ("diagnostics" if args.diagnostics else "release" if args.release else "")
    kind = kind.rstrip("_") or "normal"
    if args.hotprobe:
        if args.fast_inaccuracy:
            sys.exit("[build_vita] --hotprobe measures the normal build: not with --fast-inaccuracy")
        kind = "hotprobe"
    folder, digit, suffix = KINDS[kind]
    if args.bench:
        if kind not in BENCH_DIGIT:
            sys.exit(f"[build_vita] --bench goes with the normal build, --release, --diagnostics (also with --fast-inaccuracy) or --hotprobe, not {kind}")
        folder, digit, suffix = folder + "_bench", BENCH_DIGIT[kind], (suffix[:-1] + ", bench)") if suffix else " (bench)"
        kind += " bench"
    title_id = TITLE_ID[:4] + digit + TITLE_ID[5:]
    if args.gpu_profile:
        if not args.diagnostics:
            sys.exit("[build_vita] --gpu-profile goes with --diagnostics")
        folder, title_id, suffix, kind = folder + "_gpu", title_id[:-1] + "3", suffix[:-1] + ", GPU)", kind + " gpu"
    out = ROOT / "build" / folder

    t0 = time.time()
    # vitaGL and its libraries at their pinned commits (a quick check when up to date)
    if not args.no_setup:
        run([sys.executable, ROOT / "scripts" / "setup_vita.py", "--vitasdk", args.vitasdk, "-j", str(args.jobs)]
            + (["--profile", "gpuprof"] if args.gpu_profile else []))
    lift(args.relift)
    make = ["make", "-C", ROOT / "platform" / "vita", f"-j{args.jobs}", f"VITASDK={args.vitasdk}",
            f"OUT={out}", f"TITLE_ID={title_id}", f"TITLE={NAME}{suffix}",
            f"PROF={1 if args.diagnostics or args.hotprobe else 0}", f"FAST={1 if args.fast_inaccuracy else 0}",
            f"HOTPROBE={1 if args.hotprobe else 0}", f"BENCH={1 if args.bench else 0}",
            f"LTO={1 if args.release else 0}", f"GPUPROF={1 if args.gpu_profile else 0}"]
    run(make)
    print(f"\n[build_vita] {kind} build, {time.time() - t0:.0f} s\n"
          f"  package   {out / 'sr2.vpk'}\n"
          f"  title ID  {title_id} ({NAME}{suffix})\n"
          f"  lift      -O2, registers as locals, plain memory, 32-bit divisions (PCR-27)\n"
          f"  probe     {'on: [prof] and [hot] lines in sr2.log, ux0:data/sr2/hotprobe.txt' if args.hotprobe else 'on: [prof] and [sample] lines in ux0:data/sr2/sr2.log' if args.diagnostics else 'off'}\n"
          f"  bench     {'on: ux0:data/sr2/bench/bench.txt replayed, results in its out folder' if args.bench else 'off'}\n"
          f"  vitaGL    {'extern/vitagl/install-gpuprof: [vgl] profile lines every 30 frames' if args.gpu_profile else 'extern/vitagl/install (scripts/setup_vita.py)' if (ROOT / 'extern/vitagl/install/lib/libvitaGL.a').is_file() else 'VitaSDK packages'}\n"
          f"  LTO       {'on (not the DLL lifts)' if args.release else 'off'}\n"
          f"  accuracy  {'SR2_FAST_INACCURACY: opaque draws sorted by texture (gfx_gl.c)' if args.fast_inaccuracy else 'exact lift (portable float mode, D10)'}\n"
          f"  cores     the game on 0, the render thread (every vitaGL call, the vertex transform) on 1, others on 2\n"
          f"  game data ux0:data/sr2: games/Raw_Comparison's files")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as error:
        sys.exit(f"[build_vita] failed: {error}")
