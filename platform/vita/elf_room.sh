#!/bin/sh
# elf_room.sh ELF READELF — exit 0 when the code segment leaves at least 4 KB
# before the data segment. vita-elf-create appends its module data (3 452
# bytes, 2026-11-02) at the end of the code segment and fails ("segment 1
# overlaps", then a crash) when the data segment, aligned to 64 KB, starts
# right after it: a matter of the binary's size, any build can meet it. The
# Makefile then links again with 8 KB of padding (pad.c).
set -e
set -- $("$2" -lW "$1" | awk '$1 == "LOAD" { print $3, $6 }' | head -2 | tr '\n' ' ')
[ $# -ge 3 ] || exit 0
end=$(( $1 + $2 ))
exit $(( $3 - end < 4096 ? 1 : 0 ))
