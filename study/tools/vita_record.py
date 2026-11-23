#!/usr/bin/env python3
"""A recording made on the PS Vita by the audit build (platform/vita/measure/record.c) turned into a
scenario the PC replays (under the oracle, or the recompiled build with the audit or gdb).

    study/tools/vita_record.py <the run's folder copied from ux0:data/sr2/port/record/runN> NAME

Writes games/Replays/SR2_SAVE_<NAME>.DAT (the save the run started from: game data, never
committed) and tests/oracle/scenarios/study/<NAME>.txt (the keys, then "<last step + 1> quit").
The keys are the keyboard's default bindings the console's pad was given as."""
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main() -> None:
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    run, name = Path(sys.argv[1]), sys.argv[2]
    keys_file, save = run / "recorded_keys.txt", run / "SR2_SAVE.DAT"
    if not keys_file.exists():
        sys.exit(f"{keys_file}: missing")
    keys = [line for line in keys_file.read_text().splitlines() if line.strip()]
    trace = run / "trace.txt"
    last = 0
    if trace.exists():
        for line in trace.read_text(errors="replace").splitlines():
            head = line.split(" ", 1)[0]
            if head.isdigit():
                last = max(last, int(head))
    if keys:
        last = max(last, int(keys[-1].split()[0]))
    out = ROOT / "tests" / "oracle" / "scenarios" / "study" / f"{name}.txt"
    lines = [f"# Recorded on the PS Vita by the audit build (platform/vita/measure/record.c), {run.name}:",
             "# the pad as the keyboard's default bindings, sampled once per step; replays in lockstep."]
    if save.exists():
        dest = ROOT / "games" / "Replays" / f"SR2_SAVE_{name}.DAT"
        shutil.copy2(save, dest)
        lines.append(f"#!put games/Replays/{dest.name} SR2_SAVE.DAT")
    lines += ["clock lockstep", "include ../../noise/car.txt", "include ../../noise/exe_data.txt",
              *keys, f"{last + 1} quit"]
    out.write_text("\n".join(lines) + "\n")
    print(f"{len(keys)} key changes over {last + 1} steps -> {out.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
