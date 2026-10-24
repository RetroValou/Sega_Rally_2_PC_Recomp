#!/bin/sh
# pcrecomp's tests (extern/pcrecomp/tools/lift/difftest.py) compile with
# $RECOMP_CC and do not link the math library, which glibc keeps apart:
#   RECOMP_CC=study/tools/pcrecomp_cc.sh extern/venv/bin/python extern/pcrecomp/tools/lift/difftest.py
exec "${CC:-gcc}" "$@" -lm
