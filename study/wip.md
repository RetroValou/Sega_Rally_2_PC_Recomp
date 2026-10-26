# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## M2b — the DLLs lifted (design D12) — STARTED 2026-10-26

**Goal.** The 31 DLLs' code lifted by pcrecomp and substituted into the
game under Wine like the exe's, screen DLLs shortest first (VendorLogo,
61 KB of code, 1 582 relocations; SegaLogo next), then MUSASHI.

**Static look.** Every DLL prefers 0x10000000 and has relocations; Wine
loads them elsewhere, at bases that change with what is loaded (D12).
pcrecomp has no relocation support for this: its `reloc` hook remaps
values (va -> va), it parses no `.reloc`, and capstone's operand offsets
(`imm_offset`, `disp_offset`: checked, capstone 5.0.7) are unused. It does
have a per-instruction substitution of the imm32 / disp32 by an expression
(`_patched_imm`, `_patched_disp`, for self-modifying code): reusable.

**Design.**
1. PCR-13: `translator.py --reloc-symbol BASE_<module>` parses the
   module's base relocations (HIGHLOW) and writes an imm32 / disp32 whose
   bytes are a relocation site as `(BASE_<module> + 0x<offset>u)`, the
   `.reloc` table being the authority (HYBRID.md part 5); a switch on a
   jump table compares `_jt - BASE_<module> + <preferred base>` (the
   table's entries are relocated in memory). Also a `--name-prefix` so
   two modules' functions never share a C name (all prefer 0x10000000).
2. One substitution DLL per module (sr2sub_<module>.dll), each with its
   own bridge and state; calls between modules cross as real calls
   through the patched entries. Pointers read from memory into the module
   (vtables, callbacks) are actual addresses: its lookup subtracts the
   load delta.
3. The hook: at the game's LoadLibrary of a module with a substitution
   DLL, set its BASE (export), patch its wanted entries at actual
   addresses; at FreeLibrary forget it (the next load may be elsewhere).
4. Catalog, vtables, level 0 for the DLLs (TODO M2b), starting with
   VendorLogo's own.

**Done.** PCR-13 (`--reloc-symbol`): VendorLogo lifts to 134 689 lines,
2 823 relocated addresses written from BASE_VendorLogo, compiles; an audit
finds no module address left as a literal (but CALL_SITE / ENTER markers,
the switch normalisation, one bit mask). tools/lifter/lift.py --module
lifts any DLL and fails on the translator's swallowed errors (it writes
`/* ERROR lifting */` instead of a function: my first PCR-13 attempt used
capstone offsets pcrecomp's Instruction lacks, and every function was a
comment, silently).

**Next.** extract.py and the runtime per module (names prefixed,
BASE_<module> set by the hook at load, lookup minus the load delta); the
hook's load / unload handling; VendorLogo's catalog.

**Pass criterion.** probe (VendorLogo and SegaLogo load at its start)
equal to its baseline with the module's functions substituted; a fault
must fail.

(other tasks: none in progress. M1 is done, its results in docs/game/x87.md and
docs/testing/recomp-tests.md § Level 3; the pcrecomp evaluation ended
with D9, its results in docs/prior-art.md and
patches/modification_pc_recomp.md. Next: M2a, TODO.md.)
