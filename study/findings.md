# Findings, including the wrong ones

What the sessions found, kept with the wrong turns and why they were
wrong (rules.md #15). Moved here from HANDOFF.md on 2026-10-26, unchanged,
so that HANDOFF.md stays a short statement of the present; HANDOFF.md
keeps the current session's findings and the list of what not to
re-propose. Session detail: `study/log/`. Knowledge proven by these
findings lives in `docs/game/` and `docs/testing/`; this page is their
history.

**Oracle and state**
- **The game's state depends on the CPU** (2026-10-25): the `rsqrtps`
  estimate feeds the physics. Everything (oracle, baselines, gates, M1
  substitutions) ran on one PC, Intel Core i7-1355U (13th gen, GenuineIntel, family 6 model 186 stepping 3); results hold for it only.
  To be retested on other platforms at the end (M6, docs/issues.md).
- Frame pacing changes the RNG (shared with per-frame particles); car
  physics does not depend on pacing (1x vs 4x). Hence lockstep for every
  comparison (D6).
- Only calls of `0x470fd0` from the frame gate are steps (counting every
  call gave 3 per race step).
- Heap addresses differ between runs, even between two oracle runs with
  the same hook; `car+0x6f8` follows the hook's activity (probably stack
  garbage). Compare values, never pointers.
- Noise map (2026-10-25): moving the heap needs four ways — the exe's
  malloc (a 40-byte block alone does not move the small-block heap), the
  process heap, VirtualAlloc, and a large environment (the only one that
  moves what is allocated before step 1, the car table's pointers among
  them). Some `.data` dwords (`0x4d6e18`, `0x505084`, `0x50b114`…) differ
  between some pairs of runs only: the map is the union of all analysed
  runs. Masked, the state trace is equal in all seven variants on probe
  and SALU.
- Seeds (2026-10-25): pcrecomp's lifter (`translator.py`) took no seeds,
  only its disassembler did; PCR-7 adds `--seed-functions`. The 607
  exception entry points were aliases in pcrecomp and 383 of them functions
  in Ghidra; seeded, all are starts in both and nothing else is lost.
  Ghidra names their funclets `Unwind@…`: not FunctionID library names.
- The game has no RTTI (pcrecomp's `rtti.py`: one class): the vtable
  proof rests on stored table addresses and runs of function starts only.
- The 31 DLLs all prefer `0x10000000`; Wine puts them elsewhere, at bases
  that depend on what is loaded (SegaLogo `0x02d90000`, later `0x02df0000`):
  D12.
- The attract mode plays the 6 ADV demo pairs in turn, one every 5 235
  steps (docs/game/replays.md); the 19 CAR demos are not played by it (#17).
- ddrec, first version: calling the real stdcall methods through a
  variadic (cdecl) pointer popped their arguments twice and crashed the
  game at the first IDirectDraw4 call; the oracle's baseline check caught
  it at once. Fixed-arity calls since.
- A queue that waits with `pgrep -f <pattern>` matches its own shell and
  waits forever; `pkill -f` the same way kills the shell. Use
  `run.py --stop`, and let run.py's slots queue the runs.
- Parallel runs (2026-10-25): a slot = a mirror of the game (one symbolic
  link per file, mutable files and hook copied) + a copy of the Wine prefix
  (~1 s). The game's and the prefix's paths change, the environment's size
  with them: the masked traces did not move (13 probe runs, 3 SALU runs,
  all equal to the baselines). Probe: 63 s alone, 4 at once 112 s, 6 at
  once 153 s on this PC (12 threads); `LP_NUM_THREADS=3` gained nothing.
  Slots are counted with one digit so every slot's path has the same
  length.
- ddrec: forgetting a released surface was not enough to make two records
  equal (they diverged at step 1630): Wine's `IDirect3DTexture2` shares its
  surface's count and dies with it, so its address was reused by another
  texture. QueryInterface results now form a group forgotten as one; two
  records identical (345 111 lines).
- VS Code's `package.json` search runs `rg --follow --no-ignore` on the
  workspace: it followed the Wine prefix's `dosdevices/z: -> /` through the
  whole disk (10 cores for 10+ minutes, and every timing wrong).
  `search.followSymlinks` is off in `.vscode/settings.json`.
- `.vscode/settings.json` held absolute paths (`git.ignoredRepositories`
  needs them): replaced by a sub-folder scan that skips `extern/`
  (setup.py and download_patch.py write it; rules.md #6).
- M1 bridge: the lifted code writes the game's stack below its esp
  through g_esp, so the C side runs on a private stack. `fnsave` resets
  the control word to 64-bit precision: the bridge loads the game's 53-bit
  word back before running lifted code. The 80-bit ↔ double conversions
  are by the bits (no FP instruction while the game's state is in
  transit), checked natively on 4 million values. A rebuild of the hook
  during a run used to change that run's recorded `hook_md5` (read from
  build/ at the end): now read from the slot's copy.
- M2a, the whole exe substituted (2026-10-25): one DLL of every verified
  function, each a switch (lifted when installed, else real), the set
  given at run time (`substitute @file`), so the set is the only dial.
  What broke, in order: (1) the frame gate lifted → no step counted (the
  hook knows a step by return addresses in the gate): the hook's
  instruments stay real; (2) pcrecomp copied a tail-jumped function into
  its caller, so frames ran past the frame counter's int3: PCR-9 (tail
  jumps to verified starts are calls); (3) PCR-9 with every pcrecomp
  start: a "start" in the middle of a function ran real with a frame at
  esp → `ret` to the dummy `0xDEAD0000`; (4) 68 catalog functions proven
  only by execution were jump targets inside functions (`0x444468`): the
  game jumped into the patched entry and crashed. Found with the DLL's
  crash trails (`sub_crash.txt`: last calls out, last entries in, stack).
  The lift depends on the catalog (tail-call starts): rerun
  `pcrecomp_eval.py` after `catalog.py`.
- Demo 4 of attract (SNWSS3): the divergence at step 22609 was **not**
  the lift. One environment variable more, with no substitution at all,
  gives it too (`traces/envsize/`): the demo reads memory that follows
  the heap layout (docs/issues.md; question #18). Wrong turns on the way:
  "0x455640 is the culprit" (substituted alone it diverged because
  subst.py adds SR2SUB_* variables); "the bridge corrupts st1" (st1 was an
  empty register: the fp probe reads registers whatever their tag);
  "the probe perturbs the run" (it did not, same-length paths). Fixed:
  run.py gives the game the same environment in every run.
- Level 3 counted (2026-10-25): 930 of the 2 959 verified functions ran
  lifted in probe or SALU with every function substituted, baselines met
  (`tests/report/progress.py`; level 2 not required).
- Candidate lists moved to `study/candidates/<module>.txt` (exe.txt and one
  per catalogued DLL).
- PCR-14 (2026-10-26): an indirect jump from lifted code to real code is
  not a call. sr2-patcher's `.sr2` code in MGameD3D pushes esi and jumps
  back into the function it patched (`jmp edx`); the bridge ran it as a
  call, the real code popped the bridge's return address and returned to
  0xDEAD0000. Each lifted function now records its return slot, the
  bridge writes its return point there and jumps with esp unchanged
  (bridge_test covers it). Found when the vtable proof added MGameD3D
  `0x10004410` and its callee. setup.py's patch check was wrong for
  overlapping patches (0007, 0009 reported missing): the series is now
  checked as a whole. With it, the extended catalogs (11 672 functions):
  probe, SALU (gate 1 24/24) and attract EQUAL (`traces/m2b_ext`).
- **Guards against heap noise** (2026-10-26, owner's priority: tests
  must stay reliable): run.py refuses a scenario comparing heap-dependent
  memory without the noise masks (`--no-masks` on purpose, noise.py);
  run.json records `env_layout` and `masked`; compare.py warns first
  when environments differ or masks are missing; baselines keep
  `env_sha256`; subst.py fails a run whose environment is not the
  baseline's. All scenarios have the masks (study and x87 included). Cause
  of two false divergences at step 2755: a test scenario without masks
  (6 heap pointers in the car; physics bit for bit equal). Patching the
  game to fix the heap: set aside (oracle.md § Guards).
- **Recording a player** (2026-10-26): `run.py --record NAME` shows the
  game in a 640x480 Wine desktop, samples the keyboard once per step,
  paces at 60 steps/s and writes a scenario that replays the run (checked
  on a scripted race: same keys, replay identical). The owner will record
  an arcade race and a 10-year championship. Keys (owner): arrows steer,
  X accelerate (measured), C brake, UP/DOWN gears, V view.
- **Level 2 for DLL functions** (2026-10-26): `capture @` lists take
  `<Module.dll> 0x<addr>` lines, armed at each load. probe, every
  module: 1 803 captured, 960 pass, 0 fail, 843 not pure (fault: 960
  fail). Two hook bugs found by it: a module announced twice was armed
  twice (its byte became the int3: the game hung); concurrent captures
  from other threads mixed their maps (now one at a time).
- **Level 2 on the races** (2026-10-26): captures of every verified exe
  function on SALU, menus, arcade, champ10_1: 0 fail; 1029 distinct exe
  functions pass (SALU 645, arcade 888, champ10_1 910 per run).
- **Level 2 at scale** (2026-10-26): `capture @<list>` + delta maps;
  probe with every verified exe function: 711 captured (29 s, 112 MB),
  checked in 47 s: 484 pass (11 with the documented fnstsw residue), 200
  not pure, 27 reach game DLL code (the host was exe-only). With every
  module's lift as a .so in the host: **511 pass, 0 fail, 200 not pure**;
  the deliberate fault fails all 511 (a first fnstsw rule, too wide, let
  it pass in 118: narrowed to C0/C2/C3). Wrong
  turns, all in the tool: per-page Unicorn mappings (5 min), FS_BASE and
  x87 register writes ignored by Unicorn, a page cache keyed by address
  across captures, a "known SSE" category that hid an injected fault, a
  stop at the first pass through the return address (0x417bd0).
- **Level 2 built** (2026-10-26, owner: missing tools are built, after a
  search for existing ones; none per function found, pcrecomp's difftest
  is per instruction): `capture` directive (trace format v8), the
  original under Unicorn (GDT for fs:, fxrstor for x87/SSE, host-CPU
  estimates, pages mapped as regions), the lifted exe natively on Linux
  x86-64 (`tests/emu/l2host.c`, a first piece of M3), compared. probe: 3
  functions, 9 captures, all equal; the deliberate fault caught. Hook
  changed again (capture): the requalification waits for it to settle
  (probe, SALU, menus baselines written with the record-mode hook, not
  committed; attract, arcade, champ10_1 to write).
- Second recording (2026-10-26): `scenarios/champ10_1.txt`, the owner's
  10-year championship (24 374 steps, 1 601 key changes): 4 races,
  CHAMPAGN.DLL (podium), record.dll, ReplayGallery, EXIT. Replays running.
- Modules no scenario executes (2026-10-26, read): miscdll (start-up CPU
  check, before the hook: level 2 instead), spcArcdll (Debug build,
  never loaded), SR2.dll (launcher page), MEvent (created by no code),
  MStream (MGSound's streamed sound only, no audio in the oracle: #19).
- First recording (2026-10-26): `scenarios/arcade.txt`, the owner's arcade
  race (16 417 steps, 854 key changes, menus → race → EXIT; PASSWORD.dll
  loads at EXIT). Two headless replays identical (trace, 875 events). The
  recorded run itself: car0 equal to the replay; car1..3 and cartab
  differ from the race start (its environment differs: pointers or not,
  not measured yet). The env hash now leaves out the slot number (two
  equal replays in slots 0 and 1 were flagged "environment differs").
  Baselines to rewrite: the hook changed (record mode), requalification
  running.
- Saves: `games/Replays/SR2_SAVE_ALL.DAT`, full unlock from the owner
  (study/test-saves.md); with the install's save the CAR PROFILES
  carousel has 7 cars.
- New scenario `menus` (2026-10-26): RECORDS, OPTIONS, CAR SETTINGS and
  back; baseline from two identical runs; with every module substituted
  EQUAL (record.dll, Options.dll, mselect.dll lifted for the first time).
- Question #17 answered for COROLLA (2026-10-26): CAR PROFILES
  (mselect.dll) plays `BINDATA/CAR/<car>.REP`; the demo ends by itself.
  Static reading had found no `.rep` name for them: the measurement did.
- **M2b: every module substituted, every scenario equal** (2026-10-26,
  `traces/m2b_all3`): the exe, the 13 screen DLLs and the 11 MUSASHI DLLs
  (10 452 functions listed): probe 184 s, SALU 878 s (gate 1 24/24),
  attract 2 645 s (1 005 M lifted entries), all EQUAL; 18 modules ran
  lifted. Level 3 per module (subst.py, `progress.py --all`, bases per
  module committed): 1 282 DLL functions, 1 066 exe functions.
- M2b static checks for the DLLs (2026-10-26): `level0.py --all-modules`
  (32 modules pass), `vtables.py --module` (the COM servers' interfaces:
  MGameD3D 272 → 403 verified), the 7 message DLLs catalogued (one code,
  only SR2_MSG loaded, at start-up). crt_tag.py had never read MUSASHI
  (modules.toml's `MUSASHI\X.dll` missed on Linux): 173 exception-table
  seeds now. 11 735 verified functions in the 32 modules.
- M2b thread-safe bridge (2026-10-26, study/log/2026-10-26.md): a block
  per thread found through TLS read with fs:, one lock released around
  calls out, three TLS slots shared by every substitution DLL (allocated
  by the hook: one set per DLL would pass the TEB's 64 with 25 DLLs),
  blocks from a pool allocated at init. The game found three bugs that
  bridge_test then got a case for: the return target of a nested entry
  was overwritten (bridge_test's nested case used one return address);
  per-thread blocks allocated mid-run; the TLS count. MUSASHI's crash in
  MGAudio was sr2-patcher's get-EIP (`.sr2` code): MUSASHI had been lifted
  before PCR-13's get-EIP, every DLL relifted; catalog.py took the
  get-EIP target for a function (`called`), now a candidate "get-eip".
  Wrong turn: probe with the exe diverged at step 1854 and I blamed the
  mid-run allocation; the cause was subst.py's default `--estimate
  exact` (not parity, known since M1), bisect.py's was host. Both default
  to host now. probe with the exe: EQUAL; with every module: the trace
  equal, the events differed only by the hook's obsolete "second thread"
  error, now information.
- M2b MUSASHI (2026-10-26): catalogued and lifted; the hook sees every
  module load (LdrRegisterDllNotification). Substituting them crashes:
  COM and Wine call them from other threads, and the bridge is
  single-threaded (one private stack, global registers). Next: a
  thread-safe bridge (study/wip.md). SALU with the screen DLLs crashed
  at step 1324: sr2-patcher's position-independent code in ReplayGallery
  (get-EIP) was lifted as an ordinary call; fixed in PCR-13, equal now.
- M2b screen DLLs (2026-10-26): the 13 screen DLLs catalogued
  (`catalog.py --module`) and lifted; probe with the exe and all of them
  substituted (8 072 functions listed by `tests/oracle/make_list.py
  --screen`): equal, 4 screen modules ran lifted.
- M2b: the first DLL functions run lifted (2026-10-26): VendorLogo's 4
  exports, the module loaded at 0x03090000 by the game, probe equal, the
  deliberate fault caught. One substitution DLL per module, the hook
  hands it the base at the game's LoadLibraryA (study/wip.md).
- M2b started (2026-10-26, study/wip.md): PCR-13 lifts a DLL with its
  relocated addresses relative to `BASE_<module>` (VendorLogo: 2 823 of
  them, no literal left). pcrecomp's translator swallows per-function
  errors into comments: tools/lifter/lift.py now fails on them.
- Cleanup pass (2026-10-26, after M2a): no dead code, no warning, unit and
  bridge tests pass.
- The fixed environment broke noise.py's `heapE` variant (it passed its
  padding through the shell's environment): `run.py --env` now, checked
  (672 data bytes move, as a heap move should).
- sr2sub.dll split (2026-10-26): `sub_rt.c` the bridge, `sub_diag.c` the
  diagnostics and censuses, written with CreateFile/WriteFile and
  VirtualAlloc only (no C heap while the game runs).
- The candidates are in sr2sub.dll too (2026-10-26), always on, never
  installed: a call from lifted code runs their lifted body (a call proves
  an entry). On probe none is called from lifted code: after the hook is
  installed, all exe code but the hook's instruments already runs lifted.
- Byte classification (M2a): .text 75.1 % verified functions, 20.7 %
  candidate functions (not substituted yet), 0.4 % unknown
  (`analysis/exe/byteclass.txt`).
- Jump tables (M2a, 2026-10-26): 135 in the exe, no target missing from
  the lifted switches (`analysis/exe/jumptables.txt`).
- Lifted-C hygiene (M2a, 2026-10-26): `-O0` equal on probe; UBSan found
  pcrecomp's `idiv` dividend built by a signed left shift (PCR-11), then
  nothing; SALU at `-O0` and under UBSan equal too. clang refused the lift
  (calls without prototypes across files, accepted by gcc): PCR-12. A sanitizer trap is an illegal instruction: the DLL's crash
  report covers it (before, the game's SEH unwound it into a later
  access violation elsewhere).
- Code integrity (M2a): the exe's code is not written at run time on probe
  and SALU (`tests/oracle/integrity.py`).
- Import census (M2a): lifted code calls 26 of the exe's 156 imports on
  probe + SALU (`analysis/exe/imports_used.txt`: files, memory, clock,
  messages, CoCreateInstance). A local git pre-commit hook refuses a
  commit without HANDOFF.md (`SKIP_HANDOFF=1` to bypass).
- The lift is made by `tools/lifter/lift.py` (2026-10-25 cleanup; it was
  inside a study tool). `make -C tests/unit` runs the unit test of
  `src/trace`, which had silently failed since format v6: nothing ran it.
- SSE estimates: exact values (pcrecomp's default) are not parity; with
  `--estimate host` (PCR-8) the rcp and rsqrt helpers equal the baselines.
- Function counts used to be quoted without saying what they count (2 509,
  2 834, 2 922, 3 442): docs/prior-art.md § What each function count
  counts.
- Function ends: pcrecomp's `end` is exclusive, Ghidra's inclusive; the
  catalog mixed them (743 apparent overlaps, found by level 0). Ends in
  `analysis/exe/functions.txt` are last bytes since 2026-10-25.
- pcrecomp decodes with capstone: a "consensus" pcrecomp/capstone checks
  nothing; level 0 compares with Ghidra and objdump instead.
- A run that ends on `timeout` (`run.json` `"end"`) is incomplete: two
  SALU runs of the noise map hit the 900 s timeout while the machine
  swapped (a VS Code Node service at 13 GB, killed by the OOM killer twice
  on 2026-10-25), and lacked their last dumps. `.vscode/settings.json` now
  keeps `extern/`, `games/`, `generated/`, traces and build away from the
  file watcher, search and Pylance.
- A scenario that declares `trace` lines replaces the default regions.
- Only runs with the same hook, exe and scenario hashes are comparable (an
  early probe run from a pre-lockstep hook looked like a regression).
- The oracle runs with audio off: the game takes its no-sound path.

**Target**
- `frametrace` patched the frame gate and read the clock once more per
  frame: removed. Exe patched vs `.bak`: 150 bytes + `.sr2` 0x7ee; only the
  exe hash changed (`450e5481…`). Removing it moved the heap (140 of 144
  differing `.data` dwords) and changed nothing measured in the game.

**Replays and times**
- All SALU times are measured by the simulation (car+0x7b0, copied to
  0x4fda28 at the finish by 0x41e611). A first static look suggested a copy
  from the file: wrong. The HUD lap timer 0x5b227c is not a lap time.

**Floating point (docs/game/x87.md)**
- Wine: control word 0x027F (53-bit, nearest) on every thread and step.
- The physics is chaotic: 1 float ulp on one `fpatan`, or 24-bit
  precision, loses the SALU replay within ~20 s (drift 1 200 units, no lap).
- Ordinary C (`double`, libm) is bit-identical on the whole SALU replay.
- The hook cannot set XMM registers under Wine's wow64: the first
  "portable" result for the SSE estimates proved nothing (a ×1.5 changes
  nothing either). x87 writes and the control word do apply.
- The `rcp` helper's result is not used by the physics (10⁻³ error: no
  effect).

**Static analysis and tools**
- Ghidra 12.2 needs Java 25 and no longer installs Jython (setup.py adds
  its bundled extension).
- Ghidra misses executed code: 38 of 151 executed caller sites are in no
  Ghidra function; pcrecomp's catalog covers all 151.
- Most FP instructions of the screen DLLs are the statically linked MSVC
  CRT; the sweep also decodes data (14 `fisttp`, SSE3, in a P3 exe).
- pcrecomp lifts the whole exe in ~20 s, the C compiles with mingw; its
  host is MSVC-only.
- Stock BINDATA has 3 554 files (3 583 was a patched install); MainMode.dll
  is MODE SELECT, not the race.
- The exe's MSVC library is one block, `0x488100`–`0x4924c0` (7 %): the
  library never calls game code (only the CRT entry calls WinMain), so the
  call graph bounds it. The C++ exception funclets follow (`0x4924c0`–
  `0x4946ca`, 224 FuncInfo, 607 entry points reached only through the
  exception tables: `analysis/exe/seeds.txt`). The call-graph method fails
  on the screen DLLs (small, loosely connected game part); masked byte
  signatures of the exe's library functions work there: each screen DLL
  carries its own ~200 library functions, often half its code.
- pcrecomp's `classify` tools are specific to its first game; no MSVC 6
  FunctionID database exists for Ghidra.
- Code size: 2.2 MB of x86 in 32 modules, 589 KB in the exe; ~27 500 x87
  instructions; 12 572 indirect calls.

## Finished TODO items (until 2026-10-26)

Moved from TODO.md as they were when ticked; their results are dated
there and in study/log/.

### Phase 0 — close M0b (done 2026-10-25)

Done in M0b: function card; x87 study; pcrecomp evaluation, level 1 against
Unicorn and the CPU (7 pcrecomp patches); function catalog with proofs
(exception tables, vtables, direct calls, execution); CRT tagging; noise
map; progress report; level 0 on the exe; run.py and the hook hardened
(lock, `--stop`, stall detection, clean starts); runs in parallel slots;
the ddraw recorder deterministic (two records identical).

- [x] Collect the running results: `study/tools/cover.py` (67 of the 521
      candidates run: 23 in probe, 56 in SALU, 36 in attract → catalog
      2 989 verified, 454 candidates; then 2 921 / 522 once `ran` stopped
      counting as a proof alone), the attract-mode reference run.
- [x] The 12 ADV demos as one scenario with a baseline
      (`tests/oracle/scenarios/attract.txt`, two runs identical).
- [x] `tests/oracle/qualify.py`: the whole re-qualification (3× probe,
      3× SALU, gate 1, identical traces) and the baseline rewrite in one
      command; its runs in parallel.
- [x] Freeze the hook (format v5), re-qualify (passed 2026-10-25,
      baselines rewritten).
- [x] Commit, with the attract baseline.

### M1 — one lifted function inside the running game (done 2026-10-25)

- [x] Hook directive `substitute <addr>` (trace format v6): sr2sub.dll
      (`tests/oracle/sub`), registers, private stack, x87 stack and XMM
      handed over; `tests/oracle/subst.py` runs and checks it.
- [x] A checkpoint per step in the baselines (`expected/*.steps`) and an
      early stop at the first difference (`run.py --early-stop`).
- [x] First function: the RNG `0x46b5f0`; then the helpers `0x46b560`
      (atan2), `0x46b5a0` (rcp), `0x46b770` (rsqrt normalisation: question
      #15 answered, the CPU's estimate is needed: PCR-8), the rotations
      `0x4797b0`/`0x479850`/`0x4798f0`: each equal on probe, all seven
      together on probe and on SALU (gate 1 met, 341 525 calls).
- [x] Re-qualify the oracle with hook v6 (passed 2026-10-25, baselines
      rewritten).
- [x] Calls from lifted code into real code (our GCC bridge, pcrecomp's
      hybrid rules): unlifted callees, imports, calls through pointers;
      reentrant.
- [x] Automatic bisection over sets of substituted functions
      (`tests/oracle/bisect.py`).
- [x] D9 decided by the owner (2026-10-25): pcrecomp stays the lifter.

### M2a — the whole exe lifted, inside the original process (done 2026-10-26; open items moved to « Plus tard »)

- [x] Substitute every function of the exe (the exe stays at `0x400000`);
      level 3 of the progress report written by the runs. 2026-10-26:
      probe, SALU and attract equal with all 2 930 installed; 1 060
      functions at level 3.
- [x] **Jump tables with bounds** exported from pcrecomp →
      `analysis/exe/jumptables.txt`, with a level 0 check; **byte
      classification** of the code sections. Jump tables done 2026-10-26
      (`study/tools/jumptables.py`): 135 tables (258 lifted switches, the
      rest duplicates), every entry read from the exe is a case of the
      lifted switch (no gap); 34 sizes overestimated by the bound
      heuristic. Byte classification done (`study/tools/byteclass.py`,
      `analysis/exe/byteclass.txt`): .text is 75.1 % verified functions,
      20.7 % candidate functions (not substituted: the next thing to prove
      or drop; the largest, 0x407c20, 36 KB, pcrecomp only), 0.4 % jump
      tables, 3.4 % padding, 0.4 % unknown (43 ranges of 16+ bytes).
- [x] probe, SALU and the 12 ADV demos equal the oracle (2026-10-26,
      every verified exe function substituted).

### M2b — the DLLs lifted, inside the original process (closed 2026-10-26, the rest in « Plus tard »)

- [x] **D12**: a pcrecomp patch writing relocated addresses as
      `BASE_<module> + offset`; the hook fills `BASE_<module>` at load
      (PCR-13, with get-EIP).
- [x] The bridge thread-safe (MUSASHI is entered from COM's and Wine's
      threads), 2026-10-26.
- [x] **Catalog, vtables and level 0 for the 31 DLLs** (2026-10-26):
      `catalog.py --module` (proofs: both tools, exception tables,
      exports, direct calls, vtables; get-EIP targets left out),
      `vtables.py --module`, `level0.py --all-modules` (32 pass).
      Seeds from the DLLs' exception tables: only where crt_tag.py made
      them (ReplayGallery's 45).
- [x] Screen DLLs shortest first, then the MUSASHI servers; same gates.
      probe, SALU (gate 1) and attract with all of them: equal
      (2026-10-26), also with the extended catalogs (11 672 functions);
      menus equal too. Recorded by the owner: arcade, champ10_1
      (baselines written 2026-10-26).
- [x] Level 2 tool (2026-10-26, tests/emu/): `capture` / `capture @list`
      in the hook, the original under Unicorn, every module's lift
      natively on Linux x86-64, compared. probe: 511 of 711 exe functions
      pass, 0 fail, 200 not pure.
- [x] Level 2 over SALU, menus, arcade, champ10_1 (the race code): 0
      fail; 1029 distinct exe functions pass.
- [x] Level 2 for DLL functions as capture targets (2026-10-26): probe,
      1 803 functions (exe and DLLs), 960 pass, 0 fail.
- [x] Level 2 with every module's functions over SALU, menus, arcade,
      champ10_1 (2026-10-26): 0 fail; 1 038 exe and 1 211 DLL functions
      pass (champ10_1's capture stall was two hook bugs, fixed).
- [x] Requalification after the hook changes (2026-10-26, hook
      `db6ec895…`; arcade and champ10_1 baselines written).

## Finished TODO items: M3 (closed 2026-11-01)

Moved from TODO.md as they were. M3 is closed by the owner's decision of
2026-11-01: the small picture differences left (question #21's residue)
are accepted and go to the final polishing phase. The importer and
`src/runtime` items were superseded by D9 (win32hle, owner 2026-10-26):
win32hle maps the modules and hosts the guest; they were never built.

### M3 spike — native host to the title screen (done 2026-10-26: docs/m3-spike.md)

- [x] The lifted game natively to Title and beyond (win32hle, platform/linux,
      the src/dx6 facade); traces equal the oracle on probe, SALU (gate 1)
      and menus; arcade, championship and attract equal but for heap
      pointers (RNG identical every step).
- [x] Blockers and costs, SEH / C++ exceptions / threads / COM: docs/m3-spike.md.
- [x] design.md §7: M3 estimated at 5–8 weeks.
- [x] D9: win32hle kept for the Win32 base (owner, 2026-10-26).

### M3 — native boot (5–8 weeks, docs/m3-spike.md)

- [ ] The importer (`tools/importer`): maps every module at its fixed base
      (D12) into `generated/image/`.
- [ ] `src/runtime`: guest memory at the original addresses, the address →
      function table (fallback hits logged), SEH and C++ exceptions,
      threads. pcrecomp's `native32` host (MSVC-only) as reference or base.
- [ ] `src/win32`: the Win32 subset the import census measured; file loader.
- [ ] `src/dx6`: DirectDraw 4 and Direct3D 3 emulating the fixed-function
      pipeline with our own shaders on the OpenGL 2.1 / GLES 2.0 subset
      (D11), checked against the ddraw recorder's corpus. **Started
      2026-10-31** (study/wip.md): the game draws natively; its calls equal
      the oracle's (probe, menus); shots within 1 % RMSE but for MODE
      SELECT and the screens with 1:1 tiles (question #21), CAR SETTINGS,
      OPTIONS. Left: those (#21, CAR SETTINGS part of it), every
      scenario's shots. The shot comparison's deliberate fault: done
      (2026-10-31: all 7 probe shots fail with no texture).
- [ ] `platform/linux`: SDL3 + OpenGL; deterministic pictures with llvmpipe.
      2026-10-31: `gfx_gl.c` (a 640x480 FBO, one shader); win32hle unloads
      DLLs (PCR-19).
- [x] A build system for the lifted C and the runtime. 2026-11-01:
      `scripts/build.py [--platform linux|vita] [--relift]` lifts what is
      missing (tools/lifter/lift.py per module of analysis/) then makes the
      platform. From scratch (no generated/, no build/linux): 3 min 26 s
      with -j12, the 159 C files identical to the previous lift, probe's
      trace equal and its 7 shots identical.
- [ ] Title and menus natively, traces equal (traces done in the spike;
      the picture and the controls remain).
- [x] Keyboard **and gamepad** from SDL into the DirectInput facade (the
      game takes both, owner 2026-10-26): 2026-10-26, the virtual pad seen
      and polled by MGInput; the scenario's keys also posted as WM_KEYDOWN /
      WM_KEYUP natively, as the hook does. Left: a real pad's mapping
      checked in a race; the player's keys as messages (play mode).
- [x] The noise map for cars 1–3 and the car table, then new baselines:
      2026-10-27, 688 car + 1 834 data masks; natively all six scenarios
      match the oracle.

## Session findings moved from HANDOFF.md (2026-10-26 to 2026-10-31)

As HANDOFF.md had them; session detail in study/log/.

### Findings of this session (2026-10-31)

Detail: `study/log/2026-10-31.md`.
- **PS Vita, step 1: the guest's memory fits.** Natively the game reserves
  55.5 MB of guest memory between `0x400000` and `0x13590000`, 21 MB
  touched (SALU, smaps); the host process is 167 MB, mostly Mesa. pcrecomp
  PCR-20 gives win32hle a third memory model, a window of the host's heap
  (`RECOMP_GUEST_WINDOW`); with 128 MB on Linux probe and SALU equal their
  baselines, gate 1 met. `make GUEST=...` builds it; `SR2_RECOMP_BIN`
  makes run.py launch another native build. gdb cannot attach here
  (ptrace_scope 1): memory was read from `/proc/<pid>/smaps`.
- **PS Vita, step 2: no dlopen needed.** `make static` links the 31 DLL
  lifts into the executable (one relocatable object each, symbols local
  but `mod_init_<stem>` / `mod_lookup_<stem>`); with the window, probe,
  SALU and menus equal their baselines.
- **PS Vita, licence:** vitaGL and vitaShaRK are LGPL-3.0, SceShaccCgExt
  (vitaShaRK's dependency) GPL-3.0: rule 11 forbade linking them while D11
  named vitaGL. Owner's decision: an exception for the Vita binary only
  (GPL-3.0 when distributed; the repository stays MIT). Recorded in
  rules.md #11, D11, THIRD_PARTY.md.
- **PS Vita, step 3 started:** the renderer is shared (`platform/gl/`,
  hooks in `gl_host.h`; Linux pictures unchanged); the lift, `src/` and
  win32hle (with PCR-21) compile for ARM; `platform/vita/` builds
  `build/vita/sr2.vpk` (21 MB; text 35 MB, bss 30 MB). Not yet run on a
  console (no Vita3K here): the owner's test is next. First try on the
  console: the application returned at once with no log (main quit
  silently when `ux0:data/sr2` was missing); it now creates the folder
  and writes `sr2.log` first, naming what is missing. The owner's core
  dump of that run (read with a reader of ours: the notes MODULE_INFO,
  THREAD_INFO, THREAD_REG_INFO of the gzip'd ELF) stopped in vitaGL's
  « Splashscreen » thread inside SceGxm: the process quit (no exe) while
  vitaGL's start-up splash was still drawing. The exe is now checked
  before vitaGL starts. vita-parse-core was not run (an outside clone).
  With the game copied: the exe boots and loads DLLs on the console, then
  MGAudio's CoCreateInstance fails and the guest stack slips by a word
  (0xDEAD0000 leaks), varying between runs; with 1 MB thread stacks it
  hung there instead (CPU busy). **Cause: every `__thread` was shared by
  all threads.** VitaSDK's libgcc emulates TLS and goes per-thread only
  when `__gthread_active_p()` sees `pthread_cancel`, a weak reference that
  extracts nothing from libpthread.a; the ELF had `w pthread_cancel` = 0,
  so win32hle's machine-lock state was one for all threads and MGAudio's
  threads ran lifted code at the same time as the main one. Fixed:
  `-Wl,--undefined=pthread_cancel`; main.c checks `__thread` per thread
  at start. The 1 MB stacks (PCR-21) are kept. After the fix MGAudio's
  CoCreateInstance succeeds on the console; the next stop was
  `mciSendCommandA` (FATAL): `music/` had not been copied, so the `music`
  patch fell back to the CD. `music/` copied; PCR-22 answers MCI with
  "no such device". **Then the game ran on the console (owner,
  2026-10-31: « ça marche », slow).** Speed is not the goal now; the Vita
  build is left there, M3 resumes.
- **The picture (M3), started with the owner's go.** `src/dx6` draws on
  OpenGL (`src/dx6/d3d.c` the Direct3D semantics on the CPU,
  `platform/gl/gfx_gl.c` one shader on the GL 2.1 / ES 2.0 subset,
  `src/hal` in between; design D11 updated). The native game's calls to
  DirectX equal the oracle's, content compared (`src/dx6/dxrec.c` writes
  the record natively, `tests/oracle/ddrec_compare.py`): probe 318 954
  calls, menus 620 446. Screenshots natively (the harness's `shot.req`)
  against the oracle's (`tests/oracle/shots_compare.py`): the title
  screens, RECORDS and SALU's gallery pixel-identical, races under 1 %
  RMSE, MODE SELECT 2.4 %, the publisher logo (VendorLogo) 8 % (question #21). Traces of
  probe, SALU, menus, attract still equal their baselines.
- Findings on the way, each measured: culling is by the winding seen on
  the screen (inverting it hid the ground); fog runs on the eye-space z,
  the race's projection has `_34` = 0.906; textures expand by bit
  replication like wined3d (198, not 197); the back buffer is locked every
  frame for the `.bg` backgrounds (read back, written back); a texture
  shares its surface's reference count (ddraw); QueryInterface stubs that
  wrote nothing; the display is 32-bit as the oracle's desktop.
- **win32hle never unloaded a DLL** (FreeLibrary stopped at 1): the game
  frees each screen DLL and loads it again, so natively MODE SELECT came
  back with its texture slots from the first visit, AdvTelop with stale
  surface pointers. pcrecomp PCR-19 + `hle_module_unloading` in
  `platform/common/modules.c`: menus' record then equals the oracle's.
- `tests/unit/test_dx6.c` (CTest, CI): texel expansion, the TL and
  clip-volume mappings; a deliberate fault fails it.
- Attract 7080–7090, records version 3: the native calls equal the
  oracle's, texture pixels included; whole-vertex hashes had differed only
  by D3DLVERTEX's reserved dword (heap garbage the game leaves).
- Question #21 (pixel centres) read in wined3d 10.0's source: under the
  oracle the half pixel is the GL viewport's origin (clip control), fill
  fix-up 0; reproducing it bit for bit needs a fractional viewport origin
  (a test-only path outside D11's subset).
- The censuses are done: every module substituted under Wine, 25 runs
  (the six scenarios, the 19 CAR demos; arcade and champ10_1 end on
  `exit`, the game quitting itself, and count when the whole baseline
  matches). `study/tools/census.py` → `analysis/<module>/icall_targets.txt`
  and `imports_used.txt` (the exe: 56 call targets, 35 of 156 imports);
  catalogs +~260 verified entries.
- `study/tools/taken.py`: the DLLs' taken code addresses against their
  lift's dispatch table, 20 gaps left (🔶, none reached), and every
  module's CreateThread start routines (`thread_starts.txt`, catalog
  proof `thread-start`): MGAudio's two sound threads (`0x10001b90`,
  `0x10001bb0`) were missing from both recoveries; seeded, relifted.

### Findings of this session (2026-10-28)

Detail: `study/log/2026-10-28.md`.
- The 19 CAR PROFILES demos have baselines (two oracle runs per car
  identical, 38 runs, ~1 h 30 on 8 slots) and **natively all 19 match**,
  ~4 s each: with the six of 2026-10-27, 25 native regression scenarios.
  Replay gate 3's CAR half holds natively (state; no picture).
- With every module substituted under Wine (subst.py, 11 672 functions,
  19 runs on 8 slots, 491–1 895 s each, ~70 min): all 19 EQUAL their
  baselines, 70–96 M lifted entries a demo; level 3: exe +50 (1 140),
  mselect +2 (167). subst.py takes `--scenario car/<car>` (the baseline
  is the file's stem).
- The scenarios were cut from 14 550 to ≤ 9 790 steps: each demo ends by
  itself 2 790–4 890 reads after RETURN and mselect.dll comes back.

### Findings of the session of 2026-10-27

Detail: `study/log/2026-10-27.md`.
- The noise sweep over whole races (21 runs, then 7 on champ10_1's
  16295–16296) took the map to 688 car and 1 834 data masks; natively
  all six scenarios now match the oracle to the end.
- The trace library held 2 048 masks: the hook and the harness refused
  the new map (`out/hook_error.txt`) and the game ran on without a
  trace, so a first requalification was wasted. Limit 8 192; noise.py
  refuses to write a map that would not fit.
- platform/linux/Makefile: the generic rule now depends on sr2trace.h and
  hal.h (harness.o had kept the old struct layout).
- `run.py` uses 4 slots unless `SR2_SLOTS=8` (or `--slots 8`).
- The laptop's sleep killed two batches of long runs (idle, then the lid:
  GNOME suspends on the lid whatever `systemd-inhibit` says). Long runs:
  under `systemd-inhibit --what=sleep:idle`, lid open, on mains.

### Findings of the session of 2026-10-26

Detail and the wrong turns: `study/log/2026-10-26.md`; older sessions:
`study/findings.md`.
- The substitution bridge became thread-safe (MUSASHI is entered from
  COM's and Wine's threads); the game found three bridge bugs that
  bridge_test now covers.
- PCR-14: an indirect jump from lifted code to real code keeps esp
  (sr2-patcher's `.sr2` code in MGameD3D). setup.py checks the pcrecomp
  patch series as a whole.
- Every DLL catalogued with vtables and exception seeds (crt_tag.py had
  never read MUSASHI: a Windows path separator); get-EIP targets are not
  functions.
- CAR PROFILES (mselect.dll) plays `BINDATA/CAR/<car>.REP`; with the
  install's save the carousel holds 7 cars.
- Five modules no scenario runs, explained (docs/game/overview.md).
- `run.py --record` (a player's keys become a scenario) and guards against
  heap noise (masks required, environments compared, the slot number out
  of the env hash). Two false divergences came from a test scenario
  without masks.
- Level 2 built (tests/emu/): `capture` in the hook, the original under
  Unicorn, every module's lift natively on Linux; it found tool bugs only
  (a return through the same address from deeper; concurrent captures;
  a module armed twice). The fnstsw residue is the one known difference,
  narrowly checked; the deliberate fault fails every pure function.
- Cleanup pass (owner, 2026-10-26): HANDOFF shortened (findings to
  study/findings.md); `tests/docs/check_paths.py` (every path the docs
  name exists) found 12 stale paths; entry READMEs (root, src, tools,
  analysis, tests) were behind the work; vulture in the venv, no orphan
  script; study/wip.md back to the three open tasks; TODO.md and
  design.md §7 milestone states brought up to date; the capture events
  and lists documented; mselect.dll's role seen (✅); the record-mode
  wrong-turn traces deleted (listed in the log). The local pre-commit
  hook let SKIP_HANDOFF=0 bypass it: only =1 does now.
- Level 2 with every module over SALU, menus, arcade, champ10_1: 0 fail,
  0 broken captures; 1 038 exe and 1 211 DLL functions pass in all.
- champ10_1's capture stall (step 1623): a region freed by another thread
  between VirtualQuery and the capture's memcpy faulted the hook; the
  process exit then spun on a capture lock its own thread held. Pages are
  read with ReadProcessMemory; sites are claimed under the short locks and
  captured after; a nested capture on the lock's own thread is skipped.
- PCR-15: pcrecomp lifted `fdivp`/`fdivrp` with a zero-divisor guard (the
  dividend came back; the x87 gives ±infinity). Every module relifted.
- Requalified with the final hook (above); arcade and champ10_1 have
  baselines.
- CAR PROFILES with the full-unlock save: 19 cars, position k plays one
  `BINDATA/CAR` file each (docs/game/replays.md); a scenario per car
  written (`tests/oracle/scenarios/car/`), not yet run to a baseline.
- M3 spike, day 1 (2026-10-26): win32hle answers all 156 exe imports;
  blockers met and passed in order: DLLs mapped as data (PCR-16 hooks,
  `platform/common/modules.c`), COM classes (each MUSASHI DLL's
  DllGetClassObject asked in turn: it also loads DLLs Windows would not,
  MStream and MEvent), `CPUID` a no-op outside MSVC ("CPU Version error",
  PCR-16), a thread start the catalog missed (MGAudio's `.sr2` music
  thread `0x1000f21d`: seed + icall proof, catalog 224 → 240), winmm's
  mixer, DirectInput (a facade of ours). Now: MGInput's device
  Initialize failed with E_NOINTERFACE (the device type was missing
  from GetCapabilities). Then: COM classes from the patcher's manifest
  (`MUSASHI\MUSASHI.manifest`; probing every DLL had given 16 wrong
  objects from MGInput), the `src/dx6` facade (DirectDraw 4 / Direct3D 3,
  every method with its argument count, surfaces with guest memory),
  DirectSound answered as the oracle answers it (no device: measured with
  `+dsound`), VirtualLock, DisableThreadLibraryCalls, TerminateThread,
  and MGameD3D's `.sr2` jump back `0x1000443a` seeded (the only one: a
  static sweep of every `.sr2` section). Natively the game reaches Title
  and the attract mode.
- Noise map with races (arcade, champ10_1, attract added to probe and
  SALU; car.txt 168 → 272 masks, exe_data.txt 992 → 1 430) and the
  oracle requalified with it (`traces/requal_masks`, `traces/qual`): every
  pair identical, gate 1 3/3; against the previous runs the RNG, events
  and shots are identical on all six scenarios, so the references were
  rewritten by hand (qualify.py refuses when a trace hash changes; here
  the masks changed it). Natively now **probe, SALU, menus match their
  baselines** (`baseline.py check` has a native mode: state only);
  attract, arcade, champ10_1 diverge later (17374, 5973, 11550, cars
  only, RNG identical): pointer fields that appear later in a race; a
  noise sweep over whole runs is next.
- Input natively (`src/hal/hal.h`, `platform/linux/hal_sdl3.c`,
  `src/dx6/dinput.c`): keyboard from SDL3 as DIK codes; each SDL gamepad a
  DirectInput 5 joystick (axes, 16 buttons, hat, DIPROP_RANGE,
  EnumObjects); in a test run the scenario's keys and no pad, as the
  oracle. Checked: SALU natively still identical (but 34 s instead of
  10 s with a real window under Xvfb); with `SR2_FAKE_PAD=1` (an SDL
  virtual pad) MGInput creates the joystick and polls it each step.
  The harness posts the scenario's keys as WM_KEYDOWN/UP too (the hook's
  `post_keys`, for the exe's text screens); probe, menus, SALU still match.
- SDL2 out of the native build (D9's "isolate win32hle's SDL2"): SDL3
  built from `extern/sdl3` into `build/sdl3` (static); win32hle's
  screen.c, present.c, ddraw.c, dsound.c, bink.c left out
  (`platform/common/hle_omitted.c`); its GDI text without TrueType (PCR-18)
  until SDL3_ttf. SALU natively still meets gate 1.
- Natively, arcade, championship and attract differ from the oracle only
  by heap pointers (dumps at 3000 and 12140; RNG identical every step):
  the noise map masks pointer fields for car 0 as probe and SALU use it,
  not cars 1–3, the table or the attract's demos. Question #18 likely the
  same (🔶).
- Owner's re-plan (2026-10-26): M2b closed, the M3 spike next; the first
  CAR batch was stopped and its partial runs deleted.
- CI (`.github/workflows/ci.yml`, rules.md #27 reworded): CMake + CTest
  (sr2trace, replay_metrics) and check_paths.py; checked on a fresh clone,
  not yet on GitHub (nothing pushed).
- `tests/oracle/replay_metrics.py` (owner's step D): divergence,
  completion, position/speed gaps, time gaps against the header; on two
  qualification SALU runs: equal, completed, 24/24. Positions need
  `pos_*`/`vel_*` value regions no committed scenario traces yet.
- run.py writes `stall.txt` (winedbg `bt all` of the game) when a run
  stalls, before killing it.
- Wrong turns: blaming the bridge for subst.py's default `--estimate
  exact`; blaming the pool, the desktop, the pacing, GL for an unmasked
  scenario; a "known SSE" category that hid an injected fault.

## Finished TODO items: M5, M2's leftovers, the Vita's items to 2026-11-07 (moved 2026-11-07)

TODO.md cleaned on 2026-11-07 (owner). Moved here as they stood, ticked or
superseded: M5 (all done), M2's leftovers (all done), the NEXT SESSION list of
2026-11-06 and M6's PS Vita items. What stayed open was rewritten in TODO.md.
Superseded rather than done: the console test lists for packages since
replaced (each later run is in study/vita-optimisation.md); the title's 6 fps
(Title HLE + the native `.bg`, run9: 140 → 36 ms a frame); the indirect calls'
lookup (pcrecomp PCR-37/38, the lookup cache); `0x478390` natively (Game HLE
since 2026-11-03); the drawing code off the game's thread (src/hle/README.md
« Which core »); the code layout (taken out by the owner, 2026-11-05); the
light steering (the full stick travel reaches the game; `pad_curve`, MGInput
0x10008630, 2026-11-05).

## Finished TODO items: the readable layer's first steps (moved 2026-11-09)

1. ~~src/hle split by subsystem; registry filled; `tools/hle/gen_registry.py`
   (game_hle.h's lists, README tables, CI); specs in docs/game/hle/~~ (2026-11-09).
2. ~~Names of the 33 routines in `analysis/<module>/symbols.toml`, the registry's `name`~~ (2026-11-09).
3. ~~Naming variables and fields from proof: the method~~ (docs/readable-layer.md §4a,
   2026-11-09); its trace-relation tool when the first field needs it.
4. ~~`hle_common.h` split (machine helpers / dispatch and check)~~ (2026-11-09).
5. ~~Structs (§5 step 2): structs.toml, gen_types.py, types.h: node, triangle, vertex,
   matrix~~ (2026-11-09); the car and the scene list when a kernel needs them.
6. Kernels, leaves first (§5 step 3).

## NEXT SESSION — do these first, in order (owner, 2026-11-06, end of the session)

State: HANDOFF.md « Where the session of 2026-11-05 ended » (commits up to c950259).
On the card (sha256 checked): ux0:/sr2_diag.vpk (95b3f08f…, fast hot probe + bench) and
ux0:/sr2.vpk (9ac74289…, release); the bench is `champ10_1` (port/bench/bench.txt). 30 of 50
Game HLE routines. Last benches: arcade run29 14.44 ms a frame (traces/vita_probe_2026-11-05/run29),
champ10_1 champ_run1 25.2 ms (before the five newest routines).

- [x] 1. (2026-11-06: run2 read, 25.73 → 21.72 ms, traces equal; study/vita-optimisation.md « champ10_1 run2 ».
      Per-routine removal: none, each new routine below its run1 cost.) **Read the owner's champ10_1 bench** of sr2_diag 95b3f08f (copy
      `ux0:data/sr2/port/bench/out_champ10_1/runN`, `sr2.log`, `hotprobe.txt` to
      traces/vita_probe_2026-11-06/): `vita_bench.py diff champ_run1 runN --from 1500 --to 24300`
      (traces must be equal), the per-window profile (load windows out: those with
      ReadFile/CreateFileA; the scratchpad aggregation of 2026-11-05 is easy to redo), and each
      new routine's own time against champ_run1: MGameGL 0x1000c700 (+ cce0's c830/c840),
      exe 0x491670, 0x4810b0, 0x454cf0, MGameGL 0x10003a80. A routine is removed only when it
      makes the game slower (rules.md « Game HLE », owner 2026-11-06). Write it in study/vita-optimisation.md and HANDOFF.
- [ ] 2. **The owner's eye**: no flickering with `freeze_lit=1` (on again, with the ban of
      shared sources), the mipmaps' blur with `mip_bias` -1.0 (tune if asked), the textures'
      edges (`uv_clamp`, `ckey_fix`). The menu logo's lines are not explained yet: a
      START+SELECT screenshot of them (ux0:data/sr2/port/screenshots/) is needed.
- [x] 3. (done 2026-11-06 on Linux: d3d_fade_hint, fz_mode 4; champ10_1 « found changed » 1 668 → 30, course 1's
      frozen draws 50 → 117-123 and bytes copied 258 → 127-141 KB a frame (the PC's counts); traces and shots
      equal; the console's measure waits. Left: steps 9000-10999 copy ~170-200 KB with ~52 frozen, not the fades.)
      (2026-11-06, run4: the first lever of the slow courses: the fades take the frozen draws from 170 to
      45-65 a frame and the bytes copied from ~60-100 KB to 200-300 KB, ~3-4 ms; a changed mesh is never
      frozen again, so it lasts after the fades: study/vita-optimisation.md « champ10_1 run4 ».)
      **The scenery freeze in champ10_1**: 1 791 colour-only changes (exe 0x4810b0's fades
      rewrite pre-lit vertex colours), each such mesh drawn one frame with its former colours.
      Lead: 0x4810b0's routine knows the mesh it fades ([[item]]): tell src/dx6 to unfreeze
      that mesh (or never freeze it), as d3d_static_hint does for 0x1000d440. Check with
      champ10_1 on Linux: « found changed » back near 0, shots and trace equal.
- [ ] 4. **Next HLE candidates** from the champ10_1 profile (20 slots left), by measured weight;
      the lit kinds c830/c840 on the GPU (the shader's second term, D14) if core 1 shows.
- [ ] 4a. (2026-11-06: the four done and tested on Linux; on the card (sha256 checked): ux0:/sr2_diag.vpk
      9fd17ba4… (fast hot probe + bench champ10_1) and ux0:/sr2.vpk f8dfbdb9… (release); next: the owner's
      bench run3, `vita_bench.py diff champ_run2 run3`.) **The two lagging courses of champ10_1** (2026-11-06, study/vita-optimisation.md
      « champ10_1 run2 »), in order: exe 0x4810b0 an exact faster loop (3.9-5.5 ms of the steps
      2000-3999); exe 0x4547b0 new HLE with `place_fast` (~1.2 ms); exe 0x454cf0's items but the
      last without the x87/stack emulation, its helpers inline (~1.5-2 ms); exe 0x45d4a0 new HLE
      (0.5-0.9 ms). Then a release bench of champ10_1 (does only the loading lag?).
- [ ] 4c. (2026-11-06: built, src/hal/work.h; `vita_bench.py work RUN`; Linux champ10_1 traces/wk_champ10_1:
      trace and 6/6 shots equal; on the card: ux0:/sr2_diag.vpk 3840a265…; the console's run4 waits) **A work probe for the lagging courses** (2026-11-06, owner: find why course 1, steps
      2000-3999, is slow). Known from run3 (hot windows 7-12 against 20-30): +8.6 ms of guest a frame,
      of which 0x4810b0 +3.4, ~60 % more meshes drawn (200 against 127 draws: the draw chain and
      DrawIndexedPrimitive's front end +1.1, Blt +0.5), the rest a tail. Unknown: how much work a
      frame does (vertices faded, copied, lit) and whether it is memory-bound. The probe:
      (a) per-frame work counters as columns of bench.csv (diagnostics app, no hot probe, so at
      release speed): 0x4810b0 fades and vertices; mesh draws by path (pre-lit, lit, frozen hits,
      « found changed »); DrawIndexedPrimitive calls, vertices, indices, bytes copied (vcopy);
      lit vertices (cce0 by kind); texture uploads and bytes; Blt pixels; 0x452570 entries,
      0x454cf0 / 0x4547b0 items. vita_bench.py fits frame time against them: µs per unit on the
      console, and which counter the slow frames follow.
      (b) cold/hot timing of 0x4810b0, sampled (1 fade in 64): the loop timed as it runs, then the
      same blends again into a scratch buffer (no guest write) and timed: the ratio says how much of
      it is cache misses (prefetch and core 1 help only then).
      Then the choice between 0x4810b0's prefetch, its core-1 move (4b) and cutting the draw chain.
- [ ] 4d. (2026-11-07, run6: study/vita-optimisation.md « champ10_1 run6 ») **The heavy frames left**,
      in order: a hot-probe bench of 347f14a (the sampler's attribution is skewed); course 2's sprite
      pass exact (0x454cf0's items, the projection batched), then its vertex fill on core 1 if no
      core-0 reader and no RNG; `freeze_kb=8192` on the console (146 meshes « without room »);
      4b below; 0x1000d440's lit branch as HLE; course 2's +1.3 ms of step ❓.
- [ ] 4b. **exe 0x4810b0's fade loop to core 1** (rules.md « Game HLE off core 0 »; the pass
      of 2026-11-06, src/hle/README.md « Which core »): the vertex colours made at the draw
      from a snapshot, as `defer_light`; first prove no core-0 reader of them before the draw,
      and weigh it from item 1. Do it with item 3. Every new HLE routine gets the same review.
      Weighed 2026-11-06 (owner: keep the idea): ~2.5-3 ms of core 0 in course 1 (the lit third
      still faded on core 0 before cce0's copy); core 1 has 11-17 ms free. Risks, all picture-only
      (traces stay equal): a core-0 reader not seen by the count (only 0x1000db40's draws were
      counted) sees old colours; the colour sets read a frame late by core 1 (prove them constant,
      or snapshot them: the same memory traffic); the freeze and defer_light interplay (flicker);
      D14 applies (fast builds, shots). Exact prefetch first.
- [ ] 5. **pcrecomp: lighter calls** (B3, study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « B. »; the owner's
      « last »): a lifted call stores and reloads the 8 registers and the flags every time; a
      patch in patches/pcrecomp/ (policy: patches/modification_pc_recomp.md), relift, difftest,
      probe/menus/arcade/SALU traces and gate 1, then the console's bench.
- Done in the session of 2026-11-05/06 (details: study/vita-optimisation.md, HANDOFF): options.txt
  read whole; the slow-frame tail probe (`diag` column, `c` lines, `tail:`); MSAA run28, buffers
  run29; texture edges (`uv_clamp`, `ckey_fix`) and mipmaps (first upload only, `mip_bias`);
  START+SELECT screenshots in the diagnostics app; Game HLE 0x1000db40, 0x46cfc0, 0x45e2f0;
  `freeze_lit` (off, then on with the source ban); the limit at 50 and the five championship
  routines; the check build's per-routine counts.
- Ideas kept, not to do unless asked: the inexact vertex cache (too risky, owner), supersampling,
  Cg shaders compiled on core 2 (study/vita-optimisation.md « vitaGL's levers »).

## M5 — Linux playable

- [x] Sound: DirectSound natively (`src/dx6/dsound.c` on `hal_audio_open`,
      SDL3), effects and the music patch's tracks; only when played, a test
      run has none as the oracle. Validated by ear by the owner 2026-11-01.
- [x] Gamepad: XInput (the target's xinput patch, `src/dx6/xinput.c`),
      the owner's Xbox pad works (2026-11-01).
- [x] Widescreen and resolutions (the target's patches): the render target
      at the game's size, the stretched Blt, the window centred
      (2026-11-01, 1280x720 and 1920x1080 checked by eye).
- [x] Every screen visited natively in play mode: the owner played them on
      2026-11-02, "ça marche bien"; only the multiplayer fails, left to M7.
- [x] The player's keys as window messages in play mode: the owner typed a name in a
      records screen, 2026-11-02.
- [x] The native speed on an idle PC (2026-11-02, load 0.4, i7-1355U, lockstep, GL
      in software): probe 160 steps/s, SALU 119, arcade 137: 2 to 2.7× real time.
      A real GPU and the normal clock not measured.
- [x] MStream (question #19) runs natively with sound on (2026-11-02, `traces/fx_arc`,
      dummy driver): created by MGSound, 57 functions, 231 files read over a race,
      no fault. Which files: not looked at. By ear: not checked.

## Later: M2's leftovers

Deferred by the owner's re-plan (2026-10-26, design.md §7): M2b is closed
and the native host came first. Nothing here is dropped; each item keeps
its context.

- [x] **Indirect-target census** and **import census**: done 2026-10-31
      (study/log/2026-10-31.md). Run time, every module substituted, 25
      runs (the six scenarios, the 19 CAR demos): `study/tools/census.py`
      → `analysis/<module>/icall_targets.txt` (proof icall),
      `imports_used.txt` (the exe: 35 of 156). Static:
      `study/tools/taken.py` → `study/candidates/taken.txt`, 20 gaps left
      (🔶, none reached), and every module's CreateThread starts →
      `thread_starts.txt` (proof thread-start). Not seen: the start-up
      code (item below).
- [x] **Code integrity**: `tests/oracle/integrity.py` on `menus`, `arcade`, `attract`,
      `champ10_1`, the exe and 19 DLLs (2026-11-02): 0 bytes changed in known code; docs/game/runtime.md
      § Code integrity. The first run's alarms were the tool's (pefile skips relocations).
- [x] **Lifted-C hygiene**: gcc and clang warnings, `-O0`, UBSan. Probe and SALU earlier
      (2026-10-26; PCR-11, PCR-12). Attract natively, 2026-11-02: at `-O0` equal (31 701
      steps, 417 s); under UBSan at `-O0` it trapped on `neg` (PCR-31), then equal, 1 001 s
      under load, no trap. Alignment and null checks stay off in the lift (the guest's own).
      UBSan builds run under a memory cap: at `-O1` one `cc1` took 10.6 GB. Attract at `-O2`
      not run (the Vita's default; probe, SALU and menus were).
- [x] The candidates the coverage runs did not reach: read 2026-11-02
      (`study/tools/candidates_read.py` → `study/candidates/reading.txt`, 🔶, 2 547
      starts). Called 92, taken 847, jump-only 235, all lifted. Not lifted, 43, none
      with a direct call, a jump or an aligned word pointing at it: 39 no reference, 2
      inside a function, 2 get-eip. Not seen by this reading: unaligned or computed
      addresses; a native fallback miss would log those.
- [x] **Start-up code**: compared by what it leaves, without changing the oracle
      (`tests/oracle/startstate.py`, docs/game/runtime.md § What start-up leaves,
      2026-11-02): at step 1, of the exe's 411 648 writable words, none differs
      unexplained. Heap and DLL data not compared. The earlier idea (a launcher
      loading the hook before WinMain, a requalification) was not needed for this.
- [x] **Test runs: the clock fixed, the oracle requalified** (2026-11-01/02).
      The virtual clock's frames drifted two ticks each (the gate's spin
      grew quadratically) and loadhold slept 3 000 times a loading screen;
      both fixed in harness.c and sr2hook.c. Requalified: probe and SALU 3
      runs identical (gate 1), every other scenario 2 runs identical, traces
      equal to the old baselines but arcade and champ10_1: there the old
      clock let a catch-up step through now and then (the RNG diverges
      first, at step 14 073 in champ10_1: one drawn frame fewer, one particle
      draw fewer), the new one never does (one step per drawn frame, as
      lockstep means); their baselines rewritten, natively equal. Attract
      3 669-5 933 s under load (was > 7 200).
- [x] Pointers into DLLs in the traces: measured, not changed (2026-11-02,
      `traces/integrity/ptr_probe`, probe at step 1800, one run): of the masked words,
      4 of 2 148 in the exe's data and 0 of 125 in car 0 point into a game DLL. Too few
      to justify a hook change and a requalification; the owner may ask otherwise.
- [x] Modules no scenario executes: `miscdll`'s `CheckKatmai` runs lifted at every
      native start and answers 1 (runtime.md § What start-up leaves); `CheckCab` and
      `CheckUK` have no caller in the exe; `spcArcdll`, `SR2.dll` and `MEvent` are
      never loaded, so nothing runs to compare; MStream ran natively (M5). Level 2 on
      `CheckKatmai` not done: it reads `cpuid`, and Unicorn would answer for its own CPU.
- [x] The 19 `BINDATA/CAR` demos (replay gate 3, CAR half): played by
      CAR PROFILES; the 19 cars are mapped with the full-unlock save
      (docs/game/replays.md § CAR PROFILES, `traces/carpos_all`) and one
      scenario per car is written (`tests/oracle/scenarios/car/`, the save
      put by `#!put`). Done 2026-10-28: two oracle runs per car identical
      → 19 baselines, and **natively all 19 match** (`traces/car_native`,
      ~4 s each). Under Wine with every module substituted (subst.py,
      11 672 functions, `traces/m2_car`): all 19 EQUAL, 2026-10-28.

### M6's PS Vita items as they stood

- [ ] (M6) The PS Vita (platform/vita, study/wip.md « PS Vita »; the ideas,
      ranked: study/vita-optimisation.md): a race
      step costs 18.7 ms for a 16.7 ms budget (2026-11-01). Next: a
      per-function profile of the guest on the console, then the hot
      functions (HLE in the portable mode: a design change first); a
      render thread on core 1; the sound (`hal_audio_open` on SceAudio);
      a rebuild since the widescreen change (gfx_gl.c, not built for the
      Vita since).
- [ ] **(M6) Console tests waiting** (owner without time for the Vita, 2026-11-03;
      copy the packages to the card first, `ux0:data/sr2/port/sr2.log` back after each run,
      before the next start overwrites it):
  0. **2026-11-05, the packages with `light_shader` 2 by default on the card** (ux0:/sr2.vpk
     release, ux0:/sr2_diag.vpk hot probe + bench; sha256 checked): (a) sr2_diag as is →
     run23: against run22 (`vita_bench.py diff`): 0x452570's batch and the GPU lighting
     together; sr2.log's `[hal] vsync on, the screen refreshes at … Hz`, and vitaGL's programs
     for the lit draws (`[gfx] program for case 0x2…`, no `did not build`); (b)
     `light_shader=0` in ux0:data/sr2/port/options.txt, sr2_diag again → run24: the GPU
     lighting's cost apart; (c) the release, by eye: the cars' lighting.
  1. ✅ done 2026-11-03 (run7: study/vita-optimisation.md « The console's hot profile »).
     `build/vita_hot_bench/sr2.vpk` (SRCH40002, hot probe + bench, normal accuracy,
     with the stretch fix): arcade alone → `bench/out_arcade/runN` and
     `ux0:data/sr2/port/hotprobe.txt`: the per-function profile after PCR-32/33 (the table
     of 2026-11-03 in study/vita-optimisation.md is an estimate from the old one).
  2. The fast + diagnostics + bench package (`build/vita_fast_diag_bench/sr2.vpk`,
     SRCH20002) rebuilt with the game HLE (src/hle/README.md: 11 routines) and the
     back buffer and texture conversions on the render thread; the play package `build/vita_fast/sr2.vpk`
     alike: arcade → diff with
     `traces/vita_bench_fast/run5` (title 411-576, race 2500-15000): the HLE's gain
     (rules.md « Game HLE »: kept only with one) and the title's frame.
  3. The fast package, played by hand: the title menu's fps (owner: 7 fps), a race;
     sr2.log's `[prof]` lines need the diag package: a hand-played race with it says
     whether the GPU bounds the frame outside lockstep (owner: CPU not always 100 %).
  4. ✅ done 2026-11-03 (run8: the GPU waits 0.45 ms a race frame; study/vita-optimisation.md).
     `build/vita_fast_diag_bench_gpu/sr2.vpk` (SRCH20003, on the card as `ux0:/sr2_gpu_bench.vpk`;
     the same as 2 with vitaGL's profile): arcade alone → the `[vgl]` lines of sr2.log
     every 30 frames, « ms spent waiting for GPU »: whether the GPU bounds the frame.
     Its bench `runN` follows 2's in out_arcade: note which run is which.
  5a. ✅ done 2026-11-03 (run9: title 140 → 36 ms, race 24.6 → 23.0 ms; study/vita-optimisation.md).
      ux0:/sr2_diag.vpk (SRCH90002, 8814c6c: 16 HLE routines, GPU profile) on arcade:
      run9, against run8 (traces/vita_gpu_2026-11-03): the HLE's gain on the race and
      the title (rules.md « Game HLE »: since 2026-11-06 removed only when slower).
  5b. ✅ measured 2026-11-04 (run11: race 22.98 → 22.10 ms, render wait 2.80 → 2.01;
      title 36.2 → 37.3; picture by eye still to report). ux0:/sr2_diag.vpk of 1614a71 (the vertex transform in the shader) on arcade: run10
      against run9 (traces/vita_hle_2026-11-03): render wait and the race frame; the
      picture checked by eye (fast build: shots RMSE ≤ 0.08 % on Linux).
  5c. The packages of 2026-11-04 (owner away; nothing of them run on the console;
      build/vita_pkg/sr2.vpk release, sr2_diag.vpk fast diag bench). Copy both, then:
      - diag on arcade (bench): diff with traces/vita_xform_2026-11-04/run11. The bench
        now runs at the Vita's size (960x544): the title and race are not like for like
        with run11 (640x480); the trace must still be equal. New `[prof]` lines per
        core (core 0 guest/wait, core 1 busy/idle/light).
      - The same with `defer_light=0` in ux0:data/sr2/port/options.txt: the deferred
        lighting's gain on core 0 (and its cost on core 1); then `scratch=0`,
        `shader_variants=0`, `sema=0` one at a time if time allows (each switch's
        gain; a switch that gains nothing is a candidate for removal).
      - release by hand: the title at 724x544 and 960x544 (was 4 fps: the .bg
        composite, now one quad), a race, the sound (new: `sound=0` cuts it), the
        picture by eye (shader per case, sorted draws, lighting on core 1).
      - If a package crashes or shows garbage: set the switches to 0 one by one
        (sound, scratch, native_bg, defer_light, shader_variants, sema) to find which.
  5. build/vita_pkg/sr2.vpk (release) by hand: the title screen after the Title HLE
     and the cleared-Lock fill (2026-11-03; was 159 ms a frame, 145 of them guest).
  6. Still open from before: Options → Device Settings with the pad, the menus « cut ».
- [ ] (M6) The Vita's speed, in the order of study/vita-optimisation.md « Planned
      optimisations » (race measured 2026-11-02: 81 ms a frame, 12 fps):
  - [x] A bench on the console (2026-11-02, vita-optimisation.md A4): `--bench`, a
        scenario in lockstep timed per frame, `vita_bench.py`; `arm_static.py` counts
        the ARM code of hot functions. Linux: probe equal with it on. Console: not run.
  - [x] The `arcade` bench once on the console (2026-11-02, `traces/vita_bench_2026-11-02`,
        owner: one run, the noise not measured): race 2500-15000, gate 25.1 ms (the trace's
        writes still in it), draw 21.8, render wait 0.01; RNG equal to the oracle 11 494 steps.
  - [x] The bench's own writes out of `gate` (1 MB buffers, a `harness` column) and the
        game's own ExitProcess closing it (arcade quits itself before `quit`).
  - [x] The console's controls as an XInput pad (`hal_vita.c`, 2026-11-02).
  - [x] The x87 stack without shifting: PCR-32, exact natively (difftest 378/378;
        probe, menus, SALU with gate 1, arcade equal) and on the console (2026-11-02,
        `traces/vita_bench_pcr32`, arcade 2500-15000): step 12.92 → 4.32 ms, draw 22.23 →
        19.53, frame 35.93 → 24.63 ms; both traces equal over every step. No `*.play`
        left on the card. run1 stopped at step 3012 (a prefix of run2's trace).
  - [x] PCR-33 (2026-11-02): `fp_st_recentre` noinline and cold; the `g_icall_*` ring
        behind `RECOMP_ICALL_RING`, off on the Vita (`-DRECOMP_NO_ICALL_TRACE`). Exact:
        difftest 378/378; Linux with the Vita's options (`build/linux_vitadef`) probe,
        menus, SALU (gate 1), arcade equal (`traces/pcr33_*`). ARM, 15 hottest
        (`arm_static.py`): 30 136 → 26 673 instructions (21 932 before PCR-32), icall
        216 → 0, memmove 2.
  - [x] PCR-33 on the console (2026-11-02, `traces/vita_bench_pcr33/run4` against
        `vita_bench_pcr32/run3`, race 2500-15000): gate 4.32 → 4.24, draw 19.53 → 19.09,
        frame 24.63 → 24.12 ms (×0.979); traces equal. A small gain.
  - [ ] **The title screen at ~6 fps** (owner: "7 fps"): bench steps 411-576, draw 156 ms
        a frame. Cause read (native ddrec, steps 420-422): each frame Clear, Lock the back
        buffer (a GPU readback, a wait for the render thread), the background put back,
        Unlock (converted, uploaded), then the draws. Fixed in src/dx6/d3d.c (2026-11-02):
        a Lock right after a whole colour clear fills with the clear colour; an Unlock
        equal to the last one draws the last upload again (`hal_gfx_write(NULL)`). Same
        bytes: title shots 415-1500 0 px differ, probe, menus, SALU (gate 1), arcade equal
        with their shots. On the card: `ux0:/sr2_bench_ctrl_titre.vpk` (→ run5, diff with
        run4 from 0 to 2500) and `ux0:/sr2_ctrl_titre.vpk`.
        Console (2026-11-03, `traces/vita_bench_fast/run5` against `vita_bench_pcr33/run4`,
        steps 411-576): the render wait 23.2 → 0 ms, but draw 156 → 137 ms: run5 is at
        960x544 (run4 640x480), where the widescreen title is a stretched Blt
        (`src/dx6/dx6.c` `stretch()`), and it did a 64-bit division per pixel, a library
        call on 32-bit ARM. Now the per-column positions are computed once a call: the same
        integer arithmetic, 3 000 random cases (852x480 and 640x480 → 960x544, 16 and 32
        bit) byte-equal to the old one. Console: not run yet.
  - [ ] Controls (owner, 2026-11-02): the stick turns the car only lightly on the Vita
        (owner: "vraiment un mouvement léger"), more direct with the PC's pad. Read:
        `0x444500` takes MGInput's actions 4/5 (0..10000) to ±127 at `+0x54` with the
        player's calibration, no ramp 🔶. ❓ the stick's travel: `sr2.log` now notes the
        left stick x seen (`[pad]`). Done (not run on the console): the d-pad steers at
        full lock, the right stick's y an analog accelerator / brake (`hal_vita.c`).
        Console (2026-11-03, play package's sr2.log): `left stick x seen 0..255`: the
        full travel reaches the game, so the light steering is not the stick's range.
  - [ ] **vitaGL pass** (owner, 2026-11-02): the bottleneck at 16:9; menus sometimes cut
        on the Vita.
    - [x] `scripts/setup_vita.py`: vitaGL, vitaShaRK, SceShaccCgExt, math-neon at pinned
          commits, built with this project's flags into `extern/vitagl/install`;
          the Makefile links it when present.
    - [x] gfx_gl.c's state cache: each draw sets only what changed (vitaGL's glUseProgram
          dirtied every uniform: two uniform buffers reserved and copied per draw). Same
          picture: 44 shots of probe, menus, SALU, arcade and the title 0 px differ.
    - [ ] On the console: the normal package (`build/vita`) and the diagnostics one
          (`build/vita_diag`) at 16:9: its `[prof]` lines (cpu waits on the gpu, draw,
          swap) say whether the GPU or the CPU bounds the frame there. Bench run5
          (2026-11-03, 960x544, race 2500-15000): frame 24.98 ms against run4's 24.12 at
          640x480, traces equal; the game waits for the render thread 0.03 ms a frame,
          so in lockstep the CPU bounds it. Owner, playing: the CPU no longer always at
          100 %, the GPU looks like the limit: ❓ the `[prof]` lines of a played race
          (the play package's log has none; the diag package's sr2.log does).
    - [ ] The menus cut on the Vita: not reproduced; ❓ vitaGL's vertex pool
          (`vglSetVertexBufferSize`, 8 MB) or the scissor. A photo of the screen, and
          sr2.log, would tell which.
    - [ ] Vertices: vitaGL copies a client array once per draw when the attributes are
          interleaved (custom_shaders.c `is_packed`); left as is.
    - [x] Sorting draws by texture (owner: "dès maintenant pour tester"), behind
          `--fast-inaccuracy` only: runs of opaque draws (no blend, z test LESS/LEQUAL,
          z write) held and drawn sorted by texture. Linux: state equal (menus, arcade,
          SALU), pictures changed by at most 45 px of 307 200 (RMSE ≤ 0.002, race shots),
          menus 0 px. Package `build/vita_fast` (SRCH80002). Console: not run.
    - [x] The Vita at its screen's size (owner): 960x544 (16:9) or 724x544 (4:3), only
          those to choose (platform/vita/screens/resolution.c: the patch's size tables rewritten in
          guest memory, SR2.CFG's Resolution set to 960X544 when it is neither). Tested on
          the target's file bytes (scratch test); console: not run.
    - [x] **Options → Device Settings crashed the game** (owner, 2026-11-02; on Linux
          too, never in a scenario before): Options.dll's patch code returns to the
          original code by `lea eax, [ebx + 0x3cd6]; jmp eax` (0x1015192c), an address no
          seed had: a fallback miss, then a jump into nowhere. `study/tools/patch_sites.py`
          now seeds such base-relative targets (only 0x10003cd6 was new, of the 11
          modules). Linux, the Vita's options: no miss, the trace equal to the oracle's
          over the scenario (Options → Device Settings → RETURN, `traces/device_*`), menus
          equal. With a pad (the Vita): not run.
    - [ ] On the console: `ux0:/sr2_fast.vpk` (SRCH80002, to play) and
          `ux0:/sr2_fast_diag_bench.vpk` (SRCH20002, replays `arcade` alone → `out_arcade/run5`,
          its `[prof]` lines in sr2.log). Not run.
    - [ ] ❓ The card's SR2.CFG ends with two more [Display] sections (`Resolution=1280x800`,
          `Resolution=640x480`, lower-case x: not the game's writing); who wrote them.
  - [ ] Indirect calls: a binary search of ~11 000 entries, then each DLL's table, per
        call; a va → function cache (flushed on DLL load and unload), after measuring
        how many indirect calls a frame makes.
  - [ ] `0x478390` natively, 28.75 % of all time, then its family: design change
        first (docs/design.md: HLE of game code).
  - [ ] The drawing code that can leave the game's thread: `0x452570`, `0x46cfc0`
        (4.8 ms, dropped equal on SALU and arcade): what they read, per frame;
        why `0x47bed0` diverges; `MGameGL:0x1000db40` dropped in the race only.
  - [ ] Code layout from the hot list; MGInput; float x87 only if these fall short.

## Session findings moved from HANDOFF.md (2026-11-01 to 2026-11-07)

HANDOFF.md rewritten on 2026-11-07 (owner: clean the docs). Its state and
session narrative of 2026-11-01 to 2026-11-07, as it stood; « What not to
re-propose » stayed in HANDOFF.md. Session detail: study/log/2026-11-0*.md;
the Vita's measurements: study/vita-optimisation.md.

## State (2026-11-01)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers in TODO.md « Later: M2's leftovers » |
| **M3** | **closed 2026-11-01** (owner's decision, design.md §7): the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's; the small picture differences left (question #21's residue) accepted, for the final polish |
| M4 | **met 2026-11-02**: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`): SALU 24/24 and its trace, the 19 CAR demos, the 12 ADV demos in `attract` |
| M5 | **met 2026-11-02** (owner played the screens; the multiplayer fails, left to M7): sound (validated by ear), XInput pad, widescreen done; every screen played and a name typed by the owner (native speed and MStream done 2026-11-02) |
| M6 | the PS Vita build (early, owner's request): boots, race 12–14 fps; paused until M6 (TODO.md M6) |
| M7 | network: not before M6 |

**The target** (since 2026-11-01): the patcher's default set with its
improvements (pad, widescreen, music from files), minus borderless, lobby,
netplay, starting, dinput8 (manifest/raw-comparison.toml, rules.md #18).

**The oracle**: requalified on the new target 2026-11-01 (probe and SALU
3 runs identical, gate 1; every other scenario 2 runs identical); every
baseline rewritten, every trace equal to the old target's (only the
events gain the patcher's `kernel32.dll` load). Its prefix hides the
host's pads (setup.py, winebus off).

**Natively** (`scripts/build.py`, `build/linux/sr2`): all 25 scenarios equal
their baselines with the final binary of 2026-11-01 (probe, SALU with gate 1,
menus, attract, arcade, champ10_1, the 19 CAR demos; `traces/nt3_*`,
`traces/nt4_*`).

M4 needed no new scenario: `attract` already plays the 12 ADV files as six pairs, each
pair starting at the oracle's step and running to its end, cars 0-3 and the RNG equal
over 31 701 steps; TODO's "one scenario per demo" was never required by rules.md #25
or replays.md. The oracle was requalified on 2026-11-02 with the fixed lockstep clock (every
baseline rewritten; arcade and champ10_1 changed: no catch-up step any more;
natively equal). The Vita builds through
`scripts/build_vita.py` (--diagnostics, --release, --fast-inaccuracy). Its optimisation ideas, ranked: study/vita-optimisation.md. Done since: C1, a render thread on core 1 doing every vitaGL call and
`src/dx6`'s vertex transform (pictures identical on Linux), and A1, a sampling
profiler (`--diagnostics`, `SR2_SAMPLE=1`); not yet run on the console; the diagnostics package is built
(`build/vita_diag/sr2.vpk`, SRCH90002) for the owner to try. Played: keyboard, XInput pad, sound,
any resolution of the patcher's table.

**pcrecomp**: 33 local patches (patches/modification_pc_recomp.md).

**Vita, 2026-11-02:** the freezes since the render thread are settled (a lost
`pthread_cond` wake-up; gfx_thread.c polls; no stall in the owner's next log).
Per-function probes are in (PCR-30). A race measured on the console:
81 ms a frame, the steps 57 ms, the drawing walk 18; `0x478390` alone is 28.75 % of all
time. The plan: study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « Planned optimisations ».

**New rule (owner, 2026-11-02):** an optimisation that could change accuracy goes behind `--fast-inaccuracy` (rules.md, Standing engineering rules). The Vita's steps 3 and 5 fall under it.

**2026-11-04 (owner away, autonomous):** copy n°1 removed from d3d_draw (exact,
shots equal); rule « Graphics that give up authenticity » (D14); the `.bg` pictures
drawn natively in fast builds (sr2-patcher's bgrow composite skipped; Linux traces
equal, shots 0 px at 640x480, RMSE ≤ 0.38 % at other sizes); the bench at the
Vita's size. Then the vertices without copies (one loop per format; on the
Vita written in vitaGL's scratch pool, drawn through buffer objects), the
sound on core 2, MGameGL's vertex lighting on the render thread (same bits),
the probe per core, `ux0:data/sr2/options.txt` switches (`sound`, `scratch`,
`native_bg`, `defer_light`, `shader_variants`, `sema`; kernel semaphores for
the thread wake-ups), the 17th Game HLE routine
(exe 0x452570, 0 differ), one GL program per drawing
case in fast builds (src/dx6/README.md: the draws' path), Linux `make FAST=1` (gfx_gl.c had never been built fast
on Linux). Packages built (build/vita_pkg/sr2.vpk release, sr2_diag.vpk diag+bench), on the
card since 18:20 (ux0:/sr2.vpk, ux0:/sr2_diag.vpk, sha256 checked), not run yet:
TODO.md M6 5c lists the tests and the switches. How the game runs on the Vita
(cores, a draw's path, latency, sound): platform/vita/docs/pipeline.html (French). First console run (18:24): sr2_diag crashed at the race's start (an alignment
fault: vitaGL's scratch pool does not align, an odd index list left the next
vertices at an odd address; gl_host_scratch now aligns to 16) and played no
sound (src/dx6/dsound.c was never in the Vita build; now built and registered,
silent only while a bench scenario runs). Rebuilt packages on the card 18:29
(sha256 checked), not yet run. Proof: study/log/2026-11-04.md, traces/vita_crash_2026-11-04. The title on the console (that run): 36 fps steady, core 0 bound (core 1 idle);
its Lock fill of the cleared back buffer (~5 ms) now one row then row copies
(exact, menus equal); the rest in study/vita-optimisation.md « The title screen
on the console, 2026-11-04 ». Packages with it on the card (sha256 checked). run13 (those packages): no crash, bench
to the end; total 21.0 → 18.2 ms a frame, render wait 2.3 → 0.5; its trace
parts from run11's at step 2158 because the bench now runs at 960x544 (16:9
changes the game: Linux exact at 1280x720 parts at the same step), so the
Vita bench needs a new reference (a second equal run). The release crashed
(20:58, MSelect walking a car model): its guest window (128 MB) ran out once
the sound was on — every ended guest thread kept its 4 MB stack (MGAudio makes
one per music command; pcrecomp PCR-34 frees them), dsound.c handed out a
bogus buffer when hle_alloc failed (now DSERR_OUTOFMEMORY), first fit split
the window (PCR-35, window builds only), and the music patch keeps a whole
35-43 MB track in one buffer: tracks of 4 MB and more are now streamed from
their file (PCR-36's ReadFile hook; a ring read ahead on its own thread).
Reproduced and checked natively with the Vita's options and the sound forced
(build/linux_vitarel; menus, arcade, champ10_1 to their end, no refusal, the
streamed samples equal to the file's); a 160 MB window also worked but costs
vitaGL 32 MB, not taken. Not on the console yet. Do not re-propose: the
render thread or TerminateThread as the cause (ruled out in the log).
Shaders: vitaGL's cache on the card lacked most of its folders (vitaGL
makes 512 at its first start, ~0.2 s each on this card: that start had been
interrupted at v/47), so shaders without a folder are compiled at every
start. A folder thread and a made-ahead list were tried and taken out
(owner; they slowed the start: the log of 22:11), a vitaGL patch dropped
(owner: vitaGL is not patched). The port's files are in ux0:data/sr2/port/
(log, options, probes, bench). The release of afd8de8 + the port folder is on
the card (sr2.vpk 22:4x, sha256 checked), not run yet.
The frame gate's clock spin (core 0 at 100 % in the menus) now sleeps to
0.5 ms before its deadline (harness.c, real clock only; Linux menus: game
thread 90 → 31 % of a core, still 60 steps a second; lockstep unchanged).
The release with it is built, not yet on the card.
Core 0 without the console: the effects sweep (62 of 64 hot roots blocked:
their writes are read by other game code; nothing large leaves core 0 as it
is under the single machine lock); the indirect calls' target search was
~14 % of the game thread (perf, Vita options): PCR-37's cache + the DLL
glue's, down ~63 %, parity kept; the hot probe builds with the HLE now
(--hotprobe --fast-inaccuracy); d3d_draw's lighting check reads one copy
fewer; prof buckets rec/vcopy/lcmp for the next diag run. Then PCR-38
(the cache read inside the icall macro: lookups 30.2 → 4.6 in perf, parity
kept; the Vita package +1.8 MB of code, to weigh on the console) and
d3d_draw's header copied only up to its used lights (3.0 → 1.3 % of the
game thread). The release with all of it is built, not on the card yet.
Session: study/log/2026-11-04.md.
**2026-11-05:** the game's own pacing read (owner: « the game adapts its fps
to the load? »): the budget multiplier 0x4b2354 is 1 in a race under the
oracle (dumped at steps 300-3000), so no 30 fps mode; what adapts is the
gate's catch-up (≤ 4 undrawn steps when late). `catchup` (hal_option) off
on the Vita by default: a late frame's first gate read answers its deadline,
the time lost taken out of the game's clock. Found on the way: the gate's
sleep (34efb22) could sleep on the catch-up test's read and its overshoot
cost a catch-up step; a frame's first read never sleeps now. The countdown's
« 3 » heard over the loading picture on the Vita: textures were sent at
their first draw, so the stage's ~25 (PC count) fell on the race's first
frame, after loadhold's 3 s wait; a texture written for the first time is
now sent at its frame's present, during the loading screen (live texture
peak 9.1 → 9.4 MB on Linux). Exact: probe 7/7, menus 9/9, arcade 5/5 (also
with the render thread) traces and shots equal. Not yet seen on the console.
The owner's console run of the hot-probe bench (run15, traces/vita_probe_2026-11-05):
race 19.18 → 17.79 ms a frame against run13 (the 2026-11-04 diag, without the hot
probe's own cost), traces equal; core 1 idle 22 of 29 ms; top own times per frame
MGameGL 0x10003e30 1.30 ms (HLE), exe 0x452570 1.28 ms (1 call: next HLE candidate),
DrawIndexedPrimitive 2.04, PeekMessageA 0.46 → PCR-39 (window scans bounded; but run16, the same build again, shows PeekMessageA at 0.02 ms: the cost is real on Linux's perf, not stable on the console; PCR-39's gain is 0 to 0.4 ms). run15/run16 (same build): 17.79 / 17.25 ms, the console's noise ~3 %.
The countdown's « 3 » is the game's own timing: played at step 1418 while the
loading picture is still up, the race fading in from black two steps later
(lockstep shots); on the Vita the gap is longer, the first race frames being
heavier. A pass over the Vita code: the host's own C (src/dx6, platform,
win32hle, the DLLs' glue) at -O2 -fno-strict-aliasing on the Vita (HOSTOPT;
Linux keeps -O1, checked with HOSTOPT=-O2: probe, menus, arcade, SALU gate 1
24/24, traces and shots equal); fill() row by row; the texture conversion's
16 MB static buffer grown on demand. Then (owner: « the 3 optimisations »):
exe 0x452af0 calls MGameGL's 0x10003e30 routine directly (no lifted entry, no
dispatcher; ~1 500 a frame); the library's floor 0x488a77 as the 17th HLE routine
(check: arcade 2.1 M, SALU 60 k calls, 0 differ); sceClibMemcpy was already
VitaSDK's memcpy (memmove, memset too): nothing to do. GAMEHLE=1 probe, menus,
arcade, SALU traces and shots equal, gate 1. Console gains not measured yet. run18 (the 09:09 diag: -O2, PCR-39, the direct call, floor): race 17.21 → 16.25 ms a frame (draw 12.47 → 11.51), traces equal; frames over 16.67 ms 51 → 37 %. Then the visibility loop in one go (exe 0x452570: verdicts for all but the last test, MGameGL's e30_verdict; check arcade/SALU 0 differ, GAMEHLE=1 traces/shots equal, gate 1; the path is taken once models are attached, a few hundred steps into the race); the hot probe's slow-frame profile (frames over SR2HP_SPIKE_US, default 16 667 us; S/s/h lines; study/tools/hot_spikes.py); sr2.log's build line is the link's time and commit (stamp.sh), not main.o's. The 09:51 diag crashed on the console in the sampler: its lifts kept the old probe records (no Makefile dependency on hotprobe.h, now PROBE_H); rebuilt. [mem] lines (vglMemFree) for the HD textures question (owner): measure first. run20 (0354cca): race 15.67 ms a frame, 24 % of frames over 16.67 ms; the slow frames point at exe 0x454500/0x454360 (an 8-unit-grid placement loop, floor and __ftol): the next HLE candidate. Done: exe 0x454360 the 18th HLE routine (its vector helpers and __ftol inlined; check arcade 884 954 calls, 0 differ; GAMEHLE=1 traces/shots equal, gate 1). The Vita's ASPECT RATIO row: its five places (a constant of resolution.asm, lifted) now alternate 4:3 and 16:9 (resolution.c GROUPS_VITA), each press turns the aspect over; with four 16:9 groups the owner needed as many presses back to 4:3. vsync on by default (options.txt `vsync=0` to undo); options.txt written once with every switch commented. The Vita's 4:3 size is 720x540 (exactly 4:3): at 724x544 the countdown's 3/2/1 was not drawn (reproduced on Linux with the Vita's tables, exact build; 800x600, 960x544, 720x540 draw it); a saved 724X544 becomes 720X540. The owner's SELECT GAME/CAR titles cut at the top at 724x544 do not reproduce on Linux (fast build either); 720 is a multiple of 16, 724 not even of 8 (a guess: vitaGL's render target width): to check on the console. Then the ASPECT RATIO row down to two places on the Vita: its count (resolution.asm's `mov dword [esi + 0x74], 5` at Options 0x1015431A) is a patch site (analysis/Options/patch_sites.txt; PCR-40: the translator's --patch-sites, relocated in a DLL), read from memory by the lifted code; resolution.c writes 2 there after checking the instruction's bytes. Linux keeps five (Graphic Settings page pixel-equal), probe/menus/arcade equal. SELECT GAME / SELECT CAR cut at 720x540 too (owner): still open, not reproduced on Linux. run21/run22 read (the owner's console, bfc4b7e): race 15.4 ms a frame, 16.6 % over 16.67 ms, all in the scenery-dense sections (the draw walk 8 → 13.6 ms; the step 4.35 steady); core 1 and the GPU have room, core 0 alone binds and its profile is flat: study/vita-optimisation.md « Where core 0 goes, and why frames slip » (a 30 fps option, link order, lighter calls, the last 2 HLE slots). Then (owner): the draws' vertices are 65-88 % unchanged frame to frame (SR2_VSTAT=1, Linux), no exact cache saves core 0 that copy; the HLE reviewed (0x452570's verdicts ~340 cycles each: a batch form, no new slot); 20 496 lifted functions, 899 run in a race, the guest's time flat (20 more HLE ~1.8 ms, 100 more ~4.3); the GPU can take only what the game does not read (study/vita-optimisation.md, same day's section). sr2.log logs the screen's refresh rate. The Game HLE limit is now 30 (owner, 2026-11-05; rules.md, D13): 18 used. Then: 0x452570's verdicts in one call (e30_batch, exact, 0 differ); `light_shader` (fast builds, 2 by default: owner, 2026-11-05): MGameGL's lighting by the GPU, 1 per vertex, 2 point lights per pixel (Linux traces equal, shots RMSE ≤ 0.04 % / 0.52 %), not run on the console; frozen models designed, not built (study/vita-optimisation.md). Then the frozen scenery (`freeze`, fast builds, on: MGameGL 0x1000d440 the 19th HLE routine names the draws from a model's own data; kept by the render thread, compared with the game's memory each draw; arcade 60-180 KB a frame not copied, traces and shots equal), not on the card yet. MSAA on the Vita (`msaa`, 4 by default, owner): race frames drawn straight on the display, menus through the framebuffer object, no read back; Linux test SR2_GL_DIRECT=1 equal. The game « reads the picture back » only when MGameD3D 0x10004de0 locks the back buffer to write a whole picture (logos, loading pictures): 9 an arcade run, never in a race (SR2_LOCKLOG=1). Then: the drawing programs made once at a first start (or after a shader change) with « Loading shaders... » and a bar (Dear ImGui, platform/vita/screens/ui.cpp; setup_vita.py fetches it), a cache that lost a program noticed; run25 showed the cache working (programs 9-41 ms, no stall); the freeze's marks carry the stage epoch (the render thread's lag). Then: the grid pass's items but the last placed without the x87/stack emulation (place_fast, exact, check 0 differ); vitaGL's GC thread on core 2; vitaGL's levers read (study/vita-optimisation.md « vitaGL's levers »: GXP binaries in the vpk next, MSAA needs drawing the race to the display). Packages of 2b5bbc8 (NEON) built, not on the card (unplugged). run24 (console, 395cd69): 15.29 → 14.87 ms a race frame, over 16.67 ms 14.4 → 8.7 %; the release's first start made the cache's 181 missing folders. NEON for the verdicts done (Vita only; scalar elsewhere; the diag app checks each lane). Plan from here (owner): NEON for 0x452570's verdicts, then pcrecomp's lighter calls last; the link order and the fog culling taken out (study/vita-optimisation.md « The plan from here »). Then MGameD3D 0x10005170 (22nd HLE: the 3D draws straight to DrawIndexedPrimitive; host functions looked up at each call) and the shader cache made whole on the Vita (missing vitaGL cache folders made once per app; the programs of a former start made at the first loading picture; build times logged). Before: exe 0x454500 (21st HLE: arcade's course-2 grid pass, 3.1 ms a frame there on the console) and exact fast x87 rounding in the HLE. Before: MGInput 0x10008630 (20th HLE: the pad's action update, `pad_curve`). run23 (85970cb on the console): 15.38 → 15.29 ms, over 16.67 ms 16.6 → 14.4 %, 0x452570 1.09 → 0.73 ms, core 1's lighting 1.2-2.0 → 0.03 ms, a 4.5 s stall at the race start (the light programs compiled at their first draw), screen 59.9401 Hz. Packages of 85970cb (light shader on) on the card (release 14:58, diag hot probe + bench 15:06, sha256 checked); the runs to do: TODO.md M6 « Console tests waiting » 0. VitaSDK stays a prerequisite installed by hand (owner, 2026-11-05); README.md says so.
Session: study/log/2026-11-05.md.

### 2026-11-06: Game HLE off core 0 (owner)

New rule (rules.md « Game HLE off core 0 », D13): each HLE routine's work goes to the render
thread (core 1, graphics) or core 2 when the game does not wait for it (nothing returned that the
caller reads, or a fixed value; what it writes read only by the draw). The pass over the 31
entries (src/hle/README.md « Which core »): the lighting (`defer_light`), MGameD3D 0x10005170's
draw and Title's `.bg` already run on core 1; every other routine's result is read at once or it
calls lifted code, so stays on core 0; one candidate, exe 0x4810b0's colour-fade loop (TODO 4b,
with item 3). Nothing qualifies for core 2. No code changed.

Then the owner's champ10_1 console bench (sr2_diag 95b3f08f, traces/vita_probe_2026-11-06):
25.73 → 21.72 ms a frame, traces equal. The lag left is two courses (steps 2000-3999: exe 0x4810b0
3.9-5.5 ms; 16000-22999: 0x454cf0, 0x454360 through the new candidate 0x4547b0, 0x10003a80,
0x45d4a0); the >100 ms frames there are the bench's clock spin. 0x4810b0 on Linux: 71 vertices a
fade; its colours are also read on core 0 (cce0's copy, d290), so core 1 takes only part of it:
an exact faster loop first. The ranked plan: TODO 4a, study/vita-optimisation.md « champ10_1 run2 ».
Then (owner: one routine at a time, implemented and tested, the console test at the end):
1. exe 0x4810b0's fast loop (every vertex but the last its colour only): check champ10_1 0 differ,
   GAMEHLE=1 champ10_1 trace and 6/6 shots equal (traces/f1_, fc1_champ10_1). Console: not yet.
2. exe 0x4547b0 new (the second grid pass, place_fast for all but the last item); 3. exe 0x454cf0's
   six helpers inline; 4. exe 0x45d4a0 new. 32 of 50 routines. Check champ10_1/arcade/SALU 0 differ
   (0x4547b0's 64-byte block first differed in the check: the device's +0x8c rewrites the source in
   place, the check's second run copied the rewritten one; proved by a probe, fixed by naming it to
   hle_touch). GAMEHLE=1: probe, menus, arcade, SALU traces equal to gc_*, shots equal to h4_*, gate 1
   24/24, champ10_1 trace equal and 6/6 shots (traces/f5_*, fc5_*, f4_champ10_1).
Packages of f15ea49 on the card (sha256 checked): ux0:/sr2_diag.vpk 9fd17ba4… (fast, hot probe, bench
champ10_1) and ux0:/sr2.vpk f8dfbdb9… (release, LTO). Next: the owner's champ10_1 bench (run3) against run2.
run3 read (study/vita-optimisation.md « champ10_1 run3 »): 21.72 → 20.77 ms a frame, traces equal; the two
courses −1.5 to −2.7 ms but still 100 % over 16.67 ms. 0x4547b0 −1.2 ms, 0x454cf0 −0.45, 0x4810b0 only −0.8
(memory-bound: three strided streams), 0x45d4a0 no measured gain: kept (owner, 2026-11-06: a routine is removed only when it makes the game slower;
rules.md « Game HLE »). Next: 0x4810b0 prefetch, then core 1.
Owner: the core-1 move kept as an idea (TODO 4b, its risks); first a work probe for course 1 (TODO 4c:
per-frame work counters in bench.csv, cold/hot timing of 0x4810b0).
Done: src/hal/work.h (SR2_WORK: the Vita's BENCH=1, Linux's WORK=1), counters in src/hle and src/dx6, 20
columns of bench.csv, `vita_bench.py work RUN` (slices, 0x4810b0 cold/warm ns a vertex, a least-squares
fit of the frame time). Linux champ10_1 (build/linux_fast_work, SR2H_BENCH=1, traces/wk_champ10_1): trace and
6/6 shots equal to h4; course 1 (steps 2000-3999) fades ~4 300-4 900 vertices a frame, and its frozen draws
fall 158 → 50 a frame while the bytes copied for the render thread go 63 → 257 KB (the fades unfreeze the
scenery: TODO 3). The console package: build_vita.py --fast-inaccuracy --diagnostics --bench (fast + release + bench is refused
by build_vita.py; the light prof probe, no hot probe), on the card as ux0:/sr2_diag.vpk 3840a265… (sha256
checked). run4 read (study/vita-optimisation.md « champ10_1 run4 »): 0x4810b0 753 ns a vertex (half cache),
~4.5 ms in course 1; the fades break the scenery freeze (frozen draws 170 → 45-65, bytes copied ×3, ~3-4 ms,
lasting after the fades); course 2's sprite pass ~5-7 ms. Next, in order: TODO 3 (freeze vs fades), 0x4810b0's
loop, 0x454cf0's items, 0x1000d440's lit branch.
Done: the freeze and the fades (TODO 3). exe 0x4810b0's routine names each mesh it recolours
(d3d_fade_hint); a frozen faded mesh stays frozen, its next draw carries its colours (fz_mode 4: 8 bytes a
vertex into the frozen copy), the render thread's comparison leaves a faded mesh's colours out, and a
colours-only difference resends them instead of banning the mesh. Linux (build/linux_fast_work, champ10_1,
traces/fd_champ10_1): « found changed » 1 668 → 30, course 1 frozen draws 50 → 117-123 a frame and bytes
copied 258 → 127-141 KB; 18000-22999 copied 141-203 → 94-142 KB. Trace equal, 6/6 shots; probe, menus,
arcade, SALU traces equal, shots equal to h4, gate 1 24/24 (traces/fd_*).
Then 0x4810b0's loop without compare or branch (cblend_fast: the rounding by a double addition of 1.5 x
2^52, |t| <= 100; 400 M random cases equal to cblend_value) and the three streams prefetched 4 vertices
ahead: check champ10_1 1 026 580 calls 0 differ; champ10_1, arcade, SALU traces and shots equal to h4,
gate 1 (traces/pf_*, pfc_champ10_1).
Packages of 347f14a on the card (sha256 checked): ux0:/sr2.vpk 4f39045e… (release) and ux0:/sr2_diag.vpk
49c31043… (fast, light prof probe, bench + work counters). Next: the owner's champ10_1 run5, `vita_bench.py diff
champ_run4 run5` and `work run5`; then TODO 4a (0x454cf0's items), 0x1000d440's lit branch.

**2026-11-07:** the owner's run6 read (run5 on the card is empty; traces/vita_probe_2026-11-07,
study/vita-optimisation.md « champ10_1 run6 »): traces equal to run4; 19.50 → 18.35 ms a frame, over
16.67 ms 46.0 → 42.9 %; course 1 24.9/24.0 → 19.7/20.0 ms (frozen draws 63 → 146, « found changed »
2 308 → 32: the freeze fix holds on the console), 0x4810b0 753 → 305 ns a vertex. Heavy frames left:
course 1 (draw submission ~4.5 ms, fades 1.7) and course 2 (the sprite pass family ~4.5-5 ms, +1.3 ms
of step ❓). Core 1 idle 12-18 ms a frame there. Found: the sampler charges a sample to the last lifted
function *entered* (g_cur_func never put back at return), so MGameD3D 0x10005dd0 (SetTransform
wrapper) shows the draw after it; read [sample] as « where », not own time. The freeze is full from
step ~10 800 (146 « without room », the `freeze_kb` cap 4096). Ranked: 0x454cf0's items exact (then
maybe its vertex fill on core 1), `freeze_kb=8192` console run, 0x4810b0's pre-lit part on core 1
(4b), 0x1000d440's lit branch HLE. Core 2 takes nothing. A hot-probe bench of 347f14a first.
Then (owner): `freeze_kb` 8192 by default; MGameGL 0x1000d440's lit branches as HLE (same slot):
check champ10_1 3.75 M calls, differences ecx alone (new `ecx only` count in the check report);
GAMEHLE=1 champ10_1/arcade/SALU/probe/menus traces and shots identical, gate 1 (traces/lc2_, lw_, lf_*).
bench.csv's `mesh_lit` was double before this change. Packages of 2c365ce on the card (sha256 checked):
ux0:/sr2.vpk ab5c9fe5… (release, fast) and ux0:/sr2_diag.vpk 3785a10d… (fast, light prof probe, bench +
work counters). Next: the owner's champ10_1 run7, `vita_bench.py diff champ_run6 run7`.
TODO.md cleaned (owner): finished and superseded items (M5, M2's leftovers, the NEXT SESSION list of
2026-11-06, M6's Vita items) moved as they stood to study/findings.md « Finished TODO items: M5, M2's
leftovers, the Vita's items to 2026-11-07 »; the open ones rewritten (NEXT SESSION 1-5, M6's Vita list).
study/vita-optimisation.md cleaned (owner): a « Where it stands » summary at the top (the console runs
in two tables, what is done, where it binds, what was measured and not to re-propose); the early plans
and ideas (2026-11-01 to 11-03, sections « Planned optimisations », A-G, « vitaGL's build options ») moved
as they stood to study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`), references updated.

### Where the session of 2026-11-05 ended (read this first)

The Vita's race, `arcade` bench 2500-15000: run22 (morning) 15.38 ms a frame, 16.6 % over
16.67 ms → **run27 (318f304) 14.28 ms, 5.0 %** (course 3 3.4 %), traces equal throughout.
Done today, each checked on Linux (check builds 0 differ, traces/shots equal, gate 1) and
measured on the console where said: 0x452570 batched (+NEON on the Vita, 0 differ over 2 M
centres on the console), the light shader (on), frozen scenery (MGameGL 0x1000d440 HLE;
epoch-tagged marks), the pad as HLE (MGInput 0x10008630, `pad_curve`), the course-3 grid pass
(exe 0x454500 + place_fast), MGameD3D 0x10005170, vitaGL's GC on core 2, the shader cache made
whole + programs made at start-up once with « Loading shaders... » (Dear ImGui, platform/vita/screens/ui.cpp),
MSAA 4x with race frames drawn straight on the display (dbbbff7; menus keep the FBO). 22 of 30
Game HLE routines used. Analyses: why the picture is read back (the .bg loader's lock only).

**Evening (after the owner's run28):** run28 read (dbbbff7, MSAA 4x straight on the display):
traces equal to run27, 14.28 → 14.36 ms a race frame, slow frames 5.0 → 5.5 %: MSAA costs
~0.1 ms, at the edge of one run's noise (study/vita-optimisation.md « run28 »). The slow-frame
tail read again (same file, « The slow frames' tail »): a third of the frames over 20 ms were
the diagnostics' own ([prof] report, frames 9/12/15 mod 120); without them 4.2-4.7 % over
16.67 ms, p99 ~18.3 ms; the real tail is the drawing in dense scenery (draw median 12.6 vs 9.5 ms,
the step unchanged), spread over the scene walk, no single routine. Fixed: options.txt was read
to 1 023 bytes, the template is 1 273 (`buffers`, `pad_curve` uncommented in place were
ignored); now the whole file, spaces allowed, each line set logged `[opt]`. Added for the tail:
frames a diagnostic wrote in are marked (prof.c `sr2_prof_writes`, the hot probe's report),
kept out of the hot probe's slow profile and flagged in bench.csv (`diag`); the probe counts
calls per function in slow frames (`c` lines, hot_spikes.py shows them); `vita_bench.py
report/diff` print a `tail:` block. `buffers` compiles (declared in vitaGL.h).

**Later the same evening:** run29 read (the tail probe, `buffers` 2): `buffers` changes
nothing in lockstep; slow frames are the dense scenery drawing ~50 % more meshes (calls
194-219 against 132-141, same cost per call), median 0.6 ms over budget, p90 2.2; the ~175 ms
gate frames are the bench's lockstep clock (the gate's spin reads it a tick at a time after a
timer re-base), not the game. Levers ranked in study/vita-optimisation.md « run29 » (the lit
meshes' copies first). Graphics (owner): `uv_clamp`, `ckey_fix`, `mipmaps` in fast builds, on
by default; Linux at 1280x720: traces equal, menus identical, race shots smoother (same file,
« The textures' edges and mipmaps »). The owner's lines on a menu logo are not reproduced on
Linux: a console screenshot is needed. Diagnostics app: START+SELECT screenshots to
ux0:data/sr2/port/screenshots/ (emptied at start). Harness: `SR2H_FULLSHOT=1` full-size shots.

**Night (owner: the slow frames' levers 1-3 if the picture is unchanged; then their console
test):** 0x1000db40, exe 0x46cfc0 and 0x45e2f0 as Game HLE (25 of 30): Linux GAMEHLE=1 probe,
menus, arcade, SALU traces equal to the exact build's, gate 1, arcade 1280x720 shots identical;
check build exe 0 differ, MGameGL only ecx off by one (the check's double run of a draw).
`freeze_lit` (lever 1) built, then **off by default**: on the console models and the crowd
flickered (a lit mesh's source is sometimes a buffer the game refills: dozens of meshes at
0x03afcba0). Mipmaps now at a texture's first upload only, `mip_bias` -1.0 (« blurred too
near »). The bench pack is `champ10_1` (copied to the card's port/bench/). Details:
study/vita-optimisation.md « The slow frames' levers 1-3 ».

**Later:** the owner confirmed the flickering gone (freeze_lit off). freeze_lit back on by
default (owner) with a ban of lit source addresses seen with two sizes: Linux shots identical
(arcade 1280x720, champ10_1), traces equal; a warning in src/dx6/README.md and options.txt.
champ10_1 console run read (25.2 ms a frame; study/vita-optimisation.md « champ10_1 on the
console »): its hot code is MGameGL's other lighting kinds (0x1000c700 via c830/c840: cce0's
routine declines them), exe 0x4810b0 + 0x491670 (a colour blend per object), exe 0x454cf0 (a
second grid pass), sr2-patcher's projection (MGameGL 0x10003a80 → 0x1009800f). Found: the
scenery's freeze sees 1 791 colour-only changes in champ10_1 (one stale frame each): to fix.

**Night, continued (owner):** the Game HLE limit is 50 (rules.md, D13). The four champ10_1
candidates done: MGameGL 0x1000c700 (+ cce0's kinds c830/c840, deferred to core 1), exe 0x491670
+ 0x4810b0, exe 0x454cf0, MGameGL 0x10003a80 (sr2-patcher's projection): 30 of 50. Linux: traces
equal (probe, menus, arcade, SALU to the exact build; champ10_1 to the fast build without them),
gate 1, shots identical; the check now counts differences per routine (0 for the new ones but
the known ecx draw counts and 0x46cfc0's double run). study/vita-optimisation.md « The
championship's four candidates ».

**State at the end:** build/vita_pkg/sr2_diag.vpk (sha256 95b3f08f…) and sr2.vpk (release,
9ac74289…) built from this tree, copied to the card (ux0:/sr2_diag.vpk, ux0:/sr2.vpk; sha256
checked, 2026-11-06). The card's bench is champ10_1.

**Next, in order** (the full list: TODO.md « NEXT SESSION », written at the session's end, 2026-11-06): the owner's champ10_1 bench → the
four routines' gains (each kept only with one); the scenery freeze's colour-only changes in
champ10_1 (now made by 0x4810b0: a frozen mesh faded is drawn a frame late); pcrecomp's lighter
calls (B3, last).

### Next, in order

**Vita bench (2026-11-02, later):** `scripts/build_vita.py --bench` replays a scenario
on the console in lockstep and times each frame (platform/vita/README.md « The bench »;
`study/tools/vita_bench.py pack/report/diff`); `study/tools/arm_static.py` counts what the
ARM code of hot functions does (846 memmove of 1 203 calls in the 15 hottest: the x87
stack). Not run on the console yet: next, the owner runs `arcade` twice, then step 1 of
study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « Planned optimisations » (x87 stack), measured with both.
The owner accepts that the Vita's run does not equal the PC's (portable float mode).
First console bench (`traces/vita_bench_2026-11-02`, race): gate 25.1 ms (the trace's
writes then still in it), draw 21.8, the render thread never waited for; the RNG equal to
the oracle for 11 494 steps. Since: the bench's writes buffered and timed apart
(`harness`), the game's own ExitProcess closes it; the console's controls are an XInput
pad (`hal_vita.c`); **PCR-32**, the x87 stack without shifting, exact natively (difftest
378/378, probe, menus, SALU with gate 1, arcade). **Measured on the console
(2026-11-02, `traces/vita_bench_pcr32`, arcade 2500-15000, one run each):** the step
12.92 → 4.32 ms, draw 22.23 → 19.53, a frame (bench writes apart) 35.93 → 24.63 ms;
both traces equal over every step. The drawing is now the larger half. **PCR-33**
(same day): the recentring out of line and cold, the `g_icall_*` ring off on the Vita;
exact (difftest 378/378; Linux with the Vita's options: probe, menus, SALU gate 1,
arcade equal); 15 hottest 30 136 → 26 673 ARM instructions; on the console only −2 %
(frame 24.63 → 24.12 ms, traces equal). Then (same evening): the title's 156 ms a frame was a GPU readback at every Lock of
the back buffer; two exact shortcuts in src/dx6/d3d.c (Lock after a whole clear, Unlock
unchanged), pictures equal; the d-pad steers, the right stick is an analog throttle and
brake, `[pad]` logs the stick's travel. Packages on the card, not run. Then the vitaGL pass: `scripts/setup_vita.py` builds vitaGL and its libraries
at pinned commits with our flags (the Makefile links them), and gfx_gl.c caches the
GL state (same pictures, 44 shots). Then (owner) the Vita at its screen's
size, 960x544 or 724x544 only (platform/vita/screens/resolution.c), and the opaque draws
sorted by texture behind `--fast-inaccuracy` (`build/vita_fast`). Then the Options → Device Settings crash:
a patcher return address the lift lacked (patch_sites.py seeds base-relative jumps now).
The owner wants two packages: `--fast-inaccuracy` and `--fast-inaccuracy --diagnostics
--bench`; build_vita.py runs setup_vita.py first; the Vita Makefile tracks the lift's
options (lift.flag, mods.flag). Both are on the card (`ux0:/sr2_fast.vpk`, `ux0:/sr2_fast_diag_bench.vpk`); the link redone with padding when vita-elf-create has no room (elf_room.sh). Next: the console with those two (TODO.md M6). **2026-11-03:** their runs read (`traces/vita_bench_fast/`): race 24.98 ms a frame at 960x544 (run4 24.12 at 640x480), render wait 0.03, traces equal; the title still 137 ms: at 960x544 it is a stretched Blt, whose 64-bit division per pixel is now out of the loop (exact, 3 000 random cases). Plan: study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « The plan of 2026-11-03 »; on the card the two packages rebuilt, a `--hotprobe --bench` package next. Then (owner, no console time): the hot list of a race (study/tools/hot_split.py, the table in study/vita-optimisation.md), the **game HLE** (rules.md « Game HLE », design D13, at most 20, fast-inaccuracy builds only): src/hle, `0x478390` first, checked call by call (0 differ over arcade and SALU) and the traces equal with it on; and the back buffer's conversion moved to the render thread (hal_gfx_job_space; menus and probe shots equal with the thread on). Then the HLE in the DLLs (a module flag, the file linked into the DLL): MGameGL 0x1000c5f0/c850 (vertex colour) and 0x10003e30/3bf0 (sphere culling), then exe 0x477700 (a triangle's normal) 0x4785a0 (a walk across triangles), 0x479990 (a point through the matrix) and the three rotations 0x4797b0/0x479850/0x4798f0: 11 routines of 20, and the textures' conversion on the render thread too (hal_gfx_texture_id; 26 shots equal with the thread on), 0 differ over 43 M (arcade) and 97 M (SALU) checked calls. The packages built at 08:27/08:33 from 4e3d699 (build/vita_fast, build/vita_fast_diag_bench) and build/vita_hot_bench are on the card since 2026-11-03 (ux0:/sr2_hot_bench.vpk, sr2_fast_diag_bench.vpk, sr2_fast.vpk; sha256 checked). Only two console apps from now on (owner, 2026-11-03): build_vita.py makes `release` (SRCH00002, build/vita_pkg/sr2.vpk) or `diagnostics` (SRCH90002, build/vita_pkg/sr2_diag.vpk: anything with a probe, bench or GPU profile); the kind is in sr2.log's first line. The title screen's 6 fps: 93 % of core 0 in Title's .sr2 code (sr2-patcher's, 0x10131000 per row, 0x10131622 per pixel, 308 000 calls a frame), not the render thread: now the 12th HLE routine (Title:0x10131000, src/hle/Title_hle.c; check 0 differ on menus, menus 9/9 shots and trace equal), and d3d.c's Lock of a just-cleared target fills the surface with the converted colour directly (was 13 ms a title frame of byte-wise conversion on the Vita; menus 9/9 equal on the exact and HLE builds). Then MGameGL 0x1000c2d0 (point lights), 0x1000c870, 0x1000cce0 (the vertex loop, its lighting calls native): 15 HLE routines; the check now puts back and compares the memory each routine writes (hle_touch); 0 differ over probe, arcade, SALU; probe/arcade/SALU/menus shots and traces equal with GAMEHLE=1. The GPU run (run8, traces/vita_gpu_2026-11-03): vitaGL waits 0.45 ms a race frame for the GPU; the GPU is not the bound, core 0 is. exe 0x452af0 too (16 routines; its COM call's target looked up once, kept while sr2_modules_gen holds; 0 differ over 18.8 M arcade and 75.9 M SALU calls; shots and traces equal). The two apps of 8814c6c (16 routines: Title, lighting, 0x452af0) are on the card (sr2.vpk 22:10, sr2_diag.vpk 22:16, sha256 checked). Measured (run9, traces/vita_hle_2026-11-03): title 140.3 → 36.0 ms a frame, race 24.58 → 22.97 ms (guest −2.0 ms; render wait +1.0 ms: core 1 starts to show). Then core 1: the vertex transform moved to the vertex shader in fast builds (one matrix per draw; study/vita-optimisation.md « The vertex transform on the GPU »; Linux fast shots RMSE ≤ 0.08 %, traces equal; the packages of 1614a71 on the card 22:45; measured 2026-11-04, run11 in traces/vita_xform_2026-11-04: race 22.98 → 22.10 ms a frame, render wait 2.80 → 2.01, core 1's xform 5.1 → 2.0 ms, trace equal; title 36.2 → 37.3 ❓). Next: the console's measure of it, per-routine gains (a routine without one is removed: rules.md « Game HLE »), then the last 4 slots (exe 0x452570 is the next by the run7 table: one call a frame, two COM calls and 0x46d240 in its second half). The hot bench ran (run7, traces/vita_hot_2026-11-03): the race's own time per function in study/vita-optimisation.md « The console's hot profile of 2026-11-03 » (study/tools/hot_now.py; the gate's own samples are the bench harness); next HLE candidates exe 0x452af0/0x452570 and MGameGL 0x1000cce0/c2d0/c870. A fourth package, on the card as ux0:/sr2_gpu_bench.vpk (SRCH20003: build_vita.py --fast-inaccuracy --diagnostics --bench --gpu-profile; vitaGL with HAVE_PROFILING+LOG_ERRORS from setup_vita.py --profile gpuprof, installed apart in extern/vitagl/install-gpuprof; its messages in sr2.log as [vgl] lines through --wrap=sceClibPrintf, platform/vita/system/vgl_log.c), for the GPU's wait. vitaGL's make options read against gfx_gl.c (study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « vitaGL's build options »): core-1-only flags gain nothing while the render wait is 0.03 ms; HAVE_PROFILING (GPU wait) is the next diag; the FBO→screen blit is the GPU-side lead. The console tests waiting: TODO.md M6 « Console tests waiting ». The game caps itself at 60 fps (the gate spins on
QueryPerformanceCounter); only the bench, in lockstep, runs unpaced. Vsync stays off
(owner: later). pcrecomp's difftest.py needs `-lm` here: `RECOMP_CC` a gcc wrapper.
Which run is which: run3's sr2.log carries build 16:34:58 (build/vita_bench, after);
run2 is the before package (the owner's order); run1 stopped at step 3012.

3. M2's leftovers: all closed 2026-11-02 (TODO.md), but the pointers into DLLs, measured and left (4 of 2 148 masked words). Code integrity covers the exe and 19 DLLs: 0 bytes changed in known code. A whole-lift UBSan build at `-O1` takes 10.6 GB in one `cc1`, which killed VS Code that day: such builds run at `-O0` under a `systemd-run` memory cap.
4. M6 (the Vita: a per-function profile first), M7, then the final polish
   (#21, #26, widescreen details).

### Findings of the session of 2026-11-01

Detail: `study/log/2026-10-31.md` (continued on 2026-11-01).
- **The target takes the patcher's improvements** (owner): the pad did
  nothing natively because the old target had no xinput patch.
- **Lifting the patcher's code**: it is reached only by computed jumps and
  pointers (continuations after patched jumps, .sr2 entry tables, vtable
  entries swapped for .sr2 functions, entry points and exports moved into
  .sr2) and one `ret` to a continuation written over the return address
  (MGameD3D; PCR-25 `--computed-ret`). study/tools/patch_sites.py seeds
  the rest.
- **XInput** natively (src/dx6/xinput.c, PCR-26): the owner's pad works.
- **The oracle saw the host's pad**: under Wine, XInput reads real pads
  through winebus on any display; a press during the owner's test paused
  five running scenarios. setup.py turns winebus's sources off.
- **win32hle**: its .ini reader ignored SR2.CFG's `key = value` lines
  (PCR-28; the resolution and the pad bindings read as defaults), and a
  slot's exe link resolved to games/Raw_Comparison, so native runs read the
  reference copy's SR2.CFG and saves (PCR-29; the copy checked untouched).
- **Widescreen**: the render target follows the game's size (hal_gfx_resize),
  the title's composed picture needs a stretched Blt (linear, as Wine),
  the window is centred.
- **Sound**: src/dx6/dsound.c (from win32hle's, MIT) on hal_audio_open;
  only when played. Its QueryInterface refuses IKsPropertySet, which
  MGSound asks for and win32hle's generic QI would have faked.
- **The Vita**: -O2 with registers as locals and plain memory (parity on
  Linux), PCR-27 (32-bit divisions: the Cortex-A9 has no divide), cores
  pinned: a race step 37 → 18.7 ms, 6 → 12–14 fps.
- **My own mistakes**, written down: `pkill -f` / `pgrep -f` matched their own shell (three times: wait loops that never end, kills that kill the caller),
  and a manual test opened a window on an oracle slot's display (:97) and
  then killed it, losing one run (delta16v-1, rerun).

### Findings of the session of 2026-11-02

Detail: `study/log/2026-11-02.md`.
- **The console's profile** (race with opponents): the step is 70 % of the frame, the
  walk 22 %; `0x478390` 23.35 ms a frame, 24× its PC time: every `fld`/`fstp` shifts the
  whole x87 stack in global memory (`fp_push_impl`), the likely reason, not yet tested.
- **The PC misled twice**: with one car it showed the walk above the step (the console
  says the reverse); and `0x47bed0`, droppable on SALU, diverges on `arcade`. Only
  `0x452570` and `0x46cfc0` (4.8 ms) pass both.
- Guest sound code is under 1 % on the PC: little to move. `0x442730` first read as a
  sound update: it is a game update that reaches sound calls.
- **The Vita's freezes**: blamed first on the render thread's 32 KB stack, wrongly
  (no measurement; 1 MB stays anyway). The stall report showed a lost wake-up, both
  threads asleep with the state correct, and that its own broadcast had turned the
  endless freeze into 3 s ones.
- **My own mistakes**, written down: the first effects runs read wrong, the import class by a name list that
  missed `dev::`, then a table of 512 shims that dropped every COM method
  silently (the shim index goes beyond); the main loop tagged "graphics" for
  reaching D3D.

## Session findings moved from HANDOFF.md (2026-11-07 to 2026-11-12)

HANDOFF.md rewritten on 2026-11-12 (owner: clean the code and the docs). Its state and
session narrative of 2026-11-07 to 2026-11-12, as it stood (headings one level down);
« What not to re-propose » stayed in HANDOFF.md. Session detail: study/log/2026-11-0*.md,
study/log/2026-11-1*.md; the Vita's measurements: study/vita-optimisation.md.

### State (2026-11-07)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's; question #21's small picture differences left for the final polish |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

**The oracle**: requalified 2026-11-01 on the current target and 2026-11-02
with the fixed lockstep clock; every baseline rewritten then.

**Natively on Linux**: the exact build equals every baseline (25 scenarios,
2026-11-01/02). Every change since is checked on probe, menus, arcade and SALU
(traces, shots, gate 1), and champ10_1 for the championship's routines; the
fast build (`FAST=1 GAMEHLE=1`) against its own fast baselines (`traces/pf_*`,
`fd_*`, the newest `lf_*`, `lw_champ10_1`).

**pcrecomp**: 40 local patches (patches/modification_pc_recomp.md).

**The PS Vita** (study/vita-optimisation.md « Where it stands »): two apps
(`build_vita.py`: release SRCH00002, diagnostics SRCH90002). Race on the console:
arcade 14.3 ms a frame, 5 % of frames over 16.67 ms; champ10_1 18.35 ms, 43 % (two
dense courses at 20-23.6 ms). Core 0 binds; core 1 has 12-18 ms free. 33 of 80 Game
HLE routines (fast builds; src/hle/README.md, their proofs and cores).
How the game runs there: platform/vita/docs/pipeline.html (French).

### Where the last session ended (2026-11-09): the readable layer started

Owner's decisions: Game HLE cap **80**, sr2-patcher's code counted (`patcher_*` names);
one translation unit per module; names in full words. Detail: study/log/2026-11-09.md.

Done, each proved without a behaviour change (HLE objects identical function by
function over 9 Linux/Vita configurations, or a check run):
- `src/hle/` split by module and subsystem (README « Files »); `hle_common.h` into
  `hle_helpers.h` + `hle_dispatch.h`; the check's counters sized to 80.
- `analysis/hle/registry.toml`: the 33 routines (30 game, 3 patcher), named in
  `analysis/<module>/symbols.toml`. `tools/hle/gen_registry.py` generates game_hle.h's
  lists and the README's tables (`--check` in CI). Specs: `docs/game/hle/`.
- First structs (`analysis/exe/structs.toml`) and `src/game/types.h`
  (`tools/structs/gen_types.py`, unit test `types`); naming data from proof:
  docs/readable-layer.md §4a.
- sr2-patcher is MIT: rewriting it is allowed; its and pcrecomp's notices now ship in
  the vpk. Not shipped yet: math-neon, vitaGL/vitaShaRK (LGPL), SceShaccCgExt (GPL)
  notices — the owner's call before any public vpk.
- References to the owner's other recompilation project removed.
- Long files split where they hold separate subsystems, in place (the file includes its
  parts, one translation unit, the same objects: 18 compared over 6 Linux/Vita builds):
  `src/dx6/d3d.c` 1 919 → 745 lines (`d3d/`: lighting, surfaces, native_bg, defer_light,
  freeze, vstat), `src/dx6/dx6.c` 1 172 → 237 (`com/`: surface, direct3d, ddraw),
  `platform/gl/gfx_gl.c` 1 372 → 896 (`gfx_gl/`: programs, batch). Not split: the test
  hook (requalification), sr2trace.c (shared with the hook), the files under ~700 lines.
- Seven globals the shims read named in analysis/exe/symbols.toml: `race_block`,
  `mgamegl_device`, `mgamed3d_device`, `scene_list_on`, `scene_list_count`,
  `scene_visibility_table`, `colour_fade_on`; proofs by computation (checked shims) and
  by dumps in a race (traces/hg9_arcade, study scenario hle_globals). Not named, not
  proved: 0x50b110's object (0x4d6e18), 0x50afdc, 0x505200, 0x5b9584, 0x4e67e4.
- `src/game/globals.h` generated from symbols.toml (`G_<NAME>`, addresses, not
  variables); the exe shims use them instead of the numbers (45 objects identical).
- analysis/exe/symbols.toml had 0x4fda28 twice (`sector_times_ms`, `result_sectors`):
  merged into `result_sectors` with both proofs.
- Cleanup pass (owner): docs condensed; measurements, run numbers and owner/date
  attributions out of code comments (comments only, objects identical). The shims' ABI
  comments, rules.md, design.md's decision records and study/ kept.
- Check build (traces/hc9_*): probe, menus, arcade, SALU 0 differ but the known
  « ecx only » of MGameGL 0x1000d440/db40.

- The first kernels: `src/game/matrix.c` (0x479990 and the three rotations), called by
  their shims in `src/hle/exe/matrix.c`. Check arcade/SALU/probe 0 differ (traces/kc9_*);
  fast build probe, menus, arcade, SALU traces and shots identical to traces/lf_*, gate 1
  24/24 (traces/kf9_*). Console not measured.
- Kernel `ground_triangle_normal` (exe 0x477700, `src/game/terrain.c`; structs point3,
  triangle_corners): check 0 differ, 0 declined (traces/knc_*); fast traces and shots
  identical, gate 1 (traces/knf_*). Console not measured. The kernels so far compute
  what the shims did, so no speed is expected from them alone: the gain comes when a
  rewritten caller calls them without the shim (TODO.md « NOW »).
- Kernels `ground_find_triangle` (0x478390) and `ground_walk_triangle` (0x4785a0) in
  `src/game/terrain.c` (kernels follow guest pointers with `GUEST()`): check 0 differ,
  fast traces and shots identical, gate 1 (traces/kwc_*, kwf_*).
- Vita defaults (owner, 2026-11-09, while the console's speed is short): `msaa` 0 (was
  4) and `mipmaps` 0 (was 2; the PC keeps 2, its fast baselines' shots are taken so).
  options.txt `msaa=4` / `mipmaps=2` put them back.
- The terrain's caller native: exe 0x479040 `ground_contact`, 0x4784b0
  `ground_locate_triangle`, 0x477830 `ground_contact_from_triangle` (36 of 80), calling
  the terrain's shims straight away. Fast build traces and shots identical, gate 1
  (traces/kcf_*). The check shows 2-9 % of 0x479040's calls different, a check artefact:
  the same with the lifted code run twice (traces/kxc_*). Console not measured: the
  family is ~3 % of core 0 (champ10_1 run3), so expect 0.1-0.3 ms a frame at most.

- The owner's champ10_1 run8 of 2c365ce read (traces/vita_probe_2026-11-09): traces equal
  to run6, 18.35 → 18.28 ms a frame (neutral), the freeze's store no longer full (0
  refused); study/vita-optimisation.md « champ10_1 run8 ».

On the card: ux0:/sr2_diag.vpk e32a63cb… (fast, prof probe, bench + work counters),
built from 12cfdc8 (the terrain's kernels and caller; the tree also held another
session's uncommitted hot-probe edits, all under SR2_HOTPROBE, so not in this build);
ux0:/sr2.vpk ab5c9fe5… (release, fast, from 2c365ce). Bench `champ10_1`: the next run
measures the terrain's caller against run8 (expect 0.1-0.3 ms a frame at most).

- champ10_1's first race analysed (owner: the peaks, the hot functions for the readable
  layer; study/vita-optimisation.md « champ10_1's first race »). New: the hot probe counts
  every function's calls in each frame (`SR2HP_CALLS=from-to`, build_hotprobe.py `--fast`),
  read against a console bench by study/tools/call_spikes.py (traces/cs9_champ10_1, trace
  equal to lw_champ10_1). Found: the plateau (steps 2000-3749, +5.8 ms) is led by exe
  0x4810b0 (+1.28 ms) then src/dx6's draw path (+0.9, host); 29 isolated peaks (+12 ms) are
  deterministic but call the same functions as their neighbours: host work, not for HLE.
  Readable-layer candidates: 0x491670 then 0x4810b0 (kernels; the gain comes from the core-1
  move, NEXT SESSION 3b).

- run9 (diag of 12cfdc8, the owner's reference) = run8 (steps 1500-9000 16.22 against 16.14 ms).
  The first race's isolated peaks: at their steps src/dx6 does the same work as around them
  (new bench columns dx6_*_ns, list_bytes, fz_new, cmp_bytes; Linux traces/cw9_champ10_1), so
  the cost is the console's platform ❓. On the card: ux0:/sr2_diag.vpk 6b59c615… (hot probe
  with SR2HP_SPIKE_REL=6000, bench + these columns), to run on bench champ10_1.

- Kernels `color_lerp_*` and `mesh_color_fade` (exe 0x491670, 0x4810b0's loop; src/game/color.c,
  structs mesh_vertex, mesh): unit test tests/unit/test_color.c (3.9 M cases, 0 differ), check 0 differ
  (champ10_1 to frame 5958, arcade, SALU), fast probe/menus/arcade/SALU/champ10_1 traces and shots
  identical, gate 1 (traces/kff_*, kfc_*). The check build stalls on champ10_1 at frame 5958 with or
  without them (TODO). build/linux_hlecheck now holds HEAD~'s fade.c: rebuild it before a check.
- Of the kernels only mesh_color_fade may leave core 0 (docs/game/hle/exe/fade.md); the matrix and
  terrain answers are read at once.
- docs/game/hle/README.md « Role in the game »: each routine's role with ✅/🔶/❓ (owner); the open
  ones are study/questions.md #28. src/hle/README.md links it.

- run11 (the console, the probes above): the first race's isolated peaks are sr2.log's lines written
  to the memory card by core 0 (the diag self-check, the freeze's « found changed », in the release
  too). platform/vita/system/log.c writes the log from a core-2 thread (`log_sync=1` to undo). On the card:
  ux0:/sr2_diag.vpk 5bbb73cb… (hot probe + bench, with it): to run on bench champ10_1.

- Graphics against logic (owner): study/graphics-vs-logic.md. The hot probe tags each function's
  calls under the step or not (SR2HP_TAG; frame_split.py); 1 444 functions under the step only
  (2.45 ms on the console), 353 outside only (~7 ms without the harness), 214 both. Outside the step
  is not graphics only (0x47bed0's writes are read by the step). Pass 2 (effects + drop runs) to do.

- run12 (console, sr2.log from core 2): race 1's isolated peaks 23 → 6 (the six at the race's start
  and finish), p99 47.0 → 32.1 ms. study/vita-optimisation.md « run12 ».
- traces/ compressed (owner: clean the disk): the run logs over 100 MB gzipped (50 files), 58 → 13 GB,
  nothing deleted; read them with zgrep.

- The check build's stall on champ10_1 found: the check ran exe 0x479040, 0x4784b0, 0x477830 twice
  (native, then lifted); their native code calls lifted code whose writes hle_touch cannot undo, so
  the game itself changed (trace from step 2233, a different race, the stall at 5958). They are now
  HLE_TRACE_ONLY (src/hle/hle_dispatch.h): run natively only in the check. traces/ktc_champ10_1:
  trace identical to rg_champ10_1 over the whole run; 0x4810b0 1 026 580, 0x491670 1 626 611 calls,
  0 differ. A check build's shots always differ (hc7 too: draws submitted by both runs).
- Mixed functions (owner: frame-side code whose writes the step reads, « both graphics and logic »):
  the effects probe now records each escape's 16-byte block (A lines); build/linux_fx being built.

- Heavy maps, lever 1 done on Linux: exe 0x4810b0's fades made on the render thread
  (d3d_fade_defer/flush, fz_mode 5, fd_apply for MGameGL's lit path; 93 % of champ10_1's fades,
  15 688 of 228 612 left on core 0), traces and shots identical, gate 1, check clean
  (docs/game/hle/exe/fade.md « On core 1 »). Console: to measure. Lever 4 stage B put off (TODO).
- Mixed functions, pass 2 (study/graphics-vs-logic.md): the frame side's roots are mostly mixed;
  the bridges named (0x418f30 → 0x457c50 via 0x4d6dd0, 0x47b470 → the step, 0x425170 → the
  particles, 0x4036e0's terrain queries, 0x44c430 → 0x449db0). study/tools/mixed.py.
- Lever 4 studied (scratch study, to fold into docs/game/hle/exe/sprites.md when written): every
  per-item device method of 0x454cf0 can run natively, exactly; the state caches and the draw stay.
- traces/kdc_arcade and kdc_replay_salu held another session's check logs (wine.log.gz, kept);
  this session's validation overwrote their trace.txt, run.json, events.txt and shots, and its own
  files are now in traces/kd2c_*.

- Heavy maps, lever 4 stage A: the sprite pass's 3D device methods run natively
  (src/hle/MGameGL/device.c, sr2_hle_gl_method_at; docs/game/hle/exe/sprites.md): check clean,
  fast traces and shots identical, gate 1. Stage B (items on locals, then the batch) next.
- Mixed functions read (study/graphics-vs-logic.md « The bridges read »): a view-distance threshold
  set by the draw (0x418f30 → +0x88 of [0x50afdc]) and used by the step (0x457c50); the particles'
  ground clamp made only when drawn (0x425170: the pacing dependency's cause); a class's detail
  level and visibility chosen in its draw method (0x44c430 → 0x449db0).

- A proposal for moving the drawing to core 1 (study/graphics-vs-logic.md « Toward the drawing
  on core 1 », c395c62): for the owner's decision. (c395c62 was committed without HANDOFF by a
  bypass in a script: this commit carries it.)

- Vita packages of ec75299 (the fades on core 1, the lit path's fades, the sprite pass's device
  methods, sr2.log from core 2), not on the card (not mounted): build/vita_pkg/sr2_diag.vpk
  933fbbb4… (hot probe + bench, as run12) and sr2.vpk 4a205ad6… (release, fast). To copy to ux0:/ and
  run the bench champ10_1 against run12; then a release run (TODO « NEXT SESSION » 5).

- Correction: five roots of the mixed-function pass run under the step (pass 1's first tagging
  was wrong when they were picked): 0x4036e0 (the car's dynamics: its caller 0x4142b0 copies its
  result to the car's position), 0x449db0, 0x453d20, 0x47af90, 0x4547b0. The four bridges stand.

- run13 (console, ec75299): slower (19.94 → 21.82 ms), course 1's d3d_draw 3.5 → 13.5 ms: the fades'
  list scanned at each draw grew without end. Fixed (sorted list, binary search): Linux traces and
  shots identical, 0 scans. study/vita-optimisation.md « run13 ». Not yet on the console.

- Mixed functions, complete pass (study/graphics-vs-logic.md « Pass 2 complete »): of 281 frame-side
  race functions, 69 hybrid, 96 likely graphics, 51 graphics, 65 no escape (traces/fxall).
- exe 0x425170 `strip_build` as Game HLE with its kernel src/game/strip.c (37 of 80): check 0 differ
  over arcade, SALU, champ10_1; fast traces and shots identical, gate 1.

- Which core for every HLE routine and kernel (owner): none more can leave core 0 as it is without a
  frame of latency (answers awaited, lifted code called, writes read on core 0); the lever left is a
  native draw (D14) of the sprites, strip and grid passes (TODO 5). Registry core_why updated.

- Vita packages of bcccec0 (the fades' list sorted after run13, exe 0x425170 as HLE, all above), not
  on the card (not mounted): build/vita_pkg/sr2_diag.vpk e08cbff0… (hot probe + bench, as run12/13) and
  sr2.vpk f9a15056… (release, fast). To copy to ux0:/ and run the bench champ10_1 against run12 (the
  reference: run13's regression should be gone).

- The 51 pure graphics functions' calls a frame (study/graphics-vs-logic.md, last section): the
  drawing is four native functions at one call a mesh (100-150 a frame); 35 of the 51 run once a
  frame or less.
  Their time on core 0 (run13, estimates): the meshes' drawing ~4 ms a frame on average, ~12 ms in the
  busiest section (~30 µs a mesh, src/dx6 included); the scene walk's object draws ~1 ms (2-4 at
  worst); the result screen's 0x1000d290/0x1000cf30 up to ~6 ms in their window; the rest < 0.5 ms.

- run14 (console) ran run13's build (ec75299, sr2.log's build line): bcccec0's vpk was copied to the
  card but not installed. Same figures as run13; the sorted fades' list still to measure.

- run15 (console, bcccec0 installed): whole run 19.17 ms a frame (run12 19.65, run13 21.48), the best
  so far; race 1 18.55 → 18.24, races 2-3 25.56 → 24.52; d3d_draw back to 3.5 ms in race 1 (0 scans).

- TODO 5, the sprite pass (exe 0x454cf0) drawn natively in fast builds: culled on core 0
  (src/game/sprites.c on a snapshot), its vertices and sr2-patcher's 2D placement made on the
  render thread (src/dx6 d3d_draw_gen, new). Kernel proof: sprites_verify champ10_1 1 033 309 items,
  0 differ; native: fast probe, menus, arcade, SALU, champ10_1 traces and shots identical, gate 1;
  champ10_1 1280x720 (placement on) trace and full shots identical to the lifted draw (traces/kq*).
- MGameGL 0x1000cf30 (faces_light, routine 38 of 80): the models of four-vertex faces before each
  race's start (console run13: 12.3 ms a frame there), with 0x1000de00 and 0x1000c960 natively.
  Check champ10_1 13 750 calls 0 differ (arcade, SALU: not called); 0x1000d290 left lifted (14 ms
  own in a 10 s window: a wrapper).
- Mistake: the validation tag « kf » overwrote 2026-11-09's kfc_*/kff_* (cited above for exe
  0x4810b0, and by TODO and fade.md): kff_* are gone, kfc_* keep only their wine.log.gz. Their
  results stay in the notes (study/log/2026-11-10.md). Scratch scripts now refuse a used tag.

- Vita build of e70903b stopped by the owner: build/vita_pkg/sr2_diag.vpk of e70903b (7c1108ba…) was
  done, not copied (card unplugged); sr2.vpk still 747b8a7's (the release build interrupted).
- Vita packages of 747b8a7 on the card (sha256 checked): ux0:/sr2_diag.vpk d7a488a3… (hot probe +
  bench; sr2.log's build line « linked 2026-11-10 19:43:29, commit 747b8a7 ») and ux0:/sr2.vpk
  a59fec3c… (release, fast). To install from VitaShell, then the champ10_1 bench against run15.

- run16 (console, 747b8a7): whole run 18.80 ms a frame (run15 19.17); before a start 26.05 → 22.60
  (0x1000cf30), race 2 in the rain 25.60 → 23.26 (the sprites on core 1); the untouched sections
  1-2 % slower, logic included: variation to watch (study/vita-optimisation.md « run16 »).

- 0x1000cf30 extended (run16 showed it declining two thirds of its calls): 0x1000de30 with
  0x1000c680, and faces lit by 0x1000c5f0; champ10_1 none declined, check 13 750 calls 0 differ, fast
  traces and shots identical, gate 1 (traces/mqc_*, mqf_*). Console gain to measure.
- The owner's red turn arrow on the podium after race 2 (Vita screenshot, traces/vita_probe_2026-11-10/
  shots): on Linux too, in the fast build with or without the native sprites and in the exact build
  (traces/krn_podium, kro_podium, kre_podium) **and in the oracle** (kro2_oracle_podium, the patched
  game under Wine): the target's own behaviour, reproduced (docs/issues.md « Bugs of the original »).

**Next:** TODO.md « NEXT, in order » (review of 2026-11-09 evening): the console bench of the
async log, the check stall, the fades on core 1, the frame pacing (owner), graphics pass 2.

- Copies and NEON on the Vita, a pass over the code (study/vita-optimisation.md, last section): core 0
  copies a lit mesh three times (hle_cce0's memmove 170 KB, the job 103 KB, light_still's memcmp
  57 KB a frame in course 1); memcmp is newlib's slow C; the lifted small `rep movsd` are calls to
  memmove; exe 0x452570's batch walks its 48 KB list twice. Four levers ranked there: 2, 1 and 4 done below, 3 not needed.

- Lever 2 of the copies/NEON pass done: exe 0x452570's list read once (its last entry with a model
  found from the end) and MGameGL's e30_batch giving whole verdicts four at a time (NEON on the Vita,
  src/hle/neon_emu.h lane by lane on the PC so its traces test the same code). Check champ10_1 0 differ,
  fast traces and shots identical, gate 1 (traces/nvc_*, nvf_*; docs/game/hle/MGameGL/cull.md). Console
  not measured (owner: no Vita test now); the diagnostics app's self-check counts NEON against scalar.

- Lever 1 done (`lit_direct`, fast builds, on by default): the deferred vertex loop no longer copies
  its vertices to the output array; a stamp in the array's first word tells the draw to read the
  source; faces.c and lifted writes remove the stamp. Proof runs with the array poisoned (0xFF):
  traces and shots identical over arcade, SALU, champ10_1 (traces/ldf_*, ldp_*), gate 1. Lever 3
  (NEON memcmp for light_still) is therefore not needed for these draws. Console not measured.

- Lever 4 done (pcrecomp PCR-41, every build): a lifted `rep movs` of a constant size up to 64 bytes
  is copied inline element by element instead of calling memmove (the Vita: sceClibMemmove).
  Exact by construction; fresh Linux builds: exact runs match the oracle's baselines on all five
  scenarios, fast traces and shots identical, gate 1 (traces/rqe_*, rqf_*). The four levers of the
  copies/NEON pass are done or not needed (lever 3); none measured on the console yet.

### 2026-11-11: steps 1 and 2 of the slow-frames plan (no console)

The plan read from run16 (champ10_1; study/vita-optimisation.md « Steps 1 and 2 of the
slow-frames plan »). Owner: « do steps 1 and 2 », no Vita bench. Measured on the PC by the game
thread's instruction count (study/tools/perf_ins.py, the fast build at -O2 under perf): oi0 → oi3
−3.2 %. Each change: GAMEHLE=check 0 differ over arcade, SALU, champ10_1 for its routines; fast
probe, menus, arcade, SALU, champ10_1 traces and shots identical to lf_*/lw_champ10_1, gate 1
(traces/w1*, w3*, w4*). 44 of 80 Game HLE routines.
- src/dx6: dxrec's arguments evaluated only while it records; the freeze tables' probes
  prefetched from the frame before's draw order; `mul` in NEON (fast builds, a guard for the
  same bits; slower on the PC through neon_emu.h).
- MGameD3D 0x10005170 calls `d3d_draw` directly; new 0x10005dd0 (the world matrix → `d3d_transform`).
- exe: 0x477600 with 0x4770b0 (the walls' edges, x87), 0x47bed0 (the scene walk, its exchange
  sort native), 0x46d240 (the scene list's quads), 0x47c050 (the scene's nodes), 0x45a310 (race 2's
  view check); MGameGL's 0x1000fa80/0x10003da0 natively for the last three (`gl_method_at`).
- Every module's HLE dispatcher: a hash made at load instead of a scan (traces/w4f_*).
- Not done: 1b (the fades left on core 0 are 6.9 %, ~0.05 ms), 2b (the grid passes' MGameGL +0x70
  family, four builders: the next candidate). Console gain: to measure (the next bench against run16).
- Check artefact found: an argument slot reused as scratch beyond the check's window must be
  named by hle_touch (0x46d240's count: traces/w2c_* differed, w3c_* do not).
- Vita packages of 2f34a39 built, not on the card (the owner had no console): build/vita_pkg/
  sr2_diag.vpk 0b8f8bce… (hot probe + bench, as run16) and sr2.vpk 67eece63… (release, fast). The
  NEON `mul` checked in the object (q-register vmul/vadd, no fused multiply-add). To copy to ux0:/,
  install, and bench champ10_1 against run16.

- Step 2b (owner: « do 2b »), the grid pass's native draw (exe 0x454500, fast builds, option
  `native_grid`): each item's depth test and the batch's counters on core 0, its quad made on the
  render thread (`d3d_draw_gen_indexed`). grid_verify 0 differ over 1.2 M quads; traces and
  shots identical, gate 1 (traces/g1*, g3*); arcade's game thread −1.9 % of its instructions.
  0x4547b0 draws nothing (its items are the native sprites'); the strip 0x425170 not done (0.11 ms,
  mostly the visibility and the clamp that stay on core 0). Fixed: the render thread could read
  guest memory freed at a stage change (crash under perf, arcade frame 1411): the freeze's reset
  waits for the render thread's queue (`hal_gfx_sync`).
- Vita packages of c5cb76d built, not on the card: build/vita_pkg/sr2_diag.vpk 4f1fd262… (hot probe +
  bench) and sr2.vpk c9be9884… (release, fast). The bench to run: champ10_1 and arcade against run16.

- **run17 on the console** (the owner, sr2_diag of 2f34a39 = steps 1-2): traces equal to run16 over
  every step; 19.05 → 17.96 ms a frame, over 16.67 ms 59 → 47 %; race 1 dense 20.9 → 19.1, race 1's
  start 17.2 → 15.5, flat 15.9 → 15.1, race 2 23.1 → 21.9 (study/vita-optimisation.md « run17 »).
  c5cb76d's packages (2b's grid, the freeze's sync) copied to the card for the next bench.

- TODO.md « NEXT — the slow frames' plan » rewritten (owner): step 3 (pcrecomp's lighter calls) now,
  the other ideas kept there, and a study of why the logic reads the visibility verdicts
  (study/questions.md #29).

- **Step 3, PCR-42** (pcrecomp: registers and flags in one structure `g_cpu`, `g_mem_base` a local of
  each lifted function, the rewritten-return path out of line): exact by construction; Linux exact
  builds (default and Vita flags) match the oracle's baselines, fast builds identical, gate 1
  (traces/p1f_*, p2f_*, p3e_*, q4e_*); game thread −6.0 % instructions (Vita flags, champ10_1). Both
  Makefiles take it (`PCR42=0` turns it off for a comparison). **Not built for the Vita** (owner: no
  packages now): the next Vita build is its first test there (a missed object without the flag does
  not link: it would say so).

- **The sphere test and the logic** (owner's question; analysis/exe/visibility_logic.md): MGameGL
  0x10003e30 serves the drawing only. All its callers run outside the step; forcing every verdict
  to « visible » (`e30_force`) leaves arcade, SALU, champ10_1 identical (traces/vf_*); the « 45 118
  step-side reads » of 2026-11-10 were the effects probe's blind spot (host writes unseen: a `.bg`
  picture, textures, a loaded stage in memory a verdict table had used). The visibility the logic
  does see is the strip's +0xf8 (0x10003da0): `f8_force` diverges (traces/vg_*). So 0x10003e30 may
  move off core 0 or be approximated in fast builds (picture only); TODO.md item 4.

- **The scene list's verdicts on core 2, a frame early** (owner, TODO.md « NOW — the scene list off
  core 0 » 1-2; fast builds, D14, option `vis_defer`): a worker for core 2 (`hal_aux_post`,
  platform/common/aux_worker.c; a kernel semaphore on the Vita, sem_t on Linux); at frame N core 0
  snapshots the spheres and the view and posts the job, core 2 tests each sphere grown by a + b|v|;
  at N+1 core 0 takes them when the camera's motion is within a, b (A = R⁻¹R', c), the planes the
  same, entries changed tested exactly; else e30_batch. Not simplified (owner agreed: a looser test
  costs core 0 quads). `vis_defer_verify`: **0 missed** over arcade, champ10_1, SALU (traces/vd3_*);
  deferred in ~99 % of a race's frames (SALU 42 %: its replay cameras change the planes). Real mode
  (traces/vd4_*): probe, menus, arcade, champ10_1, SALU traces and shots identical to vdf_*, gate 1.
  Check build (e30_batch's guard factored into e30_setup): arcade exe check 0 differ (traces/vdc_arcade;
  MGameGL's 0x1000d440/0x1000db40 differ counts as in w3c_arcade, before). PC instructions of the
  game thread, champ10_1: −4.9 % (generated/study/opt2/vd0 → vd1). docs/game/hle/MGameGL/cull.md
  « The deferred verdicts ». Not built for the Vita (its objects compile): the bench says the gain.
  Next: 0x46d240's quads drawn natively (step 3).

- **0x46d240's quads drawn on core 1** (TODO.md « NOW — the scene list off core 0 » 3; fast builds,
  D14, option `native_quads`): the depth tests (0x1000fa80's lane 2) and the draw hook's
  bookkeeping on core 0, the vertices made by `sq_gen` on the render thread via
  `d3d_draw_gen_indexed`. `quads_verify` 0 differ (arcade, champ10_1: 558 527 quads, traces/sqv_*);
  native: five scenarios' traces and shots identical to vdf_*, gate 1 (traces/sqf_*). PC
  instructions: hle_46d240 + gl_method_at −1 262 M, ~−2.5 % of the game thread (champ10_1, sq1).
  docs/game/hle/exe/visibility.md « The native draw ». Not built for the Vita. Next: a console
  bench of 52e00fc + this against run17 (champ10_1, arcade); the strip (0x425170) is all that is
  left of the native draws, ~0.05 ms.

- **Who reads the draw counters** (owner): MGameD3D's vertex total and draw count (+0x12764,
  +0x12d64, with +0x12d58-0x12d7c) are read only by its stats method 0x10007880, called only by the
  exe's debug overlay 0x428140, which needs DebugDLL.DLL (absent): debug only (lift read; the
  native draw without them, `quads_nocount`: traces and shots identical, gate 1, traces/sqn_*).
  docs/game/hle/exe/visibility.md « Who reads the draw counters ». A sweep for the same kind
  (`study/tools/dead_readers.py`, globals written by code that runs and read only by code that
  never runs): no other graphics data; the debug pause [0x5a2660] and NagaSp too
  (study/graphics-vs-logic.md « Read only by code that never runs »; runtime.md's 🔶 now ✅).
- `quads_depth` (0x46d240's depth tests on core 1 as well, counters unwritten): quads_verify 0
  differ (traces/sdw_*; a first count of 4 and 11 was the verify cutting lists past 1 000),
  traces and shots identical (traces/sdf_*); **but core 0 slower** (+55 M instructions,
  champ10_1: the refused entries' copies cost more than their tests): kept **off by default**.
- `draw_far` (MGameGL cull.c `e30_far`, an enhancement, 100 % by default): every sphere test's
  far distance scaled in one place (75 the scene list, 120-240 several object kinds, 10 000 the
  grid and others; docs/game/hle/MGameGL/cull.md « Far distances »); 300 %: arcade traces
  identical, 3 of 5 shots differ (traces/dfar_arcade). The fog and the far plane: not done.
- Correction: [0x50afdc]+0x88 (0x418f30's store) is not a draw distance but the camera's zoom
  ([0x50b110]+0x564c, 1.0 by default, from the camera's +0x34 at 0x479fb0) times a constant.
- Default path (quads_depth off, draw_far 100): five scenarios identical to vdf_*, gate 1
  (traces/dff_*). Vita build of 306ea46 stopped (it was compiling the work in progress): to
  rebuild from a commit.

- **Two Game HLE routines for later enhancements** (owner; 46 of 80): exe 0x44c430 `car_draw_lod`
  (the vehicles' draw: hidden past the zoom-scaled threshold, the frustum, the level 0-3 by two
  distances and the mode, the model of that level) and 0x418f30 `view_setup` (the viewport, the
  camera, the threshold [[0x50afdc]+0x88] = zoom × a constant). Check: 0x418f30 0 differ (arcade,
  SALU, champ10_1); 0x44c430 0 differ but edx in 0.3-1.3 % of calls, all drawing the car's effects
  (0x485e30 run twice by the check). Fast: five scenarios identical, gate 1 (traces/cdc_*, cdf_*).
  Specs docs/game/hle/exe/cardraw.md, view.md.
- **Measured: the cars' level +0x220 and the threshold +0x88 are read by the logic** (bridges 1 and
  3 of study/graphics-vs-logic.md now ✅): scaled, arcade's cars diverge (step 2921 / 1419). So the
  enhancements are picture only: `lod_far`, `lod_bias` pick the model drawn, `view_far` draws the
  cars the game hides past the threshold (as its « already hidden » path), the game's values left
  as computed. Each on: arcade traces identical (traces/lod2_*, vfar2_*, lodb_*, enh_*); 8 192+ and
  16 384+ draws changed, none in arcade's five shots ❓. `draw_far` (86ccf8c) is the scenery's.

- **Vita packages of b935330 built** (the first Vita build of PCR-42, vis_defer, native_quads and
  the two routines above), not on the card: build/vita_pkg/sr2_diag.vpk fb3897d2… (hot probe +
  bench, as run17) and sr2.vpk 84e7745f… (release, fast; the two hashes were swapped here first). Both a third smaller than c5cb76d's
  (21.7 / 18.5 MB against 31.5 / 28.4: PCR-42's lighter calls). To bench champ10_1 and arcade
  against run17, with core 2's load.

- **run18 on the console** (the owner, sr2_diag of b935330): traces equal to run17 over every step;
  **17.96 → 14.73 ms a frame (−18 %)**, over 16.67 ms 46.7 → 17.3 %; race 1 dense 19.1 → 16.4,
  race 2 21.9 → 18.1, flat 15.2 → 12.3 (study/vita-optimisation.md « run18 »). Mostly PCR-42 🔶 (the
  same gain in every section); the scene list's share smaller than estimated (its comparison with
  the snapshot costs on the console about what the NEON batch did); vis_defer never late on core 2.
  Left: race 1 dense (38 % over 16.67) and race 2 (34 %), the ceremony (49 %).

- **What stays heavy in run18** (study/vita-optimisation.md « What stays heavy in run18 »): the
  draws' submission (src/dx6 d3d_draw under MGameD3D 0x10005170) 28 % of race 1's game work
  (4.6 ms), 15 % of race 2's; the big frames are more meshes drawn (+26 % race 1, +49 % race 2).
  Race 2's measured mean includes the bench's clock spin (15.8 ms without). TODO: a `vis_defer=0`
  run to see its share (it stays on); the comparison on core 2 kept as an idea (3b, 3c).

- **d3d_draw's split for the next bench** (owner: « add the counters, we test, then we think »):
  bench.csv columns d_litof_ns, d_rec_ns, d_state_ns, d_fz_ns, d_fade_ns, d_copy_ns, d_lstill_ns
  (one draw in four timed, scaled: the PS Vita's clock is a system call) and state_calls,
  tex_changes, wvp_muls (src/hal/work.h, src/dx6/d3d.c). Linux (render thread on, champ10_1, race
  1 dense): the laps cover 93 % of dx6_draw_ns; the record (viewport, matrices, lights) 98 of 252
  µs, the matrices multiplied again in 160 of 171 draws; traces and shots identical (traces/
  dw_champ10_1). Note: without SR2_GFX_THREAD=1, Linux's dx6_draw_ns holds the render work too.
  Vita diagnostics package of 894298a (hot probe + bench, as run18): sr2_diag.vpk 6cfa4eed…, copied
  to the card's root (ux0:/sr2_diag.vpk): to install and bench champ10_1 (run19).

- **run19 (d3d_draw's split on the console)**: race 1 dense 3.83 ms a frame, 205 draws, 18.7 µs a
  draw: the header and vertex copies 24 %, the record (matrices: 194 of 205 draws multiply again,
  lights, viewport) 23 %, the freeze's decision 21 %, the fades 14 %, the draw state 9 %, the lit
  check 7 %. Race 2 and the end alike. Levers listed in study/vita-optimisation.md « run19 ».

- **d3d_draw lighter, step 1** (owner's plan after run19: 1 the matrices on core 1, 2 a core-2 load
  counter, 3 the freeze's decision by place, 4 the draws merged on core 1): the view and projection
  sent to the render thread when set, each draw carries its world, the render thread makes the two
  products (same mul, same bits). Fast and exact: five scenarios identical (traces/m1f_*, m1e_*),
  gate 1. Note for step 4: batch.c already sorts the opaque draws by texture, but each stays one
  vitaGL call with its own matrix in the shader: merging needs their vertices transformed first.
  Then the header: only the draw state's recorded part (up to its transform's fields, which the
  render thread fills): ~100 bytes a draw less; fast and exact identical again (traces/m2f_*, m2e_*).
  Step 2: [prof] « core 2 ms/frame: aux, mix » (the worker's jobs, the sound's mixing; vitaGL's GC
  and the sampler not counted), diagnostics builds only.
  Step 3 started: fz_decide's split (bench.csv fz_pre_ns, fz_lit_ns, fz_probe_ns, fz_fadegen_ns,
  fz_rest_ns; sampled with their draw). Fixed on the way: neither Makefile rebuilt harness.c, src/dx6
  or the HLE objects when src/hal/work.h changed (a stale harness kept the old counters' array:
  its columns missing, d3d.c writing past it); both now depend on work.h.
- Vita diagnostics package of efdf27a (steps 1, 1b, 2 and every counter; hot probe + bench, as
  run18): sr2_diag.vpk f82d71ae…, copied to the card's root: to install and bench champ10_1 (run20).
- **Step 4a, the draws merged on the render thread** (platform/gl/gfx_gl/batch.c, fast builds,
  option `merge_draws`, on): after batch.c's sort by texture, consecutive triangle lists whose state
  is the same in every field (texture, render states, the shader's transform rows, no GPU lighting)
  go as one vitaGL draw (vertices end to end in the scratch memory, indices moved). Exact: the same
  triangles, order and state. Linux (SR2_GL_SCRATCH=1 for the Vita's path): five scenarios' traces
  and shots identical, merge_draws=0 control identical, gate 1 (traces/mgf_*, mg0_arcade);
  champ10_1 939 216 draws joined into 225 280 (~714 000 calls less, ~4.2 a join). Not yet on the
  console. Step 4b (draws of different matrices joined, their vertices transformed on the CPU,
  core 2) waits for the console's core 1 numbers.
- Vita packages of 299fb0e (steps 1, 1b, 2, 4a and every counter), not on the card (not mounted):
  build/vita_pkg/sr2_diag.vpk 1ec561fb… (hot probe + bench) and sr2.vpk 9d83757c… (release, fast).
- **run20** (efdf27a: steps 1, 1b, 2 on the console): traces equal; 15.19 → 14.96 ms (with the
  counters' cost); race 1 dense 16.96 → 16.63 (over 16.67: 49 → 42 %); the matrices' step 0.99 →
  0.55 ms. A clock read costs ~1.2 µs on the console: each lap over all draws holds ~0.25 ms of
  it (study/vita-optimisation.md « run20 »). Core 2: vis_defer 1.15 ms a frame, room left.
  Packages of 299fb0e (+ the draw merge) copied to the card's root for run21.
- **The draws prepared on core 2, issued by core 1, as they come** (owner: the release's first
  championship race is bound by core 1; « au fil de l'eau »): platform/gl/gfx_thread.c's
  preparing thread (core 2) walks the list the render thread is given; a draw is a two-halves job
  (hal_gfx_job2_space: d3d.c draw_prep, all the computation: the lighting, the vertices, the
  frozen copies, the fades, its vertices and indices written into one GPU scratch block the render
  thread takes per list; draw_issue, the GL calls); the matrices, the lights and the freeze's reset
  are pure-computation jobs run there in order (hal_gfx_job_cpu). The render thread issues each
  draw as soon as it is prepared (a kernel semaphore when it waits, [prof] « prepwait »), and waits
  for the preparing thread to finish the list before giving it back. Option `prep` (1). Linux:
  without the render thread, with it, with it and SR2_GL_SCRATCH=1: five scenarios' traces and
  shots identical (traces/pp0_*, pp1_*, pp2_*), the exact build too (ppe_*), gate 1 in each.
- Vita packages of c94c211 (+ the core-2 preparation), copied to the card's root: sr2.vpk
  ac853092… (release, fast), sr2_diag.vpk 5b6f3cf8… (hot probe + bench): run21 to come.
- **Every MGameGL light kind on the GPU** (owner): c830/c840 (c700's two colours) and c810 (the
  source's colours) join c850/c870 in the shader (hal_light kind, dir2/base2/minv2); the point
  lights add to the second colour from its own start. Fast only (light_shader). Traces identical;
  shots against the CPU's lighting RMSE ≤ 0.0006 per vertex (one 0.0052), up to 0.012 per pixel
  (an exhaust flame lighting the road). docs/game/hle/MGameGL/lighting.md. The CPU lighting
  (4-5 ms a frame on the render thread in run20) should be gone: to see on the console.
- **run21** (c94c211, the core-2 preparation): traces equal; core 1 now waits 10-11 ms a frame
  for core 2 (lighting 4-5 + vertices 3-4 there): core 2 limits the render; core 1's draws rose
  to ~5.2 ms (🔶 the draw merge's copies). study/vita-optimisation.md « run21 ». Packages of
  76d1ded (+ every light kind on the GPU) on the card: sr2.vpk c96c2bc3…, sr2_diag.vpk 2d257399….
- **The core-2 preparation reverted** (owner, 2026-11-11 evening: « gros problèmes de synchro »
  on the console): c94c211 undone, every draw prepared and issued on the render thread (core 1)
  again. Kept: the sound and vis_defer on core 2, the GPU lighting of every kind (76d1ded), the
  draw merge (299fb0e), the matrices on the render thread (9cc898d). See « What not to re-propose ».
- Vita packages of 2a5a639 (the revert: the render on core 1, GPU lighting, draw merge), not on the
  card (not mounted): build/vita_pkg/sr2.vpk 59d2fd7f… (release, fast), sr2_diag.vpk 09b7d4b6…
  (hot probe + bench). To try in play with light_shader=2 and 1 (GPU load: [prof] « cpu waits on
  the gpu »).
- **light_shader 1 by default** (owner, in play on the console: 2, the point lights per pixel on every
  kind, bound the GPU): the lighting by the GPU per vertex, as the game; 2 stays an option. Linux:
  arcade and champ10_1 identical to the light_shader=1 runs (traces/ls1_*).
- Vita packages of 0a01175 (light_shader 1 by default) copied to the card's root: sr2.vpk 5e5481be…
  (release, fast), sr2_diag.vpk eaa3114b… (hot probe + bench).
- **Open (study/questions.md #30)**: one of nine Linux runs of champ10_1 with the render thread on
  diverged at step 21018 (RNG, then car0; traces/dw2a_champ10_1); eight identical. Not explained.

- **run22 read** (the owner's bench of 0a01175: render on core 1, GPU lighting, draw merge;
  study/vita-optimisation.md « run22 »): traces equal to run20; 14.96 → 15.41 ms, core 0's wait for
  core 1 0.12 → 0.50 ms (flat sections' big frames 3 → 8 %, median wait 3.7 ms). Core 1's draw
  (batch.c + vitaGL) 1.4-3.4 → 7-11.5 ms a frame where there was no lighting to move: 🔶 the merge's
  `draw_joined` reads vertices and indices back from vitaGL's scratch pool, which is uncached memory.
  Core 1 also holds 6-9 ms a frame no counter names. Divisions are not a cost (few in hot code, none
  in a per-vertex loop on core 0). Proposals ranked in TODO.md « NEXT — after run22 »; first a
  `merge_draws=0` run.

- **The merge without a vertex copy** (owner: `merge_draws=0` removed the wait; « do point 2 »):
  the draws' vertices side by side in one scratch block a frame (the arena, gfx_gl.c), a merged run
  drawn from the block's start with its indices moved; the indices kept in ordinary memory; the
  scratch pool never read back. Linux on the Vita's path: five scenarios' traces identical, gate 1,
  shots identical to `merge_draws=0` on the same binary (traces/ar_*, ar0_*). Packages on the card's
  root: sr2.vpk 22b6b6f5… (release, fast), sr2_diag.vpk 6c68f134… (hot probe + bench): to bench
  champ10_1 against run22 (merge on) and run20.

- **GPU crash in the release** (owner, championship race 1, e5f382c; dumps/vita/psp2core-1794428914-
  GPUCRASH.psp2dmp, its sr2.log beside it: the crash at the race's first frame). Cause not found: the
  GPU registers in the dump are not readable without documentation; a bounds check over champ10_1
  (each merged index inside its draw and its block) found none out. Changed (owner: « be wide »): each
  draw on a 16-byte boundary again (a multiple of four vertices, as each draw had its own allocation
  before), blocks of 61 440 vertices plus 4 096 never given out at each block's end (65 536, the u16
  indices' limit; room for a longer draw distance), `arena=0` in options.txt to give each draw its own
  allocation again (no merge of those). Linux, Vita path: probe, SALU, arcade, champ10_1 traces and
  shots identical (traces/ag_*, ah_*; arena=0 ag0_arcade), gate 1; ah_champ10_1 diverged at step 21018
  once more (question #30, two reruns identical). Packages on the card: sr2.vpk c5affd3f… (release),
  sr2_diag.vpk 2592cc51…. If it crashes again: `arena=0` tells whether the arena is the cause.

- **The GPU crash, a lead that was not the cause** (owner's bisect in play, championship race 1: `merge_draws=0` and `arena=0`
  crash, `scratch=0` does not): the GPU lighting's normals (76d1ded, on by default since 0a01175) were
  placed after the vertices in the same buffer object; vitaGL takes attributes sharing one buffer
  whose first two lie within a stride as one interleaved stream and puts each offset in
  SceGxmVertexAttribute's 16-bit field (custom_shaders.c is_packed, handle_packed_vbo_attrib): the
  normals were read at a truncated offset through the 36-byte stream, up to twice the draw's data
  away; past mapped memory, a GPU crash. Client arrays were packed the same way (wrong normals, no
  crash seen). Fixed in platform/gl/gfx_gl.c `bind_normals`: the normals on a buffer object of their
  own (the client path copies them into GPU memory first, hal_vita.c gl_host_gpu_temp), so vitaGL
  gives every attribute its own stream. The merge and the arena were not the cause. Linux untouched
  (its GL takes each pointer as given). Packages on the card: sr2.vpk 01691cb8… (release),
  sr2_diag.vpk 955ca084…: to play championship race 1 with options.txt's test lines removed; the lit
  models (cars, crowd) may look different on the console now: their normals were wrong before.

- **15d5dd2 did not stop the crash** (owner, same place). `scratch` now 0 by default on the Vita
  (hal_vita.c; options.txt's template says so), the client path as the owner ran it without a crash
  (15d5dd2 reverted whole: with `scratch=0` its client-path half broke the 3D polygons on the console,
  owner; gfx_gl.c is 92b7f86's again). The merge does not run without scratch. TODO.md « the Vita's
  scratch path crashes the GPU ». Packages built (build/vita_pkg, of d2da93e's code): sr2.vpk
  1e1912a7… (release), sr2_diag.vpk 3e82e8c7…; to copy to the card (it was not mounted).

### 2026-11-12: the lit models' colours with scratch=0

- **Wrong colours on the cars** (owner, console, championship race 2 in the snow, since d2da93e):
  with `scratch=0` every draw is client arrays, and vitaGL takes client arrays whose first two
  attributes lie within one stride as one packed stream (custom_shaders.c is_packed /
  handle_packed_attrib): it copies nv x 36 bytes from a_pos's pointer and reads every attribute at
  its distance from it, cut to 16 bits. The GPU lighting's normals (a separate array) were read from
  the wrong place: wrong lighting on every lit model (cars, crowd). Fixed in gfx_gl.c draw_now: a
  lit client-array draw copies each vertex and its normal into one 48-byte vertex (a buffer of the
  render thread's, vitaGL copies it inside the call), all six attributes on that stream. Vita only
  (`-DGFX_LIT_INTERLEAVE` compiles it on Linux for a test). Linux with it: arcade and champ10_1
  traces and shots identical to ls1_* (traces/li_*). Not seen on the console yet. The scratch
  (mapped) path still places the normals after the vertices: wrong too, off by default.
  Packages (not on the card, not mounted): build/vita_pkg/sr2.vpk fded1ac2… (release).
- **The draw merge without scratch memory** (core 1): draw_joined joins into buffers of its own
  (ordinary memory, drawn as client arrays, vitaGL copies them inside the call) when the scratch
  pool gives nothing: the merge runs again on the Vita's default (scratch=0) and on Linux.
  Linux fast: arcade, champ10_1 traces and shots identical to ls1_*, SALU to ar_/ah_ (traces/mc_*);
  champ10_1 ~3.6 draws a merged draw. Nothing written into vitaGL's memory. Console not measured.
- **The championship's progress lost on the console** (owner): the game writes SR2_SAVE.DAT only
  from its shutdown (exe 0x428270 calls the writer 0x44f7c0 first; strace of a Linux champ10_1 run:
  the file opened for writing 18 ms before the process ends, never before); an app closed from the
  LiveArea is killed first. `platform/common/autosave.c` (option `autosave`, on on the Vita, Linux
  SR2_OPT_AUTOSAVE=1): at src/dx6 d3d_present's new hook, every 180 frames, when what the writer
  reads changed (or every 20th look), the game's writer runs with its CreateFileA/WriteFile/
  CloseHandle IAT slots on do-nothing shims; the image (0x4fdd68, 0x7310 bytes) is written when it
  changed, as SR2_SAVE.TMP then renamed; 0x4fdd60..0x505078 and the registers put back. Linux:
  champ10_1 trace and shots identical to mc_ (traces/as2_, as3_), 16 runs of the writer (~0.4 ms
  each on the PC), 2 writes; the last autosave image equals the game's own exit save byte for byte
  (as3_, option autosave_copy). Exact build (hook null): probe identical to ppe_/rqe_/m2e_ (ase_).
  Console not tried: the writer's time there unknown (a few ms every few looks).
  **Changed the same day (owner: no periodic check, and a championship quit right after its end
  must be saved):** the writer runs at the frame after each change of screen (modules.c's new
  sr2_screen_hook, after a MUSASHI DLL's DllMain attach or detach), no longer every 180 frames;
  the file is still written only when the image changed (the card's wear). champ10_1: 31 runs of
  the writer, 3 writes (settings in MSelect, the name in Record), trace and shots identical to lt_,
  the last image equal to the exit's save (traces/as5_champ10_1).
- **The held draws' vertices not copied again** (core 1, fast builds, no scratch): gfxgl_vertex_space
  gives out the end of batch.c's held_v when the platform has no memory (held_space), so d3d.c
  writes a draw's vertices where the batch keeps them (one copy of every held vertex less), and a
  merged run whose draws follow each other in held_v is drawn from there (only its indices
  written). Linux fast: arcade, champ10_1, SALU traces and shots identical to mc_* (traces/hs_*);
  with SR2_GFX_THREAD=1 arcade identical to mc_, champ10_1 to ar_champ10_1 (traces/ht_*);
  165 482 of 167 936 merged draws drawn in place. Console not measured.
- Vita packages of bde45e9 (lit colours, merge on client arrays, autosave, held vertices in place),
  not on the card (not mounted): build/vita_pkg/sr2.vpk 7f85ed52… (release), sr2_diag.vpk 366cdd60…
  (hot probe + bench).
- **Lit draws no longer cut the held run** (fast builds, option `lit_flush`, 0 by default): an opaque
  draw lit by the GPU is drawn at once without drawing the held run first (a reordering of opaque
  draws, as the sort). champ10_1 merge 608 300 → 661 788 draws joined (3.62 → 3.76 a merged draw).
  Linux fast: traces identical to hs_*; shots: 7 of 16 differ by 1 to 18 pixels of 307 200, RMSE
  at most 0.0012 (arcade s11000), equal depths between opaque draws (traces/lt_*). Console not
  measured.
- **run23** (console, champ10_1 bench of 0f117b7's diagnostics; study/vita-optimisation.md « run23 »):
  traces equal to run22; 15.42 → 15.04 ms a frame; core 0's wait for core 1 0.85 → 0.36 ms (p95
  3.74 → 0.49): core 1 no longer limits; core 1's draw 5.51 → 4.46 ms in the race windows; the merge
  runs on the console with scratch=0 (~4.2 a merge, all in place); no crash. Core 0 binds again.
  The game's save writer: 7.9 ms a run there (probe build), 37-42 ms with the write.
- Vita packages of bce674b (everything above, autosave at screen changes) on the card's root
  (sha256 checked): sr2.vpk a8c6706f… (release), sr2_diag.vpk e0a86d57… (hot probe + bench). To try: the cars' colours in
  championship race 2 (snow), a championship quit from the LiveArea then restarted (sr2.log's
  « [autosave] » lines give the writer's time on the console), a champ10_1 bench against run22.

## Finished and superseded TODO items (moved 2026-11-12)

TODO.md rewritten on 2026-11-12 (owner: clean the docs): its sections of 2026-11-07 to
2026-11-11 as they stood, done items struck through or not; what was still open went into
the new TODO.md, merged.

### NEXT, in order (owner, 2026-11-09 night)

1. ~~The console bench of the async log~~ (run12: peaks 23 → 6, the race's edges). A release
   package with it (the release prints the freeze's lines too).
2. ~~The check build's stall on champ10_1~~: the terrain natives' double run changed the game
   (trace from step 2233); they are HLE_TRACE_ONLY in the check (src/hle/hle_dispatch.h).
3. **Heavy maps, lever 1: exe 0x4810b0's fades on core 1** (colours made at the draw from the fade's
   parameters, the frozen meshes' colour copies gone; core-0 readers flush first): ~2.5-3 ms on
   champ10_1's race 1 (study/vita-optimisation.md « Why champ10_1's first race is heavier »).
4. **Heavy maps, lever 4: course 2's sprite pass**: ~~stage A~~ (the 3D device's methods native,
   2026-11-09: PC incl a call 0.211 → 0.143 ms). Stage B put off: 79 % of the items are drawn
   (champ10_1: 1.38 M items, 16 % out at the distance test, 5 % at depth or visibility), so a fast
   path must make whole drawn items, and the check compares the 8 x87 slots, the 8 xmm and the
   frame window [sp-0x30, sp+0x10): the items but the last would have to leave every slot as its
   last writer did. Worth it only if the console shows the pass still heavy after stage A.
5. **A native draw (D14) for the sprite pass, the strip and the grid passes**: their vertices made
   on core 1 from a snapshot of their items, core 0 keeping the bridges and the state calls
   (study/graphics-vs-logic.md « Every Game HLE routine and kernel: which core »): the one way left
   to move more drawing off core 0 without a frame of latency. **The sprite pass done (2026-11-10,
   docs/game/hle/exe/sprites.md « The native draw »; its gain on the console to measure: run13 had
   it at 2.5 ms a call, 3.1 ms a frame in its busiest window).** Left: the strip (0x425170: the
   height clamp stays on core 0) and the grid passes (0x454500, 0x4547b0), through d3d_draw_gen.
   Also: 0x1000cf30's colours on core 1 (they depend on the face: a hand-over of their own).
6. **Then: the graphics functions as HLE, to move them off core 0** (owner): from
   study/graphics-vs-logic.md's frame-side list, those proven graphics only (effects probe + drop
   runs, pass 2), rewritten and moved to core 1 or 2.
7. Later (owner): heavy maps' lever 2 (cheaper draws in src/dx6: state and matrices reused, draws of
   one state merged) and lever 3 (more frozen: lit meshes refused on probation, the store recycled);
   the frame pacing (catch-up) rewrite; pcrecomp's lighter calls (B3).

### NOW — the scene list off core 0 (owner, 2026-11-11), fast builds only (D14)

Estimates from run17's hot probe (champ10_1, core 0 a frame) 🔶: 0x452570 4.8 % race 1 dense
(~0.9 ms), 7.9 % race 2 (~1.7 ms); 0x46d240 + 0x1000fa80 ~0.7 % / ~2 %. Expected: ~0.9 ms race 1,
~1.9 ms race 2. The picture stays one frame late (gfx_thread.c), no more: nothing here adds a frame.
1. ~~**A worker on core 2** (hal_aux_post: the Vita's pthreads are on core 2, a kernel semaphore;
   Linux a thread and sem_t)~~ (52e00fc). Its load on the console: to measure (core 2 holds the sound, the sampler, vitaGL's GC).
2. ~~**The scene list's verdicts a frame early on core 2** (`vis_defer`)~~ (52e00fc: 0 missed, ~99 % of a race's frames): frame N's matrix, planes and
   spheres snapshotted, each sphere tested with its radius grown by a + b|v| (v its view-space centre);
   at frame N+1 core 0 takes them when the camera moved less than a and b allow (A = R⁻¹R', c: |A−I|
   ≤ b, |c| ≤ a), the planes and distances unchanged, else the exact batch; an entry changed since
   the snapshot is tested exactly. Not simplified: on core 2 the test's cost no longer counts, while
   each quad kept too many costs core 0. Checked by `vis_defer_verify` (exact computed too: misses
   must be 0), traces identical, gate 1, shots.
3. ~~**0x46d240's quads drawn natively on core 1**~~ (D14, `native_quads`, 2026-11-11): the depth tests
   (lane 2 only) stay on core 0, the vertices are made on core 1; quads_verify 0 differ.
   Console run18 (b935330 with PCR-42): 17.96 → 14.73 ms a frame; to separate vis_defer: a run with
   `vis_defer=0`; arcade not run yet.
3b. **To see (owner, 2026-11-11): vis_defer's own share on the console** (it stays on): a run of
   champ10_1 with `vis_defer=0`, the rest as run18. run18's hot probe gives ~0.2 ms (race 1) and
   ~0.7 ms (race 2) for the scene list 🔶; below ~0.2 ms everywhere it would not be worth its
   picture risk.
3c. **Idea kept, for later (owner): the comparison with the snapshot on core 2 too**
   (`vis_defer_c2`): core 2 reads the live list (relaxed atomic reads, nothing written in guest
   memory) and makes the whole verdict table in a host buffer; core 0 copies ~6 KB instead of
   reading the 1 420 entries and the snapshot (~70 KB). The price: an entry changed after core
   2's read keeps a verdict one frame old (picture only; a torn or reordered read the same).
   vis_defer_verify counts the misses; on only if they are none or rare. Est. ~0.4-0.6 ms 🔶.
4. The grid passes are already native (0x454500, step 2b, `native_grid`; 0x4547b0 draws nothing).
   Left: the strip's vertices (0x425170, ~0.05 ms at most: its clamp and visibility stay on core 0).
Enhancement hooks (owner, 2026-11-11; fast builds, off by default, picture only): `draw_far` (the
scenery's far distances, 86ccf8c), `lod_far`, `lod_bias`, `view_far` (the cars, exe 0x44c430). Left:
the fog's end and the far plane for draw_far; a shot that shows the cars' options.
Ideas noted (owner, 2026-11-11), first notes: objects drawn farther (the far distance argument of
0x10003e30's callers; the fog end and the far plane decide what shows: to measure) and a more
detailed model farther (cars' s_/m_/l_/r_ .mdl, the table 0x4bc398 read by 0x44bba0, 🔶 from the
patcher's notes: an `lod_force` run first, traces and gate 1, the car code being near the
physics). Both enhancements: off by default, never in exact builds; on the Vita they cost draws.

### TODO — the Vita's scratch path crashes the GPU (2026-11-11 night; scratch off by default)

`scratch=1` (vertices and indices written straight into vitaGL's scratch pool, drawn through
vglBufferData) crashes the GPU in release builds at championship race 1's first frames, every time
(dumps/vita/*GPUCRASH*, their sr2.log). Off by default now (owner): draws go as client arrays,
vitaGL copies them (~0.5-1.5 ms a frame on core 1, estimated, not measured), and the draw merge does
not run (it needs that memory). Known: crashes with `merge_draws=0`, with `arena=0`, and with the
lit normals on their own buffer object (15d5dd2, reverted: its client-path half broke the 3D
polygons with `scratch=0`, owner); does not crash with `scratch=0`. The diagnostics
benches of the same code did not crash (lockstep, champ10_1). Ruled out: the merged draws' size and
index bounds, the race's 87 texture uploads, the vertex layout cache. Leads: the scratch memory's
life against the GPU's lag (2 display buffers: a pool slice reused two frames later; acgc-vita-eplus
keeps 3 slots for the same pattern), vitaGL's packed-stream rule for every mapped draw, release-only
(LTO, timing) behaviour; a diagnostics build played (not benched) to the race, then `buffers=3`.
The mapped path still puts the lit normals after the vertices in one packed stream (wrong normals,
reads past the draw): before turning scratch back on, interleave them as the client path does since
2026-11-12 (gfx_gl.c draw_now, 48-byte lit vertices).

### NEXT — after run22: core 1 binds again (2026-11-11; study/vita-optimisation.md « run22 »)

Proposals, ranked; none started; each 🔶 until a bench. Exact = the same picture by construction.
1. ~~Confirm the merge's uncached reads~~: `merge_draws=0` removes the wait (owner, in play).
2. ~~The merge without reading the scratch pool~~ (done: the arena, indices only; console bench to
   run, champ10_1 against run20/run22).
3. **Name core 1's 6-9 ms**: laps for fz_raw, fd_apply, d3d_draw_gen, the texture jobs and the
   flushes outside a draw (diagnostics only).
4. **GPU-lit draws held and sorted like the others** (their `hal_light` copied into the held entry),
   their light uniforms set only when the light changes (exact).
5. **Frozen draws in GPU memory once** (exact): a frozen mesh's `hal_vertex` array kept in a static
   vitaGL buffer, not copied again each frame (draw_frozen is 70-80 % of a race's draws); merged runs
   then rewrite indices only (u32 into one arena).
6. **copy_all in NEON** (exact, moves only): the 32-byte guest vertex to the 36-byte `hal_vertex`, four
   vertices a loop, 16-byte stores into the uncached pool (core 1's xform 2.5-4.7 ms a frame).
7. Core 0, the race's big frames (more draws): fz_decide by the draw's place in the frame (no hash
   probe), the scene list's snapshot comparison in NEON (exe 0x452570, integer compares), MGInput's
   actions natively, 0x45d4a0 (race 2) for the readable layer. NEON on the game's own x87 math is
   fast-inaccuracy only (no f64 lanes on the Cortex-A9).
8. Before race 1's start: why the four-vertex faces' models (0x1000cf30) are never frozen (243 draws,
   240 KB copied a frame).

### NEXT — the slow frames' plan (2026-11-11; run17: 19.05 -> 17.96 ms, steps 1-2)

study/vita-optimisation.md « Steps 1 and 2 », « Step 2b », « run17 ». In order:
1. **Step 3 (now): pcrecomp's lighter calls (B3)**, study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « B. »: a lifted
   call writes the eight registers and the flags out and reads them back; the bulk of core 0 is
   still lifted code (~45 % of its instructions, PC count of oi4). A patch in patches/pcrecomp/.
2. A console bench of c5cb76d (on the card: 2b's grid pass, the freeze's sync), champ10_1 and arcade.
3. Ideas kept, not started (each exact unless said):
   - MGInput's actions natively (0x100078b0, 0x10007106, 0x100056c0): ~165 action queries a frame,
     ~1.5 % of core 0 on the console (run16), 5.5 % of the PC's instructions; plain integer code.
   - src/dx6: draws of one state merged, states and matrices not sent again (~200 draws a frame,
     ~17 µs each with the diagnostics' probes; picture unchanged). The ending's ceremony (410 draws,
     dx6 4.6 ms) gains most.
   - MGameGL +0x70 (0x1000e710 and its builders) as a Game HLE routine for its other callers
     (exe 0x456f90, 0x46c210: ~44 a frame in champ10_1's second race).
   - `gl_method_at`'s cost per call (MGameGL/device.c), now on the scene walk's path.
   - Fewer far objects drawn (level of detail, wholly fogged objects): a picture change, the
     owner's call (taken out once, « The plan from here »).
   - The strip 0x425170's vertices on core 1: ~0.05 ms at most (the clamp and the visibility stay).
4. ~~Study: why the game logic reads the visibility verdicts~~ (2026-11-11): **it does not**
   (analysis/exe/visibility_logic.md: forced « visible », the traces stay identical; the strip's
   +0xf8 test is the visibility the logic sees). Follow-ups, picture only, fast builds: the scene
   list's verdicts a frame early on another core from a snapshot (radius inflated by a frame of
   camera motion), or a cheaper test that never culls what the exact one keeps; weigh against
   the draws a looser test adds (src/dx6's ~17 µs a draw with the probes).
5. Step 3's rest: the registers a direct call writes and reads limited to the callee's (a lifter
   analysis, leaves first).

### NOW — the readable layer (owner, 2026-11-09; D15, docs/readable-layer.md §5)

1. Kernels, leaves first: the matrix and `0x477700` done (2026-11-09); next `0x478390`
   and `0x4785a0`. Each: spec, structs and names, kernel, shim calling it, check,
   registry, HANDOFF (rules.md « Readable layer » 6).
   Then, for speed (a kernel alone computes what its shim did, so gains nothing):
   a. their caller rewritten to call the kernels directly, without the shims' stack,
      x87 and flag emulation (exact);
   b. in the fast builds, the frame slots no caller reads no longer written
      (behind --fast-inaccuracy, once proved unread);
   c. batches / NEON where a loop calls the same kernel many times;
   d. another core last (rules.md « Readable layer » 7; the terrain's answers are read
      at once, so it is not a candidate).
   After a: a Vita bench package for the owner (champ10_1); the console decides.
2. The trace-relation tool of readable-layer.md §4a, when the first field needs it.
3. The car and the scene list's structs, when a kernel needs them.

- [ ] **The check build stalls on champ10_1 at frame 5958** (race 1's end, the next stage's
      load; run.py's 300 s without a step), with HEAD's fade.c as with the kernels (traces/kbc_,
      kfc_champ10_1, 2026-11-09); hc7_champ10_1 (2026-11-06) ran to the end. The fast build runs
      it whole. Bisect the commits since (the terrain's natives first, whose check is known to
      differ).

### NEXT SESSION — the PS Vita's speed (2026-11-07)

State and what is on the card: HANDOFF.md. Last bench: champ10_1 run6 18.35 ms a
frame, 42.9 % over 16.67 ms; course 1 (steps 2000-3999) ~20 ms, course 2
(16000-22999) 21-23.6 ms.

- [ ] 2. **A hot-probe bench of the current build** (`build_vita.py --hotprobe
      --fast-inaccuracy --bench`): per-function own time and calls in the slow frames
      (`hot_spikes.py`). It also settles MGameD3D 0x10005dd0: 1.64 ms a frame in run6's
      sampler, 0.20 ms own in run3's hot probe ❓ (study/vita-optimisation.md « champ10_1 run6 »).
      Run it with `SR2HP_SPIKE_US=25000` too: the first race's 29 isolated peaks (+12 ms, the
      same steps every run) call the same functions as their neighbours, so they are host work
      on core 0; the `h` lines say which (study/vita-optimisation.md « champ10_1's first race »).
- [ ] 3. **The heavy frames left** (study/vita-optimisation.md « champ10_1 run6 »), in order:
  - [ ] a. Course 2's sprite pass, exact on core 0: exe 0x454cf0's items but the last
        without the x87/stack emulation; MGameGL 0x10003a80/0x10003a88's projection batched
        (NEON where the operations are SSE float, `rcpss`'s table reproduced). Then its
        vertex fill on core 1 only if no core-0 reader, the draw counter as the lifted
        code leaves it, and no RNG drawn in the pass.
  - [ ] b. exe 0x4810b0's fade loop to core 1 (rules.md « Game HLE off core 0 »;
        src/hle/README.md « Which core »): the pre-lit two thirds at the draw from a
        snapshot, as `defer_light`; the lit third stays (0x1000cce0 copies the colours).
        First prove no core-0 reader before the draw. Risks, picture-only: a reader not
        counted, the colour sets read a frame late, the freeze and defer_light together
        (flicker). Or the loop in NEON integers (d × t's mantissa exact in 64 bits, the
        rounding to even), exact by construction.
  - [ ] c. The freeze's store recycled: frozen copies not drawn for N frames given back,
        a mesh refused for room tried again later instead of copied for good; the lit
        sources' ban by mesh rather than by address.
  - [ ] d. Course 2's step, +1.3 ms a frame ❓: which function (item 2).
- [ ] 4. **pcrecomp: lighter calls** (B3, study/vita-optimisation-early.md (removed 2026-11-18, `git show b35c9c7:study/vita-optimisation-early.md`) « B. »; the owner's
      « last »): a lifted call stores and reloads the 8 registers and the flags every time; a
      patch in patches/pcrecomp/ (policy: patches/modification_pc_recomp.md), relift, difftest,
      probe/menus/arcade/SALU traces and gate 1, then the console's bench.
- [ ] 5. **A release bench of champ10_1**: the diagnostics app is all that was measured;
      does only the loading lag in the release?
- Ideas kept, not to do unless asked: the inexact vertex cache (too risky, owner),
  supersampling, Cg shaders compiled on core 2 (study/vita-optimisation.md « vitaGL's
  levers »), ~~the lit kinds c830/c840 on the GPU~~ (done 2026-11-11, with c810).

## HANDOFF.md as it stood on 2026-11-15 (its state and sessions 2026-11-07 to 11-15, moved here)

## State (2026-11-15)

**Today in short** (study/log/2026-11-15.md): the console's flashes (shader NaN guards) and the
crowd's broken polygons (the standing crowd's batch as native Game HLE, 88/100) are solved, the owner
confirmed on the console; `--corrected` build flag (the original's bug fixes, on by default: the
smooth catch-up); PC/Vita extremes removed (PCR-45, NaN draws); the Vita's FPU: RunFast in fast
builds (−1.5 %, run60), IEEE in exact ones; champ10_1 run60 12.18 ms a frame (run58 12.01).
Next: TODO.md « NEXT — from 2026-11-15 » 2 (the lighting as Game HLE, then the frozen skip).


| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's; question #21's small picture differences left for the final polish |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

- **The oracle**: requalified 2026-11-01 on the current target and 2026-11-02
  with the fixed lockstep clock; every baseline rewritten then.
- **Natively on Linux**: the exact build equals every baseline (25 scenarios,
  2026-11-01/02). Every change since is checked on probe, menus, arcade and SALU
  (traces, shots, gate 1), and champ10_1 for the championship's routines; the
  fast build (`FAST=1 GAMEHLE=1`) against its own fast baselines (the newest:
  `traces/lt_*`, `cl_*`, `r3_*`).
- **arcade_v2** (2026-11-14, recorded by the owner): the whole arcade, the four races to the town's
  finish (v1 `arcade` stops before it), 23 917 steps. Its town cars hold heap pointers the noise
  map lacked: `tests/oracle/noise/car_town.txt` (28 offsets, oracle vs native dumps, included by
  arcade_v2 only). Baseline from traces/arcade_v2/m1 (m2 identical, 1 470 s each); the exact
  native build equals it over every step (traces/ex2_arcade_v2); the fast build's trace equals
  the exact one (traces/gf_arcade_v2: its shots are the fast shot reference); GAMEHLE=check
  (traces/occ_arcade_v2): the known kinds only (0x459ff0's dead stack word, as champ10_1).
- **The town on the console** (study/arcade-v2-town.md): av2_run1 (9288ed6) and av2_run2 (today's
  sr2_diag.vpk bce51edc, traces equal): town median 14.24 → 13.84 ms, over 16.67 ms 15 → 11 %;
  still ~+3.5 ms of drawing over the other courses: the cars 0x44aec0 +1.7 (mesh_draw's lit path,
  52 lit meshes a frame), the scene's items +1.1, the course objects ~+1.4, 0x46c210 +0.5. Next:
  the cars' lit meshes (piste 1 of the note). Lead 1 done: the town has up to 72 point lights on,
  the deferred lighting's snapshot took 64 (the rest lit on core 0): now `sr2_light_snap_max` = 256
  (PC: town game thread −4.5 % instructions; traces/ls_* = gf_*, gate 1; console to bench).
  Lead 2: the deferred list's depth sort 0x46c510 as Game HLE (73/100, check 0 differ, PC 37 k → 16.6 k
  instructions a town frame). Lead 3: the town's extra unfrozen draws are dynamic by nature (note).
  The capacities written in the code are globals (sr2_fz_tab, sr2_fz_ids, sr2_gfx_static_max…, each
  « limit reached » logged): the freeze's meshes' table was full (SALU 73 817 draws not frozen): now 65 536
  (SALU copies 54 → 38 KB a frame). HAL_LIGHTS_MAX (8, the shader) still reached in the town: owner's call.
  HAL_LIGHTS_MAX 8 → 16 (shader loop stops at the lights on), Direct3D's tables 512/32 (space only);
  the Makefiles' HLE objects now depend on src/hal/*.h (a stale MGameGL garbled the lighting).
  The light shader's arrays and loop take HAL_LIGHTS_MAX's value (one number to change); a 32-light
  package to bench against 16 (owner: kept if it compiles and costs nothing).
  run3 (16 lights, 63ecd3de) read: over 16.67 ms 4.3 → 3.3 %, p99 26.5 → 17.7 ms, the town's median
  as run2 (the gain is in the slow frames). run4 (32 lights): no gain in the town, the arcade's end
  60 → 87 % over 16.67 ms: HAL_LIGHTS_MAX stays 16. Reinstall sr2_diag.vpk 63ecd3de (16) on the console.
  The podium read (note « The arcade's podium »): Champagn.dll draws ~200 people a frame (0x10006e10).
  champ10_1 run51 read (note « champ10_1 on the console, run51 »): Riviera core 0-bound (23 % over
  16.67 ms; the town's object loops and the cars, not the AI), the jungle's core 1 busy 13-16 ms in the
  village (vitaGL submission 5-6.5, the frozen copies' check 2.7-3.7, conversion 2.1-2.6).
  Riviera's heavy frames: twice the draws (the town's dense views), ~55 µs of core 0 a draw;
  near_models_draw's far slots no longer write their frame (check 0 differ). Next: a champ10_1 bench with
  options.txt work_laps=1 (d3d_draw's phases on the console), then the per-draw path.
  run52 (work_laps=1) read: d3d_draw ~19 µs a draw, the freeze decision 45 %, the copies 31 %.
  study/vita_microbench: a Vita app of its own (SRCH90009, microbench.vpk on the card) measuring the
  copies, compares, hashes, clocks, calls, arithmetic, the shared cache and the cores' hand-over.
  Its run 1 read (note « vita_microbench, run 1 »): memcpy stays (sceClibMemcpy beats NEON over 1 KB),
  NEON compares and hash 1.6-2× faster, **a 32-bit division 367 ns**, core 1 streaming slows core 0 by 46 %.
  **platform/vita/docs/performance-facts.md**: the console's measured facts for the optimisations (owner:
  very important): read before choosing one, add to it after each measurement.
  Microbench run 2: the VFP division exact (4 M pairs) and 2-3× faster. Applied at link time to the
  whole Vita build (fastdiv.c), with small memcpy/memmove in place and memcmp through sceClibMemcmp
  (fastmem.c); options fastdiv=0, fastmem=0; bench columns divs, mem_small, mem_big, memcmps; test
  option fz_check=0. On the card: sr2_diag.vpk 9fdc496d (diagnostics bench), sr2.vpk 6e7fe48e (release,
  fast). run53-55 read (performance-facts.md §4b): the replacements exact on the console but no gain
  (29 divisions a frame); fz_check=0 frees core 0 0.2-0.45 ms and core 1 1-2 ms: next, check less often
  what never changes (with the glitch fix), then the per-draw path for Riviera.
  d3d_draw: the freeze lookup by the draw's place, since withdrawn (no console gain). Next: the
  game's calls into the host (the call path), then the checksum check (performance-facts.md §4c).
  TODO « Ideas »: a frozen course item's chain short-circuited (core 0's largest lever, after the call path).
  PCR-43 (imports resolved first) withdrawn (owner): run57 on the console no gain (+1.0 %, noise 0.5 %). Next: the
  freeze check's plan (performance-facts.md §4e): the model vertices' writers, a Vita audit build for
  the owner to play every course (study/wip.md: the approach is the writers, the same code on every course).
  First writers found (study/wip.md): most « changes » are freed memory reused (DLL unloads, heap frees:
  the freeze must forget those meshes), the real writers so far exe 0x482080 (UVs), exe 0x414840 (a
  3-vertex mesh every step), MGameGL 0x100189F0 (copies at loads), the fades. Vita packages on the card:
  sr2_diag.vpk 82faa981, sr2.vpk 2aeb7561 (PCR-43, since withdrawn, the lookup by place).
  PCR-44 (hle_memory_freed) + the freeze's page generations: freed memory reused is a new mesh (needed
  before the per-frame check can go). Next: the real writers (exe 0x482080, 0x414840...) told to the freeze.
  run56 = run53 repeated (the old package): run-to-run noise ~0.5 %.
  The writers exe 0x482080 (gates' UVs) and 0x414840 (a 3-vertex mesh every step) tell the freeze
  (src/hle/exe/writers.c, 75/100): changes found late arcade_v2 14 → 10, champ10_1 29 → 21, SALU 2 → 0.
  Two more (exe 0x484a50 morphs, 0x459610 UVs; 77/100): arcade_v2 → 8, arcade → 4. PCR-43 withdrawn
  (exact baselines and fast traces re-checked without it). The Vita audit build: build_vita.py
  --release --fast-inaccuracy --freeze-audit ([audit] lines in sr2.log) for the owner's years 2 and 3.
  The lookup by place withdrawn (owner: the course's scenery frozen as a whole is the stronger lever).
  Owner's Vita audit of years 2-3: no new writer (study/wip.md); the podium's Champagn 0x10004720 and
  0x10006f20 now notices (79/100, a new HLE module Champagn). Then 0 changes left on the PC audit
  (arcade_v2, arcade, champ10_1): the starter's MGameGL 0x10003fb0 (80/100; mobile marks are page
  ranges), decommits told by PCR-44, and a freeze defect fixed (a lit draw whose output array was
  refilled kept another mesh's bytes under its source's key: a one-frame wrong mesh, a likely cause
  of the console's deformed polygons). Then the per-frame check dropped (owner, 2026-11-15: no net;
  fz_check=1 brings it back, the audit build keeps it): the sky's colours (exe 0x480460, 0x480790,
  0x480c60, 83/100) found by the shots with the check off. Next: the owner's bench and audit on the
  console, then a frozen course item's chain short-circuited (core 0, Riviera).
  TODO idea: the frozen copies' raw bytes freed once converted (~3-5 MB RAM a course; not needed now).
  Next (owner): the scenery's chain short-circuited (study/wip.md: plan, expected ~1 ms of Riviera's dense frames).
  run58 (bench, check off): −2.7 % a frame, core 1 −1 to −2 ms. Lit draws ~70 % frozen already (§4f): next
  mesh_draw's copy for frozen lit draws, then the chain short-circuit (scenery and lit objects).
  The podium's champagne drops (Champagn 0x10004cb0) a fade notice (84/100): PC audit 0 changes, colours included.
  Owner's Vita audit years 2-4: 2 unknown colour writers left (course 3 year 3, course 11 year 4): replays asked.
  Console one-frame nonsense polygons gone with static_vbo=0 + merge_draws=0 + vis_defer=0 (bisect next);
  the crowd's flicker stays (maybe the game's own). TODO: the Vita's keyboard for text entry.
  static_vbo (plan 2b) removed: the polygons' cause. Recording runs (run.py --record) now use hardware GL
  (the software one crawled); record_base_vita.txt puts the owner's console save (study/test-saves.md).
  Still too slow under Wine: run.py --record NAME --target recomp records with the native build (harness.c,
  SR2H_RECORD: the keys sampled once per step, the hook's format, 60 steps a second).
  Still too slow on the owner's PC: the Vita's audit build records too (platform/vita/measure/record.c, record_keys=0
  turns it off): the pad as the keyboard's default bindings, port/record/runN/ (keys written at each change
  of screen and at EXIT, the starting save), no sound; study/tools/vita_record.py makes the PC scenario.
  The recording's pause fixed (no steps in a pause: the keys go straight to the game then; START unmapped).
  Course 11's colour writer exe 0x4579d0 (an object's colour cap) a fade notice (85/100), found by replaying
  the owner's recording (#!put lines are read in the top scenario only: a truncated one repeats it).
  Screen-wide stretched polygons for a frame on the console when it lags (catch-up frames, with the
  opponents): not the freeze (the audit sees no shape change); draw_guard=1 (fast builds) checks every
  draw's vertices; none on the PC (lockstep, nor catch-up with SR2_PACE_SIM): on by default in the Vita's
  audit build to find where on the console. The vitaGL pool reuse theory checked and dropped (the display
  queue holds the CPU; 32 MB pools). Year 5 audit: no unknown writer (fades seen a frame late: now
  counted as known). TODO: the fog's reach.
  2026-11-15 afternoon (study/log/2026-11-15.md): the console's flashes read as a lighting jump
  (owner: Riviera's barriers at night, textures suddenly dark). Not the vertices (run5: one
  `[guard]`, a 2D NaN at a change of screen); the town's >16-light loops switch GPU/CPU lighting,
  equal on the PC. The shader's `inversesqrt(d2)` and the fog's zero range guarded (release
  6d28e5e5). Then the extremes that differ x86/ARM removed (owner): PCR-45 (`fistp` of
  NaN/inf/out of range as the integer indefinite; portable rcpss/rsqrtss with the instructions'
  denormal edges), the Vita's FPSCR FZ/DN cleared on every thread, a fast draw with a NaN/inf
  position not drawn. Left: an invalid operation's default NaN is negative on x86, positive on
  ARM (only code testing a NaN's sign sees it). Year 4's Riviera change (run3 step 16925) is
  « known » in run5.
  On the card: sr2.vpk 6d28e5e5 (the shader fix alone), sr2_v2.vpk a3b7cc59 (d80f007, everything;
  the same app: install one, test, then the other).
  The short-circuit (TODO 2): the town's call-graph profile puts 0x46cfc0 at ~7.5 % of core 0's
  instructions there (study/wip.md); next, the skipped calls' write sets.
  `--corrected` (owner, 2026-11-15): the original's bug fixes behind one build flag, on by default
  (Linux CORRECTED=1, build_vita.py --corrected / --no-corrected; rules.md « Enhancements »,
  docs/issues.md « Corrections »); today the smooth catch-up (catchup=2 its default; CORRECTED=0: 1).
  The crowd's deformation (owner: only the crowd, Riviera too): oracle vs exact vs fast town shots
  under way (traces/or_town, ex_town, ls_town1fix) to tell whether the original has it.
  Town window 18000-18400: no crowd deformation on the PC (fast vs exact: edge pixels only).
  The console's game thread ran in RunFast (FPSCR 0x03000000) before d80f007; `ieee_fp=0` keeps it.
  A self-running year-4 diagnostic (owner): run3 as scenario study/vita_run3 in the bench folder
  on the card (bench pack fixed: a #!put file listed once), the diagnostics bench package building.
  PC replay of run3 with Riviera shots every 3 steps: traces/rf_run3 (fast), rx_run3 (exact).
  The standing crowd (owner: the glitch is the crowd's) is 2D billboard quads in MGameGL's batch,
  which lives in the array [MGameGL+0x12920] that the deferred lighting and the freeze also watch.
  Now Game HLE (88/100): exe 0x4562a0 / 0x456f90 / 0x456710 (exe/crowd.c, grid.md « The standing
  crowd's batch »): the quads made on the render thread from a snapshot (sizeless builder
  0x1000e430), nothing written in that array; crowd_verify 0 differ over 519 k quads, traces and
  shots = nf_*, gate 1. Console: does the glitch go (sr2.log « object batches' crowd quads »).
  Title cut at 720x540 (SELECT YEAR): scissor cut to the picture (vitaGL's two conversions of a
  region past the framebuffer disagree); to see on the console. Card copies: traces/vita_card_2026-11-15.
  **Crowd glitch solved** (owner, release 5228bef: no crowd flicker, no broken polygon). The title cut
  at 720x540 is not the scissor (the clamp never ran there): still open, postponed by the owner (TODO.md).
  Owner's console checks (2026-11-15): car colours, the autosave and the smooth catch-up valid; the
  fog better since d80f007 but its reach still too short.
  Short-circuit: the item chain's write set measured (WSET=1 study build, platform/linux/wset.c):
  ~42 words of « last item » state and counters (study/wip.md); 0x1000b520 = the lights chosen per
  mesh (rewrites every light flag: dead if every reader is preceded by its own call, to prove);
  next the replay record and its verify.
  Stopped there (owner, credits). On the card: sr2_bench_champ.vpk ae2615d0 (champ10_1 baseline bench,
  e131d0b; bench.txt = champ10_1; options.txt's ieee_fp line removed). Next: TODO.md NEXT 2 (1)-(4).
  run59 (that bench): 12.36 ms a frame, +2.9 % on run58; traces part at step 2546 (IEEE FPSCR); next a
  run with ieee_fp=0 to separate the FPU mode's cost (TODO.md NEXT 2).
  run60 (ieee_fp=0): 12.18 ms, −1.5 % on run59, trace = run58's: RunFast now the fast builds' default
  (cores.c; exact builds IEEE). sr2.vpk of this commit on the card; options.txt's ieee_fp line removed.
  Owner: the short-circuit will take the lit items too (skip all but the light); first the lighting and
  light functions as Game HLE to understand them (TODO.md NEXT 2).
  Then (owner) TODO.md NEXT 3: d3d_draw's per-draw cost (a cache by site), course 2's step (MGInput was
  already Game HLE: 0x100056c0, 0x100078b0, 0x10008630).
  On the card (5228bef): sr2_crowd.vpk 214df151 (release), sr2_bench_crowd.vpk f6f0dfd9 (bench app,
  replays run3 = year 4; options.txt carries ieee_fp=0 for it, to remove after).
  On the card at the session's end: sr2_audit.vpk a1f5b794 (6ffc3ee: audit + keys recorded + draw_guard),
  sr2.vpk 86366dfb (release), sr2_bench.vpk abd13d9c. The order to follow: TODO.md « NEXT — from 2026-11-15 » (the short-circuit before the fog).
  Order after (owner): the audit clean, then the per-frame check dropped (round-robin net), then
  a frozen course item's chain short-circuited (only the drawing part; no game state, proven).
  TODO « Ideas »: the clocks per load (a governor), classic/enhanced chosen in the game's own OPTIONS screen (owner).
  On the card: sr2_diag.vpk 63ecd3de (3cdd4ac, hot probe bench): next, the owner's run3 of arcade_v2
  against av2_run2 (same bench pack). A lockstep artefact (catch-up steps and ~160 ms clock
  spins in 6 spans) is question #32. Tools: hotprobe.txt's P lines (`hot_report.py --steps`,
  `steps`), `vita_bench.py stages`.
- **pcrecomp**: 42 local patches (patches/modification_pc_recomp.md); PCR-42
  (lighter calls) the last, in every build.
- **Game HLE**: 72 of 100 routines (cap raised from 80, owner, 2026-11-14), fast builds only;
  `analysis/hle/registry.toml`, src/hle/README.md. Readable kernels in
  src/game/: the matrix, the terrain, the colour fade, the strip, the sprites.
- **The PS Vita** (study/vita-optimisation.md): two apps (`build_vita.py`:
  release SRCH00002, diagnostics SRCH90002). Last bench, run23 (champ10_1, 0f117b7):
  15.04 ms a frame; core 1 (the render thread) no longer limits (core 0's wait for it
  p95 0.49 ms): core 0 binds again. Core 2: the sound, `vis_defer`, sr2.log's writer.
  How the game runs there: platform/vita/docs/pipeline.html (French).
- **Known problems**: the Vita's `scratch=1` crashes the GPU in release builds
  (off by default; TODO.md); question #30 (a rare divergence of champ10_1 with
  the render thread on, Linux); a check build's shots always differ (both runs
  submit draws) and MGameGL 0x1000d440/0x1000db40 differ in `ecx` only.

### What 2026-11-07 to 2026-11-12 did, in short

Detail, with every measurement and trace name: study/findings.md « Session
findings moved from HANDOFF.md (2026-11-07 to 2026-11-12) ».
- The readable layer started (D15): registry, names and structs in `analysis/`,
  generated `types.h`/`globals.h`, the kernels above, `src/hle/` split by module.
- The Vita's speed, champ10_1 18.35 (run6) → 15.04 ms a frame (run23): PCR-42
  (−18 % alone in run18), the scene list's verdicts a frame early on core 2
  (`vis_defer`), native draws on the render thread for the sprite pass, the grid
  pass and the scene list's quads (D14), the fades on core 1, the matrices on the
  render thread, every MGameGL light kind on the GPU (`light_shader` 1), the
  draws merged on core 1 (`merge_draws`), sr2.log written from core 2.
- Reverted: the draws' preparation on core 2 (synchronisation problems in play).
- Fixed: the lit models' colours with `scratch=0` (48-byte interleaved lit
  vertices; Linux only so far); the championship progress lost when the app is
  closed from the LiveArea (`platform/common/autosave.c`: the game's own writer
  run after each change of screen).
- Measured: the game logic does not read MGameGL 0x10003e30's visibility verdicts
  (analysis/exe/visibility_logic.md); the cars' level of detail and the view
  threshold are read by the logic (the enhancements `lod_far`, `lod_bias`,
  `view_far`, `draw_far` touch the picture only).

### 2026-11-12: cleanup pass (owner: « clean the code and the docs »)

- Code: `quads_depth` removed (exe 0x46d240's depth tests on the render thread:
  exact but measured slower on core 0, off by default; ~150 lines);
  `particles.c`'s replay state zero-initialised (gcc's only warning, a false
  positive); dsound's buffer creation checks its `malloc`. gcc `-fanalyzer` over
  the hand-written C found nothing else real. Fast build: arcade, SALU and
  champ10_1 traces and shots identical to `lt_*` (traces/cl_*), gate 1.
- Docs: this file cut from 786 lines (its narrative to study/findings.md),
  TODO.md's four overlapping « NEXT » lists merged into one (the old ones in
  study/findings.md « Finished and superseded TODO items »), answered questions
  moved to study/questions.md's closed table, study/wip.md brought up to date.

### 2026-11-12 evening: `--enhanced`, the GPU crash's cause

- `build_vita.py --enhanced` (owner; implies `--fast-inaccuracy`, folder `<kind>_enh`,
  the release app): the picture's enhancements on by default through `SR2_ENH(normal,
  enhanced)` (src/hal/hal.h): `mipmaps` 2, `msaa` 4, `aniso` 1 (new), `draw_far` 150,
  `lod_far` 200, `view_far` 150; options.txt still wins. Linux: `ENHANCED=1` with `FAST=1`.
  `aniso`: Linux GL_EXT_texture_filter_anisotropic (16x); the Vita sets the sceGxm
  descriptor's minification filter to its anisotropic form (vitaGL refuses anisotropy
  through GL) 🔶 the value not checked on the console. Linux fast build, arcade: defaults
  identical to lt_arcade (traces/en0_arcade, trace and 5/5 shots); the four options on
  (SR2_OPT_*), trace identical, shots RMSE 0.010-0.018 (traces/en_arcade). Not built for the
  Vita as a package (its objects compile, both ways).
- The Vita's GPU crash with `scratch=1` read with psp2_gpucrash_parse (new in extern/,
  setup.py `gpucrash`, THIRD_PARTY.md): the index fetch faulted on sr2.elf's data; gfx_gl.c
  handed ordinary-memory indices through an element buffer, which vitaGL gives the GPU as
  is. Fixed (client-array indices). The same path's lit normals (after the vertices, read as
  one packed stream: wrong normals, reads past the draw) fixed too: GPU-lit draws leave it for
  the interleaved client path. Vita objects compile; the path cannot run on Linux; scratch
  stays 0 until the console says (TODO.md).
- Console, the same evening (87011b1, `scratch=1`): unlit polygons garbled, then a GPU **TA
  lockup** near a race's start (psp2core-1794508249; no BIF fault: the index fix holds). Linux
  with SR2_GL_SCRATCH=1 is pixel-identical (traces/sc1_arcade): a Vita-side cause; lead, the
  circular pool's slices with `buffers=2` (TODO.md). Next console test: `scratch=1 buffers=3`.
- Owner, in play: **in the release, core 1 binds in some phases of the courses** (the
  diagnostics bench showed core 0 binding). Core 1's levers (`scratch=1`, TODO.md item 6)
  count as much as core 0's; a release bench of champ10_1 says which phases.
- **`scratch=1` abandoned, its code removed** (owner: `buffers=3` crashed too, the polygons
  stayed garbled): gfx_gl.c's mapped path and arena, batch.c's mapped draws, `gl_host_scratch`
  on both hosts, the options.txt line; −276 lines. The open crashes and what was ruled out:
  TODO.md « Crashes still open ». Linux fast: arcade, SALU, champ10_1 traces and 16/16 shots
  identical to lt_*, arcade with the render thread too, gate 1 (traces/ns_*, nt_arcade).
- **GPU-lit draws written as 48-byte vertices by d3d.c** (owner: lighten scratch=0): copy_all
  writes each vertex with its normal after it (`hal_lit_vertex`), so draw_now no longer copies
  them into an interleaved buffer on core 1 (one copy of every lit vertex less: cars, crowd);
  the render thread's queue and prof's `area` know the stride. Linux fast: arcade, SALU,
  champ10_1 traces and shots identical to lt_* (traces/lv_*), gate 1; champ10_1 with the
  render thread = ar_/ht_champ10_1's trace, its shots = lt_'s (lvt_champ10_1). Console gain:
  to bench (champ10_1, core 1's draw time).
- **Core 1's unnamed 6-9 ms get laps** (owner's plan for the heavy phases, point 1; diagnostics
  builds only, PROF=1): `gen`, `fade`, `fz`, `prod` per draw, sampled one draw in four and
  scaled (the console's clock is a system call), `flush` (the held run drawn from a non-draw
  call) and `texgl` (a texture's upload on the render thread), in sr2.log's « [prof] core 1 »
  line. Behaviour unchanged (arcade traces and shots identical to lt_, traces/pl_arcade). The
  plan after the bench: 2a frozen meshes kept converted, 3 lit draws grouped with their
  uniforms set only on change, then 2b frozen meshes in GPU buffers, 4 NEON, 5 the sprites'
  divisions, 6 fewer draws (TODO.md).
- **run24** (the owner's champ10_1 bench of d4723f0, no hot probe; study/vita-optimisation.md
  « run24 »): traces equal to run23; core 0's wait for core 1 p95 2.05 ms (core 1 limits in
  places, as in the release). Core 1, 15 busiest windows: **fz 6.77 ms** (fz_raw's compare of
  every frozen draw with the game's bytes, each frame), draw 6.28, xform 3.75. Next: that
  compare in NEON (exact), then the plan's 2a. The crash dump of `buffers=3` (psp2core-1794508861)
  copied to dumps/vita, not read (scratch abandoned).
- **fz_raw's compare in NEON** (run24's lead): fz_equal and same_nocol compare 64 bytes a loop
  (XOR/OR of 16-byte lanes) instead of newlib's memcmp (two calls a vertex in same_nocol). Exact:
  595 264 cases against the memcmp logic, 0 differ (every byte flipped, sizes 0-4 160); Linux
  fast arcade, SALU, champ10_1 traces and shots identical to lt_* (traces/fq_*), gate 1, the
  same 83 « [freeze] found changed / vertices changed » lines as lt_champ10_1. Console: to bench.
- **Plan 2a, frozen meshes kept converted** (d3d.c draw_run, freeze.c fz_conv_*): a frozen draw
  whose copy is unchanged (fz_mode 2), not lit on the CPU, is drawn from its vertices converted
  once (and uv_inside's verdict), dropped when its copy is replaced or recoloured, at a stage
  load, within twice `freeze_kb`. Linux fast: arcade, SALU, champ10_1 identical to lt_* (traces
  and shots), champ10_1 with the render thread = ht_'s trace, lt_'s shots (traces/cv_*, cvt_),
  gate 1; champ10_1 1 048 576+ draws from kept conversions, 340 KB kept. Console: to bench.
- **run25** (the owner's bench of 9f09793): traces equal to run24; core 1's fz 5.80 → 3.69 ms in
  the busiest windows (busy 20.49 → 17.85), total 14.41 → 14.29 ms, over 16.67 ms 16.9 → 15.5 %.
- **Plan 3, GPU-lit draws held** (batch.c `lit_hold`, 1 by default; their hal_light copied into
  held_light, their 48-byte vertices kept in held_v; never merged) and the point lights' uniform
  arrays sent only when changed (gfx_gl.c, as set_u). `lit_flush` removed (`lit_hold=0` draws them
  at once, as before). Linux fast: traces identical to lt_* (arcade, SALU, champ10_1, and with the
  render thread), gate 1; shots: 9 of 16 differ by 1-63 pixels of 307 200, RMSE ≤ 0.0012 (opaque
  draws of equal depth reordered, as the sort; traces/lh_*, lht_champ10_1). Console: to bench.
- **The slow race frames read** (owner; study/vita-optimisation.md « The slow race frames, both
  cores »): core 0's drawing pass +6.95 ms in slow frames (272 draws against 123), of which src/dx6's
  d3d_draw +2.2 (fz_decide 2.28 ms a slow frame), the rest the game's flat per-object code; core 1
  fz 3.69, draw 5.48. Next, ranked: fz_decide by draw place (core 0), fz's compare on core 2, plan
  2b, d3d_draw's smaller laps. build/vita_pkg/sr2_hot.vpk (hot probe + bench of
  1b7806c's code, not on the card: it was not mounted) for a function-level run later.
- **run26** (the owner's bench of 1b7806c, plans 2a and 3): traces equal; core 1 xform 2.21 →
  1.56 but draw 4.06 → 5.07 (2a's kept vertices copied into held_v instead of converted: the same
  data moved), busy 12.01 → 12.37; no net gain. The bench's d_*/fz_* laps are mostly the clock's
  own cost (study/vita-optimisation.md « run26 »): fz_decide's real cost is a few tenths of a ms.
  %zu (not in the Vita's newlib printf) replaced in three log lines.
- **Plan 3's holding of lit draws removed** (owner, after run26: no gain, a few pixels moved):
  GPU-lit draws drawn at once again (`lit_hold` gone); the point lights' uniform arrays still sent
  only on change (exact). Plan 2a kept: it is plan 2b's base (the converted vertices to upload).
  Linux fast: arcade, SALU, champ10_1 traces and shots identical to lt_* again (traces/r3_*), gate 1.
- **gl_method_at lighter** (perf of champ10_1, 2026-11-12: 1.6 % of the game thread's instructions,
  most of it dev_fa80's lanes written one by one into a struct then read back whole): dev_fa80's
  four lanes in locals, the same float operations in the same order, written once. Linux fast:
  arcade, SALU, champ10_1 identical to lt_* (traces/fa_*), gate 1. The check build: with MGInput's.
- **MGInput 0x100078b0 `input_action_read` as Game HLE** (47 of 80; owner: « les touches »; perf:
  1.91 % of the game thread): an action's state from the device's bindings. Check: arcade 513 694,
  SALU 124 026, champ10_1 700 694 calls, 0 differ (traces/mic_*; the other modules' differences as
  in cdc_*); fast traces and shots identical to lt_*, gate 1 (traces/mif_*). Not done:
  0x10007106 (a loop of device method calls: little to gain) and 0x100056c0 (sr2-patcher's XInput
  hook, get-EIP code). Console gain: to bench.
- **MGInput 0x100056c0, sr2-patcher's XInput query, as Game HLE** (48 of 80; owner: the patch's
  heavy code): answers a pressed pad button or a stick value below 10 000 from the pad's cached
  state, declines (before writing) every case the patch hands to the game's own query. Check with
  `SR2_XINPUT_FUZZ=1` (src/dx6/xinput.c: pad 0 random at each call, a test only): 1 283 300 calls,
  ~90 000 answered, 0 differ; without a pad arcade, SALU, champ10_1 0 differ (traces/xz_arcade,
  xc_*); fast traces identical to lt_*, gate 1. 0x10007106 left lifted (its cost is its calls).
- **Plan 2b, frozen meshes in GPU buffers** (gfx_gl.c `hal_gfx_draw_static`, option `static_vbo`,
  1): a frozen mesh's kept conversion (plan 2a) and its indices uploaded once a version into GPU
  buffers; its draws held and sorted as before, never merged, drawn from the buffers (no copy by
  us or vitaGL). Replaced buffers deleted after the next flush (deleting at once flushed the run
  and moved 430 pixels of arcade's s11000); a lit draw that is not sortable flushes the run as
  before (a slip that moved the same pixels). Linux fast: arcade, SALU, champ10_1 traces and shots
  identical to lt_*, champ10_1 with the render thread as ht_, gate 1 (traces/sv1_arcade, sv0_
  (static_vbo=0), sw_*, swt_). Console: to bench (core 1's `draw`).
- **vec3_at** (the sprite and grid passes' vector helper, perf 1.4 %): the three lanes computed in
  locals, the xmm registers written once; exact (same traces and shots).
- **Measurement** (owner: core 0's time judged better): the clock's own cost measured at start and
  taken off each lap (work.h, prof.c; logged « a clock read costs N ns »); and the game thread's
  phase (`PHASE`, a store) sampled ~4 000 times a second from core 2 into bench.csv's new
  `ph_*` columns (game, d3d_draw's seven steps, harness, waiting): where core 0's time goes, frame by
  frame, with no clock on it. Diagnostics/bench builds only; not run yet (the next console bench).
- Both dumps show the VitaGrafix and FuckPSSE plugins loaded into the game (the owner's
  console): to keep in mind for any odd behaviour on the console.

### 2026-11-13 afternoon: the frame gate in C, the smooth catch-up

- **Why `catchup=1` gave 30 fps** (owner): the game's gate 0x4287f0, once a frame is late and a
  catch-up step has run, waits for the end of the *next* 1/60 s: a 17 ms frame is shown 33 ms.
  docs/game/hle/exe/gate.md.
- **The gate in C** (owner: rewritten first, then improved, own build flag on by default):
  src/hle/exe/gate.c, `SR2_GATE` (`GATE=1` in both Makefiles, every build; rules.md « Frame gate
  in C »; not one of the 80). The game's pacing exact: exact build traces and shots identical to
  rg_* on probe, menus, arcade, replay_salu, champ10_1 (traces/gx_*), gate 1; fast build traces
  identical to lt_* (traces/gf_*), gate 1. Lockstep always keeps the game's pacing.
- **The smooth pacing**, `catchup=2`, the default where the gate is in C (Linux and the Vita):
  ends on the 60 Hz line, lateness under a step carried and repaid, a catch-up step only for a
  whole step lost. Linux with a slower machine simulated (`SR2_PACE_SIM`, study scenario
  arcade_pace.txt): +21 to +26 % frames drawn for the same steps (study/vita-optimisation.md
  « Core 0 and the catch-up steps »). 🔶 on the console until played.
- **Core 0 now** (run41 crossed with the step tags): drawing ~6 ms, one step ~3.4 ms (what each
  catch-up step costs), flat under it (the terrain, HLE, 0.22 ms; then ~40 functions of 15-85 µs).
  No single step routine is worth a slot for the catch-up; the gate was the cause.
- **Fast shot baselines**: gf_arcade, gf_replay_salu, gf_champ10_1 replace lt_*'s shots (87e1840's
  GL_CLAMP_TO_EDGE, RMSE 0.0004-0.003 at textured edges); lt_*'s traces still hold.

### 2026-11-13 evening: the RNG users as Game HLE (owner)

- The generator's users (study/log/2026-11-13.md): all under the step; heaviest 0x453d20, then
  0x424e90, 0x404120, 0x4247a0. **Game HLE 64 of 80**: exe 0x424e90 `particles_update` and
  0x453d20 (falling particles, docs/game/hle/exe/weather.md), both checked 0 differ, fast traces
  and shots identical to gf_*, gate 1; PC perf ~2x and ~4x less. Console gain: tens of µs a step.
- `SR2_HLE_SKIP=<va>` measures one routine on and off in one build. The check build's hang at a
  race's load (0x47b8b0 run twice) fixed: trace-only (question #31).
- `catchup` default: 2 in the release, 0 in the diagnostics, bench and hot-probe apps (owner).
- The console's screen reports 59.9401 Hz; the owner takes it as 60 Hz (no clock scaling).
- Packages of 98619ff (normal, not enhanced; on the card root since 2026-11-13 evening, sr2.vpk and sr2_diag.vpk): release
  build/vita_fast_release/sr2.vpk 57c8f0c5… (catchup=2 by default), diagnostics bench
  build/vita_fast_diag_bench/sr2.vpk d80af545… (catchup=0). platform/vita/docs/pipeline.html
  brought up to date (it described 2026-11-04: scratch, 17 HLE routines, no vsync), with core 0's
  time per function and the lifted / native split (run41).

### 2026-11-13 night: readable kernels, run48

- **Readable layer**: kernels for 0x424e90 (`src/game/particles.c`, `random.c`) and 0x453d20's two
  loops (`src/game/weather.c`); `strip_node` completed in analysis/exe/structs.toml (velocity —
  was `f_20` —, life, size, shrink, fall; size 0x54), `drift_particle`, `falling_particle` new.
  Check 0 differ (arcade 13 812, SALU 10 776, champ10_1 21 238 calls each), fast traces and shots
  = gf_*, gate 1. A first try differed in xmm1 only (the lane after the move, not after the shake).
  Not kernel-able as they stand: the heavy routines that are mostly calls to lifted code
  (0x479040, 0x452570, mesh_draw, 0x10005170 whose content is d3d_draw): a kernel calls no lifted code.
- **run48** (sr2_diag 98619ff, champ10_1): traces equal to run39; total 12.54 → 12.45 ms, step
  3.92 → 3.87, over 16.67 ms 6.9 → 6.7 % (study/vita-optimisation.md « run48 »).

### 2026-11-13 night: the heavy courses and the light change (owner's lead)

Detail: study/heavy-stages.md. champ10_1's races in run48 (ms a frame): the jungle (race 1) 13.70
in its village, the town (race 4) 14.18 with a step +1 ms all along, snow and tunnel ~10, the
podium 17.36 (70 % of its frames over 16.67 ms).
- **The light change is a timed fade** ✅: exe 0x4810b0 blends each mesh's two colour sets by the
  course object's t; in the jungle t goes 0 → 1 linearly over ~1 750 frames (gdb, exact build,
  traces/fg_champ10_1). During it every faded mesh is recoloured every frame; outside it none.
  0x480460 / 0x480c60 (lifted) do the same blend for another class, without the « t moved » test.
- **The freeze holds on these courses** ✅ (32 « found changed » over run48): a light change costs
  nothing in our pipeline (frozen copies keyed on vertex bytes, the light a snapshot per draw).
  The heavy parts are heavy for their draws, their fades and (town) the crowd's objects per step.
- **near_models_draw (0x45d4a0)**: its x/z distance test in native double, the x87 window written
  as the sequence leaves it; exact by construction. Check 0 differ (arcade 69 783, SALU 10 775,
  champ10_1 95 502 calls, traces/nmc_*); fast traces and shots = kg_*, gate 1 (traces/nmf_*). The
  proof builds held the other session's uncommitted d3d.c / freeze.c / work.h changes. Gain small:
  the routine is ~65 µs a town frame on the PC (perf); ~0.1-0.15 ms on the console 🔶, to bench.
- TODO.md « The PS Vita's speed » 9: the fade by steps (fast-inaccuracy), an idea to evaluate.

### 2026-11-13 night: core 1 when models appear or change (owner)

Detail: study/vita-optimisation.md « Core 1 when 3D models appear or change ».
- run48 read ✅: core 1's big waits are the courses' loads (textures and their mipmaps, 120-145
  ms); the start's animation is the lit meshes' 30-draw probation (frames 1432-1459: 44-77 lit
  draws not frozen, then 11); a newly frozen mesh was converted twice and allocated twice; a
  fade freed the conversion and its GPU copy.
- Done, same picture by construction, core 1 only: a newly frozen draw keeps its conversion
  (one conversion, not two); a fade makes the conversion stale and its allocation is reused.
  Linux fast: arcade, SALU, champ10_1 = gf_* (traces/c1_*), gate 1; with the render thread
  = HEAD's (c0t_*, c1t_*).
- bench.csv's new `r_*` columns: core 1's work per frame (busy, fz, copies, conversions,
  uploads). Linux's Makefile now builds platform/gl with WORK's define. Gains: to measure on
  the console (the next diagnostics bench), with the fz proposals listed in the same section.
- On the card: sr2_diag.vpk c8ece9e5… (bench, 988d144: these changes and 064a9d7's
  near_models_draw): run49 read (traces equal to run48, total −1.5 %). **Core 1: fz is 20 % of
  its busy time** (2 ms a frame, p99 7 ms, ~100 MB/s); a new mesh's copy, conversion and GPU
  upload together 0.1 % (upload 130 µs each, ≤ 1.3 ms a frame), study/vita-optimisation.md
  « run49 ».
- fz's NEON loop: 256 bytes a test, one lane move, both streams prefetched (`fz_pf`, 256). Same
  answers (400 000 random cases against memcmp), Linux fast traces and shots = gf_* / c1t_*
  (traces/fz_*, fzt_*), gate 1. **Not built for the console yet** (owner: the other session is
  changing core 0); then a diagnostics bench of champ10_1 against run49's r_fz_ns.
- The console's checks of 988d144 and c94ebde, step by step: TODO.md « NEXT — on the console » 6
  (another session takes them over).

### 2026-11-14: the crowd, the town's objects as Game HLE (owner)

Detail: study/crowd.md. The owner asked for the crowd's code (display, cores 0 and 1) and ways
to speed it up, then for levers 1-3 without the native crowd draw on core 1 (« retire la piste
4 »), plus the street lamps' and billboards' draws as Game HLE.
- **What the crowd is** ✅: course objects of the kind table 0x4ca698 (pools 0x4caba0, factory
  0x45c5f0): standing crowd `hito.mot`, moving crowd `hito00-06`, people jumping aside
  `esc_L/R0-7`, flashes `frash`. A person is a rigid node hierarchy: one mesh_draw per body part
  (push, translate, turns, draw, pop). All on core 0; core 1 draws a part per GL draw. Its cost
  (run41): up to 0.84 ms a frame in the jungle's village, ~0.4 ms in town. The town's heavy
  objects are the street lamps (0x459ff0) and the billboards (`plTex`, 0x45a4e0), not the crowd
  (heavy-stages.md's lead corrected).
- **Game HLE 72 of 80** (src/hle/exe/objloop.c, docs/game/hle/exe/objects.md): 0x47af90, 0x47b530
  (the step's object loops, trace-only in the check build), 0x47b030 (the draw loop), 0x459ff0,
  0x45a4e0 (0x45a580 inline), 0x458780, 0x457200, 0x458db0 (the walks). Check 0 differ but one
  dead stack word for 0x459ff0 and 0x458db0 (below the return; registers and memory equal; read
  as the check's double run of nested calls ❓). Fast: probe, menus, arcade, SALU, champ10_1
  traces = gf_*, shots = gf_* but probe f2100 (already different without these routines:
  ocs_probe), gate 1 (traces/occ_*, ocf_*).
- **Measured on the PC** (perf_ins, -O2, champ10_1): first version +1.23 % instructions (calls
  through icall_fn4 and gl_method_at; native matrix methods dearer than their lifted SSE code:
  dropped); final version: its own rows ≈ −55 M of 45 033 M, within the noise. **Neutral on the
  PC**: these routines are mostly calls, the lifted code already makes them cheaply. Console: to
  bench (kept unless slower, rules.md « Game HLE »).
- d3d_draw's state-cache lever not redone (run43, « What not to re-propose »).
- The other session's core 1 work (988d144, c94ebde) taken over (owner); its console checks:
  TODO.md « NEXT — on the console » 6, with the packages below.

### 2026-11-14: run50 read

champ_run50 (sr2_diag 168748b9, 1a96a56) against run49: traces equal over every step; total
12.47 → 12.37 ms; core 1's fz 1.96 → 1.28 ms a frame (c94ebde's NEON loop), its busy time
9.80 → 9.17 ms; core 0: the town's step 6.18 → 5.63 ms (the step's object loops, Game HLE of
2026-11-14), the draw side within the spread. Next on the console: the same bench with
`fz_pf=0` (TODO.md « NEXT — on the console » 6c), then a race of the release (6d).

### On the card

2026-11-15 (the latest): sr2.vpk b1e4ec95 (release, fast, cf11ffc: RunFast, the native crowd,
the guards); sr2_bench_champ.vpk ae2615d0 (diagnostics bench, e131d0b; port/bench set to champ10_1;
runs run59 IEEE and run60 RunFast read, copies in traces/vita_card_2026-11-15b). Older packages
there (sr2_v2, sr2_crowd, sr2_bench_crowd, sr2_bench_year4, sr2_audit…) are superseded.
options.txt: no ieee_fp line (RunFast is the fast default).

Earlier, 2026-11-14: sr2.vpk b1c398e2… (release, fast) and sr2_diag.vpk 168748b9… (diagnostics
bench, fast): both with 988d144, c94ebde (fz NEON) and the eight routines of 2026-11-14.

sr2.vpk 8411d6d2… (release, 7d244f4) and sr2_diag.vpk 13b02b00… (bench, 03837fc) installed.
run27 (champ10_1) read (study/vita-optimisation.md « run27 »): traces equal to run26, total
14.44 → 14.17 ms. Plan 2b cut core 1's draw by 1.6 ms; its swap grew 3.2 ms, first read as a
slower GPU, withdrawn: under vsync the swap waits for the display (run26's light windows spend
9 ms there), so core 1's slack shows there. To know the GPU's share: `vsync=0` with
static_vbo=1 then 0 (the owner sets options.txt). Each core's split and the candidates: study/vita-optimisation.md « run27: where each core's time goes ». The bench's probes cost ~8 µs a draw on core 0 (~3.5 ms of a slow frame): laps now off unless work_laps=1, sr2_diag.vpk f4a36b00… (not on the card yet). run28/run29 (vsync=0, static_vbo 1/0): 2b adds ~3.6 ms of swap wait on core 1 for 1.1 ms of draw saved, frame time unchanged: static_vbo now off by default (the « slower GPU » withdrawal was itself wrong). run30 (2137c06c, static_mem=1): RAM buffers keep the swap wait (not the memory); and without the per-draw laps the bench reads 12.35 ms a frame (run29 14.06), over 20 ms 1.0 % (4.7): the probes made the slow frames. static_min: run31 (128) and run32 (256) read; default now static_vbo=1 static_min=256 (core 1 −0.23 to −0.26 ms a frame, no swap wait). vitaGL pin bumped dca4b9d → e1473ff: run33 vs run32 core 1 −0.10 to −0.19 ms, over 16.67 ms 6.6 → 6.1 % (its first start rebuilds the shader cache: 42 programs at ~0.7 s). Game HLE 53 of 80: exe 0x47b610 (checked: flags/edx/dead stack only, traces and shots equal), and for reading the race frame's relays 0x418b00, 0x41b290, 0x45f1a0, 0x47c280 (exe/raceframe.c, docs/game/hle/exe/raceframe.md; trace only in the check build; traces and shots equal). Draw attribution (hotprobe draw note): the scene pass 0x47bed0 emits 49 % of champ10_1's draws (79 % frozen). On the card: sr2_diag.vpk ceb85399… (vitaGL with HAVE_CUSTOM_HEAP; option vscratch, off by default): bench champ10_1 with the run32 options (custom heap against run33), then the same with vscratch=1. run35 (vscratch=1): no crash, trace equal, but core 1 draw +2 to +2.7 ms (vitaGL's pool is uncached memory); vscratch stays off. run36 (custom heap alone): core 1 −0.3 to −0.6 ms (swap 0.6 → 0.14), kept. vscratch removed, replaced by option ring (TODO.md vitaGL item 5): sr2_diag.vpk 445b7cfe… on the card, to bench with run36's options plus ring=1 (then ring=2 if the picture breaks). run37 (ring=1): core 1 draw −0.01 to −0.14 ms only, core 0 ~4 % slower (shared L2 polluted by the ring's cached writes): the ring removed (owner). The course is already at its highest detail ([[0x50afdc]+0x4c] = 2 keeps every node level 0-2). The course as Game HLE (exe/course.c, docs/game/hle/exe/course.md; 59 of 80): 0x47b170, 0x46d050, 0x46cec0, 0x46cdd0, 0x46cef0 checked, 0x47b470 and 0x47bdb0 trace only (traces equal), 0x46d8f0 never reached; 0x47b8b0 written (the course's level of detail; option course_lod, percent of the game's switch distance, 200 in the enhanced build; never dispatched in the check build: question #31); vsync off by default in the diagnostics apps; a third app, diagnostics enhanced (SRCH90003), packages of 9288ed6: sr2_diag.vpk 578ee478… and sr2_diag_enh.vpk c6bc228d… on the card (bench champ10_1 in both, options.txt without vsync, ring or enhancement lines); sr2.vpk (release, normal) a0c12be9… and sr2_hot.vpk (hot probe, the diagnostics app: install after both benches) 7b49697f… on the card too; run39 (diag normal) read: +0.1 ms on core 0 with the course in HLE, kept; run41 (hot probe): d3d_draw is 26 % of the race frame, the course's own logic ~12 %: the state cache in d3d_draw tried and removed (run43: no gain, what it skipped cost 0.5 ms a frame); the gpu-profile diagnostics sr2_diag.vpk fbe3f6e6… on the card (vitaGL's time per draw on core 1); run42 (diag enhanced): the GPU keeps up, core 0 +0.6 ms; the lines on the 2D in enhanced were the anisotropy (kept on a texture once set, and on the native .bg picture): now per texture, only on mipmapped 3D draws (Linux boot shots equal to normal); run44 (vitaGL profile): its draw processing 1.75 ms a frame, GPU wait 0, vertex layout cache 73 % misses (lead); GL_CLAMP_TO_EDGE never applied (int16 cache) fixed: **Linux shot baselines (sv0_*, lt_*) to retake**, traces unchanged; then the optimisation (short-circuit a frozen item's whole chain when nothing changed). Owner's order: optimise first, no move to another core yet, no CIRCULAR_POOL_SPEEDHACK, no low-precision shaders before the GPU's load is measured (TODO.md). sr2.vpk (enhanced, 49ffb6e3…) on the card. The enhanced build's mip_bias default -1.0 → -1.5 (owner: the far road blurred); vitaGL takes GL_TEXTURE_MAX_ANISOTROPY_EXT without effect, our sceGxm filter value stays the only anisotropy. HAVE_ACCURATE_MSAA not taken (the race is drawn on the display; owner). sr2.vpk (release --enhanced, 7580b1a, 8c55ec2c…) on the card. The 39 s first start of run33 was the shader warm-up rebuilding vitaGL's cache once; the race's 1.7 s frames are course loads, in run32 too. vitaGL leads (other vitaGL ports read for ideas only, never named nor copied, owner): TODO.md « vitaGL: how we use it » — a mapped vertex ring with legacy draws, make flags (not SINGLE_THREADED_GC: core 2 is idle), low-precision shaders for the enhanced build, the scratch path retried with vertices only and glDrawArrays. Core 0's slowest frames (> 20 ms): d3d_draw 4.9 ms (fz_decide 1.3, copy 1.2),
the game's code 16.4. The first diagnostics package of 7d244f4 (36159375…) froze at start: a
`__thread` in prof.c (emulated TLS takes a mutex that prof_wrap.c wraps), fixed in 03837fc.

**Next:** TODO.md, in order.

## Finished TODO items (2026-11-15)

1. ~~The console's flashes and the crowd's broken polygons~~ **solved** (2026-11-15, owner on the
   console): the shader's NaN guards (d80f007) and the crowd's batch made natively (5228bef);
   study/wip.md, study/log/2026-11-15.md. Left, only if it matters elsewhere: which of our paths
   misread MGameGL's array [+0x12920] ❓.

   Earlier notes: (study/wip.md « The scenery's chain
   short-circuited »): the town's call-graph profile is done (0x46cfc0 ~7.5 % of core 0 there,
   build/perf_wrap_step.sh); next what the skipped calls write
   (the current material and texture, MGameGL's globals), then the cache, the traces, a bench.
   `lit_direct` already skips mesh_draw's copy for lit draws (step (b) was done).

5. **A console bench** (champ10_1) with an up-to-date bench package: the effect of the check gone
   (run58: −2.7 %), static_vbo removed, the notices.

## Finished TODO items (2026-11-20)

1. ~~The fog's reach on the console~~ **solved** (owner, 2026-11-20, on the console: « OK c'est
   résolu »). The complaint (2026-11-15): far polygons popping in unfogged, then turning white, then
   fading in. The shader's fog guard (d80f007) improved it first; the fade tried on 2026-11-20
   (the fog's end held at 95 % of the scenery's distance) was removed for a fog thicker than the
   game's: the fog is the game's own in every mode (study/log/2026-11-20.md « Fog: tried and
   removed »; the race fog is dynamic, ~970 changes in champ10_1). Not measured against the
   original under Wine: closed on the owner's eye.

2. ~~The small hot functions as Game HLE (TODO NEXT 0)~~ **done** (2026-11-20, checked against
   HANDOFF.md and the logs of 2026-11-18 to 2026-11-20). Steps (1)-(2) (56 small routines, the cars'
   draws), the hle_skip sets 1-3 (runs 70-72; sets 4-7 not run, owner), a2.1-a2.4 (run68 11.66 ms),
   a3.0 (HLESTAT), a3 lot 1 (MGameGL's matrices in NEON, run73 11.37 ms), lot 2 (HLE → HLE calls made
   direct, 0x1000cd30 fused, 0x1000f610/f410 NEON, 0x47e450; run76 −0.07 ms), mesh_draw's inside,
   scene_list_draw and strip_build with prefetch (run79 11.00 ms). Leftovers moved to TODO NEXT 2
   and 3d. The item as it stood:

0. **The small hot functions as Game HLE (owner, 2026-11-16 evening; 143 of 200)** — step (1) done
   2026-11-17: 50 routines (MGameGL's device methods, MGameD3D's state methods, exe's vector
   helpers, MGLBackground's sky, the car body's levels of detail 0x44beb0/0x44ba10/0x44bab0/
   0x44bba0, 0x4436b0, 0x44c3f0, the wheels' effects 0x449db0, the course's section walk 0x47bb00);
   check and fast traces in analysis/hle/registry.toml. (a) The console bench: run67 is +2.6 %
   slower than run65, all in the gate (performance-facts.md §4h); next, later (owner): the six
   hle_skip sets (platform/vita/config/hle_skip.txt) to find which, then remove the slower ones;
   **(a2) then (owner, 2026-11-17): look whether the rewritten routines must be optimised, given
   the result.** For each group the bench shows slower (or no faster) than its lifted code, find
   why before removing or keeping it, with what the Vita's optimisation notes already established:
   platform/vita/docs/performance-facts.md (§1-2 the costs measured on the hardware: integer division
   ~367 ns, 64-bit arithmetic, clock reads, cross-core hand-overs; §4-4g what was tried and what it
   gave; §5 the traps) and study/vita-optimisation.md (the console's hot probes, run38 « shims that
   only mirror calls gain nothing », the Game HLE candidates). Questions to answer: the cost of a
   dispatched native call against the lifted body for a routine of a few instructions (table
   lookup, the registers through the guest's CPU structure, call_at's return slot); integer `/` or
   `%` in a routine's hot path; MEM32/hle_f32 accesses the lifted code keeps in host registers;
   shims that call their callees through the lifted entries (cp_call, cd_call) instead of the
   natives directly. Then optimise what can be (step (3) below, exact only), measure again on the
   console, and remove what stays slower.
   **Read on the binaries 2026-11-18** (platform/vita/docs/performance-facts.md §4h « Why they are
   slower »): the loss is in the race steps only (+7.5-12.5 % on each race slice's gate median, 0.99
   on the end screens); ~2 900 entries a frame, each paying the dispatcher's nine-register save
   (its first-call set-up compiled in) and up to two more calls for a body no shorter than the
   lifted one; carparts calls its native callees through the lifted entries; the large shims
   reload g_mem_base and the guest registers after each guest store; icall_fn caches one target;
   no integer division. **Next, in order (exact):** (a2.1) the dispatchers' set-up out of line;
   (a2.2) natives calling natives directly (= step (3) below); (a2.3) icall_fn through
   RECOMP_RESOLVE's inline cache; (a2.4) g_mem_base and the registers in locals in the large
   shims; then a console package with them and the hle_skip sets, and an entry still slower
   removed as an entry (its native code kept inline in the other natives);
   **(a2.1)-(a2.4) done 2026-11-18** (performance-facts.md §4h « The fixes a2.1-a2.4 »): fast
   traces and shots equal cn_* on six scenarios (traces/a2f_*; champ10_1's first run diverged at
   step 21018, question #30, its two reruns equal), gate 1 24/24, `GAMEHLE=check` no new difference
   over arcade, arcade_v2, SALU, champ10_1 (traces/a2c_*); the guest registers left in g_cpu (not
   worth it: the counted reloads). **Next: the console bench** of build/vita_pkg/sr2_diag.vpk
   24eef1b1 against run67 and run65, then the hle_skip sets on it;
   **run68 read**: 11.66 ms a frame (run67 12.36, run65 12.05), the draw −0.55 ms, the gate still
   +3-9 % on run65's race slices: **next the hle_skip sets 1-6 on 24eef1b1** (which group still
   costs in the step), then (a3) on what they show;
   **sets 1-3 read** (runs 70-72): the 56 gain 130 µs a frame in all, the vectors neutral, wheelfx
   and secwalk a gain. Read further (2026-11-18, traces/tg_champ1's step tags): sets 4-7 are called
   ~18 times a frame in the step, too few for the step's ~100 µs; the step grows each time the draw
   shrinks (run65, set 1, set 2): core 1's L2 traffic moving into the step (performance-facts.md §2).
   **Owner: taken as the L2 traffic; sets 4-7 not run; on to (a3).** (a3.0) first: where each small
   routine's calls come from, native or lifted (study build HLESTAT=1, traces/hs_champ10_1);
   read: a third of the small routines' calls come from native routines (inline them there), two
   thirds from lifted code; (a3.1) the native callers first; **(a3.2) owner, 2026-11-18: the lifted
   functions that call them most rewritten as Game HLE with the small routines inlined, NEON where
   their own work is four float lanes** (chosen by the calls saved a frame, from the lifted call
   sites of the HLESTAT build with RECOMP_TRACK_CALL_SITES; no RNG, a specifiable size; 49 slots);
   **(a3) after that (owner, 2026-11-18): the small routines rewritten inside the larger HLE
   routines that call them**, NEON where it pays: inlined as plain C on locals (no guest return
   slot, no g_xmm or x87 window kept when the caller's next code is shown not to read them), so
   the call, the entry and the guest-state traffic disappear; checked as any routine
   (`GAMEHLE=check` on the outer routine, fast traces and shots, gate 1), NEON only where its
   result equals RunFast's VFP bits (fast builds) and never for the x87's doubles;
   (b) step (2) done 2026-11-17 (the cars' draws, their leaves and effects; 0x485920 and 0x44c380
   left lifted); (c) step (3): the natives called directly instead of
   through the lifted entries, NEON where it pays; (d) step (4): Riviera's list
   (study/vita-optimisation.md « Game HLE candidates »).

3. ~~The point lights sent to the GPU by their count~~ **done** (b334a04, 2026-11-20): the arrays
   sent up to the lights on, HAL_LIGHTS_MAX 32; console bench run101 pending.

## NEXT — on the console (the owner)

What is on the card: HANDOFF.md « On the card ». Checked by the owner on 2026-11-15: 1, 2, 5.
1. ~~The cars' colours in championship race 2 (snow)~~ ✅ right on the console (owner, 2026-11-15).
2. ~~A championship quit from the LiveArea, then restarted~~ ✅ the progress kept (owner, 2026-11-15).
3. A champ10_1 bench against run23 (15.04 ms a frame; study/vita-optimisation.md « run23 »).
4. A release bench of champ10_1: only the diagnostics app has been measured.
5. ~~The smooth catch-up~~ ✅ validated by the owner in play (2026-11-15; `catchup=2`, now the
   `--corrected` default).
6. **Core 1's commits 988d144 and c94ebde on the console** (checked on Linux only), with the
   eight Game HLE routines of 2026-11-14 (study/crowd.md): sr2_diag.vpk 168748b9… on the card
   (2026-11-14); bench champ10_1 with options.txt without lines (as run48/49). **run50 done**
   (study/vita-optimisation.md « run50 »): a ✅ traces equal; b ✅ r_fz_ns 1.96 → 1.28 ms; f ✅
   the town's step −0.55 ms. Remaining: c, d, e's HANDOFF part done.
   a. `vita_bench.py diff champ_run49 <new> --from 1500`: traces **equal over every step** (a
      difference is a bug of these commits or of the other session's: bisect with fz_pf=0, then
      freeze=0);
   b. core 1's `r_fz_ns` against run49 (mean 1.98 ms, p50 1.46, p99 7.03 ms a frame, race frames
      without diag ones; study/vita-optimisation.md « run49 »): expected 0.7-1.2 ms mean; also
      `r_busy_ns` (run49 9.92 ms mean, 1 306 frames over 16.67 ms) and µs per KB compared
      (run49 9.8);
   c. the same bench again with `fz_pf=0` in options.txt: the prefetch's share of the gain (keep
      256 if it helps, else set the default to 0);
   d. play a race of the release with the console: frozen scenery still right (no model
      flickering or drawn stale; if so `fz_pf=0`, then `freeze=0` to place it);
   e. write the reading in study/vita-optimisation.md and HANDOFF.md;
   f. the routines of 2026-11-14 (objects' loops, lamps, billboards, crowd walks): their own time
      in the town and jungle windows against run48 (step and draw columns); `SR2_HLE_SKIP` is
      Linux only, so a second bench with them off needs a package built without them.




## Moved from HANDOFF.md on 2026-11-18 (its state of 2026-11-17 and its card notes)

### State (2026-11-17)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

- **Checks**: the oracle requalified 2026-11-01/02; the exact native build equals every baseline;
  every change is checked on probe, menus, arcade, arcade_v2, SALU (traces, shots, gate 1) and
  champ10_1, the fast build (`FAST=1 GAMEHLE=1`) against its fast baselines (newest: `traces/nf_*`,
  `cn_*`).
- **Build flags**: `--fast-inaccuracy` (speed paths, D14), `--corrected` (the original's bug fixes,
  on by default: the smooth catch-up; docs/issues.md « Corrections »), `GAMEHLE=1` / `check`.
- **pcrecomp**: 44 local patches (patches/modification_pc_recomp.md; PCR-43 withdrawn); PCR-45 (fistp and
  rcpss/rsqrtss edges as x86) the last.
- **Game HLE**: 151 of 200 routines (the cap raised from 100 to 150, then 200, by the owner, 2026-11-16: the small
  lifted functions each object calls first, then the cars' draws; TODO NEXT 0). 2026-11-17: 50 small ones (MGameGL's
  device methods, MGameD3D's state methods, exe's vector helpers, MGLBackground's sky, the car body's levels
  of detail, the wheels' effects 0x449db0 (trace-only), the course's section walk 0x47bb00): `GAMEHLE=check`
  over arcade, arcade_v2, SALU, champ10_1 (traces/m9c_*), fast traces and shots identical to cn_* on six
  scenarios, gate 1 (traces/m8f_*). Then step (2), the cars' draws' leaves (exe/carparts.c: 0x46ce90,
  0x46cf70, 0x44c320, 0x443720; traces/cpc_*, cpf_*) and the draws 0x413e30, 0x442b30 (traces/cdc_*,
  cdf_*), the effects 0x4855f0 / 0x4856a0 (traces/fxc_*, fxf_*; 0x485920 left lifted). Step (2) done.
  On the console they are slower so far: run67, « On the card » below. Fast builds only
  (`analysis/hle/registry.toml`, src/hle/README.md); readable kernels in src/game/.
- **The check tool (2026-11-17)**: a routine of the same module reached during another's native run now runs
  natively, unchecked, inside the outer routine's touch log (it used to restart that log); the log holds
  16 384 writes. Many older routines' artefact counts fell with it (0x1000d440 to 0, 0x46cdd0 from
  254 343 to 13 797 in arcade): their registry lines quote the older runs.
- **The PS Vita** (study/vita-optimisation.md, platform/vita/docs/performance-facts.md): release and
  diagnostics apps (`build_vita.py`). Bench champ10_1 run60 (cf11ffc's code, RunFast FPSCR):
  12.18 ms a frame, 5.1 % of frames over 16.67 ms; core 0 binds in the busy parts (Riviera's end,
  17-19 ms). The console's flashes and the crowd's broken polygons are solved (2026-11-15).
  Fast builds keep the FPU in RunFast (−1.5 %), exact builds IEEE (docs/issues.md).
- **Heavy frames** (2026-11-16, the hot probe of 11-15): the bench's slowest slices are champ10_1's end
  screen (Champagn's podium), not Riviera; d3d_draw (through MGameD3D 0x10005170)
  is not the largest cost (the probe inflated it: ~1.2 ms of ~11, run43); the game's drawing code per object is. Candidates: study/vita-optimisation.md; the podium: TODO NEXT 2.
- **Known problems**: the menu titles cut at 720x540 (4:3) on the console (not the scissor;
  postponed); the fog's reach still short on the console; question #30 (a rare divergence of
  champ10_1 with the render thread on, Linux).
- **Next**: TODO.md « NEXT — from 2026-11-15 »: NEXT 2a, d3d_draw's per-draw cost (the scenery skip
  of NEXT 1 was built, measured on the console and removed, 2026-11-16: below). Earlier: (1) the frozen scenery's skip (lit items
  included): step (1) answered 2026-11-16 (the skip keeps each item's 0x1000b520 call: the lights'
  off bits it leaves are read by the draws outside the scenery pass); step (2) measured
  (docs/game/hle/exe/scene_rec.md: the replay's fields, the three words, 0.06-0.28 % wrong skips to
  catch); step (3) for the unlit items: `scene_skip=1` (docs/game/hle/exe/scene_rec.md: d3d_draw's
  recorded arguments called again; 56-86 % of items; traces and shots identical), off by default
  until a console bench; next the bench, then the lit items; (2) d3d_draw's per-draw cost, course 2's step; (3) the inherited off bits as a
  `--corrected` picture fix (owner, 2026-11-16).
- **Last checks (2026-11-16)**: GAMEHLE=check traces/lc_* (arcade, arcade_v2, champ10_1, SALU);
  fast traces/lf_* equal cn_* (champ10_1: lf_ diverged once at step 18574, lf2_/lf3_/lp_ equal:
  question #30), gate 1 24/24. Study build LIGHTPROOF=1 (platform/linux/lightproof.c).
- **History**: each session's detail in study/log/; the narrative up to 2026-11-14 (moved from
  here on 2026-11-15) and every finished item in study/findings.md.

### On the card (to 2026-11-18)
2026-11-17: sr2_diag.vpk 0d7ab52f (6b609d9, --fast-inaccuracy --diagnostics --bench: the 52 new
Game HLE routines of 2026-11-17, 149 in all): run67 12.36 ms against run65's 12.05 (+2.6 %, the gate
+6.6 %), traces equal (traces/vita_card_2026-11-17). Next bench (later, owner): platform/vita/
hle_skip.txt's six sets by `hle_skip_set=N` (performance-facts.md §4h). The next package must be
built again: 0d7ab52f predates the option. Built, not yet on the card: build/vita_pkg/sr2_diag.vpk
ae9e42d3 (046d4cd: the option, the effects; copy platform/vita/config/hle_skip.txt to ux0:data/sr2/port/).
After that bench (owner, 2026-11-17): for each group slower than its lifted code, find why before
removing it, with platform/vita/docs/performance-facts.md and study/vita-optimisation.md; optimise what
can be (exact), measure again (TODO.md NEXT 0 (a2)).
2026-11-18, read on the binaries without the console (performance-facts.md §4h « Why they are
slower »): the loss is the entries' cost (~2 900 a frame, a nine-register save in every dispatcher,
bodies no shorter than the lifted ones), the natives calling natives through the lifted entries,
and the large shims reloading g_mem_base after each guest store. Plan (a2.1-a2.4), then (a3, owner)
the small routines inlined in the larger HLE routines, NEON where it pays: TODO.md; the
ae9e42d3 skip-set bench is still worth running, but a package with (a2.1)-(a2.4) first is better.
The Vita's performance notes moved to platform/vita/docs/performance-facts.md (owner, 2026-11-18).
2026-11-18 evening: (a2.1)-(a2.4) done and checked (TODO.md NEXT 0). On the card (copied 2026-11-18):
build/vita_pkg/sr2_diag.vpk 24eef1b1 (--diagnostics --fast-inaccuracy --bench; copy
platform/vita/config/hle_skip.txt to ux0:data/sr2/port/): bench champ10_1 against run67 (12.36 ms) and run65
(12.05 ms), then the hle_skip sets on it.
run68 (2026-11-18): **11.66 ms a frame** (run67 12.36, run65 12.05; over 16.67 ms 4.3 %), trace equal;
the draw −0.55 ms, the gate still above run65's: next the hle_skip sets on this package
(traces/vita_card_2026-11-18, performance-facts.md §4h).

2026-11-16: sr2_diag.vpk afd50fe9 (memcmp in place: run66, no gain, the change removed). The card
still holds sr2_bench_skip.vpk, _skip2, _skip3 (superseded, to delete). Runs 61-66:
traces/vita_card_2026-11-16.

2026-11-15: sr2.vpk b1e4ec95 (release, fast, cf11ffc: RunFast, the native crowd, the NaN guards);
sr2_bench_champ.vpk ae2615d0 (diagnostics bench, port/bench set to champ10_1; runs run59 IEEE and
run60 RunFast read: traces/vita_card_2026-11-15b). The older packages there are superseded.
options.txt: no ieee_fp line. The card's earlier bench results: traces/vita_card_2026-11-15.

## Finished TODO items (2026-11-27)

1. ~~Far scenery cut by the sky in Enhanced~~ **done** (owner, 2026-11-27: « Je te confirme que le
   problème était bien le ciel. C'est parfait maintenant »). The plan of TODO « owner requests
   (2026-11-27) », in its order: (1) measured: the sky is exe 0x462f50's task (fog off), three domes
   about the eye through 0x4811e0, as far as the game's far distance (160-240 units), drawn after the
   scenery with depth test and write; no sea among them; 0x4580a0, which raceframe.md called the sky,
   draws [0x50b128]'s fogless objects (empty on the special course). (2) 0x462f50, 0x4811e0, 0x4804c0,
   0x4807b0, 0x480d00 as Game HLE (src/hle/exe/sky.c; check 0 differ over arcade_v2, SALU, champ10_1,
   the special course; fast traces and shots = cn_*, gate 1). (3) The change in src/dx6 only (depth
   range [max, max], « less or equal », no write) for the draws 0x4811e0's shim marks, with draw_far
   not 100 %; nothing in platform/gl. (4) At 1000 % on the special course every changed pixel equals
   the run without the sky (37 317 over 14 shots), 0 other; at 100 % and with sky_far=0 identical.
   (5) sky.md, course.md, raceframe.md corrected. The Vita not measured yet.

