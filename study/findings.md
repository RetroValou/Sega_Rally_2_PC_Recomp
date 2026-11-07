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
- [ ] 5. **pcrecomp: lighter calls** (B3, study/vita-optimisation-early.md « B. »; the owner's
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
          commits (daytona's), built with this project's flags into `extern/vitagl/install`;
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
          those to choose (platform/vita/resolution.c: the patch's size tables rewritten in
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
