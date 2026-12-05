#!/usr/bin/env python3
"""bisect.py — recomp-tests.md level 3, automatic bisection: which of a set
of substituted functions make a scenario differ from its baseline.

    tests/oracle/bisect.py 0x46b5f0 0x46b560 ... --scenario probe
    tests/oracle/bisect.py --from-file addrs.txt --scenario replay_salu --estimate host

The whole set is run first (tests/oracle/subst.py, early stop). If it
fails, both halves are run at once (run.py's slots), and each failing half
is split again, down to single functions: every culprit is found, not only
the first, in about 2·k·log2(n) runs for k culprits among n. A set whose
halves both pass while it fails is reported as an interaction (two
functions wrong only together). Every trial is in list mode (the DLL of
the whole exe, the set its only dial). Runs go to traces/bisect/<trial>/.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import subprocess
import threading
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "traces" / "bisect"
PY = sys.executable


class Bisect:
    def __init__(self, args):
        self.args, self.n, self.lock = args, 0, threading.Lock()
        self.pool = concurrent.futures.ThreadPoolExecutor(max_workers=16)

    def passes(self, addrs: list[str]) -> bool:
        with self.lock:
            self.n += 1
            out = OUT / f"t{self.n:03d}"
        out.mkdir(parents=True, exist_ok=True)
        listed = out / "trial.list"                 # always list mode: the same DLL in every trial
        listed.write_text("".join(f"{a}\n" for a in addrs))
        r = subprocess.run([PY, str(HERE / "subst.py"), "--list", str(listed), "--scenario", self.args.scenario,
                            "--estimate", self.args.estimate, "--out", str(out)],
                           capture_output=True, text=True)
        verdict = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr.strip()[-200:]
        print(f"[bisect] {len(addrs):4d} functions ({addrs[0]}..{addrs[-1]}) -> "
              f"{'pass' if r.returncode == 0 else 'FAIL'}   {out.name}: {verdict.split(': ', 1)[-1][:90]}",
              flush=True)
        return r.returncode == 0

    def culprits(self, addrs: list[str], known_failing: bool = False) -> tuple[list[str], list[list[str]]]:
        """(single culprits, interacting sets) inside addrs."""
        if not known_failing and self.passes(addrs):
            return [], []
        if len(addrs) == 1:
            return addrs, []
        half = len(addrs) // 2
        a, b = addrs[:half], addrs[half:]
        fa, fb = self.pool.submit(self.passes, a), self.pool.submit(self.passes, b)
        pa, pb = fa.result(), fb.result()
        if pa and pb:
            return [], [addrs]
        found, inter = [], []
        subs = [self.pool.submit(self.culprits, part, True) for part, ok in ((a, pa), (b, pb)) if not ok]
        for s in subs:
            c, i = s.result()
            found += c
            inter += i
        return found, inter


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("addr", nargs="*")
    ap.add_argument("--from-file", type=Path, help="one address per line, # comments")
    ap.add_argument("--scenario", default="probe")
    ap.add_argument("--estimate", choices=("exact", "host"), default="host")
    args = ap.parse_args()
    addrs = list(args.addr)
    if args.from_file:
        addrs += [l.split("#", 1)[0].split()[0] for l in args.from_file.read_text().splitlines()
                  if l.split("#", 1)[0].strip()]
    addrs = sorted(set(addrs), key=lambda a: int(a, 16))
    if not addrs:
        ap.error("no address")
    b = Bisect(args)
    found, inter = b.culprits(addrs)
    print(f"[bisect] {len(addrs)} functions, {b.n} runs on {args.scenario}: "
          + ("all pass" if not found and not inter else
             f"culprits {' '.join(found) or 'none'}"
             + (f"; interacting sets {inter}" if inter else "")))
    return 0 if not found and not inter else 1


if __name__ == "__main__":
    sys.exit(main())
