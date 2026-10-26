#!/usr/bin/env python3
"""check_paths.py — every path the documentation names exists.

    python3 tests/docs/check_paths.py          exit 1 when a named path is missing

Scans the tracked Markdown files (git ls-files '*.md'): relative Markdown
links, and `backticked` words that look like a repository path (a known top
folder or file of the repository, then a slash and the rest). A path is
looked up from the repository root, then from the Markdown file's folder. Left out: patterns (`*`, `<...>`, `{...}`), the
git-ignored folders whose content each machine makes (generated/, traces/,
build/, games/, extern/, dumps/, extracted/), URLs. No game needed: CI can
run it (rules.md #27). The history (study/log/, study/archive.md) and the
second-hand references (study/reference/) are not checked.
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOP = {"docs", "study", "tests", "tools", "src", "platform", "scripts", "analysis", "patches", "manifest", "rules.md",
       "README.md", "HANDOFF.md", "TODO.md", "THIRD_PARTY.md", "LICENSE", ".vscode", ".github"}
IGNORED = ("generated/", "traces/", "build/", "games/", "extern/", "dumps/", "extracted/", "/tmp/", "~")
# not checked: the record of what was (session logs, the archive: a path
# there was right when written) and second-hand material (study/reference/:
# its paths are those of other repositories, sr2-patcher's and older notes')
HISTORY = ("study/log/", "study/archive.md", "study/reference/")
LINK = re.compile(r"\]\(([^)#\s]+)(?:#[^)]*)?\)")
TICK = re.compile(r"`([^`\n]+)`")


def candidates(text: str) -> set[str]:
    out = {m.group(1) for m in LINK.finditer(text) if "://" not in m.group(1) and not m.group(1).startswith("mailto:")}
    for m in TICK.finditer(text):
        w = m.group(1).strip().split()[0] if m.group(1).strip() else ""
        w = w.rstrip(".,;:)")
        if not w or any(c in w for c in "*<>{}$|\\") or "://" in w or w.startswith(("-", "0x", "#")):
            continue
        first = w.split("/", 1)[0]
        if ("/" in w and first in TOP) or (w in TOP and "." in w):
            out.add(w)
    return out


def exists(path: str, md: Path) -> bool:
    path = path.split(":")[0]                       # file.c:123
    if path.startswith(IGNORED) or path.startswith("../") and (md.parent / path).resolve().is_relative_to(ROOT / "games"):
        return True
    return (ROOT / path).exists() or (md.parent / path).exists()


def main() -> int:
    files = [f for f in subprocess.run(["git", "-C", str(ROOT), "ls-files", "*.md"], capture_output=True, text=True,
                                       check=True).stdout.split()
             if not f.startswith(HISTORY)]
    missing = []
    for f in files:
        md = ROOT / f
        text = md.read_text(errors="replace")
        for p in sorted(candidates(text)):
            if not exists(p, md):
                missing.append((f, p))
    for f, p in missing:
        print(f"{f}: {p}")
    print(f"[doc paths] {len(files)} files, {len(missing)} missing paths")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
