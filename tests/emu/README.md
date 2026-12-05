# tests/emu — level 2: one function, the original under Unicorn against the lifted C

docs/testing/recomp-tests.md level 2. Needs the game (local only, rules.md #27).

1. Capture inputs in the game: a scenario with `capture <name> <addr> <N>`
   (e.g. `tests/oracle/scenarios/study/capture_probe.txt`) or `capture
   @<list>` (one function per line: `0x<addr>` for the exe, `<Module.dll>
   0x<preferred addr>` for a DLL, the format `tests/oracle/make_list.py`
   writes; each captured at its first entry), run by `tests/oracle/run.py`;
   the run's `capture/` folder holds each entry's CONTEXT, the process's
   pages (stored once per content, maps as deltas: order.txt) and modules.
   Game data: it stays in traces/. A scenario with the list:
   `capture @functions.list` then `include <the scenario>` (its `#!put`
   lines copied, an include does not run them).
2. `extern/venv/bin/python tests/emu/l2.py check <run>/capture`: for every
   capture, the original under Unicorn (`l2.py original`) and the lifted
   function natively on Linux x86-64 (`l2host`, `l2.py lifted`), compared:
   the eight registers, the x87 depth, every byte changed outside the dead
   stack. Verdicts: pass, pass (known: fnstsw) (eax's status-word residue
   only, documented in patches/modification_pc_recomp.md), not pure (the
   function calls the system), FAIL, capture broken. Functions whose every
   capture passes go to `generated/report/level2.txt` (the exe) or
   `generated/report/<module>/level2.txt` (tests/report/progress.py).
   Exit 1 on a failure. `L2_FAULT=1` adds 1 to the lifted side's eax: every
   pure function must then fail.

Files: `l2.py` (capture loader, Unicorn side, comparison), `l2host.c` (the
native host: the guest's 4 GB reserved, `g_mem_base`, every module's
lift loaded as a shared object, calls between them routed; a call to an
address in no lifted module ends the run "not pure"), `l2mod.c` (the glue
in each module's .so: base, lookups, preferred <-> actual addresses),
`l2base.h` (forced into a DLL's lift: its BASE_<module>),
`sse_est.c` (the host CPU's rcp/rsqrt estimates for the Unicorn side, as
the game and the lifted code built with RECOMP_SSE_ESTIMATE_HOST compute
them), `Makefile` (build/emu/: the exe's lift compiled for x86-64).
