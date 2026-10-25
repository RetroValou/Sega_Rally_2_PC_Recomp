# pcrecomp: the bugs we found, and their state upstream

pcrecomp (MIT, [github.com/sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp))
is evaluated as our lifter (design D9). Each lifter bug found on our exe is
recorded here with its reproduction, the commit it was found on, and our
patch. The fixes live in `patches/pcrecomp/` and are applied by
`scripts/setup.py` on top of the pinned commit (rules.md #16); `extern/`
stays a pristine clone plus these patches. They are not reported upstream
(owner's decision, 2026-10-24).
The list of our patches, kept with them, is
`patches/modification_pc_recomp.md`; this file keeps how each bug was
found and the differences that are not bugs.

## Checking a version

```bash
extern/venv/bin/python study/tools/pcrecomp_bugs.py                    # our pinned, patched copy: all "fixed"
git clone https://github.com/sp00nznet/pcrecomp /tmp/pc-new            # a newer upstream, without our patches
extern/venv/bin/python study/tools/pcrecomp_bugs.py --pcrecomp /tmp/pc-new
```

`pcrecomp_bugs.py` replays one minimal case per bug (our own assembler,
no game bytes) through the checkout's own harness, lifted C against
Unicorn, and prints PRESENT or fixed per bug; exit 0 when all are fixed.
The wider check is `study/tools/forms_difftest.py` (every instruction
form of the exe; it uses `extern/pcrecomp`).

When moving to a newer pcrecomp: run the check on the new clone; drop the
patches of the bugs it reports fixed; rebase the others; update
`PCRECOMP_COMMIT` in setup.py, THIRD_PARTY.md and the table below; rerun
`forms_difftest.py` and `pcrecomp_eval.py`.

## Bugs

Found 2026-10-24 on commit `944e296f`, by `forms_difftest.py` (level 1 of
docs/testing/recomp-tests.md); values checked one by one. "Uses" counts the
instructions of that form in the patched exe's function catalog.

| Id | Bug | Example (C vs CPU) | Uses | Our patch | Upstream state |
|---|---|---|---|---|---|
| PCR-1 | `imul` with 2 or 3 operands writes no flags: CF/OF stay those of the previous instruction instead of "the product was truncated" | `imul eax, ecx, 0x10000` with ecx = 0x30000: CF/OF 0 vs 1 | 133 (3 forms) | `0001-imul-2-3-operands-set-CF-OF.patch`: 64-bit (or 32-bit for 16-bit operands) product, CF = OF = truncation, flags as a literal word like the 1-operand form | present at `944e296f` |
| PCR-2 | PF of an 8- or 16-bit shift is always 1: the result is left-aligned for ZF/SF and PF is read off its low byte, which is then zeros | `shr al, 4` with al = 0x78 → 0x07: PF 1 vs 0 | 34 (`shl`/`shr` r8, r16) | `0002-narrow-shift-PF-from-the-low-byte.patch`: PF from the narrow result's low byte | present at `944e296f` |
| PCR-3 | flags of an 8- or 16-bit `sbb` computed at 32 bits on zero-extended operands: OF (and SF) wrong | `sbb al, 0x7f` with al = 0x80, CF = 0: OF 0 vs 1 | 6 (`sbb r8, i8`) | `0003-narrow-sbb-flags-at-the-operand-width.patch`: CF, OF, ZF, SF from left-aligned operands, PF and AF from the narrow result | present at `944e296f` |
| PCR-5 | **`fsincos` leaves the sine on top of the x87 stack**; the CPU leaves the cosine (ST0 = cos, ST1 = sin). `lift32_cpu` has it right, `lift32` the other way round. Found against the real CPU (Unicorn agreed with the CPU but its x87 values were not compared until results were stored) | `fld 0.5; fsincos`: ST0 0.479 (sin) vs 0.878 (cos) | 3 sites — **the rotation-matrix builders, ~43 000 executions per SALU race inside the simulation** (docs/game/x87.md): unpatched, every rotation of the recompiled game would be wrong | `0005-fsincos-leaves-cos-on-top.patch` | present at `944e296f` |
| PCR-6 | `fprem1` lifted as `fmod` (quotient truncated); it is the IEEE remainder (quotient rounded to nearest, C `remainder`) | 8 rem 3: 2 vs −1 | 2 (CRT, not executed in our scenarios) | `0006-fprem1-is-the-IEEE-remainder.patch` | present at `944e296f` |
| PCR-4 | `scas`/`cmps` on bytes or words compare the zero-extended elements at 32 bits: SF (and OF) wrong | last pair 0x90 vs 0x10 (`repne scasb`, `repe cmpsb`, `scasb`): SF 0 vs 1 | 49 | `0004-narrow-scas-cmps-compare-left-aligned.patch`: elements left-aligned like every other narrow compare, kind `FK_NARROW(FK_CMP, …)` | present at `944e296f` |

With the six patches (2026-10-24): `forms_difftest.py` matches Unicorn on
260/265 forms and **this machine's CPU on 258/265** (`--reference cpu`,
`study/tools/cpu_runner.py`, a freestanding 32-bit runner; the x87 top of
stack and the XMM destination are stored after each instruction so their
values are compared). pcrecomp's own `difftest.py` still 372/372; the whole
exe still lifts and compiles (18/18). The differences left against the CPU
are all explained below.

PCR-5 and PCR-6 were invisible until the results of x87 instructions were
stored and compared: comparing registers, flags and stack depth only, as
the first version of the test did, let a swapped sine and cosine pass.

## Bugs of the test tool

| Id | Bug | Effect | Our handling | Upstream state |
|---|---|---|---|---|
| PCR-T1 | `tools/lift/difftest.py` runs all the cases of a run in one lifted process and does not reset the lifted FPU control word between them (Unicorn starts every case from the default) | a `fldcw` case leaks into a later `fnstcw` case: a false failure | `forms_difftest.py` runs each form in its own lifted program (not patched: it is a test tool) | present at `944e296f` |

## Differences that are not bugs (or not yet)

| What | Why it is kept | Watch |
|---|---|---|
| `fnstsw` (721 uses): the lifted status word has no TOP field and starts with C3 set (CPU 0x0000, then 0x3000 after two loads; lifted 0x4000) | after a real compare (`fcompp`) C0/C2/C3 are right, which is what the game's `fcom; fnstsw ax; test ah` and `sahf` read; TOP would only reach AF through `sahf` | a `sahf` followed by an AF reader, or code that reads TOP |
| `fnstcw` (14 uses): differed in the full run, matched alone | **explained, not a lifter bug**: PCR-T1 below | — |
| x87 transcendentals (`fyl2x`, …), SSE estimates | Unicorn is not a reference (docs/game/x87.md) | test against the real CPU (level 1, x87/SSE runner) |
| `lift32` x87 in `double` with libm, SSE estimates exact | the portable semantics, bit-identical on SALU for the x87 (design D10) | questions #15 (the `rsqrtps` normalisation) |
| against the CPU: `fsincos` (1 state of 8), `fyl2x` (4/8), `f2xm1` (8/8) differ in the last bits of the double result; `rcpss` (7/8) exact vs estimate | expected: libm in double vs the x87's 64-bit result rounded; the game stores floats (D10). `f2xm1` is `pow(2, x) - 1`, which loses precision for small x: CRT `pow`/`exp` code, not executed in our scenarios | `f2xm1`/`fyl2x` if the CRT's `pow`/`exp` ever run in the simulation |
