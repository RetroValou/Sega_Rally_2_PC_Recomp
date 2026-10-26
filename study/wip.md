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

**Done too (2026-10-26).** One substitution DLL per module
(`extract.py --module`, sr2sub_<stem>.dll; no renaming: each is its own
link unit): BASE_<module> defined, real callees reached at BASE + offset,
lookups of pointers into the module brought back to preferred addresses,
the list's `<Module.dll> 0x<addr>` lines, diagnostics in
`<file>_<stem>.txt`. The hook keeps a table of substitution DLLs, loads a
module's when the game loads the module (its LoadLibraryA), sets its base
and patches its wanted entries there. run.py builds one DLL per module of
the list. probe with VendorLogo's 4 exports substituted (the game loaded
it at 0x03090000): equal, 438 entries; SR2SUB_FAULT: diverges at step
1451, caught.

**Screen DLLs (2026-10-26).** `catalog.py --module` (pcrecomp and Ghidra
run on the DLL, its seeds, proof `export`): VendorLogo 348 verified,
SegaLogo 356, Title 385, MainMode 400, ReplayGallery 461, AdvTelop 367,
Options 413, MSelect 832, Record 492, Champagn 538, spcArcdll 306,
PASSWORD 151, miscdll 103. All lifted (PCR-13) and compiling.
`tests/oracle/make_list.py --screen`: 8 072 functions (exe + screen
DLLs). probe with all of them: equal; SegaLogo (355), VendorLogo (347,
loaded at the base SegaLogo had), Title (384), AdvTelop (366) ran lifted.
A catalog function the translator did not lift stays real (counted).
SALU and attract: running.

**MUSASHI (2026-10-26).** The 11 DLLs catalogued (141–286 verified each)
and lifted. The hook now sees every load through ntdll's
LdrRegisterDllNotification (mapped and relocated, before DllMain) and the
modules already there at install (toolhelp); the exe's LoadLibraryA path
stays as a fallback. The lifted code reads segment selectors (g_seg_*,
the process's own). probe with every DLL substituted: crashes at once.
MUSASHI is called from other threads (COM, Wine's threads): MGAudio,
then MGameD3D / MGameReg / MGInput from a second stack.

**The bridge is thread-safe (2026-10-26).** Each thread has a block
(registers, private stack, return chain, call sites, xmm and MXCSR)
found through TLS read with fs:; one lock held while lifted code runs,
released around every call out. The hook allocates three TLS slots
shared by every substitution DLL (`sr2sub_set_slots`: the thread's table
of blocks, one entry per substitution DLL, and two scratch slots); the
blocks come from a pool allocated at init. bridge_test: nested entries
from another return address, four threads × 2 000 calls, module number 5.
probe with the exe: EQUAL (2 939 installed, 5.8 M entries). probe with
the exe, the screen DLLs and MUSASHI (`traces/m2b_all.list`, 10 452
functions; 14 modules loaded and substituted): the trace equal to the
baseline, the events differed only by the hook's obsolete "calls from a
second thread" error, now an information line. **probe, SALU (gate 1
24/24) and attract with all of them: EQUAL** (traces/m2b_all3, 184 s,
878 s and 2 645 s on this PC; 18 modules ran lifted). Next: the same with
the catalogs extended by vtables and seeds (traces/m2b_all2.list, 11 672
functions, SR2_MSG.dll included), then the 19 CAR demos. Done for probe
and SALU (2026-10-26, `traces/m2b_ext`, after PCR-14: 173 s and 956 s,
EQUAL, gate 1 24/24; MGameD3D's vtable methods now run lifted, 405 590
entries in probe); attract EQUAL too (2 644 s, 1 005 M lifted entries).

**CAR demos (question #17).** CAR PROFILES (mode select's 9th entry,
mselect.dll) plays `BINDATA/CAR/<car>.REP` (measured for COROLLA, `+file`);
a demo ends by itself (COROLLA: 4 890 replay reads, back to the carousel
at step 6805). `tests/oracle/scenarios/study/carprofiles_all.txt` (20 carousel positions,
`+file`) running: which position opens which file, and each demo's end.
Then: 19 scenarios (one per car, parallel slots), their baselines, then
the same with every module substituted (replay gate 3's CAR half).

**menus scenario (2026-10-26).** `menus.txt` (RECORDS, OPTIONS, CAR
SETTINGS and back, 4 900 steps): baseline from two identical runs;
with every module substituted: EQUAL (163.9 s; record.dll, Options.dll,
mselect.dll run lifted). Left without a scenario: the races (ARCADE, TIME
ATTACK, 10YEAR CHAMPIONSHIP, 2PLAYER: mselect.dll then the race code),
Champagn.dll, PASSWORD.dll, miscdll, spcArcdll, MEvent, MStream, SR2.dll.

Found on the way (study/log/2026-10-26.md): the return target of a
nested entry was overwritten; MUSASHI's lift predated PCR-13's get-EIP
(MGAudio's `.sr2` code), relifted; the catalog took get-EIP targets for
functions; subst.py defaulted to exact SSE estimates (not parity).

**Screen DLLs on SALU**: crashed at step 1324. MainMode alone: equal.
ReplayGallery alone crashed in sr2-patcher's `.sr2` code, which finds its
module's base by get-EIP (`call next; pop ecx`): pcrecomp lifted the call
as an ordinary call (dummy return address), and a jump to its target ran
real code, whose `pop` read the bridge's return address. PCR-13 now: the
translator detects `call next` + `pop`, the lifter pushes BASE + offset
and goes on. ReplayGallery alone on SALU: equal (459 functions).

**Pass criterion.** probe (VendorLogo and SegaLogo load at its start)
equal to its baseline with the module's functions substituted; a fault
must fail.

(other tasks: none in progress. M1 is done, its results in docs/game/x87.md and
docs/testing/recomp-tests.md § Level 3; the pcrecomp evaluation ended
with D9, its results in docs/prior-art.md and
patches/modification_pc_recomp.md. Next: M2a, TODO.md.)

## Level 2 tool: one function, Unicorn vs lifted (started 2026-10-26)

Owner, 2026-10-26: a missing tool is built, after looking for existing
ones. Found: pcrecomp's `extern/pcrecomp/tools/lift/difftest.py` (MIT) is per instruction
(our level 1); nothing per function on the web (McSema/remill/rev.ng fuzz
or recompile, they do not compare a function with an emulator); reusable
ideas: snapcorn (a process snapshot resumed in Unicorn), Qiling (GPLv2,
a PE loader on Unicorn: more than needed, we have the real memory).
Plan (docs/testing/recomp-tests.md level 2):
1. hook directive `capture <addr> <N>`: registers and the process's
   memory at the first N entries, pages by content hash in generated/
   (scenario format change: SR2T_VERSION, trace-format.md, rules.md #30);
2. the original replayed in Unicorn from a capture until it returns; a
   call into a module that is not the game's ends it ("not pure");
3. the lifted function in a small Windows harness under Wine, the same
   pages at the same addresses;
4. compared: return registers, memory written, outgoing calls; the result
   a list per function (pass, fail, not captured), level2.txt for
   tests/report/progress.py.
Status (2026-10-26): built, steps 1 to 4. probe captures of the RNG, the
rsqrt helper and 0x449db0: 9/9 equal, the deliberate fault caught.
At scale: probe with every verified exe function: 711 captured, 484
pass, 200 not pure, 27 stop at DLL code (host = exe only). Then the host
with every module's lift (.so each): 511 pass, 0 fail, 200 not pure; the
fault fails all 511. Next: SALU/menus/attract/arcade captures (more
functions and later entries), DLL functions as capture targets (sites at
the module's actual address), not-pure functions (level 3 covers them).
