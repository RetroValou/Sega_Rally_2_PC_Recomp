# Modifications to pcrecomp

pcrecomp (MIT, [github.com/sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp))
is pinned by `scripts/setup.py` (`PCRECOMP_COMMIT`, currently `944e296f`)
and patched with the files of `patches/pcrecomp/`, applied in name order;
`setup.py --check` verifies they are applied. `extern/pcrecomp` is never
edited by hand (rules.md #16).

**These patches are not sent upstream.** pcrecomp is still under
development; whether to offer them, or whether upstream has fixed the bugs
by then, is decided at the end of the recompilation (owner's decision,
2026-10-24, restated 2026-10-25).

How the bugs were found (level 1 of docs/testing/recomp-tests.md, every
instruction form of the patched exe against Unicorn and the real CPU), the
differences that are not bugs, and the bugs of pcrecomp's test tool:
`study/pcrecomp-bugs.md`. "Uses" counts the instructions of that form in
the patched exe's function catalog.

## Checking a pcrecomp version

```bash
extern/venv/bin/python study/tools/pcrecomp_bugs.py                    # pinned + patched: all "fixed"
git clone https://github.com/sp00nznet/pcrecomp /tmp/pc-new            # newer upstream, unpatched
extern/venv/bin/python study/tools/pcrecomp_bugs.py --pcrecomp /tmp/pc-new
```

`pcrecomp_bugs.py` replays one minimal case per bug (our own assembler, no
game bytes) and prints PRESENT or fixed. When moving to a newer commit:
drop the patches of the bugs it reports fixed, rebase the others, update
`PCRECOMP_COMMIT`, `THIRD_PARTY.md` and this file, then rerun
`study/tools/forms_difftest.py` and `study/tools/pcrecomp_eval.py`.

## Patches

| Patch | Bug | Example (lifted vs CPU) | Uses | Change | Upstream |
|---|---|---|---|---|---|
| `0001-imul-2-3-operands-set-CF-OF.patch` (PCR-1) | `imul` with 2 or 3 operands writes no flags: CF/OF stay those of the previous instruction | `imul eax, ecx, 0x10000`, ecx = 0x30000: CF/OF 0 vs 1 | 133 | 64-bit product (32-bit for 16-bit operands), CF = OF = truncation | present at `944e296f` |
| `0002-narrow-shift-PF-from-the-low-byte.patch` (PCR-2) | PF of an 8/16-bit shift always 1 (read off the left-aligned result) | `shr al, 4`, al = 0x78: PF 1 vs 0 | 34 | PF from the narrow result's low byte | present at `944e296f` |
| `0003-narrow-sbb-flags-at-the-operand-width.patch` (PCR-3) | 8/16-bit `sbb` flags computed at 32 bits: OF, SF wrong | `sbb al, 0x7f`, al = 0x80, CF = 0: OF 0 vs 1 | 6 | CF, OF, ZF, SF from left-aligned operands; PF, AF from the narrow result | present at `944e296f` |
| `0004-narrow-scas-cmps-compare-left-aligned.patch` (PCR-4) | byte/word `scas`/`cmps` compare zero-extended at 32 bits: SF, OF wrong | 0x90 vs 0x10: SF 0 vs 1 | 49 | elements left-aligned, `FK_NARROW(FK_CMP, …)` | present at `944e296f` |
| `0005-fsincos-leaves-cos-on-top.patch` (PCR-5) | `fsincos` leaves the sine on top; the CPU leaves the cosine (`lift32_cpu` was right) | `fld 0.5; fsincos`: ST0 0.479 vs 0.878 | 3 sites, the rotation-matrix builders (~43 000 runs per SALU race) | ST0 = sin, then push cos | present at `944e296f` |
| `0006-fprem1-is-the-IEEE-remainder.patch` (PCR-6) | `fprem1` lifted as `fmod`; it is the IEEE remainder | 8 rem 3: 2 vs −1 | 2 (CRT) | C `remainder` | present at `944e296f` |

Measured with all six (2026-10-24): `forms_difftest.py` 260/265 forms equal
to Unicorn, 258/265 equal to this machine's CPU, every remaining
difference explained in `study/pcrecomp-bugs.md`; pcrecomp's own
`difftest.py` 372/372; the whole exe lifts and compiles (18/18 files).

## Adding a patch

1. Reproduce the bug with a minimal case in `study/tools/pcrecomp_bugs.py`
   (PRESENT on the unpatched checkout).
2. Fix it in a scratch clone, `git format-patch` it to
   `patches/pcrecomp/NNNN-short-name.patch`, rerun `scripts/setup.py
   --force` (or reapply) and check the case now reports fixed.
3. Add the row above, with the measurement, in the same commit.
