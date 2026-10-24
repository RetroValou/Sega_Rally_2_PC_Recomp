# Project rules — SEGA Rally Championship 2 (PC) static recompilation

These rules are binding for everyone who works in this repository, human or AI
agent. They are the single rule file: `CLAUDE.md` or `AGENTS.md`, if present,
only point here. They exist because breaking them costs a polluted history, a
legal problem, or hours re-deriving something already established.

---

## Working as an agent

1. **Start of every session:** read this file, `HANDOFF.md` (including its
   "what not to re-propose" section) and the section of `docs/design.md` that
   covers the task. Say which section a decision rests on.
2. **A rule in the way is a reason to stop and ask,** not to work around it.
   The legal rules (8 to 11) are never traded against speed.
3. **Never modify the owner's installation** (the game folder, the disc
   images, the Proton prefix). Work on copies under `input/` and `generated/`.
   No destructive command (`rm -rf` outside build and generated folders,
   `git reset --hard`, force push, deleting traces or baselines) without an
   explicit request.
4. **Game bytes stay in ignored folders.** Disassembly, pseudo-C, hex dumps and
   traces live in `generated/`, `traces/`, `dumps/`. The agent never writes
   them to a tracked file, a commit message or an issue.

## Git

5. **Commit messages are short and plain.** Subject under ~70 characters. A few
   lines of body: what changed, the measurement that justifies it, anything
   that would bite the next person. No ALL-CAPS headers, no dramatic build-up.
   Tables of numbers are welcome; it is the prose around them to cut.
6. **Vendored git repositories are git-ignored.** `extern/`, `third_party/`,
   `vendor/` — SDL3, Unicorn, Ghidra, `sr2-patcher` and anything else from
   upstream. They have their own history and licences; they are fetched and
   pinned (`scripts/fetch_deps.sh`), never committed into this tree. When one
   is cloned, add it to `git.ignoredRepositories` in `.vscode/settings.json`
   in the same change, or VS Code's Source Control silently switches
   repository and a commit lands in the wrong place.
7. **Build and run output is git-ignored:** `build/<platform>/`, `generated/`,
   `extracted/`, `traces/`, `dumps/`, CMake/Ninja state, object files, the Wine
   prefix, Ghidra projects.

## Legal — the repository contains only our own code

8. **No Sega code or assets, ever.** No exe, DLL, `BINDATA` file, cabinet,
   music track or disc image; no recompiled C++, extracted texture, sample or
   model; nothing derived from those bytes. Replays (`.SR2`, `.REP`) and
   `SR2_SAVE.DAT` carry game settings and are treated the same way. The user
   supplies their own installation; the importer checks it against
   `manifest/` (sizes and MD5) and refuses anything else. This is the rule
   that keeps the project distributable.
9. **Analysis evidence is committed; game-derived output is not.** Addresses,
   sizes, function and class names, jump-table and vtable targets, hashes,
   run logs and the contents of `analysis/` are our own work and are
   committed. Pseudo-C, Ghidra projects, full disassemblies, raw traces and
   screenshots of the original contain or reproduce game data and are not —
   tests refer to them by hash.
10. **Never use leaked source.** No leaked Sega or Musashi source, SDK or
    internal documentation — not read, not consulted, not used to check an
    answer. If a search result or repository turns out to contain it, close it
    and say so. Everything here comes from our own analysis of legally owned
    binaries, public documentation, and the MIT-licensed `sr2-patcher` notes.
11. **Every third-party component is recorded** in `THIRD_PARTY.md` with its
    upstream URL, commit, licence and what was changed. "Copied from the
    patcher" is not a record; a commit hash is. **Check licence compatibility
    before lifting code, not after.** Only code under a licence compatible with
    `LICENSE` (MIT, BSD, zlib, public domain) may be lifted, its notice kept.
    GPL code is read for reference only, never copied. GPL tools (Unicorn is
    GPLv2) are allowed as development-time tools under `tools/` and `tests/`,
    never linked into or shipped with the runtime.

## The design document governs

12. **`docs/design.md` is binding, and it is checked before work, not after.**

    Order of authority when sources disagree:

    1. **The original unpatched binaries win** — the `*.bak` files of the
       target build, European Pentium III exe, MD5
       `51b3da97c3c73611d3516b65bb684cb5`. What the bytes do is the ground
       truth. The patched files in the owner's game folder are not.
    2. **The original running under the qualified Wine oracle wins over any
       reading of it** — Ghidra output, notes, a theory. It is the behavioural
       reference and the regression baseline (rules 17 to 26).
    3. **The `sr2-patcher` documentation is second-hand.** Its addresses and
       structures were checked by its author on a running game, not by us
       against the bytes. They are leads, not facts, until confirmed on the
       `*.bak` files (rule 13).
    4. **The document wins over convenience.** Do not quietly pick an easier
       design that contradicts it.
    5. **If work contradicts the document, the document is updated in the same
       change** — what was believed, what is now known, and how it was
       established. A finding that lives only in a commit message is lost.

    Where Wine and real Windows differ (the x87 precision flag, for one), the
    finding is logged in `docs/issues.md`.

13. **Facts carry their proof.** Study notes mark each claim: ✅ verified (code
    read, measurement or test), 🔶 deduced but unproven, ❓ open. **Only ✅
    entries are promoted from `study/` to `analysis/`, and each cites its proof
    in a comment** (trace, xref, test, build and module it was checked on).
    Machine-readable data is split per PE module; DLLs have their own bases and
    their own addresses. Ghidra's `FUN_xxxxxxxx` names are labels, not
    knowledge. Static analysis always runs on the `*.bak` originals.
14. **The milestone order is not optional.**
    M0 tooling and oracle → M1 prototype (one recompiled function substituted
    into the running original, replay stays in sync) → M2 lifter parity →
    M3 boot (title and menus on PC) → M4 race (replays match) →
    M5 PC playable (all screens, inputs, sound, regression builds) →
    M6 consoles (Switch, then Vita). Within M3 to M5 the order of work is: file
    loader, system-API layer, exe, screen DLLs shortest first, race code last.
    A milestone is met at its exit criterion, not when the work feels finished.
    **No subsystem is done until the replay gates (rule 25) pass.**

## Every commit updates the record

15. **`HANDOFF.md` is updated on every commit**, in the same commit as the work
    it describes: current state, what is complete, what is next in order, and
    every finding from the session — **including the ones that turned out
    wrong, and why.** Recorded failure modes are worth more than a clean
    narrative; keep a "what not to re-propose" section current. Session detail
    goes in `study/log/`, one file per session.

## Reference locations are read-only

16. **The owner's game folder, the disc images and the Proton prefix are
    read-only from this project.** Read from them, copy from them, never write
    to them, never run a tool inside them. The pinned clones in `extern/`
    (including `sr2-patcher`) are read-only too; changes to a dependency go in
    `patches/` as a patch file. When the owner's installation looks
    inconsistent with the manifest, report it; do not repair it.

## Standing engineering rules

- **Generated code is a build artefact, never hand-edited.** If it is wrong,
  fix `analysis/` or the lifter.
- **Platform seam = system APIs.** All x86 code is recompiled, Musashi DLLs
  included; only the ~90 DirectX 6 methods and the Win32 functions actually
  used are reimplemented natively (`src/win32/`, `src/dx6/`). The Musashi COM
  interfaces are not reimplemented. Changing this changes the design document
  first.
- **`src/` contains no platform call** (no SDL, libnx, real Windows API). It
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
- **Floating point:** the game stores only `float`; differences come from x87
  intermediates and a handful of transcendental instructions. The lifter has
  two selectable modes — `float` (24-bit, what Windows gives with
  `DDSCL_FPUSETUP`) and `double` rounded at every store (53-bit, what Wine
  gives). **Parity runs use the mode that matches the oracle's.** No
  `-ffast-math`, `-ffp-contract=off` everywhere, flush-to-zero checked on ARM,
  `sin`/`cos`/`atan2` computed in `double` then rounded to `float`.
- **The random generator is part of the state.** One linear congruential
  generator, state at `0x4cdc20`, never reseeded. Every state trace includes
  it. Nothing in the port calls a host RNG on a game-logic path.
- **Fixed-step simulation.** The logic runs at the game's own 60 Hz step with
  an accumulator; no spin on the performance counter is reproduced. The
  original's catch-up behaviour (extra steps without drawing) is reproduced as
  documented.
- **Enhancements are off by default and may change game logic when on.**
  Widescreen, higher resolution or fixes can touch culling or timing. With
  every enhancement off the build is the game as the oracle runs it, and all
  parity and regression checks run that way. 2D lives in a logical 640x480
  space scaled by the backend. Bugs of the original (see `docs/issues.md`) are
  reproduced until parity is reached; fixes are toggles afterwards.
- **One rendering semantics.** The fixed-function Direct3D 6 behaviour is
  implemented once in `src/dx6/` and emits neutral commands; platforms do not
  fork it.
- **External tools live in `extern/`, installed by `setup.py`.** Python tooling
  uses uv: the virtual environment is `extern/venv`, created with `uv venv` and
  filled with `uv pip install`; no global `pip`, no system site-packages. The
  only prerequisites are Python 3 and uv.
- **Ghidra output is for humans.** Names, vtables and jump-table targets go
  into `analysis/`; decompiled pseudo-C is never compiled in and never
  committed.
- **Sweep test parameters well past the value you believe**, or the test
  confirms the setting instead of testing it.

## Tests and the oracle — Linux, through Wine

Development is Linux-only. No step may require Windows.

| Level | Where | Needs the game | In CI |
|---|---|---|---|
| Unit (runtime, win32, dx6) | `tests/unit` | no | yes |
| Lifter, instruction by instruction | `tests/lifter` | no | yes |
| Original function under Unicorn vs recompiled | `tests/emu` | yes | no |
| Full scenario, original under Wine vs recompiled | `tests/oracle` | yes | no |
| Other builds (US, Australian, DigiCube) | `tests/regression-builds` | yes | no |

17. **The oracle is the original eu-p3 game under Wine, headless**, started by
    `scripts/run_original.sh`: Xvfb at 640x480x24, `LIBGL_ALWAYS_SOFTWARE=1`,
    a dedicated disposable prefix (`$HOME/.wine-sr2`). The recompiled build runs
    the same scenario with the same comparison; only the launched binary
    changes.
18. **The oracle install is generated, never hand-built.**
    `scripts/make_oracle_install.sh` copies `input/eu/` to
    `generated/oracle/` and applies the pinned `sr2-patcher` (0.9.1) with the
    patch list in `manifest/oracle-patches.toml`. Allowed: patches needed to run
    on a modern system (COM manifest, disc check, registry, music, surface and
    crash fixes) and diagnostics. **Forbidden: any patch that can change the
    simulation, and every enhancement** (widescreen, resolution). Each patch is
    listed with its reason.
19. **Versions are pinned and recorded:** Wine (or Proton) version, Mesa, the
    patcher version and the patch list are stored in the metadata of every
    baseline. Changing any of them means re-qualifying the oracle (rule 20)
    and regenerating baselines.
20. **The oracle is qualified before it is trusted.** The original, run three
    times on the same scenario, produces identical trace hashes; and for
    `SALU.SR2` the 3 lap times and 24 split times measured under the oracle
    equal the values in the file's header. If either fails, the oracle is
    wrong, not the recompile.
21. **Scenario time is the game's frame number, never `sleep`.** The game
    runs free at 60 Hz without waiting for vblank under Wine. Inputs, menu
    navigation and trace points are driven by a proxy `dinput.dll` placed in
    `MUSASHI\` (COM loads those DLLs with their own folder as search path),
    started with `WINEDLLOVERRIDES="dinput=n,b"`. It is built from source with
    mingw-w64 (i686) by `setup.sh`; only the source is committed. `xdotool` is
    a fallback for coarse steps such as the first menus.
22. **Wine logging is targeted.** `WINEDEBUG=-all` by default; add channels
    (`+ddraw`, `+d3d`, `+dsound`, `+dinput`) for a time window only. `+relay`
    is enormous.
23. **Compare by value, not by eye.** State traces (car state, RNG) are
    compared exactly. Frames are compared by hash, or by image difference with
    a stated tolerance (`compare -metric RMSE`). Captures and traces are never
    committed; hashes go in `tests/oracle/expected/`.
24. **A divergence is a bug in the lifter or in `analysis/` until the oracle's
    determinism has been re-checked** (rule 20). Report the first diverging
    frame, not the last.
25. **Replay gates, in this order:**
    1. `SALU.SR2` (Muddy SS1, car 28, 3 laps, 10 335 frames, recorded under
       Proton at 53-bit): all 24 times equal the header, exactly.
    2. State trace of `SALU.SR2` equal to the oracle's, frame for frame.
    3. The 31 `.REP` demos (19 in `BINDATA/CAR`, 12 in `BINDATA/ADV`): each
       completes, and its state trace equals the oracle's baseline for that
       same demo. They were recorded at 24-bit; bit-identity with their
       original run is not claimed.
    A replay only counts as an oracle for the build and CPU path it was
    recorded on. The three CPU builds (x87, SSE, 3DNow!) do not share physics;
    only the Pentium III build is targeted.
26. **Regression builds** (US, Australian, DigiCube) reuse the same scenarios
    for startup and menus. Their addresses derive from the mapping table in
    `study/reference/`; none is trusted before it is checked on that build's
    own bytes.
27. **CI runs unit and lifter tests only.** Oracle, emulation and regression
    suites need the game and stay local.

## Working practice

- **Measure before theorising.** Get a measurement that can refute the leading
  theory before changing code. A theory that fits the symptom perfectly is
  still a theory.
- **Every "fixed" claim is verified** against the oracle, a replay or a unit
  test — or it is stated as untested.
- **Report numbers with units, scale and cost.** "<n> replays, <t> each under
  Wine on this PC", not "<n> runs". A bare count oversells the result.
- **Open questions go in `study/questions.md`,** not into a confident
  sentence elsewhere.
