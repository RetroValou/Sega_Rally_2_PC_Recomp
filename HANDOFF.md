# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md`; session detail:
`study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, the 18 patches of
`manifest/raw-comparison.toml`, no diagnostic) for **the same behaviour**
as that game under Wine; portable output, not readable source; Linux
first. design D1, D7, D8. Decisions: D1, D8, D9 (pcrecomp, with our
patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` + libm),
D12 (relocated addresses as `BASE_<module> + offset`). The network waits
for M7 (owner, 2026-10-25; rules.md #14).

## State (2026-10-26)

| Milestone | State |
|---|---|
| M0, M0b, phase 0 | done: oracle (Wine headless, lockstep, slots in parallel), scenarios, baselines, gate 1, noise map, catalog, levels 0 and 1, progress report |
| M1 | done 2026-10-25: one function substituted in the running game, replay in sync; D9 decided (pcrecomp) |
| M2a | done 2026-10-26: every verified exe function substituted at once, probe/SALU (gate 1)/attract equal |
| **M2b** | **nearly done**: the 31 DLLs catalogued (vtables, exception seeds), level 0 on 32 modules, lifted, substituted with the exe at once (11 672 functions listed): probe, SALU (gate 1 24/24), attract, menus EQUAL. Level 2 over the races with every module: 1 038 exe and 1 211 DLL functions pass, 0 fail. Left below |
| M3 … M7 | not started (design.md §7) |

Scenarios with a baseline: probe, replay_salu, attract, menus; recorded
by the owner (`run.py --record`): arcade, champ10_1 (replays identical,
baselines to write at the requalification).

**Oracle: to requalify.** The last qualification is hook `73a33052…`
(`traces/qual_73a33052/`; the committed baselines of probe, SALU, menus,
attract were made with it). The hook changed since: the record mode, then
`capture` and `capture @<list>` (trace format v8). Behaviour is unchanged
(the runs differ only by `hook_md5`, which the tools tolerate), but rules.md
#19 asks for a requalification and new baselines; planned once the hook
stops changing, in one pass (8 slots, one run per non-qualification
scenario compared with its baseline, ~50 min). The working tree holds
probe, SALU and menus baselines rewritten by an interrupted pass with the
record-mode hook: not committed, to be replaced by that pass.

## Next, in order

1. Requalification and baselines (above), arcade and champ10_1 included.
2. The CAR PROFILES demos with the full-unlock save
   (`games/Replays/SR2_SAVE_ALL.DAT`, study/test-saves.md): which car is
   where, a scenario per car, baselines, then substituted (replay gate 3's
   CAR half).
3. M3: the native Linux host (design.md §7). The level-2 host (`tests/emu/l2host.c`) already
   runs the 32 lifted modules natively in one Linux process.

## Findings of this session (2026-10-26)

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
- run.py writes `stall.txt` (winedbg `bt all` of the game) when a run
  stalls, before killing it.
- Wrong turns: blaming the bridge for subst.py's default `--estimate
  exact`; blaming the pool, the desktop, the pacing, GL for an unmasked
  scenario; a "known SSE" category that hid an injected fault.

## What not to re-propose

- Recompiling the unpatched `.bak` originals (D1).
- Reimplementing the Musashi COM servers natively (D2).
- A readable or manual decompilation (not the goal).
- A second patched copy of the game (rule 31); a run slot links to the
  files, it copies none but the mutable ones.
- One run at a time: slots exist (run.py --slots).
- System Wine, or comparing runs on the wall clock (D6).
- Counting every call of `0x470fd0` as a step.
- Diagnostic patches in the target (rules.md #18).
- The HUD lap timer `0x5b227c` as a lap time.
- 24-bit (`float`-only) arithmetic in the recompiled game, or a
  tolerance-based portable mode for replays (D10).
- Writing our own lifter (D9: pcrecomp kept, owner 2026-10-25).
- Setting XMM registers from the hook's exception handler under Wine.
- Exact `1/x`, `1/sqrtf` for the SSE estimates in a parity build (D10).
- Comparing x87 registers below the live stack (an fp probe's `st1` on a
  depth-0 stack is garbage).
- Inheriting the shell's environment in an oracle run.
- Execution (`ran`) as proof that an address is a function entry: a jump
  target inside a function runs too.
- Substituting the hook's own instruments (int3 sites, the frame gate).
- Exact SSE estimates in a parity run (`subst.py --estimate exact`): the
  probe diverges at step 1854; parity is `host` (the default).
- One set of TLS slots per substitution DLL (25 DLLs × 3 > the TEB's 64),
  or an allocation by the bridge once the game runs.
- Running an indirect jump to real code as a call (the bridge's return
  address lands one slot below the real return slot): PCR-14.
- Checking pcrecomp patches one by one in reverse (a later patch on the
  same lines makes it fail): setup.py compares the whole series.
- Trusting an old lift after a lifter patch: relift every module
  (`tools/lifter/lift.py`, `--module`) when patches/pcrecomp changes.
- Testing an instruction form through its first instance only: the first
  `add r32, i32` of the exe is `add esp, 4`, so the whole form was skipped
  as an esp writer and never tested (fixed 2026-10-25: a non-esp instance
  is chosen).
- Hand-written lists of pointer fields to leave out of traces: the noise
  map finds them (`tests/oracle/noise.py`); rerun it for a new region.
- `wineserver -k` (or any Wine command) in a slot's prefix by hand: a
  run may hold that slot and its game dies (2026-10-26).
- Capturing in level 2 without a lock (concurrent captures from other
  threads mix their maps), or arming a DLL site twice for one load.
- Finding SSE estimate sites from the catalog (3 of MGameGL's 14): the
  lift names every one; or temporary files shared between level-2 checks.
- Calling anything that takes the loader lock inside a capture
  (CreateToolhelp32Snapshot): a capture on another thread waited for it
  while the loader's thread waited for the capture lock (champ10_1 hung
  at step 1615); the module list comes from the load notifications.
- A "known" category broader than the documented difference: the
  deliberate fault must fail every pure function.
