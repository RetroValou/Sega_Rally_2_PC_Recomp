# Project rules — SEGA Rally Championship 2 (PC) static recompilation

These rules are binding for everyone who works in this repository, human or AI
agent. They are the single rule file: `CLAUDE.md` or `AGENTS.md`, if present,
only point here. They exist because breaking them costs a polluted history, a
legal problem, or hours re-deriving something already established.

The goal, the decisions and the directory tree are in `docs/design.md`;
what is known about the game, with its proof, is in `docs/game/`.

## The goal, in three lines

- **The target is the patched game**: the European Pentium III build as
  patched by sr2-patcher 0.9.1 with exactly the patches of
  `manifest/raw-comparison.toml` — the files of `games/Raw_Comparison/`.
  That is what is recompiled, and what the oracle runs.
- **Same behaviour, not same bytes.** Success is the recompiled game
  behaving like the patched game under Wine (traces, times, pictures).
  Reproducing the unpatched original byte for byte is not a goal.
- **Static recompilation for portability; the generated C is never cleaned
  up for reading.** It exists to be compiled and run on other platforms.
  Since 2026-11-07 (owner) a second, hand-written layer sits beside it, the
  **readable layer** (« Readable layer » below, D15): our own typed C for the
  routines that matter for speed and for the PS Vita's cores, checked
  against the lifted code. It replaces nothing: the lifted code stays the
  reference and the fallback.

---

## Working as an agent

1. **Start of every session:** read this file, `HANDOFF.md` (including its
   "what not to re-propose" section), `TODO.md` (what remains),
   `study/wip.md` (tasks started and not finished), `docs/design.md`, and the page of
   `docs/game/` that covers the task. Say which section a decision rests on.
   For work on a routine of the readable layer, also `docs/readable-layer.md`
   and the routine's line in `analysis/hle/registry.toml`. For an optimisation
   on the PS Vita, also `platform/vita/docs/performance-facts.md`.
2. **A rule in the way is a reason to stop and ask,** not to work around it.
   The legal rules (8 to 11) are never traded against speed.
3. **Never modify the owner's material**: the disc images in `games/ISO/`,
   the owner's own game folder outside this repository, any Proton prefix.
   Work on what the scripts generate (`games/Raw_Comparison/`, `generated/`).
   No destructive command (`rm -rf` outside build and generated folders,
   `git reset --hard`, force push, deleting baselines) without an explicit
   request. **Traces** (`traces/`) may be deleted without asking only when
   they are absolutely no longer needed or obsolete (owner, 2026-10-25):
   no document, note, baseline, tool or open task cites or reads them, and
   they are superseded (a failed experiment whose cause is understood and
   written down, a run redone with a later hook or lift). Qualification
   runs and the runs a note cites as proof stay. Every deletion is listed
   in the session log (`study/log/`); when in doubt, keep it and ask.
4. **Game bytes stay in ignored folders.** Game files live in `games/`;
   disassembly, pseudo-C, hex dumps, memory dumps, screenshots and traces live
   in `generated/`, `traces/`, `dumps/`. The agent never writes them to a
   tracked file, a commit message or an issue. Code that must act on game
   bytes reads them at run time (the test hook reads the byte it displaces;
   it does not carry it).

## Git

5. **Commit messages are short and plain.** Subject under ~70 characters. A few
   lines of body: what changed, the measurement that justifies it, anything
   that would bite the next person. No ALL-CAPS headers, no dramatic build-up.
   Tables of numbers are welcome; it is the prose around them to cut.
6. **Vendored and downloaded tools are git-ignored.** `extern/` holds SDL3,
   Ghidra, the JDK, Wine and its prefix, the Python venv, `sr2-patcher` and
   anything else from upstream. They have their own history and licences; they
   are fetched and pinned by `scripts/setup.py` (the PS Vita's vitaGL and its
   libraries by `scripts/setup_vita.py`, owner 2026-11-02) (URL + SHA-256 in
   `manifest/deps.sha256`, or tag + commit), never committed into this tree.
   VS Code must not pick up a repository cloned there, or its Source
   Control silently switches repository and a commit lands in the wrong
   place: `.vscode/settings.json` scans sub-folders only and skips
   `extern/` (`git.autoRepositoryDetection`, `git.repositoryScanIgnoredFolders`;
   setup.py keeps it so). No absolute or personal path in that file.
7. **Build and run output is git-ignored:** `games/` (except
   `games/ISO/.gitkeep`), `build/`, `generated/`, `extracted/`, `traces/`,
   `dumps/`, CMake/Ninja state, object files, `__pycache__/`, Ghidra projects.

## Legal — the repository contains only our own code

8. **No Sega code or assets, ever.** No exe, DLL, `BINDATA` file, cabinet,
   music track or disc image; no recompiled C, extracted texture, sample or
   model; nothing derived from those bytes. Replays (`.SR2`, `.REP`) and
   `SR2_SAVE.DAT` carry game settings and are treated the same way (they live
   in `games/Replays/`). The user supplies their own discs;
   `scripts/patch_game.py` checks the result against the expected hashes
   (`manifest/`) and refuses anything else. This is the rule that keeps the
   project distributable.
9. **Analysis evidence is committed; game-derived output is not.** Addresses,
   sizes, function and class names, jump-table and vtable targets, hashes,
   run logs and the contents of `analysis/` are our own work and are
   committed. Pseudo-C, Ghidra projects, full disassemblies, raw traces, memory
   dumps and screenshots of the original contain or reproduce game data and
   are not — tests refer to them by hash.
10. **Never use leaked source.** No leaked Sega or Musashi source, SDK or
    internal documentation — not read, not consulted, not used to check an
    answer. If a search result or repository turns out to contain it, close it
    and say so. Everything here comes from our own analysis of legally owned
    binaries, public documentation, and the MIT-licensed `sr2-patcher` notes.
11. **Every third-party component is recorded** in `THIRD_PARTY.md` with its
    upstream URL, version or commit, licence and what was changed. "Copied
    from the patcher" is not a record; a commit hash is. **Check licence
    compatibility before lifting code, not after.** Only code under a licence
    compatible with `LICENSE` (MIT, BSD, zlib, public domain) may be lifted,
    its notice kept. GPL/LGPL code is read for reference only, never copied.
    GPL/LGPL tools (Unicorn is GPLv2, Wine is LGPL) are allowed as
    development-time tools under `extern/`, `tools/` and `tests/`, never
    linked into or shipped with the runtime.
    **One exception, the PS Vita build (owner, 2026-10-31):** its binary
    links vitaGL and vitaShaRK (LGPL-3.0) and SceShaccCgExt (GPL-3.0), so
    that binary, when distributed, is under GPL-3.0 with its source (this
    repository) offered. Nothing of them is copied into this tree; the
    repository stays MIT and every other build keeps this rule.

## The design document governs

12. **`docs/design.md` is binding, and it is checked before work, not after.**

    Order of authority when sources disagree:

    1. **The patched binaries of `games/Raw_Comparison/` win** — the
       recompilation target (goal above). What their bytes do is the ground
       truth. The `*.bak` files beside them are the unpatched originals: they
       identify the source build (European Pentium III exe, MD5
       `51b3da97c3c73611d3516b65bb684cb5`) and show what a patch changed,
       nothing more.
    2. **The patched game running under the oracle wins over any reading of it**
       — Ghidra output, notes, a theory. It is the behavioural reference and
       the regression baseline (rules 17 to 26).
    3. **The `sr2-patcher` documentation and the notes in `study/reference/`
       are second-hand.** Their addresses and structures are leads, not facts,
       until confirmed on the binaries (rule 13). Several have already
       turned out wrong (`docs/game/sources.md`).
    4. **The document wins over convenience.** Do not quietly pick an easier
       design that contradicts it.
    5. **If work contradicts the document, the document is updated in the same
       change** — what was believed, what is now known, and how it was
       established. A finding that lives only in a commit message is lost.

    Where Wine and real Windows differ (the x87 precision flag, for one), the
    finding is logged in `docs/issues.md`.

13. **Facts carry their proof.** Notes mark each claim: ✅ verified (code
    read, measurement or test), 🔶 deduced or second-hand, ❓ open. A ✅ says
    how it was established (a check in `study/tools/verify_facts.py`, a
    trace, an xref, a test, and on which build and module). **Only ✅ entries
    are promoted to `analysis/`, and each cites its proof.** Machine-readable
    data is split per PE module; DLLs have their own bases and their own
    addresses. Ghidra's `FUN_xxxxxxxx` names are labels, not knowledge.
    Static analysis runs on the patched files, which are what is
    recompiled. A fact checked on a `*.bak` holds for the target only where
    the patcher left those bytes alone (`verify_facts.py --patched`).
14. **The milestone order is not optional.**
    M0 tooling and oracle → M0b tools and methods (docs/design.md §7: no
    recompilation work before the tools that measure it exist) → M1
    prototype (one recompiled function substituted into the running game
    under Wine, replay stays in sync) → M2 all the x86 code lifted, running
    under Wine against the oracle (M2a the exe, M2b the DLLs) → M3 boot (title and menus natively on Linux)
    → M4 race (replays match) → M5 Linux playable (all screens, inputs, sound) → M6 other platforms (not
    designed yet) → M7 network. Within M3 to M5 the order of work is: file loader,
    system-API layer, exe, screen DLLs shortest first, race code last.
    **The network is not worked on before M7** (owner, 2026-10-25): LAN and
    online play — `MUSASHI/MGNetWk.dll`, the exe's Winsock imports
    (`WSOCK32.dll`), the network and lobby screens — come after the port to
    other platforms. Until then no milestone's exit criterion includes them,
    no scenario or gate tests them, and the native system-API layer answers
    "no network". Their x86 code is not singled out: it is lifted with the
    module that holds it, untested.
    A milestone is met at its exit criterion, not when the work feels finished.
    **No subsystem is done until the replay gates (rule 25) pass.**
    **Re-plan of 2026-10-26 (owner):** M2b is closed without gate 3's CAR
    half; that and M2's other open items wait in `TODO.md` (« Later: M2's leftovers »)
    until after the **M3 spike** (2 weeks: the lifted code natively to the
    title screen, or a costed report of the blockers), which comes before
    the rest of M3 (`docs/design.md` §7). During the spike: no new analysis
    tool, no new rule, no network, no other platform, no polishing of the
    oracle or the hook.

## Every commit updates the record

15. **`HANDOFF.md` is updated on every commit**, in the same commit as the work
    it describes: current state, what is complete, what is next in order, and
    every finding from the session — **including the ones that turned out
    wrong, and why.** Recorded failure modes are worth more than a clean
    narrative; keep a "what not to re-propose" section current. Session detail
    goes in `study/log/`, one file per session.

## Reference locations are read-only

16. **`games/ISO/`, the owner's own game folder and any Proton prefix are
    read-only from this project.** Read from them, copy from them, never
    write to them, never run a tool inside them. The pinned clones in
    `extern/` (including `sr2-patcher`) are read-only too; changes to a
    dependency go in `patches/` as a patch file. `games/Raw_Comparison/` is
    generated: it is never edited by hand, only rebuilt by
    `scripts/patch_game.py`; test runs do not write it: each runs in a slot
    of `build/slots/` (links to its files, the mutable files copied from
    `.pristine/`, a copy of the Wine prefix). When the
    discs or the result look inconsistent with the manifest, report it; do
    not repair it.

## Standing engineering rules

- **Generated code is a build artefact, never hand-edited.** If it is wrong,
  fix `analysis/` or the lifter.
- **Platform seam = system APIs.** All x86 code is recompiled, Musashi DLLs
  included; only the ~90 DirectX 6 methods and the Win32 functions actually
  used are reimplemented natively (`src/win32/`, `src/dx6/`). The Musashi COM
  interfaces are not reimplemented. Changing this changes the design document
  first.
- **`src/` contains no platform call** (no SDL, no real Windows API). It
  talks to `src/hal/*` only; `platform/<name>/` implements `hal/`.
- **Generated code touches the machine only through the runtime memory bus
  and the system-API layer**, so the same output runs under the trace harness
  and in the shipping build.
- **Every indirect call goes through the original-address → function table.**
  Log every fallback hit (unknown address) with its address, and every
  unexpected fault. The gap is a list, not a mystery; hits feed the next
  recompile's seeds. Missing entry points (about 20 % of functions are not
  found automatically) are added to `analysis/` seeds, never patched in
  `generated/`.
- **Parity before optimisation.** Flag elision, register promotion and other
  speed work come after the unoptimised output matches the oracle, never
  before. Flags are computed only where they are read, once parity holds.
- **An optimisation that could change the game's accuracy goes behind
  `--fast-inaccuracy`** (owner, 2026-11-02), above all on the PS Vita
  (`scripts/build_vita.py --fast-inaccuracy`, `SR2_FAST_INACCURACY`). The normal
  build takes only what computes the same result by construction, checked by
  the tests and traces. Equal replays alone do not prove it: they show the
  tested paths, so moved or dropped game code and lower precision go behind the
  flag. When in doubt, it goes behind the flag.
  **A fast-inaccuracy build may change the random generator's draws (owner, 2026-11-30).** An
  optimisation behind the flag may make the shared generator (`0x4cdc20`) draw differently from the
  target (effects' own generator, an object culled before its draws, another order): the traces may
  part where it does. It is then checked otherwise: gate 1 (SALU's 24 times) met, the runs end at the
  same frame, the shots close (said how close), and the step where the traces part written down. The
  exact build and every parity check keep the target's draws.
- **Graphics that give up authenticity (owner, 2026-11-04).** An optimisation
  may change how the game looks, and may skip the target's own drawing code
  (the game's or the patcher's) to draw the same thing natively, when all of
  these hold: it touches only the picture (never game state: traces stay
  equal, but for the random generator's draws, allowed above), the picture stays very close to the target's (said how close, and
  how it was checked), it brings a real, measured gain, and it is compiled
  only into `--fast-inaccuracy` builds. Exact builds and every parity check
  keep the target's code. Such a path is not a « Game HLE » routine (it does
  not leave memory as the lifted code would) and does not count among its 500.
- **Game HLE (owner, 2026-11-03; the limit raised from 20 to 30, then to 50, by
  the owner, 2026-11-05, then to 80, owner, 2026-11-09, then to 100, owner, 2026-11-14, then to 150 and the same day to 200, owner, 2026-11-16, then to 500, owner, 2026-11-20; sr2-patcher's code in
  the target counts like the game's, owner, 2026-11-09).** At most **500** very
  hot routines of the target's x86 code may run as C written from our own
  analysis of what they compute, in `src/hle/` (the forced header `game_hle.h` lists their entries; the list,
  what each computes and its proofs: `src/hle/README.md`). They are compiled
  only into fast-inaccuracy builds (`SR2_GAME_HLE`: the Vita's `FAST=1`,
  Linux's `GAMEHLE=1`); exact builds and every parity check run the lifted
  code. No instruction or listing of the game is copied into them; addresses
  and offsets are fine, as everywhere. Each leaves registers, flags, the
  memory it writes and the x87 window as its lifted code does, may decline
  (the lifted code runs), is checked call by call against its lifted code
  (`GAMEHLE=check`: no difference over `arcade` and `SALU`) before it ships,
  and is measured (on the Vita, or the PC pinned to one core when the Vita
  cannot separate it): it stays even when its gain is small or within the
  noise, and is removed only when it makes the game slower (owner,
  2026-11-06; until then a routine without a measured gain was removed).
  It is an exception to « Platform seam » above, for speed only.
- **Frame gate in C (owner, 2026-11-13).** The frame gate exe 0x4287f0, the game's pacing
  and catch-up, is rewritten in C (`src/hle/exe/gate.c`, spec docs/game/hle/exe/gate.md) behind
  its own build flag `SR2_GATE` (`GATE=1`, on by default in every build; `GATE=0` leaves it
  lifted). It is not a Game HLE routine and does not count among the 500. With the game's pacing
  it leaves the machine as the lifted code does, and every lockstep run (traces, gates,
  baselines) uses that pacing. In real time it adds a smooth pacing (options `catchup=2`, the
  default where the gate is in C and the build is `--corrected`, « Enhancements » below): the frames' ends kept on the 60 Hz line, a lateness under one
  step carried and repaid, so a frame a little late no longer costs a picture. Like the game's
  own catch-up in real time, it changes which steps are drawn, never the car physics.
- **Game HLE off core 0 (owner, 2026-11-06).** Every Game HLE routine, new or
  already written, is examined for moving its work off the game's thread
  (core 0 on the PS Vita): to the render thread (core 1) first, for
  graphics work, else to a thread on core 2. It may move only when the game
  does not wait for it: it returns nothing its caller reads, or a fixed
  value, and the registers, flags and memory core 0 reads after it can be
  left without the moved work (what that work writes is read only by the
  draw on the render thread, or by a reader that first waits for it).
  Core 0 then keeps the fixed part and a snapshot of the work's inputs,
  taken before the game can change them; the moved part computes the same
  bits, checked as the routine itself is (traces and shots equal with it
  on, `defer_light` is the model). The lifted code and the guest machine
  (registers, memory bus, x87 window) stay on core 0: work that calls back
  into lifted code cannot move. Each routine's core and the reason:
  `src/hle/README.md` « Which core ».
- **Readable layer (owner, 2026-11-07; D15, `docs/readable-layer.md`).** A Game
  HLE routine is split in two. The **kernel** (`src/game/`) is readable C on
  typed structs (`src/game/types.h`): named arguments, named fields, no guest
  register, flag, stack slot or x87 state, no `MEM32`. It computes what the
  routine computes and nothing else. The **shim** (`src/hle/`, what exists
  today) keeps the contract of « Game HLE » above (registers, flags, frame
  slots, x87 window as the lifted code leaves them) and calls the kernel.
  Rules of the layer:
  1. **Names and types first.** A kernel is written only over structs and
     names promoted to `analysis/` (`structs.toml`, `symbols.toml`, rule 13:
     ✅ with proof). `types.h` is generated from them
     (`tools/structs/gen_types.py`, `offsetof` asserts); never hand-edited.
  2. **The shim is the contract, the kernel is the content.** A kernel counts
     as correct when its shim passes `GAMEHLE=check` (0 differ over `arcade`,
     `SALU` and, for championship code, `champ10_1`), then the traces and gate 1.
     Nothing else is a proof. A kernel never replaces its lifted function in
     an exact build or a parity check.
  3. **The cap of 500 counts shims** (entry addresses in the registry). A
     kernel shared by several shims, or a helper inlined in a kernel, adds
     nothing. Moving a routine's logic into a kernel is not a new routine.
  4. **The registry is the list.** `analysis/hle/registry.toml` holds every
     routine: address, module, name, kernel, core and why, what it declines,
     check result with date and commit, measured gain. `game_hle.h`'s address
     lists and the table of `src/hle/README.md` are generated from it
     (`tools/hle/gen_registry.py`; CI fails when they differ). A routine not
     in the registry is not shipped.
  5. **Legal, unchanged and stricter in practice (rules 8 to 10).** A kernel
     is written from a written specification of what the routine computes
     (`docs/game/`, with ✅ proofs and the addresses read), never from
     Ghidra's pseudo-C or a listing pasted, paraphrased line by line or
     « cleaned up ». No table, string or constant array of the game is copied;
     data is read from the guest at run time. Ghidra output stays out of the
     tree. The number of readable kernels is not capped by rule 3, but each
     one widens what the repository reproduces of the game: **the owner
     decides knowingly how far it goes** (not a lawyer's opinion; ask one
     before any public release of `src/game/`).
  6. **Leaves first, one routine per commit.** Bottom-up: a kernel is written
     after those of the routines it calls. Each commit: spec in `docs/game/`,
     structs/names in `analysis/`, kernel, shim calling it, check result in
     the registry, `HANDOFF.md`.
  7. **Moving a kernel off core 0 needs three proofs, in this order**: (a) its
     read set and write set, measured over `arcade` with opponents and
     `SALU`, and where each is read afterwards; (b) no RNG draw (state
     `0x4cdc20`, `docs/game/runtime.md`) in it or in what it calls, unless
     the number and order of draws is proven independent of the data
     (`study/questions.md` #4 is open for the AI code); (c) the join point:
     the caller's first read of its output. The join waits on the sema
     (`options.txt` `sema`), never on `pthread_cond` (HANDOFF.md « What not
     to re-propose »). Core 0 keeps the shim and a snapshot of the inputs.
- **Floating point:** the game stores only `float`; differences come from x87
  intermediates, a handful of transcendental instructions and the SSE
  estimates. x87 code is `double` rounded at every store (53-bit, what Wine
  gives), never 24-bit. Two build modes (`docs/design.md` D10): **parity**
  (the reference CPU's estimates and libm, bit-exact, the gates apply) and
  **portable** (our own reproducible estimates and transcendentals,
  measured as "close").
  No `-ffast-math`, `-ffp-contract=off` everywhere, `sin`/`cos`/`atan2`
  computed in `double` then rounded to `float`.
- **The random generator is part of the state.** One linear congruential
  generator, state at `0x4cdc20`, never reseeded, shared by game logic and
  per-frame effects (particles). Every state trace includes it. Nothing in
  the port calls a host RNG on a game-logic path.
  (Fast-inaccuracy builds may change its draws: « --fast-inaccuracy » above.)
- **Fixed-step simulation, and pacing is state.** The logic runs at the
  game's own 60 Hz step. Because the original's state depends on which steps
  are drawn (`docs/game/runtime.md`), the recompiled main loop has a
  **lockstep test mode** (one step per drawn frame, no wall clock) that
  matches the oracle's; the catch-up behaviour of the original is reproduced
  as documented in normal mode.
- **Enhancements are off by default and may change game logic when on.**
  Widescreen, higher resolution or fixes can touch culling or timing. With
  every enhancement off the build is the game as the oracle runs it, and all
  parity and regression checks run that way. 2D lives in a logical 640x480
  space scaled by the backend. Bugs of the original (see `docs/issues.md`) are
  reproduced until parity is reached; fixes are toggles afterwards.
  **Corrections (owner, 2026-11-15): the fixes of the original's own bugs and
  shortcomings are grouped behind one build flag, `--corrected`
  (`SR2_CORRECTED`; Linux `CORRECTED=1`, `scripts/build_vita.py
  --corrected`), on by default**; `CORRECTED=0` (`--no-corrected`) is the
  original's behaviour. Each correction is listed in `docs/issues.md`
  « Corrections ». A correction that changes game state in lockstep makes
  the parity and regression checks run a `CORRECTED=0` build; one that acts
  only in real time (the pacing) or on the picture leaves them as they are.
- **One rendering semantics.** The fixed-function Direct3D 6 behaviour is
  implemented once in `src/dx6/` and emits neutral commands; platforms do not
  fork it.
- **External tools live in `extern/`, installed by `scripts/setup.py`** —
  Wine included: a pinned portable build, not the system's. Python tooling
  uses uv: the virtual environment is `extern/venv`, created with `uv venv`
  and filled with `uv pip install`; no global `pip`, no system site-packages.
  The only prerequisites are Python 3, uv, and the system packages setup.py
  lists (Xvfb, ImageMagick, ffmpeg, mingw-w64, compilers).
- **Ghidra output is for humans.** Names, vtables and jump-table targets go
  into `analysis/`; decompiled pseudo-C is never compiled in and never
  committed.
- **Sweep test parameters well past the value you believe**, or the test
  confirms the setting instead of testing it.

## Tests and the oracle — Linux, through Wine

Development is Linux-only. No step may require Windows.

| Level | Where | Needs the game | In CI |
|---|---|---|---|
| Unit (runtime, trace, win32, dx6) | `tests/unit` | no | yes |
| Lifter, instruction by instruction | `tests/lifter` | its bytes (and `extern/`) | not yet (#27) |
| Original function under Unicorn vs recompiled | `tests/emu` | yes | no |
| Full scenario, patched game under Wine vs recompiled | `tests/oracle` | yes | no |
| Other builds (US, Australian, DigiCube) | `tests/regression-builds` | yes | no |

17. **The oracle is the patched eu-p3 game (`games/Raw_Comparison/`, the
    recompilation target) under Wine, headless**, started by
    `tests/oracle/run.py`: the pinned Wine of `extern/wine/`, the disposable
    prefix `extern/wine-prefix/` (audio off, the host's game pads hidden), Xvfb at 640x480x24,
    `LIBGL_ALWAYS_SOFTWARE=1`. The recompiled build runs the same scenario
    with the same comparison (`--target recomp`); only the launched binary
    changes. How it works: `docs/testing/oracle.md`.
18. **The oracle install is generated, never hand-built.**
    `scripts/patch_game.py` installs the game from `games/ISO/` into
    `games/Raw_Comparison/`, rips the music, and applies the pinned
    `sr2-patcher` (0.9.1) as `manifest/raw-comparison.toml` says. **Since
    2026-11-01 (owner): every patch of the patcher's default set, its
    improvements included** (the gamepad: XInput and the pad menus;
    widescreen and resolutions; the fixes), **but the excluded ones, each
    with its reason** (the network until M7; what would bypass the test
    hook; what the headless oracle cannot show). No diagnostic patch: it
    would be recompiled with the target. The oracle runs the same patched
    files, so a comparison still holds. (Until 2026-10-31 the target took
    only the 18 patches needed to run under Wine.) **This list defines the recompilation target**
    (goal above): changing it changes what is recompiled, so it is a design
    change (`docs/design.md` D1), followed by a new `manifest/builds.toml`
    target hash and re-qualification (rule 20).
19. **Versions are pinned and recorded:** the Wine build, the patcher version
    and patch list (`games/Raw_Comparison/.pristine/build.json`), the hook,
    the exe and the scenario hashes are stored in every run's `run.json`.
    Changing any of them means re-qualifying the oracle (rule 20) and
    regenerating baselines.
20. **The oracle is qualified before it is trusted.** The patched game, run three
    times on the same scenario in lockstep, produces identical traces; and
    for `SALU.SR2` the 3 lap times and 24 sector times measured under the
    oracle equal the values in the file's header. If either fails, the oracle
    is wrong, not the recompile.
21. **Scenario time is the simulation step, never `sleep`.** A step is a call
    of `0x470fd0` made by the frame gate `0x4287f0` (nested calls from the
    race code are not steps). **Comparisons run in lockstep** (rule on pacing
    above): the hook gives the exe a virtual clock. Inputs, menu navigation,
    screenshots, dumps and trace points are driven by the test hook, a proxy
    `dinput.dll` placed in `MUSASHI\` (COM loads those DLLs with their own
    folder as search path), enabled with `WINEDLLOVERRIDES="dinput=n,b"`. It
    is built from `tests/oracle/hook/` with mingw-w64 (i686) by
    `scripts/patch_game.py` and `tests/oracle/run.py`; only the source is
    committed.
22. **Wine logging is targeted.** `WINEDEBUG=-all` by default; add channels
    (`+ddraw`, `+d3d`, `+dsound`, `+dinput`) for a scenario only
    (`run.py --winedebug`). `+relay` is enormous.
23. **Compare by value, not by eye.** State traces (car state, RNG) are
    compared exactly. Frames are compared by pixel hash, or by image
    difference with a stated tolerance (`compare -metric RMSE`). Captures and
    traces are never committed; hashes go in `tests/oracle/expected/`.
24. **A divergence is a bug in the lifter or in `analysis/` until the oracle's
    determinism has been re-checked** (rule 20). Report the first diverging
    step, not the last.
25. **Replay gates, in this order** (in the **parity** build, on the
    reference machine, bit-exact; the **portable** build is measured
    instead: "close", by `tests/oracle/replay_metrics.py`, `docs/design.md`
    D10):
    1. `SALU.SR2` (Muddy SS1, car 28, 3 laps, 10 335 frames, recorded under
       Proton at 53-bit): all 24 times equal the header, exactly
       (`tests/oracle/gate_salu.py`; the times are measured by the
       simulation, `docs/game/replays.md`).
    2. State trace of `SALU.SR2` equal to the oracle's, step for step.
    3. The 31 `.REP` demos (19 in `BINDATA/CAR`, 12 in `BINDATA/ADV`): each
       completes, and its state trace equals the oracle's baseline for that
       same demo. They were recorded at 24-bit; bit-identity with their
       original run is not claimed.
    A replay only counts as an oracle for the build and CPU path it was
    recorded on. The three CPU builds (x87, SSE, 3DNow!) do not share physics;
    only the Pentium III build is targeted.
26. **Regression builds** (US, Australian, DigiCube) reuse the same scenarios
    for startup and menus. Their addresses derive from the mapping table in
    `docs/game/address-map.md`; none is trusted before it is checked on that
    build's own bytes.
27. **CI runs what needs neither the game nor `extern/`**
    (`.github/workflows/ci.yml`): the unit tests (CMake + CTest), the
    check of the paths the docs name (`tests/docs/check_paths.py`) and the
    Game HLE registry's generated lists (`tools/hle/gen_registry.py --check`)
    and the readable layer's types (`tools/structs/gen_types.py --check`). The
    lifter tests join it when they run without the game and `extern/`
    (today they read the game's bytes and the pinned pcrecomp). Oracle,
    emulation and regression suites need the game and stay local.

## Working practice

- **Look before you measure.** Before working on a function or a subsystem
  (an experiment, an override, its first recompilation), look at it
  statically: the function that holds it, its callers and callees, its
  references (Ghidra, `study/ghidra/`), and write what was seen in the
  study notes. This tells which test to run and which sites matter. What
  Ghidra shows is a lead (rule 12): a conclusion needs a measurement under
  the oracle or a test. Whole-game tests (replays, qualification, gates)
  do not need this step.
- **Measure before theorising.** Get a measurement that can refute the leading
  theory before changing code. A theory that fits the symptom perfectly is
  still a theory.
- **Every "fixed" claim is verified** against the oracle, a replay or a unit
  test — or it is stated as untested.
- **Report numbers with units, scale and cost.** "<n> replays, <t> each under
  Wine on this PC", not "<n> runs". A bare count oversells the result.
- **Open questions go in `study/questions.md`,** not into a confident
  sentence elsewhere.

## Study and recompilation are separate

28. **The recompilation half must build and run without the study half.**
    Nothing in `tools/`, `src/`, `platform/` or `scripts/` imports, includes
    or reads a file under `study/` or `docs/`. When the work is done, the study
    half can be removed and the game still builds (`docs/design.md` §3).
29. **`analysis/` is the only bridge.** The lifter reads `analysis/` (plain
    data, per module, every entry with its proof) and nothing else of what
    the study produced.
30. **`src/trace/` is shared by both sides of the comparison** (the hook in
    the original and the recompiled build). A change to the scenario or trace
    format changes both, bumps `SR2T_VERSION`, and updates
    `docs/testing/trace-format.md`.
31. **`games/` holds the project's copies of the game, not copies for
    playing.** One reference copy, `games/Raw_Comparison/`, built from
    `games/ISO/`; no second patched copy.

## Testing the recompilation

32. **The test plan is `docs/testing/recomp-tests.md`, and it is followed.**
    Five levels: static checks, one instruction, one function, functions
    substituted into the game under Wine, the native build. A bug is caught
    at the lowest level that can see it; a new kind of bug found at a high
    level gets a test at the lowest level that would have caught it.
    Comparisons use values, never pointers. Changing the plan changes the
    document first.
33. **Before working on a function or a subsystem, go through
    `docs/testing/before-you-start.md`**: what it is, whether it is the
    target's code, whether and when it runs, what can make a comparison
    lie, what will count as a result, and where it is recorded.
