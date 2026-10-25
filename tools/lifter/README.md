# lifter

The lifter is **pcrecomp** (design D9, decided 2026-10-25): pinned by
`scripts/setup.py` in `extern/pcrecomp/`, with our patches from
`patches/pcrecomp/` (each one described in `patches/modification_pc_recomp.md`).
Not a lifter of our own.

`lift.py` runs it on the patched exe:

    extern/venv/bin/python tools/lifter/lift.py

Inputs: the exe of `games/Raw_Comparison/` and `analysis/exe/` only
(rules.md #29): `seeds.txt` (entry points of the C++ exception tables) and
`functions.txt` (verified entries: a jump to one is lifted as a tail call,
PCR-9). Output: `generated/pcrecomp/lift/` (never committed). Rerun it after
the catalog changes.

Floating point (D10): `double` with libm for the x87; the SSE estimates go
through PCR-8's helper (exact by default, the CPU's instruction with
`RECOMP_SSE_ESTIMATE_HOST`, what parity on this PC needs).

Tests: `tests/lifter/` (level 0, static), `study/tools/forms_difftest.py`
(level 1, every instruction form against the CPU), `tests/oracle/subst.py`
(level 3, lifted functions substituted into the game). The DLLs are lifted
at M2b.
