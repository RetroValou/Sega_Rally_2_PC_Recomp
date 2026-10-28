# Tests of the static recompilation

**Binding** (rules.md #32). How the recompiler and its output are checked,
from many small fast tests to a few large ones. A bug is caught at the
lowest level that can see it: an instruction test costs milliseconds, a
replay eight minutes. Each level exists because the one below cannot see
some class of bugs.

Status marks: ✅ exists, 🔨 to build (with the milestone that needs it).

| Level | What | Reference | Where | Game needed | CI | Time |
|---|---|---|---|---|---|---|
| 0 | static checks of the pipeline | `manifest/`, `analysis/`, decoders | `tests/lifter/static` | no (CI) / yes (local) | yes | seconds |
| 1 | one instruction | Unicorn; the real CPU for x87/SSE | `tests/lifter` | no | yes | < 1 min |
| 2 | one function | the original under Unicorn | `tests/emu` | yes | no | minutes |
| 3 | functions substituted into the game under Wine | the oracle's baselines | `tests/oracle` (hook) | yes | no | minutes, early stop |
| 4 | the native build, whole scenarios | the oracle's baselines, the replay gates | `tests/oracle` (`--target recomp`) | yes | no | per milestone |

## Level 0 — static checks (M1)

No execution. Fail the build when one fails.

✅ On the exe (2026-10-25, `tests/lifter/static/level0.py`, ~30 s, ~1 min
with `--determinism`; local, it needs the game): importer (32 modules:
size, MD5 original and patched, base, relocations, timestamp, sections);
catalog (2 932 verified functions, no overlap, the 607 seeds are starts, every start
is an instruction start); 5 951 direct calls (5 189 with the 2 509-function catalog), every target catalogued;
decoder consensus of pcrecomp (capstone) with Ghidra (161 020 common
addresses) and GNU objdump (169 305): no length difference once capstone's
split of `fwait` + `fnstcw` (Ghidra and objdump fuse them, 17 and 20
cases) is recognised, mnemonic differences only aliases (`je`/`jz`…);
two lifts byte-identical. Not covered yet: every byte classified (code,
data, padding), jump-table bounds, the DLLs, warnings of the generated C
(compiled with `-w` so far). It found a real bug at once: the catalog mixed
pcrecomp's exclusive function ends with Ghidra's inclusive ones (743
"overlaps"); ends are now last bytes.

✅ On the DLLs (2026-10-26, `level0.py --module <dll>`, `--all-modules`
for the exe and the 31 catalogued DLLs, ~25 min with the Ghidra decodes
made once): 32 modules pass. Checks 2 to 4 per module; a get-EIP (`call`
to the next instruction, a `pop`, sr2-patcher's `.sr2` code) is not
counted as a call (ReplayGallery: 2). No length difference with Ghidra
or objdump in any DLL; `pushal`/`pushad` added to the aliases. Found on
the way: objdump prints a DLL's 8-digit addresses unindented, which the
parser skipped (0 common addresses with objdump on MGAudio).

- **Importer**: hashes, sections, relocations and imports of every module
  equal `manifest/builds.toml` and `analysis/modules.toml`.
- **Coverage of the disassembly**: every byte of every executable section
  is classified (code, data, padding); every seed of `analysis/` is an
  instruction start; functions do not overlap; every direct call targets a
  known function; every jump table has proven bounds.
- **Decoder consensus**: the lifter's decoder, capstone and Ghidra agree on
  the length and mnemonic of every instruction of the code found. A
  disagreement is usually data taken for code (e.g. the `fisttp` hits of
  the exe, docs/game/x87.md).
- **Determinism**: two runs of the lifter on the same input give
  byte-identical output.
- **The output compiles** without warnings with gcc and clang.

## Level 1 — one instruction, many states ✅ (2026-10-24: `study/tools/forms_difftest.py`, the 267 forms of the exe, pcrecomp's lifter against Unicorn and against the real CPU, `study/tools/cpu_runner.py`)

The bulk of the small tests, generated, not written by hand.

1. The **instruction forms actually used** by the target (mnemonic,
   operand kinds, sizes) are listed from the code found (a few hundred).
2. For each form a generator produces random states (registers, flags,
   memory) and the edge values: 0, −1, `0x80000000`, carry in and out,
   shift counts 0, 1, 31, 32, division overflow, NaN, ±0, denormals,
   infinities.
3. The instruction runs on the **reference** and in the lifter's C; all
   registers, the defined flags (a per-instruction mask for undefined ones)
   and the memory writes must be equal.

References: **Unicorn** for integer instructions; **the real CPU** for x87
and SSE (Unicorn does not reproduce the microcode of transcendentals, nor
the vendor's estimate tables): a small native 32-bit runner (i686 under
Wine, or `-m32`) executes the instruction and returns the state.

Cases to cover explicitly: `ah`/`al` aliasing; `push esp`, `pop [esp]`;
`rep movs`/`stos` with DF set; `bsf`/`bsr` on 0; `idiv` overflow (#DE);
`fs:[0]` (MSVC's SEH chain); x87 stack (`TOP`, tag word, `fxch`),
`fnstsw`/`sahf` comparisons, `fistp` under each rounding mode (`_ftol`),
precision 53 and 24 bits; 80-bit loads and stores.

**Synthetic corpus** (CI cannot use game code, rules.md #8, #9): small
programs of ours in assembler (nasm) imitating MSVC 6 idioms — `switch`
jump tables, SEH prologues, `_ftol`, `_chkstk`, `thiscall` and vtables, x87
loops. The lifter translates them, they run, results are compared: an
end-to-end test of the lifter with no byte of the game. To be committed
under tests/lifter/corpus/ (not written yet).

Free checks on the generated C at this level: compile at `-O0` and `-O2`,
with gcc and clang, results must be identical (a difference is undefined
behaviour in the output); run the tests under UBSan.

## Level 2 — one function, differential ✅ (built 2026-10-26)

✅ `tests/emu/` (README there). Inputs: the hook's `capture <name> <addr>
<N>` (trace format v8) takes the CONTEXT at the function's first
instruction, every readable page of the process (deduplicated by content:
9 captures of probe, 54 MB) and the modules. The original runs under
Unicorn from it: contiguous pages mapped as one region (one mapping per
page took over 5 min), fs: through a GDT with the TEB as a segment base
(Unicorn ignores FS_BASE in 32-bit mode), x87/SSE loaded by an `fxrstor`
stub (its register writes do not take), a flat data segment for ss/ds/es,
the SSE estimates computed by the host CPU (as in the game); a fetch
outside the game's modules ends it ("not pure"). The lifted function runs
natively on Linux x86-64 (`l2host`: the exe's whole lift, 4 116
functions, compiles in 13 s; the guest's 4 GB reserved, pcrecomp's
`g_mem_base`). Compared: registers, x87 depth, bytes changed except the
dead stack below the final esp (callees' frames: real return addresses
against RECOMP_RETADDR). First result (probe): the RNG `0x46b5f0`, the
rsqrt helper `0x46b770` and `0x449db0` (1 639 instructions, 12 callees),
3 captures each: 9/9 equal, under 2 s; with `L2_FAULT=1` 9/9 differ.
Not covered: functions that call the system (stopped "not pure"), DLL
functions (the host links the exe's lift), captures before the hook
(miscdll).
✅ At scale (2026-10-26): `capture @<file>` makes each listed function a
one-shot site whose first entry is captured; maps are deltas on the
previous capture (`order.txt`). probe with the 2 965 verified exe
functions: 711 captured in 29 s (112 MB); `l2.py check` in parallel, 47 s:
484 pass (11 with the known `fnstsw ax` residue: eax's low 16 bits only,
after an fnstsw in the call tree, patches/modification_pc_recomp.md),
200 not pure (they call DirectDraw, kernel32, user32…), 27 stop in the
lifted host at a game DLL's code (the host links only the exe's lift).
✅ Every module (2026-10-26): each lift is a shared object
(`build/emu/mods/<module>.so`: the lift and `l2mod.c`, every symbol hidden
but its init and lookup, BASE_<module> set from the capture's modules);
the host routes calls between modules. probe, 711 functions: **511 pass
(11 with the fnstsw residue), 0 fail, 200 not pure**, 47 s; with
`L2_FAULT=1`: 0 pass, 511 fail. The fnstsw rule is narrow: only eax, the
lifted low 16 bits hold nothing but C0/C2/C3 and those equal the
original's (a first, wider rule let an injected eax + 1 pass in 118
functions). The race code (2026-10-26, every verified exe function
captured at its first entry): SALU 897 captured, 645 pass, 252 not pure;
menus 205, 109, 96; arcade (recorded) 1 269, 888, 381; champ10_1
(recorded) 1 327, 910, 417; **0 fail anywhere**; checks 12 to 182 s.
1029 distinct exe functions pass level 2.
✅ DLL functions as targets (2026-10-26): a `capture @` list may hold
`<Module.dll> 0x<preferred address>` lines (the substitution lists'
format); the hook arms them where the module is loaded (preferred base
read from the file), at every load until captured, and forgets them
when the module is freed. One capture at a time (a lock: DLL functions
run on other threads too, and two concurrent captures mixed their maps:
15 false failures and 4 unreadable captures before the lock). probe
with every verified function of every module at least 5 bytes long (11 672 listed; the counts: HANDOFF.md): 716 exe
and 1 087 DLL functions captured; **960 pass, 0 fail, 843 not pure**;
`L2_FAULT=1`: 960 fail. A function's verdict goes to its module's
report (generated/report/<module>/level2.txt).
✅ Every module over the races (2026-10-26, the same 11 672-line list):
SALU 2 179 captured, **1 193 pass**, 986 not pure; menus 1 736, 823, 913;
arcade 2 833, 1 551, 1 282; champ10_1 3 489, 1 947, 1 542 (to the end
once two hook bugs were fixed: a page freed by another thread during a
capture faulted the copy, and the exit path then hung on the capture
locks); **0 fail and 0 broken captures anywhere**; `L2_FAULT=1` on SALU:
0 pass, 1 193 fail. Distinct functions passing, over all scenarios:
**1 038 of the exe, 1 211 of 20 DLLs** (Champagn 172, MSelect 160, Record
114, ReplayGallery 91, Options 81, MainMode 77, Title 64, MGInput 62 …
SR2_MSG 3).
Ambiguity kept: SR2_MSG.dll sits at 0x10000000, inside the
other DLLs' preferred range; a pointer into it from such a DLL would be
taken for the DLL's own (as in the in-game bridge). Two tool bugs found on the way and fixed: the Unicorn run stopped at
the first pass through the return address (a virtual method, 0x417bd0,
comes back through the same call site from deeper: the stop now needs
esp popped too); the page cache was keyed by address across captures.

Design notes kept from the plan:

- One game function at a time: the original under Unicorn and the lifted
  function, from the same memory and registers. Compared: return
  registers, memory writes, and the sequence of outgoing calls (target and
  arguments; callees are stubs that record).
- **Inputs come from real runs**: a hook directive `capture <addr> <N>`
  records registers and memory at the first N calls of a function during
  probe, SALU or a demo. Pages are stored by content hash, so two captures
  cost only the pages that changed. Captures are game data: they stay in
  `generated/`, never committed.
- The result is a list: functions passing, failing, not yet captured. It
  measures M2's progress.

## Level 3 — substitution into the game under Wine 🔨 (M1: one function; M2: all)

The central test of M1 and M2.

- Lifted functions are compiled for i686 and injected into the running
  game by the hook (a jump at the original entry to the recompiled code).
  Probe, SALU or a demo runs in lockstep; the trace is compared with
  `tests/oracle/expected/`.
  ✅ Built 2026-10-25: `substitute <addr>` (hook, format v6),
  `tests/oracle/sub/` (extract.py: the bodies and their direct-call
  closure from pcrecomp's lift; sub_rt.c: the bridge — registers into
  pcrecomp's g_*, a private stack, the x87 stack through fnsave/frstor and
  80-bit ↔ double, xmm0-7 and MXCSR), `tests/oracle/subst.py` (runs, checks
  against the baseline, `--fault` must fail, `--estimate host`). The
  80-bit ↔ double conversions checked natively on 4 million values. First
  results in docs/game/x87.md § SSE estimates under substitution: the 7
  M1 functions equal on probe, alone and together, and on SALU.
  ✅ Lifted → real (2026-10-25): only the requested functions are lifted;
  each direct callee is a stub that runs the real one, calls through a
  pointer go to a lifted body or to real code (imports included), and the
  real code may call a substituted function again (reentrant: FSAVE image
  per entry on the private stack, the private stack's top moved below an
  entry that went out). pcrecomp's three hybrid rules followed (ebp
  loaded, reentrancy, edx kept). The bridge alone: `make -C tests/oracle/sub
  test` (bridge_test.exe under Wine, no game, seconds): a real caller with
  values on the x87 stack, a lifted function that calls real code, the
  stacks checked on both sides. `SR2SUB_FPUTRACE=<n>` logs the x87 stack
  at the entry, around each call out and at the exit of the first n entries
  (`sub_fpu.txt`). probe: `0x449db0` (12 real callees) and
  `0x44d160` (6) and `0x4063b0` (10) 1 460 calls each, `0x479e10` (2)
  551 calls: all equal.
  ✅ The whole exe (M2a, 2026-10-26): every verified function substituted
  at once (one DLL, the set given at run time), the hook's instruments
  kept real: probe, SALU (gate 1) and attract (12 demos, 1 005 M lifted
  entries) equal their baselines. 1 060 functions at level 3.
  ✅ Threads (M2b, 2026-10-26): MUSASHI is entered from other threads
  (COM, Wine). The bridge keeps one block per thread (registers, private
  stack, return chain, call sites, xmm and MXCSR) found through TLS read
  with fs:, and one lock held while lifted code runs, released around
  every call out; the three TLS slots are shared by every substitution
  DLL (the hook allocates them, `sr2sub_set_slots`), the blocks come from
  a pool allocated at init. bridge_test: a nested entry from another
  return address, four threads × 2 000 calls into one lifted function
  whose real callee yields, the hook's slot hand-over (module number 5).
  probe with the exe: equal; with the exe, the screen DLLs and MUSASHI
  (10 452 functions listed): the trace equal.
  ✅ Jumps out (PCR-14, 2026-10-26): an indirect jump from lifted code to
  an address with no lifted body keeps esp; the bridge writes its return
  point into the jumping function's return slot. bridge_test: from a
  function entered from real code and from lifted code.
  ✅ Every module (M2b, 2026-10-26, `traces/m2b_all3/`): the exe, the 13
  screen DLLs and the 11 MUSASHI DLLs substituted at once: probe (184 s),
  SALU (878 s, gate 1 met) and attract (2 645 s, 1 005 M lifted entries)
  equal their baselines; 18 modules ran lifted. Level 3 per module:
  1 282 DLL functions (`progress.py --all`).
  ✅ The 19 CAR demos (2026-10-28, `traces/m2_car/`): every module
  substituted, all 19 equal their baselines (491–1 895 s each, 8 slots);
  level 3 of the exe 1 140 functions.
- **Early stop** ✅ (2026-10-25): `baseline.py write` also writes
  `expected/<scenario>.steps`, 32 bits of the hash of every step's masked
  trace line; `run.py --early-stop` follows `trace.txt` while the game runs
  and ends the run at the first differing step (`"end": "diverged at step
  N"`), and `baseline.py check` names that step exactly. Done in run.py,
  not the hook, so the oracle needs no re-qualification for it. Checked:
  probe with exact `rsqrt` stops at step 1854 after 16.5 s (a full probe
  run ~80 s); a correct substitution runs to `quit`. subst.py uses it by
  default (`--full` to go on).
- **Automatic bisection** ✅ (2026-10-25, `tests/oracle/bisect.py`): the
  set, then both halves at once on the slots, each failing half again,
  down to single functions; every culprit is found, and a set failing
  while both halves pass is reported as an interaction. Checked on a known
  answer: the 7 M1 functions with exact SSE values on probe → culprits
  `0x46b5a0` and `0x46b770`, 11 runs, 5 min.
- **Shadow execution** (after bisection works): at each call the hook runs
  the original, records its effects, restores the state, runs the
  recompiled function and compares. The faulty function is found at its
  first differing call. Needs write tracking (page protection).

## Level 4 — the native build 🔨 (M3 onwards)

- Same scenarios, same trace format, `run.py --target recomp`, then
  `compare.py`.
- The replay gates (rules.md #25): `tests/oracle/gate_salu.py`, the SALU
  state trace, the 31 `.REP` demos (also a coverage suite).
- Screenshots compared by RMSE with a stated tolerance (rules.md #23).
- **No unknown indirect target** over the whole suite: every fallback hit
  is listed and becomes a seed (rules.md, indirect calls).
- The recompiled build is deterministic: two runs identical.
- **Portable mode** (design D10, 2026-10-26) is judged by its own
  criteria, measured by `tests/oracle/replay_metrics.py`: first diverging
  step, position and speed gaps over time, replay completed or not,
  sector and lap time gaps against the header ("close", not bit-exact).
  Parity mode is judged bit for bit, on the reference machine.

## Rules common to all levels

- **Compare values, never pointers.** Heap addresses differ between two
  oracle runs and between oracle and recomp (HANDOFF findings; questions
  #11, #13). The noise map masks the bytes that cannot match (pointers,
  hook- and run-dependent values) in every compared region
  (`tests/oracle/noise/`, oracle.md § Noise map); a new scenario includes it,
  and a new region is checked with `noise.py` before it is compared.
- **First divergence first** (rules.md #24): every level reports the
  first failing case, not a count.
- **Speed budget**: levels 0 and 1 under a minute together; level 2 a few
  minutes; level 3 a few minutes per run thanks to the early stop; level 4
  at milestones.
- **CI** runs levels 0 and 1 only (rules.md #27); the others need the game
  and run locally.
- A test that has never failed has not been shown to test anything: each
  new check is first seen failing on a deliberate fault (as
  `gate_salu.py` on a 1 ms change).

## Tooling around the levels 🔨 (before M1, see docs/prior-art.md)

- **Progress report** ✅ (2026-10-25, `tests/report/progress.py`; per
  module since 2026-10-26, `--module <name>`, `--all`): for every function
  of `analysis/<module>/functions.txt`, the highest level it passes,
  written to `generated/report/[<module>/]progress.json`; the committed base
  `tests/report/base/<module>.json` (addresses and levels only) and a diff
  against it; exit 1 when a function goes down. Level 0 here = catalogued
  with a proof, lifted, its file compiles; level 1 = every instruction form
  it uses matches the CPU (`forms_difftest.py --reference cpu`), the six
  explained differences listed per function under `known`. Level 1 tests
  one synthetic instance of each form, not each instruction of the
  function. Levels 2 to 4 are read from `generated/report/level<N>.txt`,
  written by their tools once they exist. Base: the verified
  functions at level 1, and since 2026-10-25 level 3 for those that ran
  lifted in a substituted run equal to its baseline (sr2sub.dll's
  `lifted_hits.txt`, collected by `subst.py`): 930 of 2 959 after probe and
  SALU with every function substituted. A level with no tool yet (2) is
  not required to count a higher one.
- **Noise map** ✅ (2026-10-25, `tests/oracle/noise.py`, oracle.md § Noise
  map): the fields that differ between oracle runs, with the hook's
  activity or with the heap moved, found from dumps and masked in every
  comparison (questions #11, #13).
- **Separate checkers** for vtables, jump tables, global data layout and
  indirect targets seen at run time (level 0), each with its own report.
- **Ghidra round trip**: `analysis/*/symbols.toml` loaded into the Ghidra
  projects, so the study sees names, not `FUN_` labels.
- **Library tagging**: the statically linked MSVC CRT (FunctionID names
  such as `__ftol`) tagged once in `analysis/`, across the exe and every
  screen DLL.
- **Cold rebuild check**: setup → game → generate → build from scratch,
  hashes of the generated output and test results in one report.
- **Seed harvesting at run time**: return addresses found on the stack
  by the hook (FP sites already do it, docs/game/x87.md) that fall in code
  Ghidra did not make a function are executed code it missed: seed
  candidates for `analysis/`, with the run as proof. First measured
  2026-10-24: 6 of 14 caller addresses seen in probe were outside any
  Ghidra function.
- **Function card** (`study/tools/card.py`, ✅): the static answers of
  docs/testing/before-you-start.md in one call.

## Order of construction (plan validated 2026-10-24)

pcrecomp (design D9) provides the lifter and its Unicorn differential
tests, so the levels are built around it rather than around a lifter of
ours.

1. **M0b**: level 0 (catalog pcrecomp ∪ Ghidra ∪ run-time callers, each
   entry with its proof; coverage, determinism, decoder consensus);
   level 1 = pcrecomp's `difftest` on every instruction form of the exe,
   plus x87/SSE forms against the real CPU (native runner); the tooling
   above (progress report, noise map, demos as scenarios, DirectDraw /
   Direct3D call recorder).
2. **M1**: level 3 for one function (`substitute`, early stop), then for
   subtrees, with bisection. Level 2 (Unicorn per function) stays for pure
   functions whose context is easy to capture; in-game substitution is the
   main function-level test.
3. **M2**: level 3 at the scale of the whole exe (native32 host under
   Wine), then of each DLL; shadow execution if bisection is too slow.
4. **M3+**: level 4, reusing the scenarios, baselines, gates and the
   recorder's corpus for `src/dx6`.
