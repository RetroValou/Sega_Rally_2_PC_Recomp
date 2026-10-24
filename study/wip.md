# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## pcrecomp evaluation (design D9) — IN PROGRESS 2026-10-24

**Goal.** Know whether pcrecomp (MIT, pinned in setup.py) can be our lifter
instead of writing one.

**Done** (docs/prior-art.md § pcrecomp on our exe; `study/tools/pcrecomp_eval.py`
reproduces it in ~3 min): recovery 2 834 functions, 151/151 executed sites
covered (Ghidra 113); whole exe lifted (590 561 lines); 18/18 files compile
with mingw i686 -O2; 39 unimplemented instructions.

**Next.**
1. Port the `native32` host's 5 MSVC inline-asm blocks to GCC as a patch
   in `patches/` (rules.md #16), or run MSVC under Wine.
2. A host `main` for this game: map the exe, bind its imports to the real
   DLLs (MUSASHI COM servers, screen DLLs stay native), run under Wine.
3. Trace from the host with `src/trace` (the hook's int3 sites cannot work
   on a lifted exe) and compare with the oracle: first boot, then probe,
   then SALU (recomp-tests.md level 3 at the scale of the exe).

**Known risks.** `lift32` is the portable FP semantics (x87.md decides if
that is acceptable); parity needs `lift32_cpu` (80-bit x87). Hybrid
pitfalls are documented by pcrecomp (docs/HYBRID.md).
