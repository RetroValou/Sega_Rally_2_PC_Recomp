# HANDOFF

The state of the work, for the next session (rules.md #15). Read with
`TODO.md` (everything that remains, in order), `study/wip.md` (tasks
started and not finished) and `study/questions.md`. What every session
found, wrong turns included: `study/findings.md` (the narrative of
2026-11-01 to 11-07 there too); session detail: `study/log/`.

## Goal

Static recompilation of the **patched** European Pentium III build
(`games/Raw_Comparison/`: sr2-patcher 0.9.1, its default patches but the
exclusions of `manifest/raw-comparison.toml` since 2026-11-01, no diagnostic) for **the same behaviour**
as that game under Wine; portable output (the lifted C is not readable;
the readable layer, D15, is hand-written beside it); Linux first. design D1, D7, D8. Decisions: D1, D8, D9 (pcrecomp, with our
patches `patches/pcrecomp/`, kept local), D10 (53-bit `double` + libm),
D12 (relocated addresses as `BASE_<module> + offset`), D13 (Game HLE),
D14 (graphics that give up authenticity). The network waits for M7
(owner, 2026-10-25; rules.md #14).

## State (2026-11-07)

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

## This session (2026-11-09): the readable layer's first task (owner)

Owner's decisions (2026-11-09): the Game HLE cap is **80** (was 50); sr2-patcher's
code of the target counts in it like the game's; `src/hle/` is split by module and
subsystem, **one translation unit per module** (`<module>_hle.c` includes its
`<module>/*.c`); then the registry, its generator, the specs, the names.
Detail: study/log/2026-11-09.md.

Done:
- The cap raised to 80 (rules.md « Game HLE » and « Readable layer » 3, D13, D15,
  readable-layer.md, game_hle.h, the registry's header). 33 routines today:
  game_hle.h's lists hold 33 entries (exe 19, MGameGL 11, MGameD3D, MGInput, Title);
  the README said 32 and its « Which core » pass 31 (both miscounts).
- `src/hle/` split (src/hle/README.md « Files »): `exe/` (exe_shim.h, terrain, matrix,
  visibility, bg, crt, grid, objects, fade, sprites), `MGameGL/` (gl_shim.h, lighting,
  cull, lighting_defer, mesh, widescreen), `MGameD3D/draw.c`, `MGInput/pad.c`,
  `Title/bgrow.c`; each `<stem>_hle.c` keeps its table and includes them. Code moved,
  not changed: 45 objects (5 modules × Linux GAMEHLE=1, check, +WORK, +FAST, check+FAST,
  +FAST+WORK; Vita FAST, +PROF, +WORK) identical to the single-file build's, function
  by function and .rodata/.data/.bss (objdump), so no run was needed. The Makefiles'
  HLE objects now depend on `src/hle/<stem>/*`.
- The registry `analysis/hle/registry.toml` filled: 33 routines (30 the game's, 3
  sr2-patcher's), fields origin, file, spec, weight added; `[[outside]]` for D14's
  bg_63b030. Only measured values in check/weight/gain (rule 13); estimates (🔶) stay
  in the specs.
- `tools/hle/gen_registry.py` writes game_hle.h's `SR2_HLE_LIST(va)` per module and the
  README's routines and « Which core » tables (between markers), checks each module's
  hle_table against the registry; `--check` in CI (rules.md #27 updated). The new
  header gives the same objects: 3 lift files (exe, MGameGL, Title) and the 45 HLE
  objects identical function by function to the old header's.
- Specs: docs/game/hle/ (one page per subsystem, index with the checks over several
  routines): the README's long rows and check history moved there; the README keeps
  the files, the generated tables and the D14 sections.
- `hle_common.h` split into `hle_helpers.h` and `hle_dispatch.h` (it includes both): the
  45 HLE objects identical per function.
- The 33 routines named (owner validated the list; words in full, sr2-patcher's code
  `patcher_*`): `analysis/{exe,MGameGL,MGameD3D,MGInput,Title}/symbols.toml` (the four
  DLL files new), proof = the shim's check against its spec; the registry's `name`, the
  README table and the spec headings carry them. No tool reads symbols.toml: nothing
  generated changes.
- sr2-patcher's licence checked (MIT, v0.9.1): rewriting its routines is allowed, its
  notice must ship with a binary. THIRD_PARTY.md's row said « No code lifted yet »
  (stale since its code is part of the target); rewritten. The Vita's vpk now carries
  `licenses/pcrecomp.txt` and `licenses/sr2-patcher.txt` (only imgui's before, though
  THIRD_PARTY.md said pcrecomp's notice ships). Still not shipped there: the notices of
  math-neon (MIT), vitaGL/vitaShaRK (LGPL-3.0), SceShaccCgExt (GPL-3.0): the owner's call
  before any public vpk.
- Naming data from proof: docs/readable-layer.md §4a (by computation, by trace
  correlation, by intervention; second-hand is a lead).
- First structs (readable-layer §5 step 2): `analysis/exe/structs.toml` (ground_vertex,
  ground_triangle, ground_node, affine_matrix; every field proved by computation from
  the checked terrain/matrix shims), `exe` data symbol `current_matrix` (0x54de20);
  `tools/structs/gen_types.py` → `src/game/types.h` (offsetof/sizeof asserts), unit
  test `types` (ctest 5/5), `--check` in CI. With it check_paths.py passes again (0
  missing paths).
- The check's per-routine counters raised to 80 (were 32: a module past 32 routines
  would alias). Check build of the day's src/hle (before the matrix kernel): probe,
  menus, arcade, SALU 0 differ but the known « ecx only » of 0x1000d440/db40
  (traces/hc9_*).
- Every reference to the owner's other recompilation project removed (owner), study/ included.
- Found: check_paths.py has failed CI since 152442c (paths the rules name before they
  exist: src/game/types.h, tools/structs/gen_types.py); 4 left, they come with step 5
  of TODO.md « NOW ».

## Where the last session ended (2026-11-07)

Done (each checked on Linux; details study/log/2026-11-07.md):
- champ10_1 run6 read (traces/vita_probe_2026-11-07): 19.50 → 18.35 ms, the freeze fix
  holds on the console (course 1 24.9 → 19.7 ms); the heavy frames ranked and whether
  each can move to core 1 or 2 (study/vita-optimisation.md « champ10_1 run6 »).
- `freeze_kb` 8 MB by default (the store was full from step ~10 800, 146 meshes refused).
- MGameGL 0x1000d440's lit branches as Game HLE (same slot): check champ10_1 3.75 M
  calls, differences ecx alone (the check report's new `ecx only` count); GAMEHLE=1
  champ10_1, arcade, SALU, probe, menus traces and shots identical, gate 1.
- TODO.md, study/vita-optimisation.md (an « early » file for the old plans), this file
  (its 2026-11-01..07 narrative moved to study/findings.md), study/wip.md,
  platform/vita/README.md (the two apps' commands, the work counters) and
  src/hle/README.md (the hot probe with the HLE, the check's `ecx only`) cleaned (owner).
- Corrected: the run6 claim that the sampler charges the last lifted function entered
  was wrong (calls restore g_cur_func); 0x10005dd0's sampler share is open ❓.

On the card (sha256 checked, built from 2c365ce): ux0:/sr2.vpk ab5c9fe5… (release,
fast) and ux0:/sr2_diag.vpk 3785a10d… (fast, light prof probe, bench + work counters);
the bench is `champ10_1`.

**Next (2026-11-09):** TODO.md « NOW — the readable layer »; then « NEXT SESSION »: the owner's champ10_1 run7 against run6
(`vita_bench.py diff champ_run6 run7`, `work run7`), then a hot-probe bench, then the
heavy frames (course 2's sprite pass first).

## What not to re-propose

- **The patcher's return addresses from the patched bytes alone** (2026-11-02):
  its code also returns by `lea r, [ebx + rva]; jmp r` from code reached through
  pointers, with no patched byte near the target (Options → Device Settings crashed).
  patch_sites.py's base_relative() sweeps for those; a screen no scenario visits can
  still hide one of another form: read the fallback-miss lines of a log first.
- **One scenario per ADV demo for gate 3** (2026-11-02): `attract` covers all 12 files,
  in the order the game plays them, against one baseline (docs/game/replays.md).

- **vitaGL's `INDICES_DRAW_SPEEDHACK`, `DRAW_SPEEDHACK`, `READBACKS_SPEEDHACK`** (2026-11-03):
  the first two hand the GPU our command list's malloc'd vertices and indices, reused
  next frame; the third reads a Lock before the scene is drawn.
- **`pthread_cond` between the game and the render thread on the Vita** (2026-11-02):
  wake-ups get lost (VitaSDK's pthread-embedded, cause unknown).
- **Gate 1 as the proof of a drop test** (2026-11-02). It stays met when the
  particle update is dropped and the RNG diverges at step 2053: compare the trace.
- **Guest memory addressed directly on the Vita** (owner's question, 2026-11-02): the
  kernel places an app's memory, so the guest cannot have its own addresses; and the
  ARM code reads `g_mem_base` once per function and folds it into `[base, index]`
  addressing (`arm_static.py`, `0x478390`): at most a register to win.
- **Comparing Vita builds by frame rate in a hand-played race** (2026-11-02): other
  steps every time, and the catch-up bends the figure; the bench (`--bench`) instead.
- **Ranking the Vita's work from the PC's profile** (2026-11-02): `0x478390` is 0.3 %
  on the PC, 28.75 % on the console. Under llvmpipe the present is 64 % of the samples.
- **A drop test on SALU alone** (2026-11-02): one car. `0x47bed0` passes there and
  diverges on `arcade` at step 1483.
- **Moving `0x478390` to another core**: every caller reads its answer. Rewrite it.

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
- A readable decompilation **of the whole game, or replacing the lifted code**
  (not the goal). Reversed in part on 2026-11-07 (owner): a readable layer of
  kernels beside the lifted code, for the hot and the multi-core routines
  (D15, docs/readable-layer.md). What stays out: readable code for cold code,
  and any kernel not checked against its lifted function.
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

- **Vita speed, measured and dropped** (study/vita-optimisation.md « Where it stands »):
  an exact vertex cache for the draw's copy (no exact cache saves core 0 that copy; the
  inexact one too risky, owner); `buffers` 2 (nothing in lockstep); the link order of the
  hot functions and not drawing objects wholly in the fog (taken out, owner, 2026-11-05);
  vitaGL's core-1-only flags while the render wait is near 0; a folder thread or a
  made-ahead list for vitaGL's shader cache (slowed the start; vitaGL is not patched,
  owner).
- **`freeze_lit` without the ban of refilled sources** (2026-11-05): models and the
  crowd flickered on the console.
- **« The sampler charges the last lifted function entered »** (written 2026-11-07,
  wrong): calls put g_cur_func back at return (pcrecomp's RECOMP_CALL and RECOMP_ICALL,
  and every HLE routine's call). Why MGameD3D 0x10005dd0 shows 1.64 ms a frame in run6's
  sampler and 0.20 ms own in run3's hot probe is open ❓ (TODO.md « NEXT SESSION » 2).
- **bench.csv's `mesh_lit` before 2c365ce**: each lit mesh counted twice.
- **A routine removed for lack of a measured gain** (owner, 2026-11-06): only when it
  makes the game slower (rules.md « Game HLE »).
- **The render thread or TerminateThread as the release's crash cause** (2026-11-04):
  it was the guest window running out (thread stacks, a whole music track in one buffer).
