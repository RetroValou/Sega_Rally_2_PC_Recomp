#!/bin/sh
# stamp.sh ROOT — the C of sr2_build_stamp: the link's time and the commit
# (+changes when the tree differs from it). Written at each link (Makefile):
# __DATE__ in main.c was main.o's, which a build that did not recompile it
# kept, so two packages could carry the same time (2026-11-05).
commit=$(git -C "$1" rev-parse --short HEAD 2>/dev/null || echo unknown)
git -C "$1" diff --quiet HEAD 2>/dev/null || commit="$commit+changes"
printf 'const char sr2_build_stamp[] = "linked %s, commit %s";\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$commit"
