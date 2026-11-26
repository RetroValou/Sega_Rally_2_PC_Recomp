#!/usr/bin/env python3
"""run.py — runs one scenario, headless, on the patched game under Wine or on the
recompiled build, and collects everything into one folder.

    tests/oracle/run.py tests/oracle/scenarios/probe.txt                 # the patched game under Wine
    tests/oracle/run.py tests/oracle/scenarios/probe.txt --target recomp

Output (git-ignored): traces/<scenario>/<date>-<target>/
    trace.txt      one line per simulation step (src/trace/sr2trace.c)
    events.txt     keys, screen DLL loads, shots, dumps, errors, by step
    shots/*.png    screenshots requested by the scenario (game stopped on that step)
    wine.log       Wine's stderr (WINEDEBUG channels with --winedebug)
    run.json       summary: versions, hashes, CPU model, frames, end reason, timings
    stall.txt      a stalled run: every thread's backtrace (winedbg), before the kill
    video.mp4      with --video

Both targets get the same scenario and write the same trace format; compare
two folders with tests/oracle/compare.py. Scenario syntax:
tests/oracle/scenarios/README.md. Every run gets a fresh slot
(build/slots/slot<k>/: a link mirror of games/Raw_Comparison with the
mutable files restored, and a copy of the Wine prefix), so runs are
independent and up to --slots of them go in parallel.
"""
from __future__ import annotations

import argparse
import contextlib
import datetime
import fcntl
import hashlib
import json
import os
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(__file__))
from baseline import read_steps, step_hash  # noqa: E402
from common import (EXE, HOOK_DIR, HOOK_DLL, RAW, RECOMP_BIN, ROOT, SLOTS, TRACES, WINE, WINESERVER,  # noqa: E402
                    md5, prepare_slot, require, slot_dir, wine_env, wine_version, winpath)


def log(msg: str) -> None:
    print(f"[run] {msg}", flush=True)


@contextlib.contextmanager
def build_lock():
    """One build at a time: parallel runs share build/hook/ and build/sub/."""
    SLOTS.mkdir(parents=True, exist_ok=True)
    with open(SLOTS / "build.lock", "a+") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        yield


def make(folder: Path, what: str) -> None:
    """Rebuild a DLL if its sources changed (the caller holds build_lock)."""
    if subprocess.run(["make", "-s", "-C", str(folder)]).returncode != 0:
        raise SystemExit(f"{what} build failed")


def install_dll(src: Path, dest: Path) -> None:
    dest.unlink(missing_ok=True)            # the mirror's link to Raw_Comparison, never written through
    shutil.copy2(src, dest)


def install_ddrec(game: Path) -> None:
    """The recorder sits in MUSASHI\\ only for a recording run, so every
    other run is the oracle as qualified."""
    with build_lock():
        make(ROOT / "tests" / "oracle" / "ddrec", "ddrec")
        install_dll(ROOT / "build" / "hook" / "ddraw.dll", game / "MUSASHI" / "ddraw.dll")


class Stopped(Exception):
    pass


# what a run writes into its folder: removed first, so a reused --out never
# mixes an old run's dumps or screenshots with the new one's
OUTPUTS = ("trace.txt", "events.txt", "run.json", "wine.log", "hook_error.txt", "shot.req", "ddraw.txt", "video.mp4", "sub_crash.txt", "fallbacks.txt", "imports.txt", "sub_fpu.txt", "lifted_hits.txt")
OUTPUT_GLOBS = ("dump_*.bin", "fp_*.bin", "shots/*.png", "*_*.txt")
SLOTS_DEFAULT = int(os.environ.get("SR2_SLOTS", "4"))


def take_slot(n: int):
    """The first free slot of n (a lock per slot); waits when all are busy.
    The holder's pid is in the lock file, for --stop."""
    SLOTS.mkdir(parents=True, exist_ok=True)
    waiting = False
    while True:
        for k in range(n):
            lock = open(SLOTS / f"slot{k}.lock", "a+")
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                lock.close()
                continue
            lock.seek(0)
            lock.truncate()
            lock.write(f"{os.getpid()}\n")
            lock.flush()
            return lock, k
        if not waiting:
            log(f"all {n} slots busy: waiting")
            waiting = True
        time.sleep(1)


def stop_run() -> int:
    """--stop: end every run in progress (each cleans up after itself)."""
    stopped = 0
    for path in sorted(SLOTS.glob("slot*.lock")) if SLOTS.exists() else []:
        with open(path, "a+") as f:
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                continue                        # free
            except BlockingIOError:
                pass
            f.seek(0)
            words = f.read().split()
        if words and words[0].isdigit():
            os.kill(int(words[0]), signal.SIGTERM)
            log(f"asked run {words[0]} ({path.stem}) to stop")
            stopped += 1
    if not stopped:
        log("no run")
    return 0


def clean_output(out: Path) -> None:
    (out / "shots").mkdir(parents=True, exist_ok=True)
    for name in OUTPUTS:
        (out / name).unlink(missing_ok=True)
    for pattern in OUTPUT_GLOBS:
        for f in out.glob(pattern):
            f.unlink()


def start_xvfb(slot: int) -> tuple[subprocess.Popen, str]:
    """Display :9<slot>: the same DISPLAY (and its length, in the game's
    environment) in every run of a slot."""
    display = f":9{slot}"
    proc = subprocess.Popen(["Xvfb", display, "-screen", "0", "640x480x24", "-nolisten", "tcp", "-noreset"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):                    # up when its socket exists
        if Path(f"/tmp/.X11-unix/X9{slot}").exists() and proc.poll() is None:
            return proc, display
        if proc.poll() is not None:
            break
        time.sleep(0.05)
    raise SystemExit(f"Xvfb {display} did not start (a stale server on it? /tmp/.X9{slot}-lock)")


def slot_scenario(scenario: Path, slot: int) -> Path:
    """The scenario at a fixed path in the slot (SR2H_SCENARIO has the same
    length in every run), its relative includes and capture lists made
    absolute."""
    lines = []
    for line in scenario.read_text().splitlines():
        words = line.split("#", 1)[0].split()
        if len(words) == 2 and words[0] == "include" and not words[1].startswith("/"):
            line = f"include {(scenario.parent / words[1]).resolve()}"
        elif len(words) == 2 and words[0] == "capture" and words[1].startswith("@") and not words[1][1:].startswith("/"):
            line = f"capture @{(scenario.parent / words[1][1:]).resolve()}"
        lines.append(line)
    dest = slot_dir(slot) / "scenario.txt"
    dest.write_text("\n".join(lines) + "\n")
    return dest


def scenario_puts(scenario: Path) -> list[tuple[Path, str]]:
    """'#!put <source> <name>' lines: files copied into the game folder for
    this run (a replay to play, a save...). Sources are relative to the repo
    root or absolute; they are read, never modified."""
    puts = []
    for line in scenario.read_text().splitlines():
        if line.startswith("#!put"):
            _, src, dest = line.split(maxsplit=2)
            p = Path(src) if os.path.isabs(src) else ROOT / src
            require(p, "file named by #!put in the scenario")
            puts.append((p, dest.strip()))
    return puts


def scenario_includes(scenario: Path, depth: int = 0) -> list[Path]:
    """Files pulled in by 'include <file>' lines (relative to the including
    file), recursively, so run.json can record their hashes. Their '#!put'
    lines are not honoured: puts belong in the top scenario."""
    found = []
    for line in scenario.read_text().splitlines():
        words = line.split("#", 1)[0].split()
        if len(words) == 2 and words[0] == "include" and depth < 4:
            sub = (scenario.parent / words[1]).resolve()
            require(sub, f"file included by {scenario.name}")
            found += [sub] + scenario_includes(sub, depth + 1)
    return found


def scenario_masked(scenario: Path) -> bool:
    """Nothing heap-dependent is compared unmasked: the scenario, or a file it
    includes, has 'mask' lines, or it traces only values (at most 4 bytes
    through a pointer). The masks (the noise map,
    tests/oracle/noise/): without them the traced car regions hold heap
    pointers, which differ whenever anything moves the heap (the
    environment, a DLL loaded or not), and two runs that behave the same
    look different."""
    lines = [line.split("#", 1)[0].split() for f in [scenario, *scenario_includes(scenario)]
             for line in f.read_text().splitlines()]
    if any(w[:1] == ["mask"] for w in lines):
        return True
    traces = [w for w in lines if w[:1] == ["trace"] and len(w) == 4]
    # no 'trace' line: the hook's default regions, the whole cars; a value of
    # at most 4 bytes read through a pointer (a position, a time) holds none
    return bool(traces) and not any(w[2].startswith("*") and int(w[3], 0) > 4 for w in traces)


def scenario_substs(scenario: Path) -> list[str]:
    """The 'substitute <addr>' and 'substitute @<file>' arguments of the
    scenario and its includes (v6); a file is resolved against the file
    that names it."""
    found = []
    for f in [scenario] + scenario_includes(scenario):
        for line in f.read_text().splitlines():
            words = line.split("#", 1)[0].split()
            if len(words) == 2 and words[0] == "substitute":
                w = words[1]
                found.append("@" + str((f.parent / w[1:]).resolve()) if w.startswith("@") else w)
    return found


def list_entries(path: Path) -> tuple[list[str], dict[str, list[str]]]:
    """A substitution list: `0x<addr>` lines are the exe's, `<Module.dll>
    0x<addr>` lines a DLL's (preferred addresses). -> (exe, {module: addrs})"""
    exe, mods = [], {}
    for line in path.read_text().splitlines():
        w = line.split("#", 1)[0].split()
        if len(w) == 1:
            exe.append(w[0])
        elif len(w) == 2:
            mods.setdefault(w[0], []).append(w[1])
    return exe, mods


def module_path(name: str) -> str:
    """'VendorLogo.dll' -> its path in the game folder ('MUSASHI/SR2.dll' for those)"""
    for rel in (name, f"MUSASHI/{name}"):
        if (RAW / rel).exists():
            return rel
    raise SystemExit(f"substitution list: no module {name} in {RAW.relative_to(ROOT)}")


def build_sub(substs: list[str], game: Path, env: dict) -> None:
    """The substitution DLLs (tests/oracle/sub), next to the hook. Addresses
    only: sr2sub.dll of those exe functions (build/sub/one). A list (@file):
    for its exe lines the DLL of the whole exe (build/sub/all-<estimate>,
    extracted again only when the lift, the catalog or extract.py is newer);
    for each module named in it, sr2sub_<module>.dll of its listed functions
    (from the module's lift, tools/lifter/lift.py --module). Every DLL reads
    its lines of the list (SR2SUB_LIST)."""
    sub_dir = ROOT / "tests" / "oracle" / "sub"
    estimate = os.environ.get("SR2SUB_ESTIMATE", "host")
    cflags = os.environ.get("SR2SUB_CFLAGS", "-O2")             # the lifted code's optimisation, checks
    tag = "" if cflags == "-O2" else "-" + hashlib.sha256(cflags.encode()).hexdigest()[:8]
    lists = [s[1:] for s in substs if s.startswith("@")]
    addrs = [s for s in substs if not s.startswith("@")]
    if len(lists) > 1:
        raise SystemExit("one 'substitute @<file>' per scenario")
    exe_entries, modules = list_entries(Path(lists[0])) if lists else (addrs, {})

    def build(sset: str, args: list[str] | None, dest: str) -> None:
        out = ROOT / "build" / "sub" / sset
        if args is not None:
            r = subprocess.run([sys.executable, str(sub_dir / "extract.py"), *args, "-o", str(out),
                                "--estimate", estimate])
            if r.returncode:
                raise SystemExit("extract.py failed")
        if subprocess.run(["make", "-s", "-j", str(os.cpu_count() or 4), "-C", str(sub_dir), f"SET={sset}",
                           f"OPT={cflags}"]).returncode:
            raise SystemExit("sr2sub build failed")
        install_dll(out / "sr2sub.dll", game / "MUSASHI" / dest)

    with build_lock():
        if lists and exe_entries:
            sset = f"all-{estimate}{tag}"
            stamp = ROOT / "build" / "sub" / sset / "sub_roots.c"
            lift = ROOT / "generated" / "pcrecomp" / "lift"
            newest = max([f.stat().st_mtime for f in lift.glob("recomp_*.c")]          # the lift, the catalog
                         + [(ROOT / "analysis" / "exe" / "functions.txt").stat().st_mtime,  # and extract.py choose
                            (sub_dir / "extract.py").stat().st_mtime])
            build(sset, ["--all"] if not stamp.exists() or stamp.stat().st_mtime < newest else None, "sr2sub.dll")
        elif addrs:
            build(f"one{tag}", addrs, "sr2sub.dll")
        for name, maddrs in modules.items():
            stem = Path(name).stem
            build(f"{stem}-{estimate}{tag}", ["--module", module_path(name), *maddrs], f"sr2sub_{stem}.dll")
    # the list at a fixed path in the slot (SR2SUB_LIST is always set, to it)
    listed = game.parent / "sub.list"
    if lists:
        require(Path(lists[0]), "the substitute list")
        shutil.copy2(lists[0], listed)
    else:
        listed.write_text("".join(f"{a}\n" for a in addrs))


def cpu_model() -> str:
    """The CPU the run ran on: the SSE estimates make the state depend on it
    (docs/issues.md), so every run says which one."""
    try:
        for line in open("/proc/cpuinfo"):
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return "?"


class EarlyStop:
    """--early-stop: follows trace.txt while the game runs and compares each
    step with the baseline's per-step checkpoints (expected/<name>.steps)."""

    def __init__(self, path: Path, want: list[str]):
        self.path, self.want, self.pos, self.part = path, want, 0, ""

    def first_difference(self) -> int | None:
        if not self.path.exists():
            return None
        with open(self.path) as f:
            f.seek(self.pos)
            data = f.read()
            self.pos = f.tell()
        lines = (self.part + data).split("\n")
        self.part = lines.pop()                 # an incomplete last line waits for the next read
        for line in lines:
            parts = line.split()
            if not parts or not parts[0].isdigit():
                continue
            step = int(parts[0])
            if step >= len(self.want) or step_hash(dict(x.split("=", 1) for x in parts[1:])) != self.want[step]:
                return step
        return None


def screenshot(display: str, dest: Path) -> None:
    try:
        subprocess.run(["import", "-display", display, "-window", "root", str(dest)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30)
    except subprocess.TimeoutExpired:
        log(f"screenshot {dest.name} timed out")


def pixel_hash(png: Path) -> str:
    if not png.exists():
        return "missing"
    out = subprocess.run(["identify", "-format", "%#", str(png)], capture_output=True, text=True, timeout=30)
    return out.stdout.strip()[:16]


def last_frame(trace: Path) -> int | None:
    if not trace.exists():
        return None
    last = None
    with open(trace) as f:
        for line in f:
            if line[:1].isdigit():
                last = line
    return int(last.split()[0]) if last else None


def env_without_slot(value: str, slot: int) -> str:
    """An environment value with this run's slot number replaced by '#'"""
    return value.replace(f"slot{slot}", "slot#").replace(f":9{slot}", ":9#")


def record_scenario(base: Path, out: Path, name: str, frames: int | None) -> None:
    """The recorded scenario: its base's lines, the keys, the end. Written to
    out/<name>.txt; it replays from tests/oracle/scenarios/ (its includes are
    relative to that folder)."""
    keys = (out / "recorded_keys.txt").read_text().splitlines() if (out / "recorded_keys.txt").exists() else []
    end = (frames or 0) + 1
    head = [f"# Recorded with run.py --record {name} ({datetime.date.today()}): a player's keys,",
            "# sampled once per step (scancodes); replays the run in lockstep.", "clock lockstep"]
    # the base's settings, includes, shots and dumps are kept; its comments,
    # keys (they are in the recording) and end are left out
    body = [l for l in base.read_text().splitlines()
            if not (l.startswith("#") and not l.startswith("#!")) and l.strip() != "clock lockstep"
            and not (l.split()[:1] and l.split()[0].isdigit() and l.split()[1:2] in (["tap"], ["down"], ["up"], ["quit"]))]
    (out / f"{name}.txt").write_text("\n".join(head + keys + [f"{end} quit", ""] + body) + "\n")
    log(f"recorded {len(keys)} key changes over {end} steps -> {(out / f'{name}.txt').relative_to(ROOT)}")


def dump_threads(env: dict, dest: Path) -> None:
    """A stalled game: every thread's backtrace (winedbg) to dest, before it is killed."""
    dbg_env = dict(env, WINEDLLOVERRIDES=env["WINEDLLOVERRIDES"].replace(";winedbg.exe=d", ""))

    def dbg(*args: str) -> str:
        try:
            return subprocess.run([str(WINE), "winedbg", *args], env=dbg_env, capture_output=True,
                                  text=True, errors="replace", timeout=120).stdout
        except subprocess.TimeoutExpired as e:
            return f"(winedbg timed out: {e})\n"
    procs = dbg("--command", "info process")
    text = procs
    for line in procs.splitlines():
        pid = next((w for w in line.split() if len(w) == 8 and all(c in "0123456789abcdef" for c in w)), None)
        if pid and Path(EXE).name.lower() in line.lower():
            # "bt all" also tries every other process: keep the game's threads only
            text += "".join(l + "\n" for l in dbg("--command", "bt all", str(int(pid, 16))).splitlines()
                            if not l.startswith(("WineDbg can't", "Either 'detach'", "warning: could not attach"))
                            and l.strip())
    dest.write_text(text)


def main() -> int:
    ap = argparse.ArgumentParser(description="Run a scenario headless and collect traces.")
    ap.add_argument("scenario", type=Path, nargs="?")
    ap.add_argument("--target", choices=("original", "recomp"), default="original")
    ap.add_argument("--out", type=Path, help="output folder (default traces/<scenario>/<date>-<target>)")
    ap.add_argument("--timeout", type=float, default=7200, help="seconds before the run is ended whatever happens")
    ap.add_argument("--stall", type=float, default=300,
                    help="seconds without a new step (or screenshot) before the run is ended as stalled")
    ap.add_argument("--stop", action="store_true", help="stop every run in progress, cleanly, and exit")
    ap.add_argument("--slots", type=int, default=SLOTS_DEFAULT,
                    help="runs allowed in parallel (default $SR2_SLOTS or 4; 1-10)")
    ap.add_argument("--winedebug", default="-all", help="WINEDEBUG, e.g. +ddraw,+dsound (large!)")
    ap.add_argument("--video", action="store_true", help="record video.mp4 (ffmpeg x11grab)")
    ap.add_argument("--no-wmkeys", action="store_true", help="inject keys through DirectInput only")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE",
                    help="one more variable in the game's environment (the environment is otherwise fixed: "
                         "noise.py uses this to move the heap on purpose); repeatable")
    ap.add_argument("--early-stop", nargs="?", const="", metavar="BASELINE",
                    help="stop at the first step that differs from expected/<BASELINE>.steps "
                         "(default: the scenario's name); end reason 'diverged at step N'")
    ap.add_argument("--no-masks", action="store_true",
                    help="accept a scenario without the noise masks (tests/oracle/noise.py, which measures the noise)")
    ap.add_argument("--record", metavar="NAME", help="a player plays in a window on this display; their keys, "
                    "sampled once per step, become traces/record/NAME/NAME.txt, a scenario that replays the run "
                    "(the scenario argument is its base, default scenarios/record_base.txt); with --target "
                    "recomp the native build plays (full speed: the Wine game crawls on some PCs)")
    ap.add_argument("--ddrec", metavar="FROM:TO", help="record the DirectDraw / Direct3D calls of these steps "
                    "to ddraw.txt (tests/oracle/ddrec, docs/testing/ddraw-record.md); 0:999999 for all")
    args = ap.parse_args()
    if not args.stop and not args.record and args.scenario is None:
        ap.error("a scenario is needed (or --stop, or --record)")

    if args.stop:
        return stop_run()
    if args.record:
        if not os.environ.get("DISPLAY"):
            ap.error("--record: no DISPLAY to show the game on")
        args.scenario = args.scenario or ROOT / "tests" / "oracle" / "scenarios" / "record_base.txt"
        args.out = args.out or TRACES / "record" / args.record
        args.stall = args.timeout = 6 * 3600     # the player pauses, menus wait
        # the original unless --target recomp was asked (its help says the native build plays then;
        # the line forced the original, 2026-11-26)
    scenario = args.scenario.resolve()
    require(scenario, "scenario file")
    masked = scenario_masked(scenario)
    if not masked and not args.no_masks:
        raise SystemExit(f"{scenario.name}: no noise masks. Add 'include ../noise/car.txt' and "
                         "'include ../noise/exe_data.txt' (paths relative to the scenario), or run with --no-masks "
                         "knowing that heap pointers will make comparable runs differ (docs/testing/oracle.md)")
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    out = (args.out or TRACES / scenario.stem / f"{stamp}-{args.target}").resolve()
    require(RAW / EXE, "run ./scripts/setup.py (or scripts/patch_game.py) first")
    if not 1 <= args.slots <= 10:
        ap.error("--slots: 1 to 10")
    early = None
    if args.early_stop is not None:
        want = read_steps(args.early_stop or scenario.stem)
        if want is None:
            ap.error(f"--early-stop: no expected/{args.early_stop or scenario.stem}.steps (baseline.py write makes it)")
    if args.target == "original":
        require(WINE, "run ./scripts/setup.py --only wine,wine-prefix")
        with build_lock():
            make(HOOK_DIR, "hook")
    lock, slot = take_slot(args.slots)
    clean_output(out)
    env = wine_env(None, args.winedebug)
    if args.target == "original":           # a wineserver left by a killed run would serve this one
        env["WINEPREFIX"] = str(slot_dir(slot) / "prefix")
        if Path(env["WINEPREFIX"]).exists():
            subprocess.run([str(WINESERVER), "-k"], env=env, stderr=subprocess.DEVNULL)
    game_dir, prefix = prepare_slot(slot)
    # what the game writes goes to a fixed folder of the slot (SR2H_OUT has the
    # same length in every run) and is moved to `out` at the end
    work = slot_dir(slot) / "out"
    if work.exists():
        shutil.rmtree(work)
    work.mkdir()
    (slot_dir(slot) / "sub.list").write_text("")
    substs = scenario_substs(scenario)
    hook_md5 = sub_md5 = None
    if args.target == "original":
        with build_lock():
            install_dll(HOOK_DLL, game_dir / "MUSASHI" / "dinput.dll")
        hook_md5 = md5(game_dir / "MUSASHI" / "dinput.dll")   # the copy this run uses, not build/'s later one
        if args.ddrec is not None:
            install_ddrec(game_dir)
        if substs:
            build_sub(substs, game_dir, env)
            sub_md5 = {f.name: md5(f) for f in sorted((game_dir / "MUSASHI").glob("sr2sub*.dll"))}
        cmd = [str(WINE), EXE]
    else:
        require(RECOMP_BIN, "no recompiled build yet (scripts/build.py --platform linux)")
        cmd = [str(RECOMP_BIN)]

    for src, dest in scenario_puts(scenario):
        (game_dir / dest).unlink(missing_ok=True)
        shutil.copy2(src, game_dir / dest)
        log(f"put {src.name} -> {dest}")

    # SIGTERM (run.py --stop), SIGHUP (the terminal went away), Ctrl-C: end the
    # run cleanly instead of leaving Wine and Xvfb behind
    def stopped(signum, frame):
        raise Stopped(signal.Signals(signum).name)
    for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        signal.signal(sig, stopped)

    t0 = time.time()
    reason, shots = "exit", {}
    xvfb = video = game = None
    try:
        if args.record:
            # the player's display; hardware OpenGL by default (the recorded run is
            # not a reference: its replay, headless, is; software GL made the game
            # crawl for the player, owner 2026-11-15; SR2_RECORD_HWGL=0 for it); a
            # Wine virtual desktop of 640x480 so the mode change spares the desktop
            display = os.environ["DISPLAY"]
            if os.environ.get("SR2_RECORD_HWGL", "1") != "0":
                env.pop("LIBGL_ALWAYS_SOFTWARE", None)
            for name in ("XAUTHORITY", "XDG_RUNTIME_DIR"):
                if os.environ.get(name):
                    env[name] = os.environ[name]
            if os.environ.get("SR2_RECORD_FAST") == "1":     # no 60 Hz pacing (tests)
                env["SR2H_RECORD_FAST"] = "1"
            if args.target == "recomp":
                # the native build (owner 2026-11-15: even in hardware GL the game under
                # Wine crawled): an SDL window on this display, the same keys file
                env["SR2H_RECORD"] = str(work / "recorded_keys.txt")
            else:
                env["SR2H_RECORD"] = winpath(work / "recorded_keys.txt")
                cmd = [str(WINE), *([] if os.environ.get("SR2_RECORD_DESKTOP") == "0" else
                                    ["explorer", "/desktop=SR2,640x480"]), EXE]
        else:
            xvfb, display = start_xvfb(slot)
        env["DISPLAY"] = display
        scen_in_slot = slot_scenario(scenario, slot)
        conv = winpath if args.target == "original" else str
        # every variable always present, with fixed-length values in normal runs
        env.update(SR2H_OUT=conv(work), SR2H_SCENARIO=conv(scen_in_slot),
                   SR2H_WMKEYS="0" if args.no_wmkeys else "1",
                   SR2SUB_LIST=conv(slot_dir(slot) / "sub.list"),
                   SR2SUB_FAULT=os.environ.get("SR2SUB_FAULT", "0")[:1] or "0",
                   SR2SUB_FPUTRACE=os.environ.get("SR2SUB_FPUTRACE", "0"),
                   SR2D_STEPS=args.ddrec or "-")
        for item in args.env:                # extra variables, asked for on purpose
            name, _, value = item.partition("=")
            env[name] = value
        if args.ddrec:
            env["WINEDLLOVERRIDES"] = env["WINEDLLOVERRIDES"].replace("dinput=n,b", "dinput,ddraw=n,b")
        if args.video:
            video = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-f", "x11grab", "-video_size", "640x480",
                                      "-framerate", "30", "-i", display, "-pix_fmt", "yuv420p", str(out / "video.mp4")],
                                     stdin=subprocess.PIPE)
        log(f"{args.target}: {scenario.name} on {display}, slot {slot} -> {out.relative_to(ROOT) if out.is_relative_to(ROOT) else out}")
        req, trace, events_file = work / "shot.req", work / "trace.txt", work / "events.txt"
        if args.early_stop is not None:
            early = EarlyStop(trace, want)
        progress, last_size = time.time(), -1
        with open(out / "wine.log", "w") as wlog:
            game = subprocess.Popen(cmd, cwd=game_dir, env=env, stdout=wlog, stderr=subprocess.STDOUT)
            while game.poll() is None:
                if req.exists():
                    try:
                        name, frame = req.read_text().split()
                    except ValueError:          # written but not yet complete
                        time.sleep(0.005)
                        continue
                    png = out / "shots" / f"{name}.png"
                    screenshot(display, png)
                    shots[name] = {"frame": int(frame), "pixels": pixel_hash(png)}
                    req.unlink()
                    progress = time.time()
                    continue
                # a step traced or an event written (a level-2 capture takes seconds): alive
                size = sum(f.stat().st_size for f in (trace, events_file) if f.exists())
                if size != last_size:
                    last_size, progress = size, time.time()
                    if early is not None:
                        diverged = early.first_difference()
                        if diverged is not None:
                            reason = f"diverged at step {diverged}"
                            break
                if time.time() - progress > args.stall:
                    reason = "stalled"
                    if args.target == "original":
                        dump_threads(env, out / "stall.txt")
                    break
                if time.time() - t0 > args.timeout:
                    reason = "timeout"
                    break
                time.sleep(0.01)
    except Stopped as s:
        reason = f"stopped ({s})"
    finally:
        if game is not None and game.poll() is None:
            game.kill()
        if args.target == "original":
            subprocess.run([str(WINESERVER), "-k"], env=env, stderr=subprocess.DEVNULL)
        if video is not None:
            try:
                video.communicate(b"q", timeout=10)
            except (subprocess.TimeoutExpired, ValueError):
                video.kill()
        if xvfb is not None:
            xvfb.send_signal(signal.SIGTERM)
            try:
                xvfb.wait(timeout=10)
            except subprocess.TimeoutExpired:
                xvfb.kill()
        elapsed = time.time() - t0
        for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
            signal.signal(sig, signal.SIG_DFL)
        for f in work.iterdir():            # what the game wrote, to the run's folder
            dest = out / f.name
            if dest.is_dir() and f.is_dir():
                for g in f.iterdir():
                    shutil.move(str(g), str(dest / g.name))
            else:
                shutil.move(str(f), str(dest))

        events = (out / "events.txt").read_text() if (out / "events.txt").exists() else ""
        # the hook writes the event "<step> quit" (then its counters) and ends the game
        if any(l.split()[1:] == ["quit"] for l in events.splitlines()):
            reason = "quit"
        frames = last_frame(out / "trace.txt")
        summary = {
            "target": args.target, "scenario": str(scenario.relative_to(ROOT) if scenario.is_relative_to(ROOT) else scenario),
            "scenario_sha256": hashlib.sha256(scenario.read_bytes()).hexdigest(),
            "includes": {str(p.relative_to(ROOT) if p.is_relative_to(ROOT) else p): hashlib.sha256(p.read_bytes()).hexdigest()
                         for p in scenario_includes(scenario)},
            "date": stamp, "end": reason, "seconds": round(elapsed, 1),
            "last_frame": frames, "shots": shots, "slot": slot,
            "wine": wine_version() if args.target == "original" else None,
            "hook_md5": hook_md5,
            "substitute": substs, "sub_md5": sub_md5,
            "exe_md5": md5(RAW / EXE),
            "cpu": cpu_model(),
            "env": {k: env[k] for k in ("WINEDEBUG", "LIBGL_ALWAYS_SOFTWARE", "WINEDLLOVERRIDES", "SR2D_STEPS", "SR2SUB_FAULT",
                                        "SR2SUB_FPUTRACE") if k in env},
            "estimate": os.environ.get("SR2SUB_ESTIMATE", "host") if substs else None,
            "sub_cflags": os.environ.get("SR2SUB_CFLAGS", "-O2") if substs else None,
            "env_extra": [item.partition("=")[0] for item in args.env],
            # the whole environment the game got: equal hashes, equal heap layouts;
            # its names and value lengths, so a comparison can say what differs
            # the slot's number (paths, the display :9k) is left out: the slots are
            # made with values of the same lengths, so it does not move the heap
            "env_sha256": hashlib.sha256("".join(f"{k}={env_without_slot(v, slot)}\n"
                                                 for k, v in sorted(env.items())).encode()).hexdigest(),
            "env_layout": [f"{k} {len(v)}" for k, v in sorted(env.items())],
            "masked": masked,
        }
        (out / "run.json").write_text(json.dumps(summary, indent=1) + "\n")
        lock.close()
    if args.record:
        record_scenario(scenario, out, args.record, frames)
    errors = [l for l in events.splitlines() if "ERROR" in l or "TIMEOUT" in l or "FAILED" in l]
    log(f"end={reason} after {elapsed:.0f}s, last frame {frames}, {len(shots)} shot(s)")
    for line in errors:
        log(f"  {line}")
    if (out / "hook_error.txt").exists():
        log(f"  hook: {(out / 'hook_error.txt').read_text().strip()}")
    if frames is None:
        log("no trace: the hook did not start (see events.txt / wine.log)")
    return 0 if reason == "quit" and not errors and frames is not None else 1

if __name__ == "__main__":
    sys.exit(main())
