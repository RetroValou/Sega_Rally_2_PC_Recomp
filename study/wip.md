# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## M1 — substitution (recomp-tests.md level 3) — STARTED 2026-10-25

**Goal.** One function lifted by pcrecomp runs inside the game under Wine
in place of the original; probe and SALU equal their baselines. First the
RNG `0x46b5f0` (design.md §7 M1).

**Static look (before-you-start.md §1–2).** `card.py exe 0x46b5f0`: 30
bytes, 27 direct callers, no callee, no FP, no indirect jump, no `fs:`,
not patched by sr2-patcher; the 5 first bytes are one instruction
(`mov eax, [0x4cdc20]`), so a jmp rel32 fits. Lifted: `sub_0046B5F0` in
`generated/pcrecomp/lift/recomp_0008.c`, global registers `g_*`, memory
`MEM32(va)` = `va + g_mem_base` (0 here: the exe at 0x400000), `ret` =
`esp += 4`, calls `RECOMP_CALL` (pushes 0xDEAD0000 on the game's stack).
pcrecomp's `runtime/hybrid` (both directions) is MSVC `__asm`: not usable
with mingw yet; for M1 only real → lifted is needed.

**Results (2026-10-25)**, probe, each alone unless said:
RNG 696 calls equal, `--fault` caught (rng region); atan2 6 793 equal;
rcp 6 938 exact: a shot differs, host estimate: equal; rsqrt 5 116 exact:
cars differ from step 1854, host: equal (question #15); rotations 6 084
each, the three together equal; the seven together equal. SALU and attract
with the RNG: equal; SALU with the seven (host estimates): equal, gate 1
met, 341 525 calls; attract with the RNG: running. Early stop and
bisection done (bisect.py found the two exact-estimate culprits in 11
runs). Not committed yet: hook v6
and sr2sub, PCR-8.

**Built:**
- `tests/oracle/sub/extract.py`: the bodies + direct-call closure from the
  lift; refuses RECOMP_ICALL/ITAIL (no dispatch back into real code yet).
- `tests/oracle/sub/sub_rt.c`: g_* state, per-entry stub → GCC asm bridge
  (registers into g_*, private 1 MB stack, the return address read at
  entry, jmp back); `SR2SUB_FAULT=1` adds 1 to eax (deliberate fault).
- Hook: directive `substitute <addr>` (trace format v6): loads sr2sub.dll
  from MUSASHI\, jmp over the 5 first bytes, refuses a breakpoint site in
  them; events `substitute … ->`, `… calls <n>` at quit.
- run.py builds sr2sub.dll for the scenario's lines; `hook_md5` now taken
  from the slot's copy (it was read from build/ at the end of the run: a
  rebuild during a run would have given the wrong hash).
- `tests/oracle/subst.py`: the copies, the runs, the baseline checks.

**Pass criterion (written before running).** probe and SALU with
`substitute 0x46b5f0`: `end quit`, `calls` > 0, nothing but `made_with.*`
differs from the baselines. With `--fault`: both must differ. Cost: probe
~1 min, SALU ~8–16 min, in parallel.

**Limits (stated):** one thread at a time in the DLL (counted: an ERROR
event if a second thread calls); no flags handed back; no call back into
real code.

**Done since:** hook v6 qualified (traces/qual/; the v5 runs kept in
traces/qual_v5/); lifted → real calls (stubs for unlifted callees,
lookup for calls through pointers, reentrant): three functions with real
callees equal on probe.

**Next:** D9 on these runs; then M2a (every exe function substituted).

---

## pcrecomp evaluation (design D9) — IN PROGRESS 2026-10-24

**Goal.** Know whether pcrecomp (MIT, pinned in setup.py) can be our lifter
instead of writing one.

**Done** (docs/prior-art.md § pcrecomp on our exe; `study/tools/pcrecomp_eval.py`
reproduces it in ~3 min): recovery 2 834 pcrecomp starts (no seeds), 151/151 executed sites
covered (Ghidra 113); whole exe lifted (590 561 lines); 18/18 files compile
with mingw i686 -O2; 39 unimplemented instructions. With the exception
seeds (2026-10-25, PCR-7): 3 442 pcrecomp starts, 166/166 sites (Ghidra 124),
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

Each count is defined in docs/prior-art.md § What each function count
counts (verified catalog 2 989, candidates 454).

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
