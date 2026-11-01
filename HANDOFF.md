# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md`; session detail:
`study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml` since 2026-11-01, no diagnostic) for **the same behaviour**
as that game under Wine; portable output, not readable source; Linux
first. design D1, D7, D8. Decisions: D1, D8, D9 (pcrecomp, with our
patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` + libm),
D12 (relocated addresses as `BASE_<module> + offset`). The network waits
for M7 (owner, 2026-10-25; rules.md #14).

## State (2026-10-31)

| Milestone | State |
|---|---|
| M0, M0b, phase 0 | done: oracle (Wine headless, lockstep, slots in parallel), scenarios, baselines, gate 1, noise map, catalog, levels 0 and 1, progress report |
| M1 | done 2026-10-25: one function substituted in the running game, replay in sync; D9 decided (pcrecomp) |
| M2a | done 2026-10-26: every verified exe function substituted at once, probe/SALU (gate 1)/attract equal |
| M2b | **closed 2026-10-26** (owner's re-plan, design.md §7): the 31 DLLs catalogued, level 0 on 32 modules, lifted, substituted with the exe at once: probe, SALU (gate 1 24/24), attract, menus EQUAL; level 2 over the races with every module: 1 038 exe and 1 211 DLL functions pass, 0 fail. Gate 3's CAR half met since (2026-10-28: the 19 demos EQUAL with every module substituted, `traces/m2_car`, and natively). The censuses done since (2026-10-31: every module, 25 runs). Not met, in TODO.md « Plus tard »: modules never loaded, the start-up code |
| **M3 spike** | **done 2026-10-26** (docs/m3-spike.md; owner's D9 decision pending), was 2 weeks: the lifted code natively to the title screen, or a costed report of the blockers (TODO.md). Base: pcrecomp's win32hle (owner's choice, design D9). Day 1: `platform/linux/` (`make -C platform/linux` → `build/linux/sr2`, run in a slot's game folder) runs the lifted game natively **through SegaLogo, VendorLogo and Title into the attract mode** (AdvTelop, MGLBackground), the same module order as under Wine, 2 min without a crash, 0 fallback misses; the `src/dx6` facade draws nothing. With `platform/common/harness.c` (the hook's work natively: scenario, trace, lockstep clock on the exe's IAT, step at `0x470fd0` from the gate, keys into GetDeviceState) and `run.py --target recomp`: **probe (2 401 steps), SALU (12 111 steps, gate 1 24/24) and menus give the oracle's trace exactly**, natively, SALU in 10 s instead of ~8 min. with the noise map (2026-10-27) arcade, champ10_1 and attract too: 6/6 |
| **M3** | started: the picture (2026-10-31, `src/dx6` on OpenGL; study/wip.md) |
| M4 … M7 | not started (design.md §7). Exception: a **PS Vita test build** started 2026-10-31 at the owner's request (design.md §7 M6, D12; study/wip.md) |

Function counts (2026-10-26; each counts something different):

| Count | What it counts | Where from |
|---|---|---|
| 11 735 | verified functions in the 32 modules' catalogs | `analysis/*/functions.txt` |
| 11 672 | those at least 5 bytes long (the hook's `jmp rel32` must fit): the every-module substitution list | `tests/oracle/make_list.py --all` (`traces/m2b_all2.list`) |
| 2 965 | verified functions of the exe | `analysis/exe/functions.txt` |
| 2 942 | the exe's at least 5 bytes long | the exe lines of the list above |
| 2 937 | the exe's installed in the game by the bridge (5 refused: the hook's own instruments) | subst.py, SALU, 2026-10-26 |
| 2 930 | the exe's installed at M2a (2026-10-26 morning, the catalog before the extended seeds) | historical |

Scenarios with a baseline: probe, replay_salu, attract, menus, and the
owner's recordings (`run.py --record`) arcade and champ10_1.

**Oracle: qualified** (2026-10-27 evening, hook `340b362e…`, trace format v8,
noise map 688 car + 1 834 data masks; `traces/qual`,
`traces/requal_masks3`): 3 probe and 3 SALU identical, gate 1 met on
each; menus, attract, arcade, champ10_1 two runs each identical; against
the previous runs RNG, events and screenshots identical on all six, so
the six baselines were rewritten (the masks change the trace hashes).
14 runs on 8 slots, ~75 min. Docs: oracle.md.

**Natively** (2026-10-28): **all six scenarios and the 19 CAR demos
match their baselines** (probe, SALU with gate 1 24/24, menus, arcade,
champ10_1, attract: `traces/native3`; CAR: `traces/car_native`): they are automatic native regression tests now.

## Next, in order

0. **The target changed (owner, 2026-11-01): the patcher's improvements
   are in it** (every default patch but borderless, lobby, netplay,
   starting, dinput8; manifest/raw-comparison.toml). games/Raw_Comparison
   rebuilt, 11 modules patched, hashes in manifest/builds.toml and
   analysis/modules.toml. Probe under the oracle: trace equal to the old
   baseline (only exe and hook hashes differ). The lift: done for probe
   (2026-11-01, see below). Requalified (probe, SALU: 3 runs each identical, gate 1; baselines rewritten by hand: SALU's events gain the patcher's `load kernel32.dll`). Native XInput done (src/dx6/xinput.c, PCR-26): the owner's Xbox pad works natively (owner's test, 2026-11-01). In progress, in order: the native check of every scenario (every baseline on the new target since 2026-11-01, traces equal to the old target's), widescreen (works natively at 1280x720 2026-11-01: the target follows the game's size, stretched Blt; to check: the race HUD, menus, other sizes); M5 sound started 2026-11-01 (src/dx6/dsound.c on hal audio, played only outside test runs; validated by ear by the owner) (src/dx6 at other sizes than 640x480); the native XInput (xinput1_4.dll's
   XInputGetState/SetState on SDL3 gamepads), new baselines for every
   scenario, qualify.py.

1. The picture (`src/dx6` on OpenGL, M3's largest item; #21 closed as measured 2026-10-31, CAR SETTINGS part of it; the deliberate-fault check done (no texture: 7/7 probe shots fail); arcade and champ10_1 have shots now; GetTickCount in lockstep (#22, hook and harness; requalified) and device lighting for the start-line marshal (FVF 0x112) brought them to 5/11 within tolerance, the rest #21's residue; the CAR demos already had 5 shots each (races mostly within tolerance; their CAR PROFILES screens are #21's sprite rows: the logo and the car sprites are drawn one row higher natively, rhw not the criterion); `scripts/build.py` (lift + make in one command; from scratch in 3 min 26 s, the lift identical); study/wip.md): started
   2026-10-31, the game draws; what is left and how to resume:
   `study/wip.md` (question #21, CAR SETTINGS and OPTIONS shots). GDI text
   is M7's (only the lobby draws any). Then the native speed measured on an idle PC, a real
   gamepad tried in a race.
2. The PS Vita test build: resumed 2026-11-01 at the owner's request (study/wip.md): the lift at -O2
   with registers as locals and plain memory (parity checked on Linux), PCR-27 (32-bit
   divisions), cores pinned (cores.c: game core 0, other threads core 2); the owner's
   profile: race 11.7-13.8 fps (was 5.8-6.7), a step 18.7 ms (was ~37). Before: **stopped until M6** (owner, 2026-10-31,
   late; study/wip.md « PS Vita »: what is left). Optimisation so far: Profile (attract race, PROF=1): 6-7
   fps, the game thread's step 35-40 ms, 5 steps per frame (catch-up), the
   GPU idle, and no core at 100 %: on the Vita sched_yield sleeps
   (pthread-embedded), and win32hle hands its machine lock over in
   sched_yield loops. PROF=1 now counts the game thread's "sleep" and
   "lock"; the back-buffer conversion (35 ms a frame in menus) is fast now.
   The second profile: in a race the game thread slept 70 ms of a 131 ms
   frame (lock 0.1 ms, its own work 42 ms). Cause: VitaSDK's sched_yield is
   pte_osThreadSleep(1) = sceKernelDelayThread(1000), a millisecond asleep
   per call, and win32hle yields in loops. platform/vita/sched.c replaces it
   (sceKernelDelayThread(0)); not yet run on the console.
   Next: the owner's new profile, then the lift's speed (`volatile` MEM,
   global registers: RECOMP_LOCAL_REGS exists in pcrecomp, our lift does
   not use it; -O2).
3. TODO.md « Plus tard »: the rest of M2.

## Findings of the session of 2026-11-01

Detail: `study/log/2026-10-31.md` (continued).
- The owner's Xbox pad did nothing natively; it works in the owner's own
  patched install, which has the xinput patch. Owner's decision: the
  patcher's improvements go into the target (rules.md #18, design D1);
  excluded: borderless, lobby, netplay, starting (M7), dinput8 (bypasses
  the test hook). 11 modules patched, hashes in builds.toml and
  modules.toml. Probe under the oracle: trace equal to the old baseline.
- The lift of the patched modules: the patcher's code is reached only by
  computed jumps and pointers: the continuation after each patched jump
  (`jmp eax` back), the .sr2 entry tables, vtable entries swapped for .sr2
  functions, the old entry point and exports behind moved ones (Title's
  `_TitleExec@4`), and a `ret` to a continuation written over the return
  address (MGameD3D 0x10017273; pcrecomp PCR-25, `--computed-ret`, on for
  every module). All but the last seeded by study/tools/patch_sites.py.
  Native probe: trace equal to its baseline, 2400 steps, no miss.
- win32hle read SR2.CFG wrong (PCR-28: `key = value` with blanks gave the default) and
  resolved a slot's exe link to games/Raw_Comparison, so native runs read the reference
  copy's SR2.CFG and saves (PCR-29: the file's own name kept; the copy checked untouched).
- XInput natively: win32hle's system modules lacked xinput*.dll (PCR-26);
  src/dx6/xinput.c answers XInputGetState/SetState from hal pads (no pad in a
  test run, as the oracle). SALU's oracle events gain one line on the new
  target (step 1336, the patcher loads kernel32.dll): qualify.py refuses any
  event change, so the baselines were written by hand after 3 identical runs.

## Findings of this session (2026-10-31)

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

## Findings of this session (2026-10-28)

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

## Findings of the session of 2026-10-27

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

## Findings of the session of 2026-10-26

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

## What not to re-propose

- **Running the oracle with the host's pads visible** (2026-11-01). Wine's winebus
  reads hidraw/evdev/SDL pads on any display; the target's xinput patch then sees
  the owner's pad and a press pauses every running scenario. setup.py keeps them
  off in the prefix.
- **Seeding the patcher's `call $+5` targets, or the address after a
  `jmp` in .sr2** (2026-11-01). The first breaks get-EIP (the lift knows
  the idiom only while the target is no function); the second splits a
  function at its own next block (the exe crashed). study/tools/patch_sites.py
  seeds after `ret` only.

- **Reading made_with.hook_md5 as a behaviour change.** The hook DLL is
  not byte-reproducible (the same source gave c975… then c48d…, 2026-10-31);
  qualify.py is the test (passed then with the current hook).

- **Copying wined3d's draw set-up to close question #21** (2026-10-31).
  Both its paths were reproduced to the expression (matrices, shader,
  ddraw's clip-space fold of Viewport2's clip volume, viewport): with clip
  control 6/27 shots within tolerance (against 13 now), RECORDS and the
  gallery no longer exact, races doubled; without it the races at 37 193
  px. The oracle fits 63/128 px in 2D and 1/2 in 3D, which d3d_math.h
  already does. Numbers: study/questions.md #21.

- **Vita: blaming thread stack sizes for MGAudio's corruption.** It was
  the shared emulated TLS (`pthread_cancel` not linked); check `nm` for
  `w pthread_cancel` first when threads misbehave on the Vita.

- **Colour key: discarding every texel with alpha < 0.5** (the owner's
  "black edges" lead, 2026-10-31). Measured worse: probe f2100 514 →
  1 523 px, SALU end 1 691 → 3 656, attract snwss3 4 650 → 10 486, nothing
  better. The oracle draws the dim, half-transparent edge texels too
  (the key is tested on the filtered colour); the shader keeps
  `a < 0.5 && rgb ≈ 0`. The gaps left are one-pixel shifts (darker and
  brighter pixels in equal numbers on every shot): question #21.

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
- 24-bit (`float`-only) arithmetic in the recompiled game (D10).
- Holding the portable mode to bit-exactness, or a tolerance in the
  parity mode (D10, 2026-10-26: parity bit-exact on the reference
  machine, portable "close", measured).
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
- A map larger than `SR2T_MAX_MASKS`: the hook keeps the game running
  without a trace (only `out/hook_error.txt` says so); noise.py checks.
- Long oracle runs with the laptop free to sleep: a suspend kills every
  running game as stalled; inhibit idle sleep and keep the lid open.

