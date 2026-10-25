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
with mingw i686 -O2; 39 unimplemented instructions. With the exception
seeds (2026-10-25, PCR-7): 3 442 functions, 166/166 sites (Ghidra 124),
591 128 lines, 18/18 compile.

**Level 1 done 2026-10-24** (`study/tools/forms_difftest.py`, ~20 s):
pcrecomp's own suite passes on Linux (372/372, with `pcrecomp_cc.sh` for
libm). Our exe has 267 instruction forms (control flow and esp writers
apart: 265 tested, 8 states each, 2 120 cases; since 2026-10-25 all 267,
the esp writers through a non-esp instance, in a realistic context: a
flag producer before flag readers, two values on the x87 stack). The
negative control (each form's C against another form on the CPU) catches
255/265. **251/265 match Unicorn on every state.** Real lifter bugs, values
checked: `imul` never sets CF/OF on overflow (3 forms, 133 uses); PF of
8/16-bit `shr`/`shl` wrong (34 uses); OF of 8-bit `sbb` (6); SF of
`repne scasb` / `repe cmpsb` (49). `fnstsw`: the lifted status word
has no TOP field and starts with C3 set (CPU: 0x0000, then 0x3000 after
two loads; lifted: 0x4000); after a real compare (`fcompp`) C0/C2/C3 are
right — harmless for the game's `fcom; fnstsw ax; test ah` / `sahf`
patterns (TOP would only reach AF through `sahf`). `fnstcw` alone matches;
the difference in the full run is unexplained. Not relevant: `fyl2x` (Unicorn not a
reference), `fisttp` (SSE3, data decoded as code). Fixes go to
`patches/pcrecomp-*.patch` (rules.md #16); reporting them upstream is the
owner's call (outward-facing).

**Bugs patched 2026-10-24** (`patches/pcrecomp/`, `patches/modification_pc_recomp.md`,
check: `study/tools/pcrecomp_bugs.py`): with the 4 patches 260/265 forms
match (251 before), pcrecomp's own suite still 372/372.

**Next.**
0. Level 1 done against the real CPU too (`--reference cpu`): two more
   bugs found and patched, PCR-5 (`fsincos` order: the rotation matrices!)
   and PCR-6 (`fprem1`); 258/265 forms match the CPU, every difference left
   explained (patches/modification_pc_recomp.md).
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
