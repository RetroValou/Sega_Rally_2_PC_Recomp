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

