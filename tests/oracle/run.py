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
    run.json       summary: versions, hashes, frames, end reason, timings
    video.mp4      with --video

Both targets get the same scenario and write the same trace format; compare
two folders with tests/oracle/compare.py. Scenario syntax:
tests/oracle/scenarios/README.md. Every run first restores the mutable files
of games/Raw_Comparison, so runs are independent.
"""
from __future__ import annotations

import argparse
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
from common import (EXE, HOOK_DIR, HOOK_DLL, PRISTINE, RAW, RECOMP_BIN, ROOT, TRACES, WINE, WINESERVER,  # noqa: E402
                    md5, require, reset_state, wine_env, wine_version, winpath)


def log(msg: str) -> None:
    print(f"[run] {msg}", flush=True)


def refresh_hook() -> None:
    """Rebuild the hook if its sources changed, and keep the game's copy current."""
    if subprocess.run(["make", "-s", "-C", str(HOOK_DIR)]).returncode != 0:
        raise SystemExit("hook build failed")
    dest = RAW / "MUSASHI" / "dinput.dll"
    if not dest.exists() or md5(dest) != md5(HOOK_DLL):
        shutil.copy2(HOOK_DLL, dest)
        log("hook updated in the game folder")


def start_xvfb() -> tuple[subprocess.Popen, str]:
    r, w = os.pipe()
    proc = subprocess.Popen(["Xvfb", "-displayfd", str(w), "-screen", "0", "640x480x24",
                             "-nolisten", "tcp", "-noreset"], pass_fds=(w,),
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(w)
    with os.fdopen(r) as f:
        num = f.readline().strip()
    if not num:
        raise SystemExit("Xvfb did not start")
    return proc, f":{num}"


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


def screenshot(display: str, dest: Path) -> None:
    subprocess.run(["import", "-display", display, "-window", "root", str(dest)],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def pixel_hash(png: Path) -> str:
    out = subprocess.run(["identify", "-format", "%#", str(png)], capture_output=True, text=True)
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


def main() -> int:
    ap = argparse.ArgumentParser(description="Run a scenario headless and collect traces.")
    ap.add_argument("scenario", type=Path)
    ap.add_argument("--target", choices=("original", "recomp"), default="original")
    ap.add_argument("--out", type=Path, help="output folder (default traces/<scenario>/<date>-<target>)")
    ap.add_argument("--timeout", type=float, default=600, help="seconds before the run is killed")
    ap.add_argument("--winedebug", default="-all", help="WINEDEBUG, e.g. +ddraw,+dsound (large!)")
    ap.add_argument("--video", action="store_true", help="record video.mp4 (ffmpeg x11grab)")
    ap.add_argument("--no-wmkeys", action="store_true", help="inject keys through DirectInput only")
    args = ap.parse_args()

    scenario = args.scenario.resolve()
    require(scenario, "scenario file")
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    out = (args.out or TRACES / scenario.stem / f"{stamp}-{args.target}").resolve()
    (out / "shots").mkdir(parents=True, exist_ok=True)

    require(RAW / EXE, "run ./scripts/setup.py (or scripts/patch_game.py) first")
    if args.target == "original":
        require(WINE, "run ./scripts/setup.py --only wine,wine-prefix")
        refresh_hook()
        cmd = [str(WINE), EXE]
    else:
        require(RECOMP_BIN, "no recompiled build yet (scripts/build.py --platform linux)")
        cmd = [str(RECOMP_BIN)]

    # one run at a time: every run resets and writes games/Raw_Comparison and
    # its Wine prefix; a second run waits for the first instead of corrupting it
    lock = open(PRISTINE / "run.lock", "w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        log("another run holds games/Raw_Comparison: waiting")
        fcntl.flock(lock, fcntl.LOCK_EX)
    removed = reset_state()
    for src, dest in scenario_puts(scenario):
        shutil.copy2(src, RAW / dest)
        log(f"put {src.name} -> {dest}")

    xvfb, display = start_xvfb()
    env = wine_env(display, args.winedebug)
    if args.target == "original":
        env.update(SR2H_OUT=winpath(out), SR2H_SCENARIO=winpath(scenario))
    else:
        env.update(SR2H_OUT=str(out), SR2H_SCENARIO=str(scenario))
    if args.no_wmkeys:
        env["SR2H_WMKEYS"] = "0"

    video = None
    if args.video:
        video = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-f", "x11grab", "-video_size", "640x480",
                                  "-framerate", "30", "-i", display, "-pix_fmt", "yuv420p", str(out / "video.mp4")],
                                 stdin=subprocess.PIPE)

    log(f"{args.target}: {scenario.name} on {display} -> {out.relative_to(ROOT) if out.is_relative_to(ROOT) else out}")
    t0 = time.time()
    req = out / "shot.req"
    shots = {}
    with open(out / "wine.log", "w") as wlog:
        game = subprocess.Popen(cmd, cwd=RAW, env=env, stdout=wlog, stderr=subprocess.STDOUT)
        reason = "exit"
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
            elif time.time() - t0 > args.timeout:
                reason = "timeout"
                break
            time.sleep(0.01)
        if game.poll() is None:
            game.kill()
    if args.target == "original":
        subprocess.run([str(WINESERVER), "-k"], env=env, stderr=subprocess.DEVNULL)
    if video:
        video.communicate(b"q", timeout=10)
    xvfb.send_signal(signal.SIGTERM)
    xvfb.wait(timeout=10)
    elapsed = time.time() - t0

    events = (out / "events.txt").read_text() if (out / "events.txt").exists() else ""
    if "quit" in events.split():
        reason = "quit"
    frames = last_frame(out / "trace.txt")
    summary = {
        "target": args.target, "scenario": str(scenario.relative_to(ROOT) if scenario.is_relative_to(ROOT) else scenario),
        "scenario_sha256": hashlib.sha256(scenario.read_bytes()).hexdigest(),
        "includes": {str(p.relative_to(ROOT) if p.is_relative_to(ROOT) else p): hashlib.sha256(p.read_bytes()).hexdigest()
                     for p in scenario_includes(scenario)},
        "date": stamp, "end": reason, "seconds": round(elapsed, 1),
        "last_frame": frames, "shots": shots, "removed_before_run": removed,
        "wine": wine_version() if args.target == "original" else None,
        "hook_md5": md5(HOOK_DLL) if HOOK_DLL.exists() else None,
        "exe_md5": md5(RAW / EXE),
        "env": {k: env[k] for k in ("WINEDEBUG", "LIBGL_ALWAYS_SOFTWARE", "WINEDLLOVERRIDES")},
    }
    (out / "run.json").write_text(json.dumps(summary, indent=1) + "\n")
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
