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

## HANDOFF.md as it stood on 2026-11-29 (its state and card notes since 2026-11-18, moved here)

Moved verbatim when HANDOFF.md was cut back to the current state (owner, 2026-11-29: « nettoie toute la doc »).

### State (2026-11-27)

| Milestone | State |
|---|---|
| M0, M0b, M1, M2a | done (2026-10-25 / 26): oracle, tools, one function then the whole exe substituted under Wine, replays in sync |
| M2b | closed 2026-10-26 (owner's re-plan); its leftovers all closed 2026-11-02 |
| M3 | closed 2026-11-01: the lifted game natively on Linux (win32hle, SDL3, OpenGL), every scenario's trace equal to the oracle's |
| M4 | met 2026-11-02: gates 1 to 3 natively, parity build, this PC (`build/regress_2026-11-02.txt`, `traces/rg_*`) |
| M5 | met 2026-11-02: sound, XInput pad, widescreen, every screen played by the owner (multiplayer left to M7) |
| **M6** | **in progress: the PS Vita** (platform/vita). Other platforms and the portable mode not started (TODO.md M6) |
| M7 | network: not before M6 |

- **Checks**: the oracle requalified 2026-11-01/02; the exact native build equals every baseline.
  Every change is checked on probe, menus, arcade, arcade_v2, SALU (traces, shots, gate 1) and
  champ10_1, the fast build (`FAST=1 GAMEHLE=1`) against its fast baselines `traces/cn_*`, and the
  routines by `GAMEHLE=check` over arcade, arcade_v2, SALU, champ10_1. Last: 2026-11-18,
  traces/a2f_* (fast) and a2c_* (check).
- **Build flags**: `--fast-inaccuracy` (speed paths, D14), `--corrected` (the original's bug fixes,
  on by default: the smooth catch-up; docs/issues.md « Corrections »), `GAMEHLE=1` / `check`.
- **pcrecomp**: 44 local patches (patches/modification_pc_recomp.md; PCR-43 withdrawn); PCR-45 (fistp and
  rcpss/rsqrtss edges as x86) the last.
- On the card: sr2_diag.vpk 4c16524c (6d4d2a3, probe + bench); its run111 read (performance-facts §4w).
- **2026-11-29, F1 + F2 on the console** (performance-facts §4z15-16): champ10_1 slow frames 6.56 → 4.47 %, race 1's fading frames 21.0 → 2.8 %, 11.69 ms a frame. A release fast package built and copied.
- **2026-11-29, F2: faded course nodes stay native** (TODO « the colour fades on the GPU »): cn_take runs the fade routine 0x4810b0 for the node and the course job sends faded draws as fz_mode 5. PC: everything equal to the step before, gate 1; champ10_1 +8 % nodes native, the cache off 656 frames instead of 2 928 (traces/ff2_*). Console: to measure.
- **2026-11-29, `fade_lit_step`** (fast, 1 by default): a lit faded copy is faded again only every 1/16 of t (or at 0 and 1); PC traces equal, s3000 within 2 levels of F1 (traces/fl_*). Guessed first that the lighting saturates on those words: wrong, it follows t smoothly.
- **2026-11-29, F1: the colour fades on the GPU** (`fade_gpu`, fast builds, 1 by default; TODO « the colour fades on the GPU »): a frozen unlit faded mesh keeps its copy, is converted once with both colour sets (A diffuse, B in the specular's rgb) and the shader blends by t; its later draws carry the last t. PC: every trace equal, gate 1 met, one shot 851 px at 1 level. Lit faded meshes (a third) stay as before: the fade there feeds the lighting's normal. Console: to measure.
- **2026-11-29, lighting idea A measured, dropped** (performance-facts §4z14): a static lit mesh's inputs equal at its next draw for only 22 % of champ10_1's lit vertices (4 % arcade_v2; 32 % / 17 % with the direction rounded): the light direction in the mesh's space follows the camera. Baking would serve < 0.1 ms. D (per-pixel) refused by the owner. Release fast package built (sr2.vpk 5799c75f) and copied to the card.
- **2026-11-29, 4b + 4c on the console** (performance-facts §4z13): champ10_1 11.72 ms a frame (4a 12.09, all off 12.51), slow frames 6.56 % (7.53, 7.91). One stage filled the arena (119 518 draws not put): try `course_kb` larger.
- **2026-11-28 night, 4b and 4c** (fast builds; TODO « 4, the design »). 4b: a pass's native nodes as one
  render-thread job (src/dx6/d3d/skip.c « the course's job », course_run → draw_exec; d3d_kept_send_state
  gone). 4c: `course_vbo` (1), the course's arena (platform/gl/gfx_gl/static.c): the nodes' converted
  vertices appended once into buffers of 65 535 vertices through glMapBufferRange (vitaGL maps in place),
  merged runs of one buffer drawn with rebased indices only. One arena, not a buffer a section: per-section
  buffers would split the merged runs (run_vbo's lesson, performance-facts §4z10). PC: 4b and 4c each
  pixel-identical to the step before on four scenarios (traces/cnf_*, cng_*). Not yet on the console.
- **2026-11-28 night, `scene_cache` and `course_native` on by default** (fast builds; owner, after run126: 12.09 against 12.51 ms on champ10_1). PC: probe, menus, replay_salu, arcade traces and shots equal, gate 1 MET (traces/df_*).
- **2026-11-28 night, 4a on the console** (performance-facts §4z12): 12.51 → 12.14 ms a frame but slow frames 7.9 → 8.2 % (the fades' frames: the cache's bookkeeping for nothing); since, the cache turns itself off when futile (PC exact, traces/cne_*). To measure again.
- **2026-11-28 night, 4a: `course_native`** (with `scene_cache=1`; fast builds, 0 by default; TODO « 4, the design »):
  a course node with a valid unlit opaque compact record is not appended by 0x47c050 but queued (its lamps
  chosen there; lamps in reach: the game's way); sent after 0x46cfc0's loop with its kept state, the pass's
  fog and the world matrix once. PC: traces equal on four scenarios, 31 of 32 shots equal (traces/cnc_*).
  Wrong turns: sending at the loop's start (the fog's range is set by the items' draws: darker walls), the
  lamps skipped (the tunnel's lit walls went dark). Not yet on the console.
- **2026-11-28 night, the plan's 0-2 on the console** (performance-facts §4z11): champ10_1 12.66 → 12.47 ms a frame, slow frames 8.27 → 7.58 %, every race better, traces equal. The card's options back to the defaults (all on).
- **2026-11-28 night, the plan's 1 and 2** (TODO « the plan of 2026-11-28 evening »): `grid_fast` (1): the grid pass
  0x454500's items but the last through the same arithmetic without the lifted protocol (frames, xmm, flags, the
  dropped length, the sphere test's call); exact: six scenarios = cn_*, gate 1 (traces/gf_*). `defer_texgen` (1):
  0x1000cd30's loop (the cars' bodies) handed to the render thread with 0x1000cbe0's coordinates (cbe0_pure: the
  same operations from a snapshot of the matrix's two columns and [B+0x1290c]); exact: arcade, arcade_v2, champ10_1,
  SALU, the special course = before (traces/tg_*). `fz_short` (1): the freeze's shortcut can be turned off. Items 3,
  6, 7 skipped (owner: already native, little left). On the card: sr2_diag_enh.vpk 7d33e7fb (A: defaults; B: fz_short=0
  grid_fast=0 defer_texgen=0 vis_trust=0), champ10_1. Next: 4 (TODO's design, 4a-4d).
- **2026-11-28 evening**: the freeze's shortcut (fz_decide: an unlit frozen unfaded mesh decided frozen under the
  same generation skips the mobile, pages, fade and dirty reads; `fz_short_verify` 0 differ over ~1.3 M draws)
  and `vis_trust` (the scene list's deferred verdicts kept for the same model and x; trusting the model alone
  moved the car's ground marks a frame, ~1 % of 4 shots; with x every shot equal) — PC: probe, menus, SALU =
  cn_*, gate 1, arcade, arcade_v2, champ10_1, the special course = vis_trust 0 (traces/sh_*, shv_*, vt_*).
  champ10_1 on the console with the cache's lit items: 12.45 / 12.51 ms but slow frames 8.2 / 7.6 % (the jungle's
  fades): scene_cache stays off. The plan's order: TODO.md « NEXT — the plan of 2026-11-28 evening ».
- **2026-11-28, the cache's lit items, the fades' fix, the sections' pre-test, the held sort by keys** (PC, all exact:
  traces and shots = cn_* on six scenarios, gate 1, 150 % and 1000 % = without; scene_cache_verify 0 differ over
  ~2.6 M matches on arcade_v2, champ10_1, the special course; traces/pt_*, lt_*, ltv_*, ky_*). champ10_1 on the
  console gained nothing with the first cache (12.66 vs 12.64 ms: fades raised the generation 876 k times, every
  send checked again; performance-facts §4z10): a faded mesh faded again now checks only its own draws (PC
  champ10_1: checks 980 k → 34 k). The special course on the PC: 86 % of items sent (73 % unlit only).
  `sec_pretest` (1): the sphere test's depth made as MGameGL makes it, a section out of the near-far range skips
  both device calls (champ10_1 at 1000 %: 41 % of sections). Next: the console (champ10_1 and the special course,
  scene_cache 1 then 0).
- **2026-11-28, docs/graphics-flow.html** (owner): each graphic element's path from the game's code to the screen and the optimisations on it, one page (also published as a private artifact).
- **2026-11-28, the compact cache: faster on the console** (`scene_cache`, what `course_bake` now means;
  performance-facts §4z10, study/draw-chain-review.md §8): special course 150 %, traces equal, 11.22 against
  11.47 ms a frame, over 16.67 ms 3.8 against 6.2 %, the finish 18.6 against 44.8 %. Why the first form was
  slower (hot probe): scene_skip's own bookkeeping +1.06 ms for −1.26 spared, its tables slowing the rest.
  PC: course_bake=1 six scenarios = cn_*, gate 1, special = without; scene_cache_verify 0 differ (arcade,
  arcade_v2, special, champ10_1). **On the card**: sr2_diag_enh.vpk cc03270d; the bench switched to
  champ10_1 (the special course's bench.txt and files in traces/vita_card_2026-11-28/bench_special_backup),
  options.txt scene_cache=1 for its run 1, then 0.
- **2026-11-28, the analysis package on the card**: sr2_diag_enh.vpk 5e63e115 (--hotprobe --enhanced --bench,
  B and new bench.csv columns: sk_tried, sk_sent, sk_refused, sk_kept; r_run_hits, r_run_made, r_run_made_ns,
  r_run_miss). The runs to make on the special course: run_vbo=1 alone (set), course_bake=1, then neither.
  The bench before it: build/vita_pkg_keep/sr2_diag_enh_bake_4ae52e78.vpk.
- **2026-11-28, course_bake on the console: slower** (performance-facts §4z10; traces/vita_card_2026-11-28):
  the special course's enhanced bench, traces equal, 11.82 ms a frame with it against 11.48 without, over
  16.67 ms 10.1 against 6.7 %. Keep it off. Next on the card: `run_vbo=1` alone (set in options.txt, with
  course_bake=0) to tell which part costs.
- **2026-11-28, B: `draw_far_scan`** (1 by default, fast builds, draw_far not 100 %): 0x47bb00 at the game's
  depth and zones, then secwalk.c sw_scan sends every section it left (wider zones, within draw_far)
  through the walk's body once, buckets 4-6 included (secwalk.md « B »). PC: 100 % = cn_*; 1000 % shots
  equal to the wide walk until the RNG parts (arcade 1829, champ10_1 12552; owner accepts). Not on the
  card (sr2_diag_enh 4ae52e78 was built before it). **On the card (2026-11-28)**: sr2_diag_enh.vpk
  4ae52e78 (09b53a2: 0x485210, course_bake), options.txt `course_bake=1` appended (the old one in
  traces/vita_card_2026-11-28/options_before.txt): bench it, then course_bake=0.
- **2026-11-28, A: `course_bake`** (owner: « exécute ton plan », fast builds only; study/draw-chain-review.md
  §7): scene_skip plus `run_vbo`, the render thread's merged runs of small frozen meshes kept in GPU
  buffers once the same list of (id, version) came 3 frames in a row (platform/gl/gfx_gl/static.c
  run_cached). 0 by default. PC: traces and shots = cn_* on six scenarios, gate 1, the special course at
  150 % = without; arcade_v2 74 % of merged runs from buffers. Not on the console yet. Also: the batches
  counted (SCENETAG « [stag] batches »: ~15 states for the frozen unlit scenery of a heavy frame), the
  race-start textures (SR2_TEX_LOG: 75 new ones, made by the game then: nothing to move).
- **2026-11-28, exe 0x485210 (the zone's mask) as Game HLE** (owner; 170 of 500; course.md « exe:0x485210 »):
  the four course tests natively (0x484d30 circles, 0x484d80, 0x484dd0, 0x484e00 circles, boxes and its
  device test), the device call through the game's method. draw_far's wider mask no longer calls the
  lifted 0x485210 256 times a frame on 0x484e00's courses (14, 15): the native test, which writes nothing.
  Check 0 differ (arcade_v2, SALU, champ10_1, the special course; traces/znc_*), fast traces and shots
  = cn_*, gate 1; at 1000 % = the build before (traces/zn_ch1000, zn_sp1000 against znb_*).
- **2026-11-28, the draw chain and the « loading by parts » reviewed** (owner; study/draw-chain-review.md,
  no code): nothing is read from the disk in a race; what goes by parts is the walk's visibility, and
  the slow frames are the parts where it lets many draws through (~51 µs of core 0 and ~59 of core 1
  an object), not the moments a part appears. Every per-item saving so far gave tenths at most: the
  unit of work is wrong. Proposed: a native retained course (sections baked once, a command a
  section; 🔶 ~2-2.5 ms on today's slow frames), a visible set by section, the start and mid-race
  spikes; the order in TODO.md « NEXT — the draw chain seen from a distance ».
- **2026-11-27, far scenery cut by the sky in Enhanced: done** (owner on the PC at 1000 %: « c'est
  parfait »). The sky is exe 0x462f50's task: three domes about the eye (0x4811e0: 0x4804c0 the dome,
  0x4807b0 the clouds, 0x480d00 the band at the horizon) as far as the game's far distance (160-240
  units), so with draw_far they covered the scenery past them (0x4580a0 is not the sky: raceframe.md
  corrected). The five as Game HLE (src/hle/exe/sky.c, 169 of 500), check 0 differ (arcade_v2, SALU,
  champ10_1, the special course; traces/skc_*), fast traces and shots = cn_*, gate 1 (traces/sk_*).
  0x4811e0's shim marks the layers (d3d_sky_layer); src/dx6 puts them at the far depth, « less or
  equal », no write, when draw_far is not 100 (option `sky_far`, 1). Special course at 1000 %: every
  changed pixel = the run without the sky (37 317 px / 14 shots). Spec docs/game/hle/exe/sky.md.
  Not measured on the Vita. `sky_far=2` (owner's idea): the sky scaled about the eye by draw_far's factor
  now, so the scenery appears from behind it as at 100 % (sky.md); the default (owner, 2026-11-27). **Vita default
  distances 350 %** (owner, 2026-11-27: all four; SR2_ENH_DIST in platform/vita/Makefile, the start
  screen's defaults; the PC's enhanced build keeps 500). Sweep (traces/sw_sp_*): on the special course
  400-500 % within ~25 px a shot of 2000 %; arcade and champ10_1's first courses (shots before the RNG
  parts, traces/sx_*): 400 % within the noise, 300 % close (course.md « The smallest draw_far »).
  **The distances on screen** (owner, 2026-11-27): `log=1` in options.txt (the release: also sr2.log)
  shows top right course_lod, draw_far, lod_far (as the adaptive detail moves them) and view_far, each
  « now % / as set », and the pressure (d3d_detail_now, hal_vita.c detail_overlay, ui.cpp sr2_ui_overlay:
  ImGui on the render thread before the swap). Built (release sr2.vpk b04734ec), not yet run on the console.
  **The adaptive detail's probes, brake and freezes** (owner, 2026-11-27: P1 P2 P5 M1 M4, not M3):
  bench.csv's ad_*/dr_*/fz_held columns and study/tools/adapt_report.py (summary, slow, cost, noise);
  the way back up braked by a budget of draws (`adapt_draws`, `adapt_room`); a late frame that froze
  new meshes left to the window (`adapt_fz_late`); `fz_new_max` (0: off). P5 on run2/run3: the share of
  slow frames repeats (1.44 / 1.40 %), the frames themselves half noise (46 of 72 common). PC: traces
  equal (traces/ad_sp350_off, ad_sp350_fz2). Not yet run on the console (on the card, below);
  the runs to make: performance-facts §4z4.
  **The floor after the GO** (owner: the release fell to 80 % at the GO with room to spare): the gate's
  catch-up steps (real time, in a race only) were counted as the frame's work; now out of it (gate.c,
  d3d_idle_us; « catch-up steps » in the 5 s line). Lockstep benches never showed it. The overlay is top right.
  The owner's race before it (traces/vita_card_2026-11-27/sr2_release_go80.log, sr2.vpk 63773cbe): in the race
  « core 0 » 11.6-16.3 ms a frame for a period of 16.4-16.6 ms (the gate almost never waited), 64-120 µs a
  draw against ~25 on the lockstep bench, the pressure at 1.0: what the catch-up steps would give 🔶; the
  period under 16.67 ms on average is not explained yet (❓ more presents than gate frames?).
  **Pressure held at 1 in the race** (owner: core 0 rarely over 80 % on the console's meter; their log
  traces/vita_card_2026-11-27/sr2_release_p1.log: catch-up 0, « core 0 » 16.35 ms for a period of 16.37):
  the wall clock less the known waits counted the game thread's other blocked waits as work. Now core 0's
  CPU time (hal_thread_cpu_us: runClocks on the Vita 🔶 units checked against the clock at run time,
  CLOCK_THREAD_CPUTIME_ID on Linux) less the gate's busy wait (`adapt_cpu`); the way up only under 90 % of
  a frame (`adapt_up_pct`, 15.0 ms) and stopped when the last 4 frames reach it; on the way up all three
  back to 100 % together (p 1-0.85), then all on to their values, the course the fastest (owner: « a
  priority is some faster, all come back »; adapt_up); the overlay shows core 0's load.
  PC: traces equal (traces/ad_sp350_cpu against ad_sp350_off); CPU ≈ wall when nothing blocks.
  **Its run** (sr2_release_cpu.log, 7af35ce): core 0 11-14 ms a frame in the race at any detail (floor or
  350 %, ~1-2 ms apart): the game's own work, not the draws; the pressure 0.85-1.0 from its spikes, which a
  lower detail does not remove (performance-facts §4z4). Next: lower only when the draws account for the excess.
  **Then (owner, 2026-11-27 evening): the way up left for now.** Done in code, off: a slow frame lowers only
  when its draws pass the calm frames' by 10 % (`adapt_geo`), under 100 % only after 5 frames over 16.67 ms
  in the window (`adapt_below`), the way up on the window's mean (PC: traces/ad_sp350_geo equal). Then
  **the adaptive detail off by default** (`draw_adapt` 0, every build) and **the Vita's distances 150 %**
  (SR2_ENH_DIST); next: the hotprobe enhanced bench (special course) to find where the slow frames are.
  **Its run** (traces/vita_card_2026-11-27/sp_hot8, performance-facts §4z5): 18.6 % of frames over 16.67 ms
  (real, probe off), plateaus not spikes, the finish 100 %; core 0 bound (freeze and core 1 not the cause); the
  draw hook ~15 µs a draw the largest item, MGameGL's sphere test the one that grows (1.1 → 7.7 µs a call).
  probe_cost.py now skips the card's torn lines.
  **The draw bench** (owner, 2026-11-27 night: the d3d_draw work reopened, « de très nombreux tests avant
  de faire quoi que ce soit », a special Vita package): study/vita_drawbench/README.md. A PC capture of
  every call into src/dx6's drawing and the guest bytes they read (src/dx6/d3d/drawcap.c, `DRAWCAP=1`
  build with the 128 MB window, build/linux_drawcap) replayed by the console's release enhanced build
  in place of the game (`build_vita.py --drawbench`, app SRCH90011), each call timed alone. Capture:
  traces/dcap_sp150 (special.txt at 640x480: at 960x544 the PC's race starts 11 steps late and is
  another race; at 640 the RNG equals the console's all along), steps 1250-5665, 4415 frames, 530 MB,
  ~190 draws a frame (300+ in the heavy parts). PC replay: jobs equal to the capture's on 4415 of 4415
  frames (loop 2; loop 1's 12 are the first texture uploads). On the card: sr2_drawbench.vpk 7c3dcc31 (3b038eed sat minutes looking for the textures list through 4.4 M records: now cap.bin.tex; the snapshot streamed into the window, ~15 MB free; no start menu),
  port/drawbench/cap.bin. **Run 1** (performance-facts §4z6): jobs equal on 4415 of 4415 frames; d3d_draw 6.6 µs a draw warm, 15.5 with 256 KB touched between draws (the in-game cost: cache misses); frozen draws 82 % of draws, 74 % of its time. The bench ignores options.txt and graphics.txt (the capture's defaults). **Run 2 prepared** (sr2_drawbench dfd6829f, study/vita_drawbench/drawbench_mid.txt): the 500-frame capture traces/dcap_mid (steps 3300-3800) on the card as cap.bin (the full one kept as cap_full.bin), cold draws sampled one in 8 and warmed back by part (state, freeze slots, vertices) to see what misses. **Run 2** (performance-facts §4z7): a frozen draw 5.5 µs warm, 13.3 cold; warming the state or the freeze slots gives back ~1.6 µs each, both with the vertices 2.8: its footprint is spread over ~100 lines; even 64 KB touched (L1 only) costs it 5 µs. **Run 3 prepared** (sr2_drawbench 5db596bd, study/vita_drawbench/drawbench_variants.txt): d3d.c variants in the bench build only (DB_VAR): 1 the draw's lines prefetched at its start, 2 the state's memo (draw_state and viewport_of skipped when nothing they read changed: 81 % of draws); PC: jobs equal with each. **Run 3** (performance-facts §4z8): V1 +5.5 % a frame, V2 −1.5 %: neither kept. **Run 4 prepared** (sr2_drawbench 651f835e, study/vita_drawbench/drawbench_code.txt): code or data, `icode=1` runs ~100 KB of straight code before the sampled draws (the instruction side emptied, the data hardly touched). **Run 4** (performance-facts §4z9): a cold draw's loss is ~75 % data, ~25 % code; ~6 µs of data misses still unnamed. The next steps: TODO.md « NEXT — the draw bench ».
  On the card: sr2_diag_enh.vpk 2b91d168 (--hotprobe --fast-inaccuracy --enhanced --bench, 150 %, adapt off);
  sr2.vpk 3e41481b (graphics.txt on the card: 120 %, draw_adapt 0, the owner's).
  Before: sr2.vpk 3e41481b and sr2_diag_enh.vpk 8e6f186b (the rise together). Before them 991e9ed9 / ab6e7e0d (7af35ce), de377b77 / 508dab44
  (9f96e19), sr2.vpk 63773cbe (--release --fast-inaccuracy) and sr2_diag_enh.vpk 61bed29d (4d93f34), options.txt log=1. Before them sr2.vpk 17de9666 and sr2_diag_enh.vpk a0b8d8f2 (be89011: a late frame acts at once, the overload remembered; the bench: the special course). Before them 1efadcf2 / 6f7ec1aa (8a4a44f, run6). Before them 69bc53da / 4dec2eea (822a418, run5). Before them cd96f682 / 902f8e43 (962cb8b). Before: 6fb4da77 / d149ec8a (d0baa76, runs sp_run2/3).
  Their bench (performance-facts §4z3, traces/vita_card_2026-11-27/sp_run2, sp_run3): 10.35 ms a frame,
  1.5 % over 16.67 ms (19 of the 82 the loads), traces equal; the adaptive detail holds the scenery at
  125-170 % for most of the race (pressure 0.65-0.8). The sky's own cost not separated (no sky_far=0 run).
  **The adaptive detail's yoyo** (owner): judged on core 0 alone and on the 90th percentile of the frames
  since the last change (30 at most), not frame by frame with core 1 (222 of 348 triggers there were core
  1's absorbed spikes); replayed on run3: 483 → 89 changes, scenery mean 141 → 330 % 🔶 (to measure).
  On the console that was worse (runs 4-5: 1.5 → 5.0 / 6.6 % over 16.67 ms, performance-facts §4z3);
  now a movement every frame (1/32 up, 1/8 down) with the scene list's verdicts a frame late (within 2 %
  of the distance, owner: « one frame late is fine as long as the speed stays »). run6: 7.2 % over 16.67 (the swing stays,
  vis_defer kept); now a late frame (core 0 over 16.67) lowers at once and the level that overloaded is
  remembered 10 s (coming back past it after 120 frames under 13.5 ms). run7 (be89011, on the card): 2.1 % over
  16.67, 9.71 ms, the scenery at its 80 % floor most of the race; its slow frames are the detail coming
  back (360 draws against 184; the freeze in 19 of 81). Stopped there (owner): next steps in TODO
  « owner requests (2026-11-27) » 4. Before that: each change eased in 8 steps over 32 frames (`adapt_ease`; steps, not every frame: a change of the
  distance costs vis_defer one frame), the sky and the scenery together. PC: traces equal, no pressure
  there (traces/se_sp350): the easing seen only on the console. TODO « owner requests (2026-11-27) » 3:
  how many pops the sky hides (noted, not done).
- **2026-11-26, draw_far's section walk by the longest path** (owner, 2026-11-25: at 1000 %
  mountains and trees appear by pieces): 0x47bb00 marks a section visited even when reached with
  depth 0 (drawn nothing); with the depth × draw_far the walks ahead and behind meet on a looping
  course and a gap of one section moves along the far side. The shim (secwalk.c, course.c
  `sw_wide_begin`; fast builds, draw_far not 100, option `draw_far_walk`) leaves a depth-0 arrival
  unmarked and walks again the children of a section reached deeper (secwalk.md « draw_far and the
  visited mark »): champ10_1 at 1000 %, nodes popping within 850 units 106 → 0. At 100 % off: fast
  traces and shots = cn_* (traces/f17_*), gate 1.
- **2026-11-26, the special course's lighting in Enhanced** (owner's recording, study/special.txt): the hidden
  cars' lamps (obj_view's cd_lamps, view_far) over-light the night course; left out on course 16 only
  (`hidden_lamps_off`, owner): Enhanced shots there = without them (traces/sp_enh_fix). TODO « owner requests
  (2026-11-26) » 1. run.py --record now honours --target recomp (it forced the original). The card's bench
  is the special course (champ10_1's saved in traces/vita_card_2026-11-26/bench_champ10_1_backup); the
  card's save is SR2_SAVE_ALL (the earlier one there too).
- **2026-11-26, run116 (enhanced bench, 500 %)**: 11.74 ms, 1.0 % over 16.67 (performance-facts §4z2); the
  adaptive detail's pressure high on isolated spikes: its way back up now a notch per 8 calm frames, 5 apart
  (owner). Simulated on run116: scenery at 100 % or less 13 → 5.4 % of frames 🔶.
- **2026-11-26, the first course's far trees: put aside (owner)**: course.md « What was left on the first
  course at 500 % ». course_lod 1000 removes the swaps below 600 units but the owner still sees trees pop;
  `walk_depth` and the near models' +0xf8 scaling tried and removed (no change). Next: a recorded run.
- **2026-11-26, run115** (027a9b4 + PCR-47, classic bench; performance-facts §4z): traces equal, 10.05 ms,
  0.9 % over 16.67 (run114's +0.2 ms was placement); the 1.7 s screen loads −1 to −3 %: ReadFile's bytes and
  LoadLibraryA are what is left (the prefetch, point 3).
- **2026-11-26, the console's popping: the walk's depth and the zones no longer adapted** (owner: far pieces
  missing after a U-turn at Riviera; graphics.txt draw_adapt=1): course.md « The walk's depth and the zones
  are not adapted ». Equal without pressure (traces/f19_1000 = fog_f17_1000, f19_champ10_1 = cn_*).
  Packages on the card: sr2.vpk c4415c28, sr2_diag d5cd0258, sr2_diag_enh 257b2720 (also PCR-47). The
  card's graphics.txt set to 500 % (owner; the earlier one in traces/vita_card_2026-11-26).
- **2026-11-26, run114** (eeab97d, classic bench; performance-facts §4y): traces equal, work counters equal,
  10.41 → 10.43 ms (draw +0.2 ms, 1.1 → 1.5 % over 16.67): placement 🔶, the changes are off in classic.
- **2026-11-26, faster loads: PCR-47** (owner: points 1 and 2 of study/wip.md « Loading on the Vita »):
  win32hle keeps each directory's listing (a name not kept: the disk as before; every guest create,
  delete, rename, mkdir, rmdir and autosave.c's write forget them) and reads read-only files through a
  64 KB window (large reads straight, other descriptor uses end it, a write renews it). Fast build
  linux_fast18: traces and shots = cn_* on probe, menus, arcade, arcade_v2, champ10_1, SALU, gate 1
  24/24 (traces/f18_*). Not yet: the exact build's run, the console's load times. Off:
  HLE_PATH_CACHE=0, HLE_READ_AHEAD=0. The popping: a 128 MB guest window build on the PC
  (build/linux_fast_win, traces/ww1000) and the render thread (traces/wt1000) show no pop either.
- **2026-11-26, the console's popping and the loads** (owner): on the PC at 1000 % Riviera shows no scenery
  appearing in view, 4:3 or 16:9 (traces/w1000*, n1000o); the owner still sees it with the adaptive detail
  off, « the course built piece by piece »: something console-only (texture uploads, the GPU copies, a
  shader made at first use) 🔶, to find with sr2_diag_enh and a screenshot. Loads: study/wip.md « Loading
  on the Vita » (the path lookups and small reads of win32hle; a cache and whole-file reads proposed).
- **2026-11-26, Enhanced defaults at 500 %** (owner): draw_far, course_lod, lod_far, view_far (SR2_ENH and
  the start screen's table); Riviera on the PC draws the same at 500 and 1000 %. The card's graphics.txt
  keeps the owner's own values (1000 everywhere).
- **2026-11-26, Riviera's popping: the adaptive detail stuck at its floor** (owner): course.md « Riviera's
  far buildings popping ». PC probe: 500 % = 1000 % on Riviera; at the floor (0.8) the scenery pops at
  100-150 units, nearer than the game. The card's log: the start-up's loads put the pressure at 1
  before the first race. A load frame (>200 ms) now resets the pressure to 0; the way back up faster
  (20 frames under 14.5 ms a notch, was 60 under 13.5); floor 80 % kept (owner). Console: to measure.
  Podium HLE paused (study/wip.md « Podium's remaining routines »).
- **2026-11-26, the VPK's images** (owner): platform/vita/logo/ (README.md: icon0 128x128, bg 840x500,
  startup 280x158, pic0 960x544, 8-bit indexed PNG), packaged by the Makefile through tools/logo.sh
  (checks size and format, writes a minimal template.xml); the images git-ignored. Model: the
  daytona-arcade-recomp project's logo_livearea.
- **2026-11-26, TODO.md checked against what was done** (owner): ticked the wide2d path (NEXT 2), the
  Classic / Enhanced start screen and A/B (owner requests 3, Ideas), draw_far's console look, the far
  plane; the fog's end marked not to do. Still open: Champagn 0x10009760, 0x1000fb10, 0x10003c30,
  0x10003010; the release crash's window-mode search; core 1; the lamps' off bits; question #30.
- **2026-11-26, Vita packages of 87bbb45** (the wide walk), on the card (copied, md5 checked): sr2_diag.vpk c13acc8e (probe, bench),
  sr2_diag_enh.vpk ae9efee9 (probe, Enhanced, bench), sr2.vpk a371cd9a (release); build/vita_pkg_keep/*_87bbb45_*.
- **2026-11-26, a global fog colour tested** (owner's question; course.md « A global change of the
  fog's colour »): scaling or offsetting the fog's colour only moves it away from the sky beside the
  fogged scenery (error 7.92 levels unchanged, 10-15 with ×0.95/×1.05 or ±3-6). Not added.
- **2026-11-26, the « soft limit » at 1000 % and the fog's colour** (owner's questions; course.md
  « What still limits the view at 1000 % »): measured, the limit is the game's fog (end 118-186
  units by course), not a cut: at 1000 % the vertices reach 500-1000 units, at 2000 % the same
  (+1 % at most); with the fog off the far rows of trees are all there. Past the fog's end the
  scenery is drawn flat in the fog's colour, which is not the sky's: at 1000 % those shapes show
  on the sky. The fog's colour equals the oracle's within 1 level on every course (exact and fast
  builds). Nothing changed: the fog stays the game's (owner).
- **2026-11-25, run110** (the specular kinds, the clock skip, 0x10018ed0; performance-facts §4v;
  traces/vita_card_2026-11-25): traces equal to run109 over every step. Single-step frames 10.62 →
  **10.36 ms**, over 16.67 ms 384 → **195 (0.82 %)**: Riviera 2.12 → 1.01 %, podium 8.78 → 3.86 %
  (76 of 82 within +10 %). The 2-step frames 138 → 29 ms (two real steps). Over 20 ms: loading only.
- **2026-11-25, wide2d's quad path native** (owner: the podium, part 2): MGameD3D 0x10005120
  (wide2d.c, docs/game/hle/MGameD3D/wide2d.md): the plain draws and the centred or stretched quads;
  declines one edge (extend), HUD frames (anchor), bg pending, trace, the bar. The object's fields read
  on the patched bytes (the asm's own layout counted by hand gave the width table 12 bytes early).
  Check 0 differ over 974 707 calls, 424 524 of them at 1280x720 (scenarios/study/champ10_1_1280x720:
  the scaled path runs only off 640x480). How many podium quads it declines: the console's probe.
- **2026-11-25, sr2-patcher's texture scan native** (owner: point 4 of the mid-race slow frames): the
  lift had a copy of the scan (0x10018d82) inside the texture create 0x10003f90 (a goto: no HLE entry,
  the probe's « 4.49 ms own » of 0x10003f90). analysis/MGameD3D/tail_starts.txt makes the jump a tail
  call (2 lines of the lift changed; exact build = the oracle's baselines, gate 1, traces/ex16_*).
  texscan.c hle_18d82: the walk natively, then the create's rest as the lift's tail. Checked at
  0x10004129 (check builds only: the rest makes surfaces and cannot run twice): 0 differ.
  The rest of 0x10003f90 is DirectDraw calls (timed apart as imports): nothing more to take there.
- **2026-11-25, grid_pass2's fold** (owner: « oui »): exe 0x4547b0's items but the last write only
  their result (grid.md « The fold »); check champ10_1 5 944 calls 0 differ; fast traces = cn_*.
- **2026-11-25, run113** (the bench of 114f1b3, classic; performance-facts §4x): 10.36 → 10.28 ms,
  over 16.67 ms 0.82 → 0.65 %; podium 14.12 → 12.17 ms (3.86 → 2.49 %); Riviera unchanged; the
  finishes of races 1-2 −15/−12 ms and their next frames −9/−23 ms, race 3's unchanged (❓). run112
  was not a measurement (the old probe app still installed, Enhanced graphics chosen).
- **2026-11-25, Enhanced defaults at 200 %** (owner): draw_far, course_lod, lod_far, view_far default
  to 200 % in Enhanced (the start screen's table, platform/vita/screens/graphics.c, and the
  --enhanced builds' SR2_ENH defaults); Classic and every PC test unchanged (100 %). A graphics.txt
  already on the card keeps its values.
- **2026-11-25, the freeze kept at a texture swap** (owner, point 1 after run111): the « texture made
  mid-race » frames are each race's finish (14 textures released, 3 made, 600-1 900 frozen copies
  dropped). fz_reset (src/dx6/d3d/freeze.c) keeps them when the course words are unchanged and
  the frame has had < 32 texture events (option fz_keep_on_swap); stage loads reset as before.
  Traces and shots = f16_* (k16_*), shots after each finish equal with the option 0/1 (fk0/fk1).
  performance-facts §4w. To measure on the console.
- **2026-11-25, scripts/prepare_game.py** (owner: a tool players use on their discs): one file, Python
  3.11+ stdlib: finds the discs, downloads sr2-patcher 0.9.1's two files at the pinned commit (the
  script and net/MGNetWk.dll, which its --install's default patches need) checked by SHA-256,
  installs, rips, patches (all but EXCLUDED), checks the MD5s (README.md « Your game files »).
  patch_game.py now runs its steps with the project's clone and refuses to go on if its constants
  differ from manifest/raw-comparison.toml and builds.toml. The owner's other European dump
  (games/other_ISO, Redump .cue split tracks): the same 3 971 game files but the music's samples
  (aligned differently, same sizes); fast16 traces and shots = f16_* on probe, menus, arcade, SALU
  (traces/oth_*, tests/oracle/common.py SR2_GAME_DIR). Languages: French, German, Italian, Spanish
  install the same game files (HELP/ and README.txt only); SR2_MSG.dll is the same in all; the
  game is in English in every language (menus are pictures). Japanese: sr2-patcher 0.9.1 refuses
  its files (OPTIONS.TXR sheet 4), left out. SR2_LANG (platform/common/shims.c; the Vita's options
  lang 0-4) gives the game's GetUserDefaultLangID (exe 0x4272b0 → [config+0x60]): menus traces and
  shots unchanged in fr, es, de, it (traces/l*_menus).
- **2026-11-25, run111** (performance-facts §4w): the podium's 0x10005120 4.55 → 3.73 ms (33 quads a
  frame left lifted: one edge, extend), podium work 16.21 → 14.56 ms; the grid's fold 0.40 → 0.28 ms
  in Riviera; the scan 6.6 → 0.8 ms in the slow frames. The mid-race spikes: start + 2 (110-150 ms)
  = the render thread uploading the race's textures (render_wait); a texture made (37-63 ms) =
  Surface4::Release → fz_reset (a sync and the whole freeze cleared, the next frame copies all
  again); start + 180 (47-78 ms) = ❓ ~45 ms with no lifted code, MGAudio's CreateThread there. The
  music idea was wrong for the bench: the sound is off there (DirectSoundCreate fails).
- **2026-11-24, MGameD3D 0x10018ed0 native** (owner; sr2-patcher's texture scan, a pixel's channels,
  ~20 000 calls in a slow frame where a texture is made mid-race): texscan.c, 162 of 500. Check 0
  differ over 26.9 M calls, fast = cn_* (traces/tsc_*, tsf_*). NEON: only in its caller 0x10018d82
  (a patcher detour ending in `jmp ebp+0x4129`), gain 🔶 under 1 ms on 45-80 ms frames: not done.
  The check build's champ10_1 diverged once under load, not again (study/questions.md). On PC no
  file is opened during races 1-3: the mid-race spikes are not file opens (traces/fl_champ10_1).
- **2026-11-24, the bench's 2-step frames were the harness's** (owner: « pics de frames lentes »):
  every lockstep frame with a catch-up step waited 166 666 clock reads (~120 ms on the Vita: 91
  frames of champ10_1). Fixed (gate.c asks harness.c's `sr2_harness_clock_skip`; Linux traces =
  cn_*, traces/clk_*). Real numbers without them: run109 10.66 ms, Riviera 12.63 ms 4.05 % over
  16.67 (was read 15.97 ms, 6.64 %). The real slow frames: Riviera's heavy views, the podium,
  loading frames (race starts, mid-race texture and file loads 45-80 ms): performance-facts §4u.
  To rebuild sr2_diag for the console with it before the next bench.
- **2026-11-24, the lighting left lifted made native** (owner): 0x1000cce0 / 0x1000cd30 now take the
  specular kinds 0x1000c890 / c8b0 (c680's colour, +0x30 | 0xffffff, c8b0 then c2d0; lighting.c
  `light_kind_at`, c680_at moved from faces.c), deferred to the render thread's CPU (`c680_pure`).
  Riviera ran 0x1000cce0 lifted once a frame with them (0.14 ms incl, run107). GAMEHLE=check 0
  differ, MGameGL's declined calls 43 006 → 0 in champ10_1; fast traces = cn_* (traces/lkc_*, lkf_*).
- **2026-11-24, scenery missing at 1000 % (owner's night picture)**: two causes. (1) The fog is the
  game's (owner, 2026-11-20): past its end (~120 units in most races) the scenery is drawn in the
  fog's colour. (2) 0x47bdb0's `v` is the depth of 0x47bb00's section walk (5 or 10, not a variant
  as believed): Riviera reached 21-32 of its 59 sections at 1000 %, all at depth ×4 (a temporary
  count). Now the pushed depth is ceil(v × draw_far's factor) (course.c, course.md « The walk's
  depth »). At 100 %: arcade, champ10_1 = cn_* (traces/wd100_*); at 1000 % champ10_1 s15000,
  s19000, s23000 show more far trees than before (traces/wd1000_* against y1000_champ10_1). A
  `fog_far` (the fog moved with draw_far) offered to the owner, not done.
  Release of 4bdb7f8 to copy (the card was unplugged): sr2.vpk 34b97654
  (build/vita_pkg_keep/sr2_depth_34b97654.vpk, --release --fast-inaccuracy).
- **2026-11-24, the lit skip** (owner: « oui fait le », despite the study's 🔶 0.1-0.25 ms): under
  `scene_skip=1` a lit item is sent from its record too (option `scene_skip_lit`, 1 by default). Its
  lighting is made again at each replay by MGameGL/mesh.c `lit_prep` (what 0x1000d440 writes before
  its draw, then the snapshot of the lights of now, cce0_defer, shared with hle_cce0); skip.c checks
  the source as fz_decide does. PC fast build: probe, menus, arcade, arcade_v2, SALU, champ10_1 =
  cn_*, gate 1 24/24 (traces/lsk_*); lit items 12.4 % (arcade_v2) and 20.8 % (champ10_1) of those
  sent. An unlit item is no longer kept when a lighting call came during it. Next: the console's
  bench: runs 108-109 (scene_skip=1, lit on / off): 11.24 / 11.21 ms, no gain (performance-facts §4t).
  options.txt on the card restored.
- **2026-11-23, the lit items studied** (owner: avoid d3d_draw for dynamically lit objects): study
  option `scene_lit_stat` (objects.c, d3d/skip.c, MGameGL/mesh.c timed parts, off by default, no cost
  off). With the render thread on (as the console) a lit frozen item costs core 0 ~0.9-1.05 µs on the
  PC (unlit 0.63-0.70), its lighting already on core 1: a lit skip would give 🔶 0.1-0.25 ms a frame at
  most; not done (scene_skip.md « The lit items »). The tests without the render thread put the
  lighting inside d3d_draw (26-31 µs): read the PC's per-draw times with SR2_GFX_THREAD=1.
- **2026-11-23, the zones exact; the console's probe run107** (sr2_diag f5d0fbc8, classic, hp_mode 3,
  champ10_1; traces/vita_card_2026-11-23b): the real times **11.54 ms a frame, 4.58 % over 16.67 ms**
  (the frames without the probe, measured); the probe 131.9 ns a call measured (calibration 35 hot,
  118 cold: the real cost is the cold one), 1.07 ms a probed frame. Slow frames: Riviera (steps
  18000-21000, 10-19 %) and the podium (22000-24000, 22-47 %). Riviera corrected: MGameD3D's draw path
  2.14 ms, sphere tests 0.52, 0x4547b0 0.40, mesh_draw 0.36 own; the podium: the draw path 2.70,
  sr2-patcher's wide2d (0x10005120, 0x10017c94, 0x10017de9) ~2 ms. exe 0x4287a0 (2 898 calls a frame
  in Riviera) is the gate's clock read in its wait loop: idle time, not work; not to skip. Zones:
  the circle lists read exactly (course.md « The visibility zones »).
  On the card (2f7760d, 2026-11-24): sr2_diag.vpk 4b57c640 (classic bench, the lit skip; options.txt
  `scene_skip=1`, `scene_skip_lit=1` appended, the old file in traces/vita_card_2026-11-24).
  Before (a83b353): sr2.vpk 3f1e3c5e, sr2_diag_enh.vpk 1d70da5a; sr2_diag.vpk f5d0fbc8 (d81ac59).
- **2026-11-23, the course's visibility zones under draw_far; settings to 1000 %; the probe in one run**:
  0x485210's zones (course.md « The visibility zones ») kept the other zones' pieces out whatever
  draw_far: the mask now takes the zones within draw_far's extra distance (champ10_1 400 %: +21 %
  scenery drawn; 100 % = cn_*). Vita Enhanced options up to 1000 % (owner; the far plane ~2 400 m at
  1000 %: depth precision to watch). Probe hp_mode 3 (default): a bench frame on, one off; bench.csv
  hp, hp_calls; `probe_cost.py bench` gives the real times, the cost a call and the corrected profile
  from ONE run (PC arcade: traces and shots = cn_*, 5.8 ns a call, traces/hp3_arcade).
  Packages of d81ac59, to copy (the card was not mounted): sr2_diag.vpk f5d0fbc8 (the probe, not
  enhanced, hp_mode 3), sr2.vpk 66f50f53, sr2_diag_enh.vpk d3aa8016 (build/vita_pkg_keep/*_d81ac59_*).
- **2026-11-23, the adaptive detail measures the work, the GPU apart** (owner: cores nearly idle, the
  detail at its floor): src/dx6/d3d/detail.c far_adapt now takes the busier of core 0 (its frame less
  its wait for the render thread) and core 1 (its lists less the present: hal_gfx_times, gfx_thread.c);
  a frame over 17.5 ms with both under 15.5 ms is a GPU miss, a notch only in 3 of the last 8 frames.
  Floor (draw_min 80) and the way up unchanged (owner). A line every 300 frames: « [d3d] adaptive:
  pressure, factors, core 0, core 1, period, GPU misses ». PC (llvmpipe, slow) at 400 %: misses
  236-291 of 300, the floor: the mechanism shown, not the console's numbers. The release writes no
  sr2.log unless options.txt `log=1` (owner: the players' cards). The console's probe run106
  (classic, hp_mode 1): calibration 36 ns a call (cold 120, off 11), the probe ~0.3-1.0 of 13.3 ms a
  frame (traces/vita_card_2026-11-23). On the card: sr2.vpk e0c89a61, sr2_diag_enh.vpk 3999ee8b
  (0f89a24 + these; build/vita_pkg_keep/*_0f89a24p_*).
- **2026-11-23, draw_far's later cuts** (owner: no difference at 400 % on the console, popping): the
  nodes' tests in 0x47c050, the native quads, the grid pass and the sprites follow draw_far
  (course.md). On the PC 400 % draws +30-65 % scenery, the crowd farther; shots barely change (fog,
  ground). Lead for the console ❓: the adaptive detail (on in Enhanced) climbs at any frame over
  15.5 ms and comes back only after 60 frames under 13.5 ms, down to draw_min 80 % (below the
  game's): its « [d3d] the adaptive detail » lines in sr2.log will say.
- **2026-11-23, platform/vita tidied** (owner): system/, screens/, speed/, measure/, tools/, config/
  (platform/vita/README.md « The folder »); the Makefile by vpath and -Isystem -Iscreens; every path
  in the docs and tools/layout/gen_order.py's NATIVE_SRC updated. The release builds and links
  (build/vita_tidy.log). On the card: sr2_diag.vpk cbc426aa (the probe, not enhanced: hp_mode),
  sr2.vpk c61f377c, sr2_diag_enh.vpk 8951d5d0, all of cf582fa (build/vita_pkg_keep/*_cf582fa_*).
  The paths in the study scenarios' comments and src/hle/hle_helpers.h followed in the next commit.
- **2026-11-23, the probe's own cost** (owner): `hp_mode` 0/1/2 (off in the same binary, on, a window
  each), a calibration line at start, `F` lines per window, study/tools/probe_cost.py (correct, fit,
  windows); platform/vita/README.md « The probe's own cost ». PC: champ10_1 traces and shots = cn_*
  in the three modes (traces/hpm*_champ10_1); the PC's calibration is a few ns, noisy (the console's
  is the one to read).
- **2026-11-23, draw_far for the course's objects** (owner: crowd and animals late at 400 %): the
  objects' wake/draw threshold [[0x50afdc]+0x88] and the near models' distance times draw_far's
  factor, the cars keep the game's (docs/game/hle/exe/view.md « draw_far for the course's objects »).
  Changes the state when draw_far is not 100 %; at 100 % = cn_*. Vita menu: a held direction repeats
  (400 ms, then 80 ms, 30 ms after 1.5 s), a click at once (ui.cpp pressed). The visible level-of-detail
  changes at 400 % on the console: likely the adaptive detail lowering course_lod first (p 0-0.5)
  when frames pass 15.5 ms ❓ (to test with « Adaptive detail » off).
- **2026-11-23, course_lod in the section walk**: 0x47bb00 (arcade's path) ignored course_lod, so the
  Vita's « Course detail distance » did nothing there; fixed (course.md). The skip's PC measure (game
  thread's instructions, lockstep): arcade_v2 −0.12 %, champ10_1 −0.28 % (~21 k / 57 k a frame): small,
  as the frozen draw was already cheap; the console bench will say.
- **2026-11-23, the scenery's skip without d3d_draw** (`scene_skip`, 0 by default; docs/game/hle/exe/
  scene_skip.md « The skip »; src/dx6/d3d/skip.c, objects.c sk_before/sk_after): a frozen unlit item's
  kept draws sent straight to the command list, mesh_draw and d3d_draw not run. Traces and shots = cn_*
  on six scenarios on and off, gate 1. 51-85 % of 0x46cfc0's items skipped (lit and recoloured ones
  refused). Core 1 unchanged by construction. Next: the console bench, then carry the colours (B).
  Vita Enhanced options: draw_far and view_far up to 400 % (owner), as course_lod and lod_far.
- **2026-11-23, what unfreezes the scenery or forbids the skip** (docs/game/hle/exe/scene_skip.md): only
  the writers (A) take a mesh out of the freeze, all told to it; the fades, the sky, the light cap
  (B) never unfreeze: a skipped draw must carry its colours; C (camera, fog, states, lamps, ids) is
  checked per item.
- **2026-11-23, the writers of model vertices rewritten** (owner: for the code's reading, before the
  scenery's short-circuit): exe 0x459610, 0x482080, 0x480460, 0x480790, 0x480c60, 0x4579d0,
  0x484a50, 0x414840 and Champagn 0x10004720, 0x10004cb0, 0x10006f20 now compute natively (kernels
  src/game/mesh.c; mesh_vertex's position and texture named); MGameGL 0x10003fb0 already was.
  GAMEHLE=check over arcade, arcade_v2, SALU, champ10_1: 0 differ each; fast traces and shots = cn_*,
  gate 1 (traces/wrc_*, wrf_*). Not split one routine per commit (readable layer rule 6): one shared
  kernel file, one check run for all.
- **2026-11-23, the check build links again**: GAMEHLE=check without FAST failed to link since
  2026-11-22 (cardraw.c calls obj_view_on, defined only under SR2_NATIVE_QUADS): a stub returning 0.
- **2026-11-23, which flows of the scenery are frozen** (owner: by bucket; study build `SCENETAG=1`,
  29 runs with fz_check=1, traces/stag_*; docs/game/hle/exe/course.md « Which of the scene's flows
  are frozen », study/log/2026-11-23.md). No frozen copy changed in any run. Buckets 1-12 are ~1 draw
  a frame (3, 4, 5, 8, 12 always frozen after probation; 2, 9, 10 never; 1, 6 no draw; 7, 11 empty):
  nothing to gain there. The frozen scenery is 0x46cfc0's items (58 draws a frame, 98.9 % unlit /
  94.1 % lit frozen) and bucket 0 (21 a frame). Each still runs its chain and d3d_draw on core 0.
  Next (owner's question): skip d3d_draw itself for those, not replay it (scene_skip's +2 %).
- **2026-11-22, draw_far for the course's sections and the cars' lamps** (owner: cliffs pop; the
  light of the cars passed pops). draw_far scaled only the objects' sphere test; now also bucket 0
  (170 m), the detail buckets (100 m, inside the fog's 120) and the sections' sphere test (MGameGL's
  far 160-240). Detail buckets 4, 5, 6 draw the RNG (arcade from step 1761): taken anyway, owner's
  choice, so **draw_far not 100 changes the game's state** (enhanced default 130); at 100 traces =
  cn_*, gate 1. The car method +0xcc is its lamps (0x44bf80), not its body: obj_view now adds the
  lamps of a car out of view (`cd_lamps`, the game's « already hidden » calls; the light manager keeps
  a lamp only when its reach meets the view): traces = the obj_view runs', the player's car lit from
  behind in dusk and rain shots. `view_far` adds far cars' lamps only (TODO). Detail:
  docs/game/hle/exe/course.md « draw_far », visibility.md « obj_view », study/log/2026-11-22.md.
- **2026-11-22, `obj_view` « Increase object view »** (owner: popping in 16:9, cars passed gone too
  early with their lamps; detail study/log/2026-11-22.md, docs/game/hle/exe/visibility.md
  « obj_view »). Measured at 1280x720: **the sphere tests' side planes are 2x too wide, not too
  narrow** (rect in pixels, focal in 640 units): not the cause. The causes: the scene list's quads
  dropped when one vertex is nearer than 0.1, and a car hidden when its centre is nearer than 1.2 m.
  Option 0/1 (owner: binary), 1 in enhanced builds, also on the Vita's Enhanced options screen.
  Quads: picture only (six scenarios = cn_*). Cars: not hidden for the logic either (owner's
  choice): the state differs from the game's when on (arcade RNG from step 2753), so .REP demos
  and replays recorded in Classic desync in Enhanced. Off: traces = baselines. A « drawn but hidden »
  variant draws nothing (0x442b30 skips a car marked 2): `view_far` probably draws nothing either
  (❓, TODO). Vita: not built, not measured (run105 to do).
- **2026-11-20 evening** (detail: study/log/2026-11-20.md):
  - **The data between the cores, counted** (PC, fast build, temporary `SR2_TM` instrumentation kept
    as build/tm2_measure.patch; performance-facts.md §4s): draw headers 1/3-1/2 of the command list
    (36-86 KB a frame), their 56 B lightset unused in 99-100 % of draws, viewport never changing;
    core 1 copies the held vertices again (36-88 KB a frame); vitaGL 200-300 KB a frame. Light
    snapshots small on the PC, their lights changing mesh to mesh (no dedup lever); textures no lever.
    Levers (a)-(e) in TODO « owner requests » 4. **(a)+(b) done**: a 32-byte record plus only the
    blocks that changed (d3d.c draw_rec / r_job): headers 321 → 74-96 B a draw (−70 to −77 %, podium
    90 → 21 KB a frame); fast traces and shots = cn_* (six scenarios, and with the render thread),
    exact = baselines and its own shots. Owner's order: a Vita test build of (a)+(b), then (c) and a
    build, (d) decided on those two results. **(c) done**: the light snapshot written into the list
    and read there by core 1 (copied at the list's end only if still current; hal.h
    hal_gfx_job_lives, hal_gfx_on_list_end in gfx_thread.c, the job queue, not the picture): fast
    traces and shots = cn_* (six scenarios, and three with the render thread). **(d) measured and
    dropped**: 55-75 % of the held copies end in merged runs (which must stay contiguous), net
    9-31 KB a frame (Riviera 8.6). Left on core 1: vitaGL's own copy, (e) L1. **(e) done** after
    gpubench cleared static_vbo (§1b, §4g corrected): platform/gl/gfx_gl/static.c, static_min 64
    (the size measured: 60-75 % of the frozen bytes), age 8, ban after 2, no delete while racing;
    PC fast traces and shots = cn_* (nine runs), ASan clean with the render thread; run99 to do.
  - **Release crash** (audio mixer, a host buffer past the guest window overwritten): pcrecomp PCR-46
    guard (4 MB past the window, logged once). ASan clean. Open: the window-mode PC build
    (build/linux_fast_win) on long scenarios to catch a writer past the window.
  - **Hot code placement**: the slim order (gen_order.py --slim, 69 natives + 49 lifted) kept: run92
    156 frames over 16.67 ms, run91 (wide) 418, run89 135 (performance-facts.md §4r2).
  - **Release start screen** (Classic / Enhanced / Enhanced options, platform/vita/README.md);
    enhanced defaults draw_far and view_far 130 %, course_lod and lod_far 150 %; the **adaptive
    detail** (course_lod, then draw_far, then lod_far down to 80 %, fast drop, slow rise): run94
    enhanced 325 frames over (run90 fixed 785, classic run92 156), the podium 235 at the floor (§4r3).
    **The fog is the game's in every mode** (a fade tied to draw_far was tried and removed).
  - **The PS Vita's keyboard for text fields**: exe 0x47ecd0 ([[outside]], declines) +
    platform/vita/screens/ime.c (docs/game/hle/exe/textentry.md). PC menus equal; untested on the console.
  - **Core 1, exact**: the GPU light once per generation (piste 1), 32-byte hal_vertex in fast
    builds (piste 2), normals and uv verdict in the copy pass (piste 3). PC traces and shots equal.
    run95 (pistes 1-2): core 1 8.07 → 7.97 ms, podium 12.43 → 12.28, frames over 515 → 507;
    core 0 within noise (performance-facts.md §4r4). Piste 3: sr2_diag cc12e4ad on the card, run96.
  - **Cleanup**: carparts.c split (cardraws.c, careffects.c), visibility.c (scene.c), MGameGL
    device.c (device2.c), d3d.c (d3d/detail.c): includes only, the same translation units.
  - Open (owner): the « online » entry must do nothing (TODO « owner requests » 1); core 1 next
    pistes (TODO 4); the podium's lifted code (wide2d, Champagn, Record).
- **2026-11-20, the course map and the code's placement**: the map before a race 16.67 → 12.88 ms
  (MGameGL 0x1000cf30's faces in NEON lanes, §4q); the podium's people (Champagn 0x10006e10) native.
  **The placement of the code moves the console's times by 0.1-0.2 ms** (run88: 1.7 KB of padding
  alone); the race's hot code now linked first in a fixed order (platform/vita/layout/order.ld from
  tools/layout/gen_order.py, -ffunction-sections, §4r): **run89 10.84 ms the whole run (best),
  Riviera heavy 15.31, frames over 16.67 ms 113 (Riviera 5, podium 93)**. Regenerate the order
  after a change to the hot set. Earlier « no gain » / « small loss » readings mixed placements:
  to re-measure with the layout fixed. Owner: render-side work for the podium not for now (earlier
  tries failed); the podium's core 1 ~17.7 ms stays the limit there. Next: the wide2d quad path
  (sr2-patcher, menus/map/podium), then re-measure the abandoned rewrites with the layout fixed.
  The release (LTO) placed too since gen_order.py --elf (§4r): `ux0:sr2.vpk` 86308f7b on the card
  for the owner's test in real play. Next owner feature: the Classic / Enhanced choice at start
  (TODO.md « Ideas »: ImGui, remembered, the pad).
- **2026-11-20, the heaviest lifted code in Riviera as Game HLE** (owner): the sprites' chain (exe
  0x46d560 + 0x46c140, MGameGL 0x1000f190, exe 0x485920) and the HUD (exe 0x429d70, 0x42d5d0); the
  cap raised to 500 (owner). run85 (90442bbb) against run80: 11.00 → 10.99 ms, within the noise;
  kept. Learned (performance-facts §4p): the dispatcher's hash must stay at 256 slots (1024 cost
  0.2 ms); x87 shims must compute in locals and set the window once; hle_touch the argument slots
  a routine writes. Checks: traces/p11f_* equal to cn_*, gate 1; p11c_* 0 differ but 0x429d70's
  3-4 a run in [0x5b2454] (its lifted element callbacks run twice by the check). Next in the HUD:
  0x42ac60, 0x42dba0, the list walk 0x4010d0 (sr2-patcher's hook inside). objects.md: 0x46d560 spec.
- **2026-11-20, prefetch along the quads and the objects** (owner: « que 1 et 2 »): sq_loop
  (0x46d240) and objloop.c's three loops (0x47af90, 0x47b030, 0x47b530) fetch ahead. run80:
  frames over 16.67 ms 393 → 245 (Riviera 76 → 32), Riviera heavy −0.23 ms, whole run +0.03
  (the early stages ~+0.1, not separated from drift; run81 quads alone worse). PC: traces/p4f_*
  equal to cn_*, gate 1; GAMEHLE=check traces/p4c_* the same counts as p3c_*. Riviera needs ~0.5 ms
  more; the podium (~280 slow frames) is the larger block (wide2d, owner's decision).
  Owner: a loss on light frames does not matter (slow frames are the target): kept as is.
- **2026-11-20, points 2 and 3 (owner: « fait que 2 et 3 »)**: run78 (probe 07a14513) saw inside
  mesh_draw (no dominant piece: ~1.5-2 µs of glue a routine a mesh, d3d_draw the rest) and
  scene_list_draw (three walks of a 2 000-entry list waiting on memory). Changes, exact by
  construction: 0x452570's scan and e30_defer's walk prefetched, 0x452570's walk of the empty tail
  skipped, strip_build prefetches the next node. **run79 (b729e58d): 11.36 → 11.00 ms a frame,
  Riviera heavy −0.59 ms**, trace equal (performance-facts §4o). PC: fast traces and shots equal
  to cn_* on the six scenarios, gate 1 24/24 (traces/p3f_*); GAMEHLE=check arcade and SALU the
  same counts as d2c_* (452570 and 425170 0 differ); arcade_v2 and champ10_1 check (p3c_*) were
  still running at the commit. Not taken: points 1 (d3d_draw's frozen path) and 4 (batching).
- **Game HLE**: 161 of 500 routines (cap raised from 200 to 500 by the owner, 2026-11-20), fast builds only (`analysis/hle/registry.toml`,
  src/hle/README.md; readable kernels in src/game/). 2026-11-16/17: 56 small hot routines and the
  cars' draws (TODO NEXT 0 steps 1-2), slower on the console at first (run67). 2026-11-18: why
  (each entry cost more than its body) and the fix a2.1-a2.4 (the dispatcher's set-up out of line,
  natives calling natives directly, icall_fn's cache, the memory base read once): src/hle/README.md,
  platform/vita/docs/performance-facts.md §4h.
  a3 lot 1 (2026-11-18 night): MGameGL's matrix methods in NEON lanes when the FPSCR is RunFast
  (fa80, f280, f370, f4f0, f580; f1d0/f160 copies): checked (traces/n1c_*, n1f_*); **run73: 11.37 ms a
  frame (run68 11.66), 854 frames over 16.67 ms (3.5 %, run68 1 036)**, performance-facts.md §4i.
- **How to optimise** (the method, the techniques, a checklist): docs/optimisation-methods.md (general; the Vita as the example)
  (2026-11-19).
- **The PS Vita** (platform/vita/README.md, platform/vita/docs/performance-facts.md,
  study/vita-optimisation.md): release and diagnostics apps (`build_vita.py`). **Bench champ10_1
  run68 (bf2e497's code): 11.66 ms a frame, 4.3 % of frames over 16.67 ms** (run65 12.05, run67 12.36).
  The step (« gate ») is still ~0.15 ms above run65's in the races: some of the 56 still cost there.
  Fast builds keep the FPU in RunFast, exact builds IEEE (docs/issues.md).
- **Heavy frames**: the bench's slowest slices are champ10_1's end screen (Champagn's podium);
  d3d_draw is ~1.2 ms of ~11 (run43), the game's drawing code per object weighs more (TODO NEXT 2, 3).
- **Adaptive detail** lowers twice as fast since 2026-11-21 (`adapt_rate` 2; back up unchanged): run104 (533d22f7): no measurable change against run103 (0.9 % both; Riviera's slow frames 111 → 102). 0x1000b600 never called: dropped.
- **run103 (enhanced, adaptive detail)**: 10.71 ms, 0.9 % over 16.67 ms = classic run102; run94 was 1.8 %.
- **MULTI-PLAYER** goes back to MODE SELECT (2026-11-21, gate.c sr2_no_lobby, every build).
- **mesh_compose 0x10003fb0** native since 2026-11-21 (b50/b90 inlined, NEON; check 0 differ, traces = cn_*); console bench to do.
- **TODO.md** brought up to date 2026-11-20 (NEXT 0 closed, fog closed, « Where it stands » from run98-100).
- **Known problems**: the menu titles cut at 720x540 (4:3) on the console (not the scissor;
  postponed); question #30 (a rare divergence of
  champ10_1 in the fast build on Linux, at step 21018 or 18574; reruns of the same binary equal).
- **Goal (owner, 2026-11-18): no frame over 16.67 ms; never an added frame of latency.** run68: 4.3 %
  over (the podium ~660 frames, Riviera ~285 of which 92 are bench spins). TODO.md top of NEXT.
- **2026-11-19, the per-object chain (not yet on the console)**: the HLE → HLE calls through the
  lifted entry made direct (visibility.c `method_at`, objloop.c `ocall`: nat_at first; mesh.c's
  three MGameD3D/MGameGL calls), MGameGL 0x1000cd30 (the texture-coordinate vertex loop) fused with
  its lighting and 0x1000cbe0, MGameGL +0xdc 0x1000f610 and +0xb8 0x1000f410 in NEON lanes, exe
  0x47e450 (a car's wheels) as Game HLE. Checked: GAMEHLE=check 0 new difference (traces/d1c_*,
  d2c_*), fast traces and shots identical to cn_* on six scenarios, gate 1 (d1f_*, d2f_*). Estimated
  0.2-0.3 ms a frame; **measured run76 (2026-11-20): −0.07 ms a frame (draw −1.0 %), Riviera −0.11 ms,
  podium ~0; over 16.67 ms 3.9 % → 3.7 %; trace equal** (performance-facts §4m). A third of the
  estimate. The probe now sees the natives (`n:<module>` records, options.txt `hp_seconds`, §4l);
  its package sr2_diag 973d4119 (build/vita_pkg_keep/sr2_diag_hotnative_973d4119.vpk) is on the card
  with `hp_seconds=2`. **run77 read (§4n): +51 µs of core 0 an extra draw in Riviera = exe natives ~17,
  d3d_draw ~10-15, mesh_draw ~10, lifted ~9; no single routine to rewrite. Next: d3d_draw's
  frozen short path (exact, ~0.5 ms), mesh_draw's inside on the probe, scene_list_draw's loop.**
  Owner (2026-11-20): points 2 and 3 only. Done first: the probe sees inside mesh_draw, strip_build's
  device calls and scene_list_draw (§4n « Seeing inside »); package sr2_diag 07a14513
  (build/vita_pkg_keep/sr2_diag_hotinner_07a14513.vpk) on the card with hp_seconds=2: run78, then
  rewrite what it shows (windows 207-209 vs 175-176 as in §4n).
- **Hot probe read (2026-11-19, run75, performance-facts.md §4j)**: Riviera's slow frames are twice
  the draws (~15 µs a draw + ~35 µs a lit mesh on core 0), 72 % of core 0 already in HLE routines,
  the lifted rest 3.6 ms over 314 functions; core 1 15.1 ms there. The podium: both cores ~17 ms,
  half its core 0 still lifted (MGameD3D 0x10005120 and the patcher's 0x10017xxx code, Champagn, Record).
  The MGameD3D part is sr2-patcher's wide2d (2D copied and scaled when the buffer is not 640x480:
  always on the console, never under the oracle): 1.77 ms a podium frame (§4j).
  Lights are already sent only when they change (the 1.7 KB a lit draw was the vertex copies).
  Slow frames are close to the line: Riviera all within +10 % (median +0.81 ms), podium 92 % within
  +10 %. grid_pass2 (double precision) and sprites (core 0 cull already native) are not NEON levers.
  Draws by origin and the HLE's lifted calls (§4k, probes `[hdb]` and `--edges`, PC): Riviera's heavy
  view +36 scenery draws (91 % frozen) and +13 opponents' car draws; 610 lifted calls a frame from HLE
  routines (~0.75 ms, spread), 919 HLE → HLE through the lifted entry (~0.1 ms).
- **Next** (TODO.md, top of NEXT): the per-draw path inside the HLE (d3d_draw, mesh_draw's lit path,
  0x418b00/0x47bed0's native parts) measured by laps then trimmed; the podium's lifted heads as
  Game HLE; then (d) Riviera's candidates, NEXT 2 the podium,
  NEXT 3 (course 2's step, the heavy frames' candidates), NEXT 4 (the lamps' inherited off bits,
  `--corrected`).
- **History**: each session's detail in study/log/; the narrative up to 2026-11-14 and every
  finished item in study/findings.md (« Moved from HANDOFF.md » there for the older states).

### On the card

- **On the card (032f8de, copied 2026-11-23)**: `ux0:sr2_diag_enh.vpk` bdfe2679 (enhanced bench:
  build/vita_pkg_keep/sr2_diag_enh_skip_bdfe2679.vpk) and `ux0:sr2.vpk` 7930db84 (release:
  sr2_skip_7930db84.vpk): the writers native, course_lod in the section walk, draw_far and view_far up
  to 400 % in Enhanced options, the scenery's skip compiled in but off. The skip's bench: two runs of
  champ10_1, options.txt `scene_skip=0` then `scene_skip=1` (traces must be equal).
- **On the card (84a849b, copied 2026-11-22)**: `ux0:sr2_diag_enh.vpk` 0572f9c9
  (enhanced bench: build/vita_pkg_keep/sr2_diag_enh_df_0572f9c9.vpk), `ux0:sr2.vpk` e4c06c39 (release:
  sr2_df_e4c06c39.vpk). They replace 1e924acc and b831124c below. run105 with 0572f9c9: more scenery
  drawn (the sections at draw_far), so a cost to watch; the trace differs from run104's by design.
- obj_view built (febbf78), replaced by the line above: `ux0:sr2_diag_enh.vpk` 1e924acc
  (enhanced diagnostics bench, obj_view on: build/vita_pkg_keep/sr2_diag_enh_ov_1e924acc.vpk), run105
  against run104 (533d22f7); `ux0:sr2.vpk` b831124c (release, obj_view on under Enhanced:
  build/vita_pkg_keep/sr2_ov_b831124c.vpk). The bench's trace will differ from run104's (the cars
  passed are no longer hidden for the logic).
- `ux0:sr2.vpk` 0f4237ec (0c481b5: adapt_rate 2, MULTI-PLAYER guard): the release, build/vita_pkg_keep/sr2_0f4237ec.vpk.
- `ux0:sr2.vpk` bbc6a60f: the release (start screen, adaptive detail, the keyboard, pistes 1-2).
  Release 027210c8 (replaced on the card by 96522cd4) (48aa6b0,
  build/vita_pkg/sr2.vpk = build/vita_pkg_keep/sr2_vbo_027210c8.vpk) with (a)+(b)+(c)+(e): the draw
  records, the light snapshot in place, the frozen meshes in GPU buffers (`static_vbo=0` turns the
  last off). bbc6a60f kept as build/vita_pkg_keep/sr2_p12_bbc6a60f.vpk.
- **On the card** `ux0:sr2_diag.vpk` = build/vita_pkg_keep/sr2_diag_mc_3ce49543.vpk
  (d0ee3a6, classic diagnostics bench, mesh_compose native): run102 done: trace equal to run101; total
  10.68 → 10.77 ms (noise/placement), over 16.67 ms 1.0 → 0.9 %; podium core 0 13.84 → 13.77 ms, its
  frames over 16.67 ms 71 → 40; core 1's slow frames 309 → 269.
- e1fca30a (2bec473, the ban on two give-ups within 60 frames): run100 done, trace equal to run98,
  core 0 +0.22 ms against run99 (placement 🔶), core 1 equal. Release 96522cd4 of that commit.
- `ux0:sr2_diag.vpk` f3e2c1a0 (b334a04): classic bench, HAL_LIGHTS_MAX 32 (§4s2): **run101 done**:
  trace equal to run100; 10.68 ms a frame, **1.0 % over 16.67 ms** (run100 1.9, run99 1.1); Riviera's
  core 1 −0.33 ms, core 0 −0.32 everywhere (placement 🔶), core 1's slow frames 250 → 309.
  traces/vita_card_2026-11-20/champ_run101.
- dd72f873 (build/vita_pkg_keep/sr2_diag_vbo_dd72f873.vpk): classic bench, (a)+(b)+(c)+(e) the frozen meshes in GPU buffers
  (static.c, static_min 64): run99 done: **core 1 −0.44 ms a frame, its slow frames 273 → 175, core 0
  −0.16**, no GPU wait added; the trace diverged at step 18569, the RNG first: question #30 (the fast
  builds' timing dependence) now seen on the console too (performance-facts §4s (e)). Riviera
  gained nothing: its meshes switch layout as its lights come and go and were banned at the second
  give-up; now banned only on two give-ups within 60 frames (PC: Riviera's draws from buffers +31 %).
- e2658d80 (kept in build/vita_pkg_keep/sr2_diag_recc_e2658d80.vpk): run98 done, trace
  equal to run97; core 0 −0.12 ms (Riviera 11.47 → 11.35, slow frames 65 → 36), core 1 −0.08,
  vita_bench 1.6 → 1.2 % over 16.67 ms (traces/vita_card_2026-11-20/champ_run98). run97 (1a8d9d36, (a)+(b)) done: trace equal, list −22 % (podium −39 %), slow frames core 0
  388 → 274, core 1 382 → 322, vita_bench 2.1 → 1.6 % over 16.67 ms (traces/vita_card_2026-11-20/
  champ_run97). Kept in build/vita_pkg_keep/ (sr2_diag_recab_1a8d9d36, sr2_diag_recc_e2658d80,
  cc12e4ad, b68bcc2b).
- `ux0:gpubench.vpk` (study/vita_gpubench, SRCH90010): run 1 read (performance-facts §1b): vitaGL's
  client-array copy ~3.5 µs a KB on core 1 (a buffer draw ~4 µs flat: the port's ~0.8-1.2 ms a frame
  🔶); every lifetime pattern, static_vbo's included, 0 of 600 frames wrong: static_vbo's cause is
  elsewhere (lit 48-byte stride, layout cache, VRAM full, thread). **Run 2 on the card** (part C:
  static_vbo with the fog attribute, lit 48-byte draws, textures, VRAM nearly full, a heavy frame,
  drawn on a thread of core 1; seven variants × reference / as it was / the plan): read, 0 frames
  wrong everywhere (performance-facts §1b): static_vbo cleared (« What not to re-propose »).
- `ux0:sr2_diag_enh.vpk` 1fefb5f5: enhanced bench, adaptive detail (run94).
- The bench's results: traces/vita_card_2026-11-20 (run83-94); on the card
  port/bench/out_champ10_1/runNN.

## TODO.md as it stood on 2026-11-29 (before the cleanup)

Moved verbatim; the items still open were carried into the new TODO.md, the finished and superseded ones stay here only.

The state of the work is in [HANDOFF.md](HANDOFF.md) only; the plan is
[docs/design.md](docs/design.md) §7. Tick an item in the commit that
finishes it, then move it out (finished items: study/findings.md
§ Finished TODO items). Each phase ends on the replay gates; the hook and
run.py are frozen during a phase and re-qualified (`tests/oracle/qualify.py`)
after a change. Every speed figure below is 🔶 until a console bench says it.

### NEXT — from 2026-11-15 (the order to follow)

**Latest (2026-11-25, run113, classic, performance-facts.md §4x):** 10.28 ms a frame, **0.65 % over
16.67 ms**; the podium 12.17 ms (2.49 % over), Riviera unchanged.
**Where it stood (2026-11-20, run98-100, performance-facts.md §4s):** vita_bench champ10_1 10.8-10.9 ms
a frame, **1.1-1.2 % of frames over 16.67 ms** (run68 4.3 %); core 0 ~9.8-10.0 ms (Riviera ~11.35, its
slow frames 36), core 1 ~7.2-7.7 ms (static.c's GPU buffers: run99 −0.44 ms). The podium is left
aside (its Game HLE not finished, both cores ~17 ms). run100 core 0 +0.22 ms on run99 (placement 🔶).
run101 (HAL_LIGHTS_MAX 32): 10.68 ms, 1.0 % over (§4s2).
**Next, in order:** (2) the podium's lifted heads as Game
HLE: ~~sr2-patcher's wide2d quad path~~ done 2026-11-25 (MGameD3D 0x10005120 with its callees inlined,
wide2d.c; check 0 differ at 640x480 and 1280x720; run113 podium 14.12 → 12.17 ms), then Champagn 0x10009760, Record 0x1000e8f0..., MGameGL 0x10003b50/b90
(owner 2026-11-20: game side only at the podium, no d3d_draw or batching); (3) core 1 (NEXT owner
requests 4); question #30 now seen on the console.

**2026-11-19, the draws' origins and the HLE's lifted calls (performance-facts.md §4k):** Riviera's
heavy view = +36 scenery draws (91 % frozen) and +13 for the opponents' cars in sight; the podium
= Champagn's +211 (the people 81, all through wide2d's quads). The HLE routines still make 610
lifted calls a frame (~0.75 ms of the console, spread over 142 functions, the cars' draws the
largest family ~0.25 ms) and 919 HLE → HLE calls through the lifted entry (~0.1 ms: mesh_draw's
three D3D calls, 0x47bed0's tree, billboard_draw, the sky's color_lerp, MGInput). Next for them:
the direct paths (d3d_method_at / nat_at) where the entry is taken, then the cars' lifted callees.

**The goal (owner, 2026-11-18): no frame over 16.67 ms.** run68 (champ10_1, 24eef1b1): 1 036 frames
over (4.3 %): the end screen and podium ~660 (steps 22 000-23 999, up to 45 %), **Riviera ~285**
(steps 16 000-21 999; 92 of them the bench's catch-up spins, question #32, not in real play), the
jungle ~57, the rest ~25. Riviera's 191 real slow frames: 17.9 ms (p90 18.3), core 0 bound (the
wait 0.1 ms): the draw 12.7 against 8.0 ms in its normal frames, 222 draws against 130, ~51 µs of
core 0 a draw more; core 1 busy 14.7 ms there (no room to move work to it). Needed: ~1.5-2 ms less
on core 0 in those frames (~30 % of the cost a draw). Next for it: a console hot probe of the
current code (build_vita.py --hotprobe --fast-inaccuracy --bench), read with hot_spikes.py on
Riviera's slow frames, then those functions as Game HLE (a3.2, NEON) in that order.
**And the L2 (2026-11-18, performance-facts.md §0):** our pipeline streams ~0.6 MB a frame through the
2 MB shared L2 (command list ~150 KB, core 1's converted vertices held_v ~290 KB written then read by
vitaGL's copy, the frozen meshes' kept vertices ~170 KB copied again). Measured proxy: run55 took
~270-540 KB of core 1 reads away and core 0 gained 0.17-0.45 ms (Riviera 0.29) with its own work
unchanged. Levers by risk: (L1) the frozen meshes in GPU buffers again (static_vbo, core 1 −0.25 ms
on 2026-11-15) with every free or replacement deferred past the frames the GPU may still read
(the bug it was removed for, 4g); (L2) the converted vertices written straight into GPU memory
(vglVertexAttribPointerMapped, no held_v nor vitaGL copy): the scratch=1 path given up 2026-11-12
on a GPU_TA_LOCKUP whose cause was not found; (L3) a smaller command list.
**No added latency (owner, 2026-11-18):** no third display buffer, no picture a frame late; (L1)'s
deferred frees are allowed (memory only); (L2) must work with 2 display buffers (its 2026-11-12 test
with buffers=3 is not an option); work moved off core 0 must end within its frame.

0. ~~The small hot functions as Game HLE~~ **done** (2026-11-16 to 2026-11-20: steps (1)-(2), a2.1-a2.4,
   a3 lots 1-2, the direct native calls, mesh_draw's inside, scene_list_draw and strip_build: run68
   11.66 → run79 11.00 ms a frame). Detail: study/findings.md « Finished TODO items (2026-11-20) ».
   Its leftovers moved to 2 (the podium) and 3d (the race).
1. **The scenery's chain short-circuited on core 0** — **where it stopped (2026-11-15 night,
   e131d0b; owner: stop, credits)**: done (a) the town's call-graph profile (0x46cfc0 ≤ ~7.5 % of core
   0 there); (b) the item chain's write set measured (WSET=1 study build, platform/linux/wset.c):
   ~42 words of « last item » state and counters, no RNG (study/wip.md); (c) 0x1000b520 read: the
   light manager's choice of lamps for a sphere. **Done 2026-11-16:** the manager's methods as Game
   HLE (0x1000b330, b520, b690, b6b0, b6e0; docs/game/hle/MGameGL/lights.md) and step (1) measured
   (LIGHTPROOF build): the lit count is never read across items, the off bits are (draws outside
   the scenery pass), so **the skip keeps each item's 0x1000b520 call** and does not cache it.
   **Step (2) done 2026-11-16** (docs/game/hle/exe/scene_rec.md, `scene_verify`): the replay = the
   recorded headers with the current world, epoch, draw state (fog) and, lit, a new deferred
   lighting; three MGameGL words set; wrong skips 0.06-0.28 % to catch (a recorded id no longer
   frozen, a state the draw sets back). **Step (3) done for the unlit items 2026-11-16**
   (`scene_skip=1`, off by default; scene_rec.md « The replay »): d3d_draw's recorded arguments
   called again after mesh_draw's world-matrix call, the words set; replayed 56-86 % of items;
   verify 0 differ over arcade, arcade_v2, champ10_1, attract, vita_run3; skip traces and shots
   identical, gate 1. **Next:** (3b) a console bench, `scene_skip=1` against run60 (the gain is
   not measured; estimate 🔶 a few tenths of a ms in the town, d3d_draw's cost stays); (3c) the lit
   items (their vertices are mesh_draw's lit output: most of the town at night); then the
   default. Earlier plan, for the record: (3) the skip in 0x46cfc0
   (mesh_draw replaced; 0x46cdd0, 0x1000b520 and 0x4810b0 kept) when the material and texture are the record's, every recorded frozen id is still valid (entry,
   pages' generations, no pending fade, not banned or found changed) and a running digest of the
   device's states equals the record's; first the unlit items, then the lit ones (their deferred
   lighting made again); `scene_verify` then compares the skip's output with the draw it
   replaced; (4) traces, shots, then a console bench against the baseline below.
   **Removed 2026-11-16 (owner):** the console bench (run64, the skip on, the static hint fixed)
   was +2 % against run61/62, traces equal: an unlit item's mesh_draw is already native, the
   replay still pays d3d_draw. The code is gone (docs/game/hle/exe/scene_rec.md keeps what was
   learnt); the bench of the package without it (sr2_diag.vpk, below « on the console ») tells the
   code's own weight. **Next: NEXT 2a, d3d_draw's per-draw cost** (the frozen draws' header made
   from the previous frame's, the freeze's entry cached by site), which the replay showed to be the
   cost that matters. (2026-11-20: the draw records' header as a delta, (a)+(b), cut its bytes −70 to
   −77 %; its frozen short path was proposed after run77 and not taken by the owner.) **Baseline bench on the card**
   (2026-11-15): sr2_bench_champ.vpk ae2615d0 (diagnostics bench, e131d0b, champ10_1 in
   port/bench): **run59 read** (traces/vita_card_2026-11-15b/champ_run59): 12.36 ms a frame against
   run58's 12.01 (+2.9 %: gate +3.9 %, draw +2.5 %), over 16.67 ms 5.4 % against 4.9 %; the traces
   part at step 2546 — expected, the game's thread now computes in IEEE mode (FPSCR was RunFast,
   d80f007), so the floats differ from there. **run60** (`ieee_fp=0`, RunFast): 12.18 ms, −1.5 % on
   run59, its trace equal to run58's over every step: RunFast is now the fast builds' default
   (owner). Left against run58: +1.4 % (the NaN draw check, PCR-45's range tests, the crowd batch:
   not separated).
   **The lit items too (owner, 2026-11-15): skip everything but the light.** ~80 % of the town's
   items at night are lit, so most of the gain is theirs (estimate 🔶: ~0.8-1 ms a town frame,
   frames over 16.67 ms ~5 % → 2-3 %, against ~0.3 ms for the unlit ones alone). For a frozen lit
   item: replay its draws' headers (mesh_draw and d3d_draw skipped) and keep the light: its choice of
   lamps (0x1000b520, run every frame: step (1), its choice can change by rounding) and the
   lighting snapshot sent with the replayed draw.
   **Owner's order: the lighting as Game HLE first** — done for the manager (2026-11-16); left
   of it: who calls 0x1000b330 and how often a frame (which lights move: headlights? ❓), and
   0x1000b600 (one vertex lit): never called in the four check scenarios (2026-11-21): dropped.
2. **The podium's figures as Game HLE (owner, 2026-11-16)**: the bench's slowest slices (champ10_1
   steps ~22 250-23 000, 87-91 % of frames over 16.67 ms in run61) are the end screen, where
   Champagn draws ~200 figures (6.4 ms of core 0 in the arcade's podium, performance-facts §3).
   Candidates by the console's hot probe of 11-15 (incl, 1 % ≈ 0.3 ms a frame there): 0x10009760 (a
   figure's mesh between two +0x3c states, 8.0 %, 4 286 calls/s), 0x10006e10 (the figures' loop,
   7.9 %), 0x1000fb10 (own 0.9 %, 2 835 calls/s), 0x10003c30 (3.2 %), 0x10003010 (4.6 %, 615
   calls/s). Already HLE in Champagn: 0x10004cb0 (a writer notice). First: the steps of the scenario's
   screens confirmed, a new hot probe of the current code, the static look (rules « Look before you
   measure »), docs/game/hle/Champagn/writers.md's notes. Done since: 0x10006e10 (the people,
   Champagn/people.c, 1fec748), the wide2d path (2026-11-25). Left: 0x10009760, 0x1000fb10,
   0x10003c30, 0x10003010; 167 of 500 slots used (2026-11-26).
3. **Speed without changing the picture (owner, 2026-11-15), after 1:**
   a. **d3d_draw's cost per draw** — re-read 2026-11-16: ~1.2 ms of ~11 ms on the console (run43;
      the hot probe's 26 % and 13 % were the probe's own weight); two attempts gave nothing (the
      state cache, run43; the lookup by place, run57). Left in it: the copy 0.38, light_of 0.19,
      the fade 0.10 ms: at most ~0.2-0.3 ms. Not first. What weighs is the game's drawing code,
      ~55 µs of core 0 per extra draw in Riviera's heavy frames (run51): Game HLE ground.
   b. ~~MGInput's actions natively~~: already done (owner was right): 0x100056c0 (sr2-patcher's
      XInput query), 0x100078b0 (an action read) and 0x10008630 (an action's update) are Game HLE
      (analysis/hle/registry.toml); 0x10007106 left lifted on purpose (a loop of device method calls:
      its cost is its calls, HANDOFF.md). The run16 figure predates them.
   c. **Course 2's step, +1.3 ms a frame** against the others, unexplained: a hot-probe bench of
      champ10_1's second race (the step's own functions) to find the routine, then its HLE.
   d. **Game HLE candidates in the race** (study/vita-optimisation.md « Game HLE candidates »; most
      of that list is done: MGameGL's matrix stack, 0x449db0, the sky, 0x1000cd30, 0x1000c180,
      0x45d4a0). Left: MGameGL 0x10003b50 / 0x10003b90 (a vertex's position / normal through the
      matrix) for their other callers (inlined in mesh_compose, NEON, already); the lifted callers of the small routines by HLESTAT (0x457ee0, 0x46c140, 0x45a240);
      the car's dynamics 0x4036e0 only after a study (logic, RNG, exactness). A new hot probe of the
      current code before choosing.
4. **The lamps' off bits left by the last scenery item, as a correction** (owner, 2026-11-16:
   after the short-circuit; `--corrected`, picture only). Measured (docs/game/hle/MGameGL/lights.md,
   traces/lp_*): draws outside the scenery pass lit after 0x1000b6b0(1) read the off bits the last
   item's 0x1000b520 left (champ10_1 30 883 of 158 877 lit mesh draws), so a lamp near such a model
   can be skipped depending on what scenery was drawn before. Fix: 0x1000b6b0(1) / 0x1000b690 also
   clear every light's bit 31 (the per-vertex reach test does the rest). Before deciding: (a) which
   models read the inherited bits (the probe can name the mesh); (b) a CORRECTED=1 build with the
   fix, shots against CORRECTED=0 (RMSE, where it shows); (c) the cost on the console (more lamps
   per draw); then docs/issues.md « Corrections ». Traces unchanged (lighting is picture only).
5. ~~The fog's reach~~ solved (owner, 2026-11-20 on the console): study/findings.md
   « Finished TODO items (2026-11-20) ».
6. The rest of « Ideas »: the clocks per load, the frozen copies' raw bytes freed (the keyboard and
   the classic / enhanced choice: done, below).

### NEXT — the colour fades on the GPU (owner, 2026-11-29; first)

Why (run127, champ10_1, performance-facts §4z13's run): race 1's fading frames (2 157 of 5 878, 37 %)
14.60 ms a frame, 21.0 % over 16.67 ms, core 1 15.7 ms busy, 9 839 vertices converted again a frame;
its other frames 9.85 ms, 0.7 %, core 1 7.3 ms. Race 2 12.4 against 9.5, Riviera 14.8 against 13.1.
A fade (exe 0x4810b0, docs/game/hle/exe/fade.md) moves every visible mesh's colours from a set A to a
set B by one t a frame: each faded frozen mesh is coloured again in its copy on core 1 (fz_mode 5), its
conversion made again, nothing stays in GPU buffers, and on core 0 its item leaves the compact cache and
the native path.
The way (fast builds, an option `fade_gpu`): each vertex carries both colours (A where the diffuse is, B
in the specular's place when the draw does not use it, else another attribute), the draw's state carries
t, the shader makes mix(A, B, t). The mesh no longer changes while it fades: converted once, kept in the
arena or its buffer; t alone changes. Picture: the game rounds each channel to an integer after the
blend, the GPU in float: at most 1 level of 255 a channel, during a fade only.
Steps:
- F1. ✅ built 2026-11-29 (`fade_gpu`, 1 by default; d3d.c draw_exec, freeze.c gf_*, the shader's FADE case).
  PC: traces equal on probe, menus, SALU (gate 1 met), arcade, arcade_v2, champ10_1; shots equal but
  champ10_1 s3000 (in race 1's fade): 851 pixels, each 1 level (traces/fg_*). champ10_1: 2/3 of the
  faded frozen draws by the GPU, the rest lit (MGameGL's lit path reads those words as the normal's y
  and z: not a colour blend, kept on core 1). Console: to measure.
  Lit faded copies (the third left): `fade_lit_step` (1), their fade made again in the copy only when t
  moved by 1/16 or reached 0 or 1, their kept conversion drawn meanwhile. PC: traces equal; s3000 134 469
  pixels apart from F1, 128 581 by 1 level and 5 888 by 2 (the road, the buildings: their lighting
  follows t smoothly, not saturated as first guessed) (traces/fl_*). A GPU version (both normals in the
  vertex) left aside: little more to gain.
  Frozen unlit draws faded by the GPU (the conversion keyed without t, the state's t); after the
  fade the mesh drawn with its last t (its copy no longer holds the blended colours: freeze.c). Lit
  faded meshes (MGameGL's lit path reads the colours) stay as now.
- F2. ✅ built 2026-11-29: a fade on, cn_take runs 0x4810b0 for the node itself (after its lamps) and the
  course's job sends a faded draw as d3d_draw would (fz_mode 5, the fade's parameters: then F1's GPU
  blend); faded draws are captured too. PC: traces and shots equal to fl_* on champ10_1, arcade,
  arcade_v2, probe, menus, SALU (gate 1 met); champ10_1 469 925 nodes native (434 535), the cache off 656
  frames (2 928), 0 lost (traces/ff2_*). Console: to measure.
  The course's faded nodes kept in the compact cache and the native path (the state's t).
Proof each step: PC traces equal, shots within 1 level (compare's fuzz), then champ10_1 on the console.
Gain 🔶: race 1 ~11.6 → ~10.5 ms, slow frames ~8 → 2-3 %.

### NEXT — the plan of 2026-11-28 evening (owner: this order; fast builds only, Classic unchanged)

Gains 🔶 (ms a frame of core 0, dense parts). Each step: an option, the PC (traces equal or the RNG's
divergence noted and accepted on the « RNG » lines; pixels measured), then two champ10_1 runs on the
console (owner: champ10_1 only on the Vita). Not done (owner): fades by steps, AI, physics, inputs, the
far objects' animation every other frame, the records' and code's small savings.

| # | what | RNG | gain 🔶 |
|---|---|:-:|--:|
| 0 | ~~the freeze's shortcut (checks skipped while fz_gen stays), vis_trust with x~~ done, PC exact | no | 0.1-0.2 |
| 1 | the grid pass 0x454500 natively in float, four at a time (NEON), without the x87's emulation | no | 0.2-0.3 |
| 2 | the cars' bodies' lighting (MGameGL 0x1000cd30) by the GPU | no | 0.2 |
| 3 | the scene list's quads 0x46d240 transformed and clipped by the GPU | no | 0.15 |
| 4 | the course drawn natively (sections prepared, one command each; walk, nodes, item loop replaced) | yes | 0.5-1 |

**4, the design (2026-11-28, started)** — measured first (the special course at 150 %, run13, own/incl a
frame): the scene pass 0x47bed0 5.37 ms incl = the items 0x46cfc0 2.86 (draws included), the buckets'
pieces 0x47b610 1.44, the walk 0x47b8b0 0.56 + the nodes 0x47c050 0.34 + 0x47bed0's own 0.25. The walk's
sphere tests are native already: the lever is the items. A node of the course is an item of 0x46cfc0
(0x47c050 appends the node itself), static in a stage. Steps, each an option (`course_native`, fast
builds, 0 until measured), checked on the PC (shots; the RNG may part) then on champ10_1:
- 4a. ✅ **built 2026-11-28** (`course_native`, with `scene_cache=1`; PC: traces equal on arcade, arcade_v2,
  champ10_1, the special course; shots 31 of 32 equal, the last 726 px of ground under the car: coplanar
  opaque draws in another order; traces/cnc_*). Two traps met: the fog's range (only it changes frame to
  frame, set by the items' own draws: the queue is sent after the loop) and the lamps' choice (its off bits
  light the tunnel's walls: made at the take; lamps in reach send the node the game's way). Console: not yet.
  **Nodes taken out of the item loop**: a node whose draws are a valid compact-cache record (unlit,
  frozen, no fade) is not appended by 0x47c050 (its sphere test still made, the game's): marked visible
  in its section's bake instead. The game sees fewer items (its current material and texture stay those
  of what it drew: consistent); the lamps' choice for those nodes skipped (picture only). The record keeps
  each draw's whole state (s_core), the pass's fog, viewport and transform taken at the send.
- 4b. ✅ built 2026-11-28 (src/dx6/d3d/skip.c « the course's job »): **one command a pass**, not a
  section: the pass's native nodes as one render-thread job (viewport, world, the distinct states, then
  small entries: frozen id, vertices, indices, state index), drawn on core 1 through draw_exec. PC:
  pixel-identical to 4a on four scenarios (traces/cnf_*).
- 4c. built 2026-11-28 (platform/gl/gfx_gl/static.c « the course's arena », `course_vbo`): **one arena,
  not a buffer a section** (a buffer a section splits the merged runs, more draw calls: §4z10's lesson):
  the nodes' converted vertices appended once into buffers of 65 535 vertices (glMapBufferRange in the
  unwritten room, vitaGL maps in place), a merged run of one buffer drawn with rebased indices alone.
- 4d. The lit nodes (the snapshot per section).
Invalidation: the freeze's generation (fz_gen, plus texture releases and makes), as the cache.
| 5 | the visual effects' own RNG (particles, rain, snow, wheels, trails), then on core 2 | yes | 0.3-0.6 |
| 6 | the screen sprites 0x454cf0 projected in NEON | no | 0.1 |
| 7 | billboards and the crowd's people (0x45a4e0, 0x456f90) in NEON batches | no | 0.1 |
| 8 | the trails 0x425170: the nodes' test in NEON | yes | 0.1-0.2 |

### NEXT — the draw chain seen from a distance (owner, 2026-11-28; study/draw-chain-review.md)

A study, no code yet; the rendering parts wait for the owner's yes. In order:
1. ~~The batches counted~~ done 2026-11-28 (study/draw-chain-review.md §7: ~15 draw states for the
   frozen unlit scenery of a heavy frame; the scene_skip measure not made, owner).
2. ~~The loading spikes~~ C1 measured: the race's 75 first textures are new at the start (the game makes
   them then): left, their core-1 cost to time on the console; C2 was already fz_keep_on_swap.
3. **A: `course_bake` = the compact cache** (scene_cache; study/draw-chain-review.md §8): the console's
   special course 11.47 → 11.22 ms, slow frames 6.2 → 3.8 %. The first form (scene_skip + run_vbo) was
   +3 %: scene_skip stays apart, run_vbo apart and off. **Next: champ10_1's bench** (on the card, run 1
   scene_cache=1, run 2 0), then the owner's default.
4. **B built** (`draw_far_scan`, 1 by default in fast builds, draw_far not 100 % only): the game's walk at
   its depth and zones, then a scan of the sections it left (secwalk.md « B »). PC: 100 % = cn_*, 1000 %
   the same shots as the wide walk until the RNG parts (accepted). Next: the console (its cost against
   `draw_far_scan=0`, Enhanced at 150 %+ on arcade's path).
5. **Owner's question (2026-11-28): « geler la carte par défaut »** — the whole item loop skipped for
   the frozen unlit scenery (one command a frame), then the walk itself: proposed after the console's
   course_bake bench (study/draw-chain-review.md §7).

### NEXT — the draw bench (owner, 2026-11-27 night: d3d_draw reopened, « de très nombreux tests avant de faire quoi que ce soit »)

The bench: study/vita_drawbench/README.md (a PC capture of src/dx6's drawing replayed on the console
by the release code, `build_vita.py --drawbench`, app SRCH90011). Findings so far:
performance-facts.md §4z6-§4z9. In short: d3d_draw costs ~6 µs a draw warm, ~15 in the game; the
difference is cache misses, **~75 % data, ~25 % code**; frozen draws are 82-88 % of the draws and
three quarters of its time; the prefetch (+5.5 %) and the state's memo (−1.5 %) do not pay. Bound:
src/dx6 is ~4.5 ms of a 300-draw game frame; halving d3d_draw is ~1.5-2 ms at best.
Rules for every step below: a variant lives in d3d.c behind `DB_VAR` (compiled out of every other
build), is checked by a `hash=1` pass on the console (jobs equal to the capture's on every frame:
else refused), and timed warm and cold (`thrash_kb=256 thrash_every=8`, `icode=1`) with a noise pass
at the start and the end. Nothing goes into the game without the owner's yes, with the bench's numbers.

1. **Name the ~6 µs of unnamed data misses** (§4z9): more `warm=` groups in drawcap.c's db_warm:
   16 the job's static (draw_body's `hdr`, moved to file scope; its lightset), 32 the command list's
   next lines (a hal hook giving gfx_thread.c's write pointer), 64 gfx_thread's and hal's statics
   (use_thread, ready, the list's own state), 128 the option statics a draw reads (freeze_on,
   sky_mode, fade_defer_on, freeze_lit_on...). One console run (~6 min, traces/dcap_mid).
2. **Then a frozen draw's short path, as a DB_VAR variant**: what the groups of point 1 and the
   code's 25 % point at. 🔶 Leads: the hot per-draw state in one compact block (a few lines, the
   options read once into it); the frozen decision taken from the mesh's entry before any state is
   built; the record written straight into the list without the job static. Target: a cold frozen
   draw from ~14 to ~8 µs, ~1-1.5 ms a heavy frame (230 frozen draws).
3. **d3d_defer_light** (80 calls a frame, 4 µs warm, 5.1 cold, 0.32-0.41 ms): its snapshot's fill
   into the list; measure it as point 1 does once the draws are done.
4. **A release check of the winner** in the game itself (the special course's bench and the hot
   probe at 150 %): the bench's gain must show in the game's slow frames (memory « optimise slow
   frames »), or it is not kept.
5. If points 1-2 give little: **fewer calls instead of cheaper ones** (the frozen scenery's draws
   not made one by one; the scene skip's +2 % of 2026-11-23 is the warning: measure in the bench first).
Bench upkeep: the capture runs at 640x480 (at 960x544 the PC's race starts 11 steps late, another
race: study/questions.md if it matters); the PC build `build/linux_drawcap` (DRAWCAP=1, the 128 MB
window, SR2_ENH_DIST=150); on the card port/drawbench/cap.bin is traces/dcap_mid, the whole race
kept as cap_full.bin; the bench ignores options.txt and graphics.txt.

### NEXT — owner requests (2026-11-27)

1. ~~Far scenery cut by the sky in Enhanced~~ **done** (2026-11-27; owner on the PC at 1000 %: « c'est
   parfait »): the sky's five routines as Game HLE (exe/sky.c), its layers at the far depth when
   draw_far is not 100 % (`sky_far`); detail in study/findings.md « Finished TODO items (2026-11-27) »
   and docs/game/hle/exe/sky.md. Left: the Vita's cost and look (one flag test a draw), and the
   owner's question of the clouds (kept with the sky, recommended; a per-layer option if wanted).
2. ~~The smallest draw_far that shows the whole course~~ **measured** (2026-11-27, course.md): 400 %
   within the noise of 2000 % on the special course, arcade, champ10_1's first courses; 300 % close.
   The Vita's default 350 % (owner). Left: champ10_1's later courses (the RNG parts there).
3. **How many pops the sky hides** (owner, 2026-11-27, noted, not to do yet): a study build logging,
   for each object or section drawn for the first time, its eye distance against the sky's
   (`sky_far=2`: the dome's radius × draw_far's factor now) and its angle below the horizon (the dome
   stops ~5° under it, 15.24 units under the eye for 180): which pops the sky hides, which stay seen
   (objects whose own distance, 75-200 units × the %, is shorter than the dome's; scenery seen below
   the dome's lower ring). Then decide whether the dome's ring should go lower, or the short-distance
   objects be scaled further.
4. **The adaptive detail on the special course** (owner, 2026-11-27: noted, stopped there). Runs
   (traces/vita_card_2026-11-27/sp_run3..7, performance-facts §4z3): the old controller (core 0 and 1,
   frame by frame) 1.5 % over 16.67 ms with a yoyo; core 0 + a window 5.0 %; + eased in 8 steps 6.6 %;
   + a movement every frame, the verdicts a frame late 7.2 % (vis_defer kept); + a late frame acting at
   once and the overload remembered 10 s (be89011, on the card) 2.1 %, 9.71 ms a frame, but the scenery
   at its 80 % floor most of the race. run7's slow frames are the detail coming back: 360 draws against
   184, and only 19 of 81 are new frozen meshes; without any, 350-399 draws a frame are 64 % over
   16.67 ms (~25 µs of core 0 a draw; the console holds ~300 draws a frame there). Proposed, not done:
   (a) the overloaded level remembered to the race's end (reset at a load), coming back past it in
   steps of 0.025 after 4 s calm; (b) a slow frame that freezes new meshes not lowering on its own (at
   most part of the 19); (c) the floor `draw_min` 80 → 100 (owner's choice); (d) the real lever: the
   cost a draw on core 0 (Game HLE, d3d_draw), to hold 350 % there.
   **2026-11-27 afternoon (owner: P1, P2, P5, M1, M4; not M3, a memory per course):** done in code,
   to measure on the console (performance-facts §4z4): bench.csv's ad_*/dr_* columns and
   study/tools/adapt_report.py; (b) as `adapt_fz_late`; the draws' brake on the way up
   (`adapt_draws`, `adapt_room`); `fz_new_max`. Next: the console runs §4z4 lists (defaults twice,
   then adapt_draws=0 adapt_fz_late=0, then fz_new_max=4), `adapt_report.py cost` for the µs a draw
   of each kind (P2), then decide the defaults. P4 (a slow frame's functions) after.

### NEXT — owner requests (2026-11-26)

1. **Night special course over-lit in Enhanced** (found 2026-11-26, the owner's recording
   tests/oracle/scenarios/study/special.txt, complete save): the cars the game hides keep their lamps
   (cardraw.c `cd_lamps` under obj_view, and the view_far path), and on that night course with 16 cars
   they over-light the player's car and the ground. PC shots: obj_view alone changes 13 of 14 shots,
   view_far alone 1 (traces/sp_enh, sp_enh_nolamps, sp_objview, sp_viewfar); classic = the night as the
   game. Proposed: no lamps for the hidden cars (obj_view's other parts and view_far's bodies kept).
   Also: the exact cause of the over-brightness (lamps added twice? at full reach?) not read yet.
   **Done (owner: keep the lamps, only not on that course)**: course 16 (mode 3) leaves them out
   (cardraw.c `cd_hidden_lamps_ok`, option `hidden_lamps_off`, 16 by default, -1 none): the 14 shots
   at Enhanced equal the run without them (traces/sp_enh_fix). Other night courses not checked.
2. **Popping left at 500 %** (put aside, course.md « What was left on the first course »): course_lod's
   swaps at 400-600 units; trees the owner saw at ~37 s on the first course; next a recorded run replayed.
3. **The adaptive detail**: run116 enhanced, a notch per 8 calm frames since 32ee505; a bench of it
   (frames over 16.67 ms and the scenery's mean factor); the « 3 of 8 frames » rule simulated, not built.
4. **The loads**: point 3 of study/wip.md « Loading on the Vita » (the prefetch on core 2); PCR-47 gave
   −1 to −3 % (run115): ReadFile's bytes and LoadLibraryA are what is left.
5. **Enhanced hotprobe** (build/vita_pkg_keep/sr2_diag_enh_hotprobe_32ee505.vpk, not yet on the card):
   Riviera's slow frames (core 0 draw 12 ms, core 1 14.4 ms busy, lit meshes ×2); the lit meshes'
   freeze: why each is not frozen (the SCENETAG study build, platform/linux/Makefile).
6. **The podium's remaining routines as Game HLE** (paused, study/wip.md « Podium's remaining routines »).
7. **The championship's left/right sign** that keeps appearing: the owner's description awaited;
   the sign's timing read (exe 0x4310c0 ff.: a voice queue, the next sign at the next voice's start).

### NEXT — owner requests (2026-11-20 evening)

1. ~~The « online » menu entry~~ **done** (2026-11-21): MODE SELECT's MULTI-PLAYER built the lobby (screen
   10, factory 0x450c80) whose first call hit an import the port lacks (SystemParametersInfoA): the
   game stopped. A guard in every build (src/hle/exe/gate.c sr2_no_lobby) runs MODE SELECT's factory
   (screen 4, 0x450700) instead: back to the menu, its cursor on ARCADE (the menu is reloaded).
   Fast traces and shots = cn_* (probe, menus, arcade, SALU: traces/nlf_*).
2. **The release crash** (HANDOFF.md « 2026-11-20 evening »): finish the window-mode PC search.
3. ~~**Classic / Enhanced A/B** on the console, then the start screen~~ **done** (2026-11-20/21:
   runs 90-94, the release start screen Classic / Enhanced / Enhanced options, the adaptive detail;
   HANDOFF.md, platform/vita/README.md).
4. **Core 1 (owner, 2026-11-20: « faudra optimiser le core 1, on s'est beaucoup concentré sur le
   core 0 »)**: the podium's limit (~17.7 ms busy) and the enhanced mode's (run90: 944 frames of core 1
   over 16.67 ms). First a profile of the render thread on the console at the podium and in Riviera
   (the diagnostics' core 1 split: transform, lighting, draw, conversion, texture uploads, swap, the
   GPU's wait): CPU work (NEON, fewer copies) or GPU-bound (msaa, pixels, geometry). Then the known
   levers (« The PS Vita's speed » 6, the L2 notes: frozen meshes in GPU buffers with deferred frees,
   converted vertices straight to GPU memory, a smaller command list). Render-side work: with the
   owner's go-ahead (memory: no rendering changes without approval).
   **The data between the cores counted (2026-11-20, performance-facts.md §4s)**, levers in order:
   ~~(a) the header's unused lightset; (b) the draw header as a delta~~ done 2026-11-20 (−70 to −77 %
   of the headers, PC; console bench to do); ~~(c) the light snapshot in place~~ done 2026-11-20
   (run98: core 0 −0.12 ms, 1.2 % over); ~~(d) held draws by pointer~~ measured, dropped (most of the
   copy is merged runs': net 9-31 KB a frame, performance-facts §4s); ~~(e) L1~~ done on the PC
   2026-11-20 (static.c, static_min 64; run99: core 1 −0.44 ms, core 0 −0.16). **Question #30 now on
   the console** (run99's trace off from step 18569, the RNG first): the fast builds' dependence on
   the render thread's timing, to find (study/questions.md #30's leads).
   **2026-11-20 night (performance-facts §4s2)**: HAL_LIGHTS_MAX 32 (run101: Riviera core 1 −0.33 ms, 1.0 % over; core 1's slow frames up 250 → 309, to look at); core 0's sprite
   placement and cull to core 1 (owner: core 1, not core 2): MGameD3D's counters proven unread;
   grid_pass2's own writes still to prove.

### NEXT — on the console (the owner)

What is on the card: HANDOFF.md « On the card ». Done on 2026-11-15: the cars' colours, the
autosave, the smooth catch-up (study/findings.md « Finished TODO items »). Left:
0. Done 2026-11-16: run65 (the skip removed) 12.05 ms = run61; run66 (memcmp of 64 bytes or less in
   place) 12.06: no gain, removed. Next on the console: the cars' draw once it is Game HLE.
1. A release bench of champ10_1: only the diagnostics app has been measured.
2. The freeze's prefetch: a bench with `fz_pf=0` against run60 (keep 256 if it helps, else 0).

### The PS Vita's speed: core 0 binds in the bench, core 1 in parts of the release

run23 (champ10_1, the diagnostics app in lockstep): 15.04 ms a frame, core 0's wait for core 1
p95 0.49 ms. **But in the release, core 1 binds in some phases of the courses** (owner,
2026-11-12, in play): the bench does not show what the release does (vsync, no lockstep,
LTO, the release's options). So core 1's levers (item 6) count as much as core 0's; first, which phases: a release bench of champ10_1 (« NEXT — on the console » 4).
Ranked; none started.
1. **Core 0, the race's big frames** (more draws): the scene list's snapshot comparison (exe 0x452570,
   MGameGL/cull.c): still scalar, but its memory wait is treated by the prefetch (2026-11-20, run79);
   NEON measured only if a hot probe still shows the loop; ~~MGInput's actions natively~~ (done: Game HLE, 0x10007106 left lifted on purpose);
   0x45d4a0 (race 2) for the readable layer. NEON on the
   game's own x87 math is fast-inaccuracy only (no f64 lanes on the Cortex-A9).
2. **vis_defer's own share**: a champ10_1 run with `vis_defer=0`, the rest as run18 (the hot
   probe gave ~0.2 ms race 1, ~0.7 ms race 2). Kept idea: the comparison with the snapshot on
   core 2 as well (`vis_defer_c2`: core 2 makes the whole verdict table, core 0 copies ~6 KB;
   an entry changed after core 2's read keeps a verdict a frame old, picture only).
3. **pcrecomp, step 3's rest**: the registers a direct call writes and reads limited to the
   callee's (a lifter analysis, leaves first; PCR-42 did the first part).
4. **The freeze's store recycled**: frozen copies not drawn for N frames given back, a mesh
   refused for room tried again later; the lit sources' ban by mesh rather than by address.
   Before race 1's start: why 0x1000cf30's four-vertex faces are never frozen (243 draws,
   240 KB copied a frame); its colours on core 1 (they depend on the face).
5. **Graphics functions moved off core 0** (owner): from study/graphics-vs-logic.md's frame-side
   list, those proven graphics only, as Game HLE on core 1 or 2. The native draws done: the
   sprite pass, the grid pass, the scene list's quads; left the strip 0x425170 (~0.05 ms).
6. **Core 1** (the limit in parts of the release). The owner's plan (2026-11-12), in order:
   (1) ~~name core 1's 6-9 ms~~ (laps `gen`, `fade`, `fz`, `prod`, `flush`, `texgl`: a bench
   of the diagnostics package reads them); (2a) frozen meshes kept as converted hal_vertex,
   not converted again each frame; (3) GPU-lit draws held and grouped, their uniforms set only
   when the light changes; (2b) frozen meshes in GPU buffers (glBufferData once: vitaGL's copy
   gone); (4) copy_all and the fades in NEON; (5) the sprites' per-pass divisions hoisted;
   (6) fewer draws (merging lit draws of one light). Done: (1), (2a), (3), the compare in NEON.
   Kept for later (owner, 2026-11-12: other optimisations first): **fz's compare on core 2**
   (run25: still 3.69 ms of core 1 in the busiest windows). Core 1 draws its copy whatever the
   compare says; only core 0 reads the result (fz_dirty, the next frame), so core 2 can make it.
   Cost: a changed frozen mesh drawn one frame longer with its old copy (2-3 frames instead of
   1-2; ~32 changes a championship on the console, picture only). Risks are the hand-over: core 2
   only reads and raises a flag; each copy versioned, freed by core 1 only after the compare in
   flight, a stale result ignored; `fz_c2=0` to undo; a Linux check counting the changes caught
   later than today; played on the console before any bench (the core-2 preparation of 11-11 was
   reverted for synchronisation problems in play). Earlier notes: GPU-lit draws held and sorted like the others, their
   light uniforms set only when the light changes; frozen draws in GPU memory once (70-80 % of
   a race's draws); copy_all in NEON; laps naming core 1's unexplained 6-9 ms (run22).
   **fz, the other ways to lighten it** (study/vita-optimisation.md « Core 1 when 3D models
   appear or change »), after 6's bench: the indices left out of the check when proven never
   written (5 096 « changed » lines, all « indices same »: a proof to write, not assumed); a mesh
   drawn several times a frame checked once (count first ❓); behind the fast-inaccuracy flag
   with the owner's consent: a long-unchanged mesh checked one frame in K, or a 64-bit checksum
   of the game's bytes (one stream read instead of two).
7. Smaller: MGameGL +0x70 (0x1000e710 and its builders) for its other callers (exe 0x456f90,
   0x46c210); `gl_method_at`'s cost per call; course 2's step, +1.3 ms a frame ❓ (which
   function). Lever 4 stage B (the sprite pass's items) put off: only if the console shows it.
8. ~~The frame pacing (catch-up) rewrite~~ (done 2026-11-13: the gate in C, `catchup=2` smooth
   by default; docs/game/hle/exe/gate.md). Left: the owner's eye in play on the console
   (`catchup=2` against `1`); the steps' own cost (each catch-up step is one: ~3.4 ms on the
   console, flat; study/vita-optimisation.md « Core 0 and the catch-up steps »). The RNG users as
   Game HLE (owner): 0x453d20 and 0x424e90 done; next 0x404120 (1 047 instructions, 37 µs own),
   0x4247a0 (15 µs), 0x417bd0's own part. Fewer far objects
   drawn (a picture change, the owner's call).
9. **Idea, to evaluate (owner, 2026-11-13): the light change by steps** (study/heavy-stages.md
   « The light change is a timed colour fade »). The jungle's (race 1) light change is exe
   0x4810b0's fade, t 0 → 1 over ~1 750 frames: every faded mesh recoloured every frame
   (90-113 meshes, 4.5-7 k vertices). Fast-inaccuracy (D14, picture only): the frozen copies on
   core 1 coloured with t rounded to a step (`fade_step`, e.g. 32 or 64) and made again only when
   that step changes; the game's fields (+0x70, +0x74, the cap counter) and every core-0 reader's
   colours stay exact, so the traces stay equal. Gain bounded by the fades' cost, ~0.3-0.5 ms a
   frame during a transition only 🔶 (the jungle's village is heavier mostly for its draws). To
   evaluate first: the console's real cost of the fades in that window, the picture (jungle shots
   against exact, RMSE, a visible « pop » at 1/16), the steps' count.

### vitaGL: how we use it (owner, 2026-11-13)

Kept: vitaGL e1473ff (run33: core 1 −0.1 to −0.2 ms), HAVE_CUSTOM_HEAP (run36: −0.3 to −0.6 ms,
the swap's GC wait 0.6 → 0.14 ms), static_vbo with static_min=256 (run32: −0.25 ms; removed 2026-11-15 for one-frame nonsense polygons, wrongly blamed: cleared by vita_gpubench and back
since 2026-11-20 as static.c, static_min 64, run99).
Tried and removed (study/vita-optimisation.md runs 30, 35, 37; HANDOFF « What not to re-propose »):
the frozen meshes' buffers in RAM (static_mem), vertices unfolded into vitaGL's data pool
(vscratch: slower, the pool is uncached), a ring of our own (ring: no core-1 gain, core 0 4 %
slower through the shared L2). Not taken: SINGLE_THREADED_GC (core 2 is idle, the GC belongs
there), HAVE_ACCURATE_MSAA (the race is drawn on the display: no gain in a race).
Not now (owner, 2026-11-13): CIRCULAR_POOL_SPEEDHACK (one ring wrapping with no GPU sync: too
strong an impact); low-precision shaders (vglUseLowPrecision, vitaShaRK's unsafe optimisation)
only after the GPU's load has been measured.

**Order of work (owner, 2026-11-13)**: optimise first, nothing moved to another core for now
(the moves, e.g. fz_raw's comparison or the course's collection to core 2, later, with their
impacts weighed: the shared L2, run37). Next: the course's drawing as Game HLE then optimised
(exe/course.c), game logic still lifted (0x476dd0, 0x476e90, 0x4036e0), d3d_draw's cost for a
frozen draw whose state did not change, fewer draws reaching vitaGL.

### Crashes still open on the console: the scratch path, abandoned (owner, 2026-11-12)

`scratch=1` (vertices written straight into vitaGL's scratch pool, drawn through a buffer
object, no copy by vitaGL) is **given up and its code removed** (gfx_gl.c, batch.c,
`gl_host_scratch`; the commit after 0bc6d6a: `git show` it to bring the path back). The Vita
draws every vertex as client arrays (vitaGL copies them). What was still wrong when it was
dropped, causes not found, for whoever reopens it:
1. **GPU TA lockup** near a race's start (GPU stuck in vertex processing, no BIF fault, no
   partial render): dumps/vita/psp2core-1794508249-GPUCRASH (87011b1, `buffers=2`); the owner
   saw it with `buffers=3` too (its dump not read: the card was away).
2. **Unlit polygons garbled** with `scratch=1`, `buffers=2` or 3. Fine with `scratch=1` before
   2026-11-12 (owner); the commits since that touch the path: 83e981f, e276436, bde45e9,
   0f117b7, 8f4db21, 87011b1. Linux with the scratch path emulated (SR2_GL_SCRATCH=1, a host
   ring) was pixel-identical (traces/sc1_arcade): a Vita-side cause.
3. Fixed before it was dropped: the index fetch's BIF fault (ordinary-memory indices handed
   through an element buffer, 8f4db21) and the lit normals packed after the vertices (87011b1).
Ruled out: the merged draws' bounds, the race's texture uploads, vitaGL's vertex layout cache
(invalidated on a pointer or buffer change), vglBufferData (only sets the pointer), the slices'
life alone (`buffers=3` neither cured the polygons nor the crash).
Tool: extern/psp2-gpucrash-parse (platform/vita/README.md « A crash on the console »).

### The readable layer (D15, docs/readable-layer.md §5)

Kernels so far (src/game/): the matrix, the terrain (0x477700, 0x478390, 0x4785a0, their caller
0x479040 native), the colour fade (0x491670, 0x4810b0's loop), the strip (0x425170), the sprites.
1. Next kernels when a hot routine needs them, leaves first (rules.md « Readable layer » 6); for
   speed: callers calling kernels without their shims; unread frame slots not written (fast
   builds, once proved unread); batches / NEON for loops over one kernel.
2. The trace-relation tool of readable-layer.md §4a, when the first field needs it.
3. The car and the scene list's structs, when a kernel needs them.

### Enhancements (fast builds, off by default, picture only)

`draw_far` (the scenery's far distances), `lod_far`, `lod_bias`, `view_far` (the cars, exe 0x44c430).
The far plane follows draw_far (src/dx6/d3d/detail.c far_k); the fog's end stays the game's (owner,
2026-11-20 and 2026-11-24: not to re-propose; 2026-11-26 a global fog colour measured, no gain:
docs/game/hle/exe/course.md). Left: a shot that shows the cars' options. Idea: a
more detailed car model farther (`lod_force`, the table 0x4bc398 read by 0x44bba0, 🔶 from the
patcher's notes: traces and gate 1 first, the car code being near the physics). On the Vita they
cost draws.

### Ideas (owner, 2026-11-14; not started)

- ~~**The PS Vita's on-screen keyboard where the game asks for text**~~ (done 2026-11-20, works on the
  console, owner 2026-11-21: docs/game/hle/exe/textentry.md); Device Settings with the pad works too (owner, 2026-11-15): the
  replay save's name (and any other name entry) cannot be typed on the console, so a replay saved
  there takes the default name and overwrote SALU.SR2. The system's IME dialog
  (sceImeDialog) opened when the game's text entry starts, its result fed as key presses.
- **The frozen copies' raw bytes freed once converted** (memory only, no speed): since the per-frame
  check is off (2026-11-15) the raw copy serves only to convert again when a fade or the sky
  recolours a mesh, and to rebuild a dropped GPU buffer; kept for the recoloured meshes only it
  would save ~3-5 MB of RAM a course (champ10_1 on the PC: up to 1 513 frozen, 4.9 MB kept). Not
  needed today (the console's log: ~60 of 97 MB RAM free); for when RAM runs short.
- **A frozen course item's whole chain short-circuited** (core 0's largest lever, ~1-1.5 ms a dense
  frame 🔶; after the call path). The scene pass (0x47bed0, 0x46cfc0, 0x47b610: Game HLE) makes about
  half the draws, ~80 % of them frozen, yet the game's code still runs each item's device methods,
  mesh_draw and d3d_draw every frame (~55 µs of core 0 a drawn object in Riviera's dense views, ~19 of
  it in d3d_draw). When an item's draws were all frozen and nothing changed (model, level of detail,
  states, texture), its method calls skipped and its frozen headers sent with the new matrix; the
  game's visibility and level of detail still decide. To solve: the render states the skipped
  methods set (kept in our state), MGameGL's globals they write (fast-inaccuracy only, the traces
  equal), a cheap « nothing changed ». Not the whole game (cars, sky, sprites, crowd, podium each
  their own path: too much).

- **The Vita's clocks per load.** The CPU is set to 444 MHz, the GPU to 222 (platform/vita/system/main.c).
  Estimated from av2_run3 (diagnostics build, probes on): at 333 MHz the desert, mountain and snow
  medians 12-14 ms, the town 17.4-18.5 ms (over the frame), so a fixed 333 is out for now. Idea: an
  automatic governor, each race started at 333 and raised to 444 for the rest of the race when the
  frames come near 16.67 ms, back to 333 at the next load (the switch made during a load); the same
  for the GPU at 166 if it has room (core 1's swap wait ~0.1 ms says it finishes in time, not by how
  much). First a measuring package without probes, options `arm_mhz` and `gpu_mhz`, the arcade_v2
  bench at 444/222, 333/222, 444/166. Gain: heat and battery, not speed.
- ~~**Classic or enhanced chosen at start, one build**~~ **done** (2026-11-21, platform/vita/screens/
  graphics.c; Enhanced options and the adaptive detail too, src/dx6/d3d/detail.c). As asked
  (owner, 2026-11-20, replaces the in-game row):
  At the application's start, before the game, a black screen offers the graphics choice:
  « Enhanced » first and selected by default, then « Classic ». Classic: no visual enhancement,
  only the game's bug fixes (`--corrected`), and the application's own graphics settings as they
  are. Enhanced: overrides some of the application's settings: the ones at « max » or « high »
  raised further for the detail and the draw distance (the SR2_ENH defaults today: msaa, mipmaps,
  mip_bias, aniso, draw_far, lod_far, view_far, course_lod; which values: to propose). Our own
  screen, not the game's (no change to the game's menus or state), drawn with ImGui (already used
  for the shaders' compile bar). Owner, 2026-11-20: the choice is remembered (one press at the next
  start goes straight on); default values now, to be reviewed later; chosen with the pad.
  Owner, 2026-11-20 (later): beside the choice, an « Enhanced options » entry on that screen sets
  the enhanced values one by one (the objects' draw distance, the antialiasing amount, mipmaps on
  or off, the rest of the SR2_ENH list: aniso, mip_bias, lod_far, view_far, course_lod, the fog's
  fade), each with its default (the current enhanced values), remembered with the choice.
  Owner, 2026-11-20: an **adaptive draw distance** among the Enhanced options, on by default: the
  scenery's distance (draw_far, with the fog's fade tied to it) moved frame to frame toward 60 fps
  steady from the last frames' core 0 and core 1 times, slowly (1-2 % a frame), between draw_far
  (the most) and a minimum that may go below the game's own (default 80 %, settable 50-100 %;
  below 100 the fog comes closer than the original's in the heavy views only). Picture only (traces
  equal). Measure: an enhanced bench against run90 (enhanced fixed) and run91 (classic).
### M6 — other platforms

- [ ] **Test on other platforms and compare.** Everything so far is
      measured on one PC, Intel Core i7-1355U (13th gen). The SSE estimates (`rcpss`/`rsqrtps`)
      make the game's state depend on the CPU, so: rerun the oracle and
      the recompiled build on an AMD CPU, on ARM, on another Intel
      generation; compare traces and the SALU gate with this PC's
      baselines (docs/issues.md § State depends on the CPU).
- [ ] The portable mode (D10, 2026-10-26): our own reproducible
      `rcpss`/`rsqrtss` estimates and transcendentals; its gap to the
      oracle measured (`replay_metrics.py`), not closed. Lead for the
      estimates: R. O'Callahan, "Emulating AMD approximate arithmetic
      instructions on Intel" (2021).
- [ ] **The PS Vita, besides its speed** (platform/vita, study/wip.md « PS Vita »):
  - [ ] The owner's eye: no flickering with `freeze_lit=1`, the mipmaps' blur with `mip_bias`
        -1.0 (tune if asked), the textures' edges (`uv_clamp`, `ckey_fix`).
  - [ ] The menu logo's lines: not explained; a START+SELECT screenshot
        (ux0:data/sr2/port/screenshots/) is needed.
  - [ ] SELECT GAME / SELECT CAR / SELECT YEAR titles cut at the top at 720x540 (owner); not
        reproduced on Linux started at 720x540. The owner's screenshot of 2026-11-15 (SELECT YEAR,
        cut straight across the text at y≈45 of 544) came after a switch 960x544 → 720x540 in
        OPTIONS during the run; still cut after a restart at 720x540 (owner). Not the scissor: the
        clamp of a viewport past the picture (5228bef) never ran in the owner's 720x540 session
        (sr2.log, no « viewport past the picture » line) — that guess was wrong; the clamp stays
        (harmless, exact in GL). Next: dump the title draw's state on the console (its viewport,
        vertices, texture) at 720x540 against the PC's.
  - [ ] Each options.txt switch's gain on the console (`defer_light`,
        `shader_variants`, `sema`, one at a time): a switch that gains nothing is a
        candidate for removal.
  - [ ] ❓ The card's SR2.CFG ends with two more [Display] sections (`Resolution=1280x800`,
        `Resolution=640x480`, lower-case x: not the game's writing); who wrote them.

### M7 — network (after M6; owner, 2026-10-25)

- [ ] GDI text (moved from M3, 2026-10-31): only the exe's lobby draws
      text through GDI (`TextOutA` and `CreateFontIndirectA` callers all in
      `0x435000`–`0x440400`, the lobby; no DLL imports a text function; no
      census run called one). win32hle draws it with SDL2_ttf, left out of
      the SDL3 build (PCR-18): SDL3_ttf then.
- [ ] LAN and online play: `MUSASHI/MGNetWk.dll`, the exe's Winsock imports
      (`WSOCK32.dll`), the network and lobby screens. Not worked on before
      M6 is done (rules.md #14); until then "no network" natively.

### Final polish (owner, 2026-11-01: the last phase)

- [ ] Question #21's residue: 2D sprites one row higher natively (logo,
      CAR PROFILES: 15 000-34 000 px), race shots at RMSE 0.013-0.032 for
      a 0.01 tolerance (arcade 3/5, champ10_1 3/6).
- [ ] Question #26: the attract ranking screen's mirrored logo (the same
      at 640x480: compare with the oracle).
- [ ] Widescreen details: the race HUD's 16:9 frame, menus at every size.
- [ ] **Dithered fade-in at the draw distance** (owner, 2026-11-22; to do after draw_far's course
  limits, below; studied 2026-11-22, not started): the fragment shader trams a draw's pixels in a band before its limit L (4x4 Bayer,
  discard), L one value a draw: the sphere test's far for the objects (75 for the whole scene list),
  the bucket's limit for the course's sections ([0x54de3c] bucket 0, [0x54e2bc] the detail buckets),
  0 for no fade (2D, sky). Enhanced option, several steps (band 0/10/20/30 %). Not the LOD
  cross-fade. Open: the shader's depth in L's units, the frozen meshes' state, the pattern at
  960x544; alpha to coverage with MSAA 4x ❓ (study/log/2026-11-22.md).
- [x] **draw_far for the course's sections** (2026-11-22): bucket 0, the detail buckets and the
  sections' sphere test scaled (docs/game/hle/exe/course.md « draw_far »). Console look: done (owner,
  2026-11-25: pieces popping at 1000 %, fixed 2026-11-26 by the wide walk, docs/game/hle/exe/secwalk.md).
- [ ] `obj_view` (2026-11-22): measure on the Vita (run105: frames over 16.67 ms with it on/off),
  look at a night stage (the lamps, now kept for the cars out of view: cardraw.c `cd_lamps`).
  `view_far` adds a far car's lamps but never its body (+0xcc is the lamps; 0x442b30 skips a car
  marked 2: docs/game/hle/exe/cardraw.md): make it draw the body (not hidden for the logic, as
  obj_view) or rename it to what it does.

### Open questions

[study/questions.md](study/questions.md) (#30: one champ10_1 run in nine with the render thread
on diverged at step 21018, not explained).

## Finished study/wip.md task: the scenery's chain short-circuited (moved 2026-11-29)

Done as the compact cache and the course drawn natively (HANDOFF.md « The fast build's draw chain today », study/draw-chain-review.md, docs/game/hle/exe/scene_rec.md); the section as it stood:

### The scenery's chain short-circuited (owner, 2026-11-15: « pas de réécriture du décor »)

**Goal:** a frozen course item (the scene pass 0x46cfc0) no longer run through the game's chain
on core 0 each frame: when all its draws are frozen and its material, texture and level of detail
are unchanged, its frozen headers sent with the new matrix; 0x46cdd0's device state calls, the
object's +0x20, 0x4810b0 and [this]'s +0x64 (mesh_draw, d3d_draw) skipped. Fast builds only; what
is skipped must be proven to write nothing the game reads (write sets over arcade_v2, champ10_1,
SALU; no RNG draw; traces equal), rules.md « Readable layer » 7.
**What it can give (study/arcade-v2-town.md, runs 2 and 51):** the scene's part of Riviera's extra
is ~1.1 ms (0x47c280: 0x46d050 0.35, 0x46cfc0 0.30, 0x47bed0 0.29); the cars ~1.7 and the town's
objects ~1.4 (lit, not frozen) are larger. Heavy frames: lit meshes 108 against 41.
**Next:** a console bench and a hot probe of Riviera with the check off (the new packages), then
the static look at the chain's callees (course.md has 0x46cdd0, 0x46cef0, 0x46cec0, 0x46d050),
then the write-set measurement.
**The PC call-graph profile of the town (2026-11-15) 🔶:** build/linux_perf2 at d80f007 (-O2,
registers as locals, fast + Game HLE, render thread on), arcade_v2 to step 21200, perf from step
17544 for 15 s (build/perf_wrap_step.sh starts it at a step read from the trace; `-c 400000`,
dwarf 8 KB: 4.5 GB; 16 KB / 20 000 made 20 GB), the game thread only (`--tid`), inclusive
instructions as a share of the game thread's (generated/study/town_cg): the scene 0x47c280 23 %,
0x47bed0 15 %, MGameGL 0x1000d440 (mesh_draw) 10 %, **0x46cfc0 7.5 %** (of it 0x46cdd0 1.3 %,
0x4810b0 0.3 %, 0x46cec0 0.3 %), 0x46d050 1.9 %. The stacks are cut at 8 KB, so the outer frames
are undercounted; the inner shares hold. The short-circuit is worth at most ~7 % of the game
thread's instructions in the town (console hot probe +0.30 ms, study/arcade-v2-town.md), less what
stays (the headers sent, the matrix). Next: the write sets of 0x46cdd0, [this+8]+0x20 and
[this]+0x64 over arcade_v2, champ10_1, SALU (what core 0 reads after them).
**The owner's direction (2026-11-15):** understand the course's loading so that the static scenery
is frozen and skipped by construction, not checked map by map. The entries 0x46cfc0 draws are
rebuilt each frame by the course walk (0x47b470, then 0x47bdb0 / 0x47b8b0: visibility), each
pointing to an item and a matrix made at the course's load; for a static, unlit, unfaded item the
chain's work is the same every frame (the camera is applied on the render thread).
**The chain's write set, measured ✅** (2026-11-15, platform/linux/wset.c, a WSET=1 study build:
the guest's writable memory read-only during each item's four calls, the pages written copied and
compared, the writer named by the faulting instruction; arcade_v2's town, 300 frames from the
16 000th call of 0x46cfc0, traces/ws_town; 2 956 items whose draws were all frozen unchanged and
unlit, 13 176 others): only ~42 words, all « the last item drawn » state or counters:
- the renderer (exe 0x4d6e18)'s current material +0x214 and texture +0x9a80 (0x46cdd0);
- MGameGL's draw state, by 0x1000d870: +0x113f4, +0x12910-1291c, +0x12958, +0x129e8-129f4,
  +0x12c0c-12c18;
- one word at +0x34 of each 64-byte entry of a heap array (0x1042a7f4 + 0x40 k, up to 9), by
  MGameGL 0x1000b520 ❓ what it is (a matrix stack's entries?);
- MGameD3D's draw path, by 0x10005360: +0x1224, +0x1238, +0x1258, +0x2764 (the index total),
  +0x2d64-2d70 (the draw counter and two words).
(The 64 bytes at 0x103ffd74 were 0x46cfc0's own argument slots below esp: dead; the tool now
excludes from the calls' esp down.) Nothing else, no RNG.
**0x1000b520 ✅ (2026-11-16): the light manager's choice of lamps for a sphere** (its method +0x20;
the note of 2026-11-15 took `this` for the mesh: wrong, it is the manager). The manager's methods
are Game HLE since 2026-11-16 (src/hle/MGameGL/lights.c, docs/game/hle/MGameGL/lights.md).
**Step (1) answered ✅ (LIGHTPROOF build, traces/lp_*):** the lit count is never read across
items; the lights' off bits are, by draws outside the scenery pass lit after 0x1000b6b0(1)
(champ10_1 30 883 of 158 877 lit mesh draws), never inside another item. So the skip keeps each
item's 0x1000b520 call (its chain's second call, `[this+8]`+0x20 with the entry's sphere at +4
🔶) and does not cache its choice.
**Step (2) measured ✅ (2026-11-16, docs/game/hle/exe/scene_rec.md, option `scene_verify`):** the
part to replace is mesh_draw (the chain sets no matrix per item; 0x46cdd0 does nothing when the
material and texture are the current ones). With a record and the same material and texture,
96 % of items are replayable again; the new draw equals the record but for the camera's fields
(world = the current transform, the epoch, the fog's distances in the draw state, the lit draws'
deferred-lighting generation, a stale fade field); three MGameGL words (+0x12914, +0x12918,
+0x12c14) take the recorded value, the 18 others are never changed. Wrong skips to catch: 0.06 %
(arcade_v2) and 0.28 % (champ10_1) of compared items: a draw no longer frozen, or a state change.
**Removed 2026-11-16 (owner):** the console bench of the skip was +2 % (run64); the code is gone,
the findings stay in scene_rec.md and HANDOFF « What not to re-propose ». This section is kept until
the bench without the code is read, then removed. **Step (3), unlit items, done ✅ (2026-11-16, `scene_skip`, off by default):** the replay calls
d3d_draw again with the recorded arguments after mesh_draw's own first call (+0x148, the world
matrix); conditions and results in scene_rec.md « The replay ». **Left:** the console bench, the
lit items, the default.
**Plan:** (1), (2), (3) unlit done; (4) traces, shots, a console bench
against the baseline probe bench of champ10_1.

## Finished TODO item 0 and its study/wip.md task: the sphere tests and core 2's verdicts (moved 2026-11-30 night)

Verbatim as they stood when closed. Outcome: performance-facts §4z18 (site 1 −0.43 ms on the console; sites 2 and 3, the hidden test and the 1-pixel test measured without a gain).

### TODO item 0

0. **NEXT SESSION: the game's sphere tests replaced by a better test, core 2's verdicts trusted** (owner,
   2026-11-30 evening; study/wip.md « The culling at the game's sphere tests », memory « trust core 2's
   verdicts »). Owner's words: « en gros le but est de remplacer le test de sphère par un test plus
   efficace »; « faire confiance au verdict du core 2 sans faire de vérif hormis en changement brutal de
   caméra (pas du mouvement de la cam, vraiment changement de position violent) ».
   - **A3 done** (run142, traces/vita_card_2026-11-30/run142_A3_off): all off 11.49 ms, 3.9 % (A2 11.51:
     the builds agree). E3 / A3: +0.44 ms whole run; steps 300-11 500 (traces equal) +0.65 ms, **gate +0.33
     ms** although the game's step is the same code and state, draw +0.30. Core 2's aux time 1.15 -> 4.71 ms
     a frame: **core 2's job slows core 0 through the shared L2 / memory 🔶** (as core 1's check, run55).
     So the new test's core-2 job must be light in memory traffic too (measure its aux ms and A/B the gate).
     vis_defer (both runs): verdicts taken 16 205 of 16 384 frames; 2 031 frames with another list (12 %),
     19 143 entries changed (~1.2 a frame): the list does change mid-course, so the « no per-entry check »
     needs the list's change caught once a frame (its address and count, or a generation) 🔶, not per entry.
   - **Why (runs 133-141)**: at d3d_draw the culling is slower whatever its form. run141 E3 (all on,
     9e04c39) 11.93 ms, 4.7 % over 16.67 against A2 (run138, all off) 11.51 ms, 3.9 %. Core 2's job is now
     3.8 ms (9.1 in run139; the PC's 0.21 x ~18), but 67 % of the frozen draws looked up found no verdict of
     the frame before; only 6.7 draws a frame left out (4.6 outside, 1.6 hidden, 0.5 past the limit). Core 0
     pays ~1.5 us a frozen draw (cl_skip: oc_slot's line, oc_verdict's line and place check, oc_note's
     world compare and record: memory misses 🔶) = +0.3 ms a frame in B2 and E3 alike; what it saves is
     core 1's (9.65 -> 9.43 ms), and core 1 is not the bound (core 0 waits 0.13 ms a frame on it). At the
     draw the game has already done the object's work; at its sphere test that work is skipped.
   - **The test to write**: in place of the game's sphere test, a verdict made on core 2 one frame early
     that culls more (outside the view with a tighter shape where the sphere is loose, hidden behind the
     opaque scenery: the sphere's screen rectangle and its nearest depth against occ.c's depth of the frame
     before, past the draw limit's cut) and costs core 0 only its read. **No per-object check on core 0**:
     no per-entry compare of sphere or model, no per-frame motion bound, no instance place check. Core 2's
     margin covers the camera's normal motion. One test a frame for a camera cut (the view's translation
     or rotation jumping past a threshold, the list replaced, a replay restart), and only then the game's
     exact test. Fast-inaccuracy builds only, picture only (rules « Graphics that give up authenticity »).
   - **The three sites, in this order** (run138, draws a frame, mean / slow frames over 16.67 ms):
     1. **The scene list** (exe 0x452570 -> MGameGL e30_defer, far 75): 44 / 44. **1a done (2026-11-30,
        `vis_direct`; console run144 against run143: 11.48 → 11.04 ms, over 16.67 ms 3.8 → 2.1 %)**: the list is the cars' wheel marks, rewritten in place by exe 0x4527c0 alone;
        core 2 reads it and hands back the table, core 0 copies it and tests only the entries appended or
        rewritten (0x4527c0's notice); 0 missed, traces and shots equal (MGameGL/cull.md,
        performance-facts §4z18). **1b next**: hidden and the limit in core 2's verdict (the depth of
        occ.c's job; mind core 2's memory traffic). Below, the plan as written before 1a:
        Its sphere verdicts are already core 2's (vis_defer, taken in ~99 % of frames). Add hidden and the
        limit to vd_run's verdict; remove e30_defer's per-entry `same` compare and the vd_moved bound (the
        walk that compares ~2 000 entries, ~90 KB a frame, was 0.54-0.96 ms with the tail walk:
        performance-facts §4o). **To measure first** (PC, champ10_1): how often vd_changed and vd_list
        count, i.e. whether the list is rebuilt or reordered mid-course; an index that no longer names the
        same entry would hide the wrong object. If only at section or course changes, that is the « cut ».
     2. **Measured 2026-11-30 night: whole sections are hidden 0.02-0.13 a frame** (PC, traces/so_*,
        performance-facts §4z18): a hidden test at the sections gains nothing; what is left is their cost on
        core 0, not to be guessed (a console hot probe first). The plan as it was:
        **The course's sections and nodes** (+0xf8 0x10003da0 in the section walks 0x47b8b0 / 0x47bb00,
        then 0x47c050's nodes; docs/game/hle/exe/course.md): 114 / 129. A hidden section skips all its
        nodes. Course draws are most of the frozen draws and most of what vis_box / vis_occ found.
     3. **The single 0x10003e30 tests** (~200 a frame: crowd 0x456f90, billboards 0x45a4e0, stands,
        lamps...; far table in docs/game/hle/MGameGL/cull.md « Far distances »): 88 / 181: the slow
        frames have twice as many of these. Their callers that pass far in a register (0x414840,
        0x458cd0, 0x459720) are not studied ❓: check first that the state does not read their verdict.
   - **Occluders**: core 2 still needs the opaque scenery's triangles: note at the draw only the meshes core
     2 kept as occluders (a bit a freeze id), not every frozen draw. vis_box / vis_occ at d3d_draw go off by
     default once the sphere-level test is in (keep the code until the console says).
   - **Expected gain (🔶, estimated 2026-11-30 from run138)**: a draw's core-0 cost by kind, regression of
     the frame's pre+gate+draw+wait on the three counts over 23 051 race frames: **course ~16 us, scene
     list ~24 us, other objects ~11 us** (the game's object work + mesh_draw + d3d_draw; run77 measured
     51 us an extra draw on an older build). If the new test leaves out ~10-20 % of the course's draws
     (vis_box found 20 frozen draws a frame outside in B2; at Enhanced 150 % 27 % of a heavy frame's draws
     hidden, PC oc150, fewer at object level), ~5-10 scene entries and ~10-30 other objects: ~0.3-0.5 +
     0.1-0.25 + 0.1-0.3 ms, plus the e30_defer compare walk removed ~0.2-0.4 ms: **~0.6-1.2 ms a mean
     frame, more on heavy frames**. Frames over 16.67 ms in run138 (race, without diag frames) with a
     uniform gain g: 3.99 % at 0, 2.75 % at 0.5 ms, 1.77 % at 1 ms, 1.28 % at 1.5 ms, 1.08 % at 2 ms
     (median overshoot of a slow frame 0.79 ms). None of this measured: the console decides.
   - **Proofs, each site**: before writing, the static look (rules « Look before you measure »,
     docs/testing/before-you-start.md); traces equal to the all-off build (champ10_1, arcade, SALU; with
     wx_c2=0); shots of tests/oracle/scenarios/study/champ_occ_shots.txt (211) against all off at 100 % and
     at Enhanced 150 %, each difference looked at (an object missing for a frame is the failure to hunt);
     one package for the console with all three sites switchable (batch the changes: one console run each
     for all off, all on, each site alone), against A3. performance-facts.md gets the result (§4z18).
   - **What not to redo**: the box tested on core 0 at the draw (c83f214, run135: +0.31 ms core 0), the
     verdicts read at the draw (002c786 / 9e04c39, runs 140-141: +0.3 ms core 0), vis_occ with memcpy and
     clock reads in core 2's loops (run139: 9.1 ms job, verdicts too late).

### The culling at the game's sphere tests, core 2's verdicts trusted (owner, 2026-11-30)

**For:** the culling of 9e04c39 (vis_box / vis_occ / draw_limit at d3d_draw) is slower on the console
(run141 E3 11.93 ms against A2 11.51): core 0 pays ~1.5 us a frozen draw for the lookup and the note
(+0.3 ms a frame) and saves almost nothing (the game already built the draw); core 1 gains, but it is not
the bound. **Owner:** apply the verdicts in place of the game's sphere tests, and trust core 2's verdict
with no per-object check on core 0; only a violent camera cut (a change of place, not the camera's
motion) falls back to the exact test.
**The three sites** (run138, draws a frame, mean / heavy frames over 250): the scene list (exe 0x452570
→ e30_defer, far 75: 42 / 59; its sphere verdicts are already core 2's, vis_defer); the course's sections
(+0xf8 0x10003da0 in 0x47b8b0 / 0x47bb00, then 0x47c050's nodes: 110 / 157); the single 0x10003e30
tests (crowd, billboards, ~200 a frame: 85 / 123).
**Plan:** (1) the scene list: core 2's job adds « hidden » (the sphere's screen rectangle and nearest
depth against occ.c's depth of the frame before) and the draw limit to its verdict; core 0 drops
e30_defer's per-entry compare (`same`) and its per-frame motion bound, keeps one camera-cut test a
frame (the view's translation or rotation jumping past a threshold, the list replaced), core 2's margin
covering the normal motion. (2) the course's sections and nodes. (3) the single tests. Occluders: only
those core 2 kept are noted at the draw (a bit a mesh). vis_box / vis_occ at d3d_draw off by default.
**Proofs needed:** traces equal to all off (the state must not read these verdicts:
analysis/exe/visibility_logic.md for the scene list ✅; 0x414840, 0x458cd0, 0x459720 ❓), shots close
(champ_occ_shots), then the console against A3.
**Where it stands (2026-11-30):** site 1a done on the PC (`vis_direct`: the list is the cars' wheel
marks, rewritten in place by exe 0x4527c0 alone; core 2 reads it, core 0 copies the verdicts and tests
only the entries appended or rewritten, 0x4527c0's notice; 0 missed, traces and shots equal;
MGameGL/cull.md). Next 1b: hidden and the limit in core 2's verdict for the scene list, then sites 2, 3.
Console: A3 (all off, run142) on the card; no package of vis_direct yet.

## HANDOFF's « On the card », 2026-11-30 (moved that night, verbatim)

- **Installed and run** (2026-11-30 night; on the card now with `vis_direct=1`): `build/vita_pkg/sr2_diag_enh.vpk` d261a08d (sr2.elf « linked
  2026-11-30 20:05:16, commit 11cda78 »: vis_direct, site 1a), enhanced diagnostics bench, the same
  champ10_1 bench files as before (already on the card). Runs against A3 (run142, 11.49 ms): **A4**
  `vis_box=0 vis_occ=0 draw_limit=0 wx_c2=0 vis_direct=0` (the reference again, same package), **V4** the
  same lines with `vis_direct=1`. Then `study/tools/vita_bench.py diff` A4/V4 (the gate and draw phases).
  The package a1086e0e it replaces: build/vita_pkg_keep/sr2_diag_enh_a1086e0e_9e04c39.vpk.

- `ux0:sr2.vpk` ca0b59dc (2026-11-30 night, commit a7c2ae1): the release, fast-inaccuracy, with vis_direct (the one before, noted c2fba053 on 2026-11-29: sha256 ca25abef, build/vita_pkg_keep/sr2_ca25abef.vpk).
- Run on the card 2026-11-30: `sr2_diag_enh.vpk` 1df00b53 (c83f214), runs 133-137 (A, E, B, C, D:
  traces/vita_card_2026-11-30). Then `sr2_diag_enh.vpk` efc3abd7 (002c786, the verdicts on core 2): runs
  138 A2, 139 E2 (core 2's job 9.1 ms, nothing culled, slower), 140 B2 (vis_box on core 2: core 0 still
  +0.3 ms). On the card now: efc3abd7, options.txt with run B2's lines. Then `sr2_diag_enh.vpk` a1086e0e
  (9e04c39): run141 E3 all on 11.93 ms, 4.7 % (core 2's job 3.8 ms, 67 % of lookups without a verdict, core 0
  still +0.3 ms). Run142 A3 all off 11.49 ms, 3.9 % (E3 +0.44 ms; gate +0.33 ms with core 2 busy 4.7 ms: shared L2 🔶). On the card now: a1086e0e, options.txt with A3's lines. B3 dropped (owner: the verdicts move to the sphere tests; plan and gain estimate in TODO.md item 0).
- Before: `build/vita_pkg/sr2_diag_enh.vpk` 1df00b53 (2026-11-30, c83f214: vis_box / draw_limit / wx_c2), the enhanced diagnostics bench, champ10_1 by itself;
  the A/B runs' options.txt lines: study/log/2026-11-30.md « The console's runs ».
- Before it, `ux0:sr2_diag_enh.vpk` e272d745: the enhanced diagnostics bench (c8fb320), champ10_1 in
  `ux0:data/sr2/port/bench/`; options.txt: scene_cache, course_native, course_vbo 1, course_kb 16384
  (the defaults written out), course_bake 0, run_vbo 0. Results: port/bench/out_champ10_1/runNN, copied
  to traces/vita_card_2026-11-28/ (run124-130: cn4a_*, cn4a2_on, cn4bc_*, fade_f1, fade_f2).
- Older packages: build/vita_pkg_keep/. The special course's bench files: traces/vita_card_2026-11-28/
  bench_special_backup.

## Finished TODO items (2026-12-04)

Closed by the owner on 2026-12-04: the popping, draw_far and the sky's pops « resolved »; the
release crash and question #30 « not seen again ». Their text as it stood in TODO.md « Owner requests
still open »:

- **How many pops the sky hides** (2026-11-27, noted, not to do yet): a study build logging each
  object or section drawn for the first time against the sky's distance and angle (`sky_far=2`).
- **draw_far's smallest whole-course value**: champ10_1's later courses (the RNG parts there).
- **Popping left at 500 %** (course.md « What was left on the first course »): course_lod's swaps at
  400-600 units; trees at ~37 s on the first course; next a recorded run replayed.
- **The release crash** (2026-11-20 evening): the window-mode PC search to finish
  (study/findings.md « HANDOFF.md as it stood on 2026-11-29 »).
- **Question #30 on the console**: the fast builds' dependence on the render thread's timing
  (study/questions.md #30).
