# Design — SEGA Rally Championship 2 (PC, 1999), static recompilation

This document is binding (rules.md #12). It is read **before** work, and
updated in the same change as any work that contradicts it. Facts about the
game live in [`docs/game/`](game/); this file holds the decisions.

Status marks, used in every document: ✅ verified (code read, measurement or
test, with its proof), 🔶 deduced but unproven, ❓ open.

---

## 1. Goal

Turn the x86 code of the European Pentium III build of *SEGA Rally
Championship 2* (PC, 1999), **as patched by sr2-patcher** (the files of
`games/Raw_Comparison/`), into portable C/C++ by **static recompilation**,
and run it **natively on Linux**. The result must **behave** like the
patched game, checked automatically against the patched game running under
Wine.

- **Behaviour, not bytes.** Matching the unpatched original byte for byte,
  or its code, is not a goal. The patches already solve running on modern
  systems; they are recompiled with the rest.
- **Portable output; readable only where it pays.** The generated C is addressed
  by original addresses and is a build artefact, never read or edited. The hot
  routines alone get readable C beside it (D15), checked against it.

- **Now:** Linux (x86-64). Development is Linux-only (rules.md).
- **Later, not designed for yet:** other systems (Windows, consoles). They
  stay possible because platform code is isolated (§5), but nothing is built
  for them until Linux works.

No Sega code or data is ever committed (rules.md #8–#11). The user supplies
their own discs; everything derived from them is generated locally.

## 2. Decisions

| # | Decision | Why | Status |
|---|---|---|---|
| D1 | Target: the European Pentium III build (original exe MD5 `51b3da97c3c73611d3516b65bb684cb5`) **as patched** by sr2-patcher 0.9.1 with the patches of `manifest/raw-comparison.toml`; target hashes in `manifest/builds.toml`. **2026-11-01 (owner): the patcher's improvements are in the target** (every default patch but the network's, dinput8 and borderless: the manifest gives each reason), so the recompiled game is the one people play: 11 modules patched (exe, AdvTelop, MGAudio, MGInput, MGSound, MGameD3D, MGameGL, Options, Record, ReplayGallery, Title) | best documented build; the patches already make it run on modern systems, and the oracle runs the same bytes, so recompiled and oracle code are identical by construction | decided 2026-10-24; ✅ hashes, `verify_facts.py --patched` |
| D2 | **Recompile all x86 code**: the exe, the screen DLLs **and the MUSASHI COM DLLs** | the Musashi interfaces are 150–300 Sega-specific methods to understand; the system APIs under them are few and documented | decided (rules.md, standing rules) |
| D3 | Reimplement natively only the **system APIs** actually used: ~90 DirectX 6 methods (`src/dx6/`) and the Win32 imports (since D9's decision of 2026-10-26: pcrecomp's win32hle, the few it lacks in `platform/common/shims.c`) | narrow, documented, measurable seam ([game/musashi.md](game/musashi.md)) | ✅ measured on a Wine trace |
| D4 | The recompiler works on **addresses**, not names: `MEM32(0x4d6a3c)` | understanding is needed only where the port must intervene | decided |
| D5 | **The patched game under Wine is the oracle** (the same bytes as the recompiler's input, D1); replays and scripted scenarios are compared step by step | replays store inputs only; the simulation is fixed-step | ✅ deterministic in lockstep, §6 |
| D6 | **Lockstep clock** for every comparison: one simulation step per drawn frame | the original's state depends on frame pacing (the RNG is shared with per-frame particles) | ✅ measured 2026-10-24, [game/runtime.md](game/runtime.md#frame-pacing-changes-the-state) |
| D7 | The only copy of the game is `games/Raw_Comparison/`, built from `games/ISO/` with the minimum of patches. It is both the oracle and the recompiler's input | the patches that make the game run on Wine; no enhancement. One copy means the oracle and the recompiled build start from the same bytes | ✅ `scripts/patch_game.py`, `manifest/raw-comparison.toml` |
| D8 | Patcher code is recompiled like game code. The `.sr2` section the patcher appends to the exe and the hooks of the allowed patches are part of the target; no diagnostic patch is (`frametrace` removed 2026-10-24: it patched the frame gate and added a clock read per frame, rules.md #18); the test hook (`MUSASHI/dinput.dll`) is not part of it | same bytes on both sides; nothing to re-implement by hand, and no useless code. The sr2-patcher code is MIT (rules.md #11) | decided 2026-10-24 |
| D9 | **The lifter: pcrecomp (MIT), with our local patches** (`patches/pcrecomp/`, `patches/modification_pc_recomp.md`). Whatever lifter is used, it is judged by docs/testing/recomp-tests.md, consumes `analysis/` (rule 29), and its output stays in `generated/`. Its MSVC-only hosts (`native32`, `runtime/hybrid`) are not used: our bridge (`tests/oracle/sub/`) runs the lift inside the game, our runtime will at M3. **M3 spike (owner, 2026-10-26, provisional):** the native host starts from pcrecomp's portable `runtime/win32hle` (a Win32 on libc/SDL2, PE loader, threads, COM; four commercial titles run on it), our changes as patches in `patches/pcrecomp/`; we write what it lacks (DirectDraw 4 / Direct3D 3, guest SEH and C++ exceptions, the D12 bases). **Decided after the spike (owner, 2026-10-26): win32hle stays** as the Win32 base (docs/m3-spike.md: all 156 exe imports answered, 2 local patches, traces equal the oracle); `src/dx6`, input and sound are ours, and win32hle's own SDL2 use is isolated (done 2026-10-26: its SDL2 files left out of the build, PCR-18) | M1 (2026-10-25): it lifts the whole exe (3 442 functions, ~45 s, 18/18 files compile); 14 functions substituted into the game under Wine (RNG, FP helpers, rotations, physics methods, AI) equal the oracle, 341 525 substituted calls on SALU with gate 1 met; its own suite 372/372; cost: 8 patches, 6 of them real flag / x87 bugs found by our level 1. Writing a lifter would cost weeks with no measured benefit | **decided 2026-10-25 by the owner** |
| D10 | **Floating point, two build modes** (owner, 2026-10-26). x87 code in both: `double` arithmetic with `float` stores (53-bit, round to nearest, as Wine runs the game); never 24-bit. **Parity mode**: the SSE estimates (`rcpss`, `rsqrtps`, `rsqrtss`) are the reference CPU's own, bit for bit (on x86 the lift runs the instruction: pcrecomp PCR-8, `RECOMP_SSE_ESTIMATE_HOST`), transcendentals from the reference machine's libm; it is bit-exact, and the replay gates (rules.md #25) are unchanged **on the reference machine** (Intel Core i7-1355U, 13th gen, family 6 model 186 stepping 3; glibc). **Portable mode**: estimates and transcendentals computed by code of ours, the same on every platform (reproducible, not the CPU's or the libm's); the criterion is **"close", measured** (`tests/oracle/replay_metrics.py`: first diverging step, position and speed gaps over time, replay completed or not, sector and lap time gaps against the header), not bit-exact. **Two risks to the bits, beyond the CPU:** the libm (glibc's `sin`/`cos`/`atan2`/`sqrt` rounding is not that of another libc or another glibc version; parity holds only with the reference libm) and the CPU's estimates (another vendor or generation gives other bits) | measured on SALU (docs/game/x87.md): C double + libm gives bit-identical state and times; the physics is chaotic (1 float ulp or 24-bit loses the replay), so a portable build cannot promise the bits; M1, 2026-10-25: exact `1/sqrtf` in `0x46b770` moves the cars from step 1854 of probe, with the CPU's instruction both equal the baselines | **decided 2026-10-24** (x87), **2026-10-25** (SSE estimates), **2026-10-26** (the two modes; M6 measures the gap instead of closing it) |
| D11 | **Rendering on standard OpenGL**: the subset common to OpenGL 2.1 and OpenGL ES 2.0, with Direct3D's fixed-function pipeline emulated by our own shaders (no GL fixed function); window and context by SDL3. **How (2026-10-31):** `src/dx6` does the Direct3D semantics once on the CPU (transforms, the viewport's clip volume, the pixel-centre offset, the fog distance, texel formats) and hands `src/hal` clip-space vertices and a draw state; the platform's one shader does what is per pixel (TEXTUREMAPBLEND, colour key, specular, fog). The game's vertices are pre-lit (FVF `0x1e2`) or pre-transformed (`0x1c4`): no lighting to emulate. Other platforms use a GL equivalent (vitaGL on PS Vita, Mesa on Switch); vitaGL is LGPL-3.0 and its shader compiler's extension GPL-3.0, linked into the Vita binary by the owner's exception to rules.md #11 (2026-10-31): that binary is GPL-3.0. Deterministic test pictures come from Mesa llvmpipe (software OpenGL), as for the oracle: no software renderer of ours. **Fog (owner, 2026-10-31): it reproduces the original game's look, not Wine's arithmetic.** Linear table fog on the eye-space depth (world x view's z), with the render states' start and end, as Direct3D defines table fog; wined3d's own expressions (its shader's fog coordinate and `(end - c) x 1/(end - start)`) are not copied for exactness, and a fogged picture is compared with a tolerance. Measured: wined3d's fog formulas changed nothing in probe's race (1 102 px either way). A capture of the PC game on period hardware decides the density if it ever disagrees (none found on the web: MobyGames 403, Sega Retro blocks robots) | owner's decision 2026-10-24; one back end covers Linux and the GL-equivalent consoles | **decided 2026-10-24** |

| D12 | **Module bases: the translator writes every relocated address as `BASE_<module> + offset`** (from the module's relocation table). In the native build each DLL gets its own fixed base chosen by us (no two overlap), so `BASE_<module>` is a constant the compiler folds and nothing is relocated at run time; under Wine (M2b, lifted code inside the original process) it is a variable the hook fills when the DLL is loaded. The exe has no relocations and stays at `0x400000` | the 31 DLLs all prefer `0x10000000` and Wine loads them elsewhere, at bases that depend on what is loaded (SegaLogo at `0x02d90000`, later `0x02df0000`, measured 2026-10-25); rebasing the files would change the target's bytes (D1, rules.md #18). One generated C serves both cases. Pointers into DLLs held in memory differ between the oracle and the native build: comparisons express them relative to their module | **decided 2026-10-25** (owner); needs a pcrecomp patch (its `reloc` hook only moves addresses at lift time). **Limit (2026-10-26):** the guest's memory sits at its original fixed addresses (the exe at `0x400000`, data and heap below 2 GB, our DLL bases); a platform whose process cannot reserve those addresses — a constrained 32-bit address space, as on PS Vita or Switch — cannot run this memory model as is (it would need every guest address translated at run time). **Guest window (2026-10-31, pcrecomp PCR-20):** the lift already adds `g_mem_base` to every VA (`ADDR`), and the DLLs are placed "anywhere" by the host; so the guest's memory can be one block of the host's heap (`RECOMP_GUEST_WINDOW`, 128 MB) with the DLLs packed from `0x01000000`. Measured: the game reserves 55.5 MB natively (SALU), and with the window on Linux probe and SALU equal their baselines (gate 1 met) |

| D13 | **Game HLE in the fast-inaccuracy builds** (owner, 2026-11-03; the limit raised from 20 to 30 by the owner, 2026-11-05: the race profile is flat, study/vita-optimisation.md; then to 50, same night: the 10-year championship's courses hold other hot code; then to 80, owner, 2026-11-09, sr2-patcher's code of the target counted as the game's; then to 100, owner, 2026-11-14; then to 150 and to 200 the same day, owner, 2026-11-16: the small methods each object calls, and the cars' draw; then to 500, owner, 2026-11-20: the lifted code left in Riviera's heavy views is spread thin): at most 500 hot routines of the target's x86 code run as C written from our analysis (`src/hle/`). A lifted function's entry hook (pcrecomp's `RECOMP_ENTER_EXTRA`, `src/hle/game_hle.h` forced into the exe's lift) hands the machine to the routine, which leaves registers, flags, the memory it writes and the x87 window as the lifted code does, or declines. Exact builds and the gates never use it (D10's parity build is untouched); each routine is checked call by call against its lifted code (`GAMEHLE=check`) and kept unless it makes the game slower (owner, 2026-11-06: a small gain is enough; rules.md « Game HLE »); its work goes to the render thread (core 1) or core 2 when the game does not wait for it (owner, 2026-11-06, rules.md « Game HLE off core 0 »). An exception to D2/D3 for speed only: the Vita's step and drawing are guest code (study/vita-optimisation.md) | the console runs the game's x87 code several times slower than the PC; a few routines hold most of the step (`0x478390` 28.75 % of a race, 2026-11-02) | **decided 2026-11-03** |
| D14 | **Graphics that give up authenticity, fast-inaccuracy builds only** (owner, 2026-11-04): the picture may differ slightly from the target's, and the target's drawing code (the game's or sr2-patcher's) may be skipped for a native path, when the change touches only the picture (traces equal), stays very close (said how close and how checked), has a measured gain, and is behind `--fast-inaccuracy` (rules.md « Graphics that give up authenticity »). First: the `.bg` pictures (src/hle/gfx_native.h, src/dx6/d3d.c `d3d_native_bg`): sr2-patcher's bgrow composed every frame on the CPU, stretched by a CPU Blt and uploaded whole; now one texture per picture and screen size, one quad. Then MGameGL's vertex lighting moved to the render thread (the same bits: shots 0 px) | sr2-patcher's paths assume a GPU doing Blt; our surfaces are guest memory, so its wide title was ~4 frames/s on the Vita | **decided 2026-11-04** |
| D15 | **The readable layer** (owner, 2026-11-07): beside the lifted code and the Game HLE shims (D13), our own typed, readable C — **kernels** in `src/game/` over structs generated from `analysis/*/structs.toml` — for the routines that decide speed and for the PS Vita's cores. A shim keeps D13's contract (registers, flags, frame slots, x87 window) and calls its kernel; the kernel has none of that. The kernel is correct when its shim passes `GAMEHLE=check` and the traces and gate 1; exact builds and parity checks keep the lifted code. The cap of 500 (D13) counts shims, listed in `analysis/hle/registry.toml`, from which `game_hle.h` and the README table are generated. Written from a specification of what the routine computes, never from pseudo-C (rules.md 8 to 10). Off-core-0 moves need the read/write-set, RNG and join proofs (rules.md « Readable layer » 7) | the shims are unreadable by construction (frame slots, x87 zeroing: `exe_hle.c`) and cannot be moved to another core as they are; typed kernels can be tested alone, read, and threaded when the proofs hold | **decided 2026-11-07** |
| D16 | **The Nintendo Switch port** (owner, 2026-12-06: « commence le port switch », on the branch `switch-port`): `platform/switch/`, built with devkitPro (devkitA64, libnx; a prerequisite installed by the user, as VitaSDK is for the Vita) into a homebrew `.nro`. The same layout as the Vita's host: the exe's lift and the 31 DLL lifts linked into one executable, win32hle with the guest in a 128 MB window of the heap (D12, PCR-20), `src/dx6` and `platform/gl`'s renderer; the render thread on core 1, the game's thread alone on core 0, every other thread on core 2 (an application has cores 0-2). **Renderer: Mesa** (devkitPro's `switch-mesa`, the nouveau driver on the Tegra X1), an OpenGL compatibility context through EGL, its entry points by glad: the same GLSL 1.20 shaders and client arrays as Linux (D11's « Mesa on Switch »), ES 2.0 if the compatibility context is refused. The picture at the console's resolution (owner, 2026-12-06), followed when docked or undocked: the game at 1280x720 (its size table and SR2.CFG set as the Vita's resolution.c does), the picture drawn at 1920x1080 docked and 1280x720 handheld (platform/gl's render size, the game's pixels scaled; the window remade at a change of mode). Was until the same day: the size chosen at start and kept. Controls: libnx's pad (handheld, Joy-Con, Pro Controller) as one XInput pad, the face buttons by position; sound: audout at 48 kHz, the game's 44.1 kHz resampled. Float mode portable (D10): AArch64 without contraction (`-ffp-contract=off`: GCC fuses into FMA by default there), FPCR IEEE. Licences: libnx (ISC), Mesa, libdrm_nouveau, glad (MIT): no exception to rules.md #11 is needed, unlike the Vita's. The game's files on the SD card (`sdmc:/switch/sr2/`), never in the `.nro` (rules.md #8); the `.nro` holds the lifted code: never distributed. Network: not before M7, as everywhere (wsock32 a stub, as on the Vita) | a 4×A57 at 1 GHz and a Maxwell GPU: several times the Vita's CPU and GPU, so the exact build may run at full speed; Mesa makes it the same renderer as Linux's | **decided 2026-12-06** (owner); the target is the fast build, as on the Vita (owner, the same day: « on vise aussi le rapide comme sur vita »): `FAST=1` and the Vita's start screen by default (the measuring apps `ENHANCED=1`), the distances at 300 % (owner, after the console's benches), the Game HLE's NEON paths compiled for AArch64 (its lanes follow the scalar FPCR there: `hle_neon_exact` is 1) |

Rejected or deferred:

- **Native reimplementation of the Musashi servers** (proposed in an earlier
  tree draft, `arborescence_en.md` §2): rejected by D2. It needs the
  semantics of every Musashi method; recompiling them needs only DirectX 6.
- **Recompiling the unpatched original** (`*.bak`): rejected by D1. It
  would mean re-implementing every Wine fix the patcher already makes, and
  the oracle would run different bytes from the recompiled build.
- **Manual decompilation of the whole game** (readable source): not the goal;
  6–12 months more and legally harder; out of scope (D15 covers only the hot
  routines).
- **Emulation** (Box86, Wine on ARM) as the product: not a recompilation;
  kept only as a test tool (Unicorn, `tests/emu/`).

## 3. Two halves: study and recompilation

The repository has two halves that must stay separable. When the work is
done, **the recompilation half alone builds and runs the game**; the study
half is how we get there.

```
 STUDY (to understand)                     RECOMPILATION (the product)
 ─────────────────────                     ───────────────────────────
 study/       notes, Ghidra scripts,       manifest/   what we expect from the discs
              analysis tools, reference    scripts/    setup, patch_game, (import,
 docs/game/   current knowledge of the                 recompile, build: to come)
              game, with proof marks       tools/      importer, lifter (x86 -> C)
                                           src/        runtime, win32, dx6, hal,
        │ promotion (proof required)                   game, app, trace
        ▼                                  platform/   linux/ (SDL3)
 analysis/    machine-readable facts  ───► read by tools/lifter
              per PE module                            ▼
                                           generated/  C/C++ output (ignored)
                                           build/      binaries (ignored)

 TESTS (both)   tests/oracle  patched game under Wine vs recompiled, same scenario
                tests/unit, tests/lifter, tests/emu
```

Rules of the separation (rules.md, "Study and recompilation"):

1. Nothing in `tools/`, `src/`, `platform/` or `scripts/` imports, includes
   or reads anything under `study/` or `docs/`.
2. The only bridge is `analysis/`: plain data (TOML/text), one folder per PE
   module, every entry with its proof (rules.md #13).
3. `study/` may read anything (it uses `analysis/` and `generated/`).
4. `tests/oracle/` serves both halves: it observes the patched game for the
   study and checks the recompiled build for the product. It shares one
   piece of code with the product: `src/trace/` (scenario + trace format),
   so both sides are measured by the same code.

## 4. Directory tree

Committed unless marked [ignored].

```
README.md               what the project is, quick start
rules.md                binding rules (git, legal, authority, oracle)
HANDOFF.md              state of the work, next steps, what not to re-propose
THIRD_PARTY.md          every dependency: URL, version/commit, licence, changes
CMakeLists.txt          root build (Linux)
.gitignore

docs/                   design and knowledge, committed
  design.md             this file (binding)
  game/                 what is known about the game, with proof marks
  testing/              how the oracle works, trace format, scenarios
  issues.md             bugs of the original, Wine vs Windows differences

study/                  ═══ STUDY (never consumed by the product) ═══
  reference/            the source notes this knowledge started from
  tools/                analysis scripts (PE, replays, vtables, facts check)
  ghidra/               Ghidra headless scripts (projects go to generated/)
  log/                  one file per session: what was established, how
  questions.md          open questions (❓)

analysis/               ═══ BRIDGE: proven, machine-readable ═══
  modules.toml          every PE module: base, relocations, role, MD5
  exe/ MainMode/ …      per module: symbols.toml, seeds.txt, vtables.txt, …

manifest/               expected inputs (hashes only, no game bytes)
  builds.toml           files and MD5 of the target build
  raw-comparison.toml   the patches allowed in games/Raw_Comparison, with reasons
  deps.sha256           pinned downloads (setup.py)

scripts/                one script = one step
  setup.py              installs everything into extern/ and builds the game copy
  download_patch.py     fetches sr2-patcher (pinned)
  patch_game.py         games/ISO -> games/Raw_Comparison

tools/                  ═══ RECOMPILATION PIPELINE ═══ (to be written)
  importer/             checks the game against manifest/, maps PE modules
  lifter/               x86 (x87, SSE) -> C; reads analysis/, writes generated/

src/                    ═══ RUNTIME, common to all platforms ═══
  trace/                scenario player + state trace (shared with the oracle hook)
  runtime/              guest memory, registers/flags, x87/SSE, indirect dispatch, module loader
  win32/                the Win32 functions actually imported
  dx6/                  DirectDraw 4 / Direct3D 3 / DirectInput / DirectSound, XInput (the patcher's), once, emitting neutral commands
  hal/                  interfaces a platform implements (video, audio, input, files, time, log)
  hle/                  the game's hot routines as C, fast-inaccuracy builds only (D13)
  game/                 native game-specific code: file loader, config, fixes as toggles; the readable kernels and `types.h` (D15)
  app/                  main loop (fixed 60 Hz, lockstep test mode)

platform/
  linux/                SDL3 + OpenGL implementation of src/hal
  vita/                 PS Vita: vitaGL (M6)
  switch/               Nintendo Switch: libnx, Mesa through EGL (M6, D16)
  gl/                   the OpenGL renderer the three share (D11)
  common/               what every native host shares (DLL lifts, harness, Win32 shims)

tests/
  oracle/               run.py, compare.py, scenarios/, hook/ (proxy dinput.dll), expected/
  unit/                 runtime, trace, win32, dx6 — no game needed (CI)
  lifter/               instruction-level tests (CI)
  emu/                  original functions under Unicorn vs recompiled (needs the game)
  regression-builds/    US, Australian, DigiCube builds, same scenarios (to come, rules.md #26)

patches/                changes to a pinned dependency, as patch files (rules.md #16): pcrecomp/

games/                  [ignored] ISO/ (the user's discs), Raw_Comparison/ (built),
                        Replays/ (replays used by scenarios)
extern/                 [ignored] Wine, wine-prefix, Ghidra, JDK, venv, SDL3, sr2-patcher
generated/  build/  traces/  dumps/  extracted/      [ignored]
```

## 5. Runtime layering (recompilation half)

```
generated/<module>/*.c ─┐
src/runtime/            ├──► libsr2 ──► + platform/linux (implements src/hal) ──► sr2
src/win32/  src/dx6/    │
src/game/   src/app/    │
src/trace/  ────────────┘
```

1. `src/` makes no platform call (no SDL, no real Windows API): it talks to
   `src/hal/` only.
2. Generated code touches the machine only through the runtime memory bus
   and the system-API layer, so the same output runs in the test harness
   and in the shipping build.
3. Every indirect call goes through the original-address → function table;
   unknown addresses are logged (they become seeds in `analysis/`).
4. 2D is drawn in a logical 640x480 space, scaled by the backend.
5. The main loop runs the game's own 60 Hz step with an accumulator. In
   **test mode** it runs in lockstep (one step per drawn frame, no wall
   clock), exactly like the oracle (§6).

## 6. Verification

The patched game runs headless under a pinned Wine, driven by a test hook; the
recompiled build runs the same scenario; both write the same trace format;
`tests/oracle/compare.py` reports the **first** diverging step.
Details: [testing/oracle.md](testing/oracle.md),
[testing/trace-format.md](testing/trace-format.md). The tests of the
recompiler and its output, from one instruction to the native build:
[testing/recomp-tests.md](testing/recomp-tests.md) (binding, rules.md #32).

- **Clock = simulation steps.** Step N is the N-th call of the scene-tree
  update `0x470fd0` **made by the frame gate** `0x4287f0`; nested calls by
  the race manager are not steps ✅. Every scenario command is keyed on it.
- **Lockstep** (D6): the hook gives the exe a virtual clock so the gate never
  catches up. Measured: three lockstep runs of the SALU replay are identical
  over its 12 110 steps (RNG, car state, events, screenshots), the oracle
  qualification of rules.md #20, `tests/oracle/expected/` ✅; with the wall clock at 1x
  and 4x the RNG diverges at step 2072 and the car object right after ✅.
- **Gates** (rules.md #25): SALU.SR2 lap and sector times equal its header;
  state traces equal the oracle's; the 31 `.REP` demos complete with equal
  traces.

## 7. Milestones (rules.md #14)

The state of each milestone (done, closed, started) is in
[HANDOFF.md](../HANDOFF.md) only.

| | Milestone | Exit criterion |
|---|---|---|
| M0 | Tooling and oracle | game built from ISO; it runs headless under Wine, deterministic, driven by scenarios; traces compared; SALU times = header |
| M0b | Tools and methods | what M1 needs: instruction conformance (level 1 against the real CPU), the function catalog with proofs and its level-0 checks, the progress report, the noise map, the oracle hardened (lock, stop, stall), the function card; the oracle re-qualified with the hook frozen. **Closed as "enough for M1"** (owner, 2026-10-25): the other tools moved to the milestone that needs them (TODO.md) |
| M1 | Prototype (~1 week) | one function lifted by pcrecomp runs inside the game under Wine (hook directive `substitute`): the RNG `0x46b5f0`, then the FP helpers (settles question #15, and measures whether the SSE estimates make the oracle depend on the CPU), the rotations; SALU and probe equal their baselines, with a checkpoint per step, early stop and automatic bisection. Decides D9 on a real run |
| M2a | Whole exe lifted, under Wine (2–4 weeks) | every function of the exe substituted inside the original process by the hook (the exe never moves, `0x400000`), rather than porting pcrecomp's `native32` host first; with the indirect-target and import censuses and the code-integrity check; probe, SALU and the demos equal the oracle |
| M2b | The DLLs lifted, under Wine (3–6 weeks) | D12 (relocated addresses as `BASE_<module> + offset`), screen DLLs shortest first, then the MUSASHI servers; same gates with all the x86 code lifted |
| M3 spike | Native host to the title screen (2 weeks, owner 2026-10-26) | a Linux executable runs the lifted code to the title screen: a minimal importer (modules at their fixed bases, D12, `mmap` `MAP_FIXED`), a minimal runtime (guest memory, address → function table, every fallback logged), `src/win32` (the measured imports and what is needed to go on, the rest logging stubs), `src/dx6` a facade drawing nothing; SEH, C++ exceptions, threads and COM listed with what each needs. **Exit:** the title screen natively with a trace compared to the oracle, **or** a written report of the blockers ranked by cost; either way this table gets a realistic M3 estimate |
| M3 | Boot (**closed 2026-11-01**, the owner's decision; estimated 5–8 weeks after the spike, docs/m3-spike.md) | the native host: win32hle hosts the guest and maps the modules (D9, D12 with the relocated lifts), the measured Win32 subset, `src/dx6` on OpenGL checked against the recorder's corpus; title and menus natively on Linux, traces equal. **Met:** every scenario's trace equals the oracle's natively (probe, SALU with gate 1, menus, attract, arcade, champ10_1, the 19 CAR demos), the picture within tolerance on most shots. **Accepted by the owner (2026-11-01):** the small picture differences left (question #21's residue: some 2D sprites one row off, race shots at RMSE 0.013–0.032 for 0.01) go to the final polishing phase (TODO.md). Done with it: keyboard and XInput pad, the patcher's widescreen, and M5's sound. (GDI text: only the lobby draws any, it goes with M7.) |
| M4 | Race | replays match |
| M5 | Linux playable | all screens, input, sound |
| M6 | Other platforms | not designed yet. The parity mode stays bit-exact on the reference machine only; on other platforms (AMD, ARM, another Intel generation, another libc) M6 **measures the gap** of the portable mode against the oracle (`replay_metrics.py`), it does not try to close it (D10, 2026-10-26). The fixed-address memory model (D12) excludes constrained 32-bit address spaces (Vita, Switch) as it stands; the guest window (D12, PCR-20) lifts that. **PS Vita test build started early (owner, 2026-10-31):** an exception to the order, to learn what the port costs while M3 goes on; it does not move M3–M5's exit criteria, and nothing in `src/` forks for it. Its renderer is vitaGL (D11), built from pinned sources with this project's flags by `scripts/setup_vita.py` (2026-11-02); its float mode is portable (D10); it draws at the screen's size, 960x544 or 720x540 (platform/vita/screens/resolution.c, a platform enhancement; 724x544 until 2026-11-05: not exactly 4:3, the countdown went missing) **Nintendo Switch started (owner, 2026-12-06; D16):** platform/switch, branch `switch-port`; the fast build as on the Vita, first to the title screen |
| M7 | Network | LAN and online play (`MUSASHI/MGNetWk.dll`, the exe's Winsock imports, the network and lobby screens), after the port to other platforms (owner, 2026-10-25; rules.md #14). Until then the native layer answers "no network" and nothing tests it |

Why the spike comes first (owner, 2026-10-26): a review found the method
and the oracle solid, but every "EQUAL" so far runs inside Wine's process;
the native host (loader, Win32, DirectX 6, SEH and C++ exceptions,
threads, COM) is not started and carries the risk. So M2b is closed with
its gate-3 CAR half and censuses deferred (the CAR half met since,
2026-10-28: substituted under Wine and natively, 19 of 19), and a bounded spike measures
the native host before anything else is added. During the spike: no new
analysis tool, no new rule, no network (M7), no other platform, no
polishing of the oracle or the hook.

Across phases: a phase ends on the replay gates (rules.md #25), never when
the work feels done (M2b's closing above is the owner's one exception); the hook and run.py are frozen during a phase, and a
change to them is followed by `tests/oracle/qualify.py`.

Within M3–M5: file loader, system-API layer (`src/win32`, then `src/dx6` checked against the M0b recorder's corpus), exe, screen DLLs shortest
first, race code last.
