# Prior art: what other projects do, and what we take from it

Read 2026-10-24. Only methods and tools are taken; no code (rules.md #10,
#11: anything lifted is recorded in THIRD_PARTY.md with its licence first).

## LEGO Island (isledecomp, 1997 PC game)

Sources: [isledecomp/isle](https://git.mattkc.com/isledecomp/isle) and its
[README](https://raw.githubusercontent.com/isledecomp/isle/HEAD/README.md);
the tooling, now [reccmp](https://raw.githubusercontent.com/isledecomp/reccmp/master/README.md)
([PyPI](https://pypi.org/project/reccmp/0.1.4/)); the portable fork
[isle-portable](https://raw.githubusercontent.com/isledecomp/isle-portable/master/README.md).

**Their approach differs from ours.** They write C++ by hand and build it
with the original compiler (MSVC 4.20) until each function's machine code
matches the retail binary: a *matching decompilation*, readable source,
judged by byte equality. We generate C automatically and judge by
behaviour against the running game (design D1–D5). Their portable fork then
changed that source to run on many platforms. So their byte-level tools do
not apply as such; the way they organise and measure the work does.

| What they do | Why it matters | What we take |
|---|---|---|
| **Annotations in the source** (`// FUNCTION: LEGO1 0x100b12c0`, also data, vtables) are the single list of what is done, read by every tool | progress and checks are computed, never declared | our equivalent is `analysis/` plus a per-function status file written by the tools (lifted, tested at each level of recomp-tests.md) |
| **reccmp**: per-function match percentage, a verbose diff of one function, an HTML report, a JSON base and `--diff base.json` | every change shows what got better and what got worse | a **progress report** per function and level, with a stored base and a diff against it (`tests/report/progress.py`, ✅ 2026-10-25, per module since 2026-10-26) |
| **aggregate**: several samples combined, highest score kept | some results vary between builds | our variation is in the oracle (heap pointers, stack garbage): a **noise map** — fields that differ between qualified oracle runs or with the hook's activity are found automatically and left out of comparisons (questions #11, #13) |
| **vtable**, **datacmp**, **stackcmp**, **roadmap** checkers: vtables, global data, stack layout, symbol locations compared one kind at a time | a class of mismatch has its own detector, not a generic diff | level 0 of recomp-tests.md gets the same split: vtables and jump tables of `analysis/` vs Ghidra vs targets seen at run time; data layout of the generated image vs the original |
| **Ghidra import**: the project's knowledge (names, types, stacks) pushed back into Ghidra | the reverse engineer sees the current state, not raw `FUN_` names | a Jython script that loads `analysis/*/symbols.toml` into our Ghidra projects (🔨) |
| **LIBRARY** functions marked apart (the C runtime, SmartHeap, Smacker recreated from known library versions) | library code is not decompiled like game code | the MSVC CRT linked into the exe and every screen DLL (`__ftol`, `pow`, `printf`…, recognised by Ghidra's FunctionID) is tagged once in `analysis/`, studied once, and is the first candidate for native overrides |
| **Locating code**: start from a known function and follow callers/callees; find a vtable from a class-name string; use assertions and embedded source file names | cheap, systematic ways in | our `card.py` and FpCallers do the first; this build has no RTTI names, only one PDB path string, so the other two are mostly closed to us |
| **Reproducible verification** (ReproBit): a cold rebuild from scratch, every output byte checked, a `report.json` per run, deltas against `master` printed in CI; generators with a `--check` mode | the pipeline itself is tested, not only its output | a **cold rebuild check**: setup → game → generate → build, with the hashes of the generated output and the test results in one report; the lifter's determinism (level 0) is part of it |
| **isle-portable**: one replacement per Windows subsystem — SDL3 for window, events, files, threads, input, DirectDraw; SDL3 + miniaudio for sound; Direct3D on SDL3 GPU (Vulkan, Metal, D3D12), D3D9, OpenGL 1.1, GLES 2/3 **and a software renderer**; registry → ini file; 12 platforms | the system seam is narrow enough to swap; several back ends of one rendering layer are feasible | confirms design §5 (`src/dx6` once, `src/hal` per platform); a **software back end** is worth having: deterministic pictures for comparisons, and a fallback for platforms without a GPU API |

**What does not apply:** byte matching and the original compiler (our
output is generated C, compiled by modern compilers); hand-written,
readable source (not a goal); "accuracy %" of machine code (our score is
the test level a function has passed, and the replay gates).

## Direct3D 3 / DirectDraw 4 re-implementations (read 2026-10-24)

The game's footprint is narrow (docs/game/musashi.md, a Wine trace):
`IDirect3DDevice3` (16 methods: DrawPrimitive and DrawIndexedPrimitive
~137 per frame, SetTransform, SetRenderState, SetTexture, viewports,
legacy lights), `IDirect3D3` (6), Viewport3/Light/Material3/Texture2,
`IDirectDraw4` (8), `IDirectDrawSurface4` (7: Blt, Lock/Unlock for texture
loads, colour keys), a clipper. **No execute buffers** (the old D3D3 path),
no retained mode, 2D as pre-transformed vertices (FVF `0x1c4`), 3D as
untransformed vertices transformed by the device, 1555 textures with a
colour key. The M0b recorder gives the exact list of calls, states and
formats.

| Project | What it does | Licence | For us |
|---|---|---|---|
| **Wine ddraw + wined3d** | DirectDraw 1–7, Direct3D 2–7 on OpenGL/Vulkan; `IDirect3DDevice` 1, 2, 3 and 7 share one implementation; extensive conformance tests for D3D3 corner cases (`dlls/ddraw/tests`) | LGPL-2.1 | **read only** (rules.md #11): the tests are the best executable spec of the API; it is also what the oracle runs, so our pictures are compared with wined3d's |
| [D7VK](https://github.com/WinterSnowfall/d7vk) | Direct3D 3, 5, 6, 7 on a modified DXVK D3D9 Vulkan back end, with Wine's or Windows' DirectDraw underneath; D3D3 brought "in line" in v2.2 (execute buffers, colour keying, texture lifetime, using Wine's D3D3 tests); now in maintenance mode; Windows DLLs for Wine, not tested on Windows | zlib (DXVK base) | a reference for mapping D3D3/D6 states onto a D3D9-style fixed-function model; liftable with notice. Also a **second renderer for the oracle**: running the original under Wine with D7VK separates the game's behaviour from wined3d's quirks in picture comparisons |
| [dxwrapper](https://github.com/elishacloud/dxwrapper) (Dd7to9) | DirectDraw/Direct3D 1–7 converted to Direct3D 9 inside a wrapper DLL; tested on hundreds of games, many 2D | zlib-style | another mapping reference (a unified `IDirect3DDeviceX` across versions); Windows only |
| [DXGL](https://github.com/dxgldotorg/dxgl) | `ddraw.dll` on OpenGL; DirectDraw 1–7 works, "3D graphics only partially supported"; 0.6 dev branch non-functional | LGPL-2.1 | read only; its DirectDraw-on-OpenGL design (surfaces as textures, FBOs) is a lead |
| [DDrawCompat](https://github.com/narzoul/DDrawCompat) | fixes DirectDraw/D3D 1–7 on modern Windows by hooking the real runtime | source: Free Public License 1.0.0 | not a re-implementation; its notes list the corner cases modern drivers break |
| dgVoodoo2 | Direct3D 2–7 on D3D11/12 | proprietary | not usable |
| [isle-portable](https://raw.githubusercontent.com/isledecomp/isle-portable/master/README.md) | LEGO Island (DirectDraw + Direct3D Retained Mode) on SDL3 GPU (Vulkan, Metal, D3D12), D3D9, OpenGL 1.1, GLES 2/3 and a software renderer | — | proof that one rendering layer with several back ends, a software one included, covers 12 platforms |

**What we take.** `src/dx6` stays our own (design D3): the footprint is
small enough, it must emit neutral commands for every platform back end,
and no permissive project covers DirectDraw 4 + Direct3D 3 on Linux and
consoles. Its semantics come from the DirectX 6 SDK documentation, Wine's
D3D3 tests (read, not copied) and the recorder's corpus; D7VK and
dxwrapper (zlib) are references, and pieces may be lifted with their
notice (THIRD_PARTY.md first). Pictures are checked against the oracle
(wined3d) and, to tell a game behaviour from a wined3d quirk, against the
oracle run with D7VK.

## Static recompilation of x86 games (read 2026-10-24)

Project pages only; claims are the projects' own, not checked by us. None
of their code is used; anything reused later is recorded first
(rules.md #11).

### pcrecomp — x86 PC executables to C ([github.com/sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp), **MIT**)

The closest project to ours: Win32 games, x86-32, lifted to C.

- Lifters: `lift32` (registers as globals) and `lift32_cpu` (an explicit
  CPU struct, reentrant, "for hybrid builds"; covers x87 with 80-bit
  operands, `fprem`, `fcmov`, MMX, SSE/SSE2, `lock`); also 16- and 64-bit.
- Hosts: **`native32` forwards the imports to the real Win32 API**;
  **`win32hle` answers them itself on libc/POSIX/SDL2** (PE loader, window
  manager, GDI, software DirectDraw and DirectSound, COM, registry,
  Winsock). Out of scope there: guest SEH / C++ exceptions, and **DirectX
  past DirectDraw 2 / DirectSound 1** — our game needs DirectDraw 4 and
  Direct3D 3, exactly the part they have not done.
- Verification: differential tests against Unicorn (registers, flags,
  memory) for x86-32, the host CPU for x86-64; a flag self-test; a score
  of function catalogs against a reference. Runs Tiberian Sun and Red
  Alert 2 natively on Linux (their claim); Monster Truck Madness 2: 22 279
  functions lifted, 2.46 M lines of C; a missed thunk table faults at the
  first call through it.
- It notes that lifted output is a derivative of the binary and carries
  its licence — the same reason our generated C is never committed (rules
  #8, #9).

### xboxrecomp — original Xbox (x86-32) to C ([github.com/sp00nznet/xboxrecomp](https://github.com/sp00nznet/xboxrecomp), licence not checked; parts of its runtime derive from xemu, LGPL)

The most detailed description of the hard parts of x86 lifting:

- **Function detection**: seeds plus control flow; padding (`int3`, `nop`)
  as boundaries; a *closed-body proof* for vtable methods (the body reaches
  a `ret` or a proven exit within its gap); a sweep of gaps after padding
  for code reached only through pointers; weak immediates accepted as
  callbacks only on a code boundary; measured jump tables.
- **Library identification before lifting**: Ghidra FunctionID names the
  statically linked CRT and SDK helpers; calling conventions and argument
  counts recovered (`abi_analysis`), otherwise cdecl is assumed.
- **Flags**: per basic block, rebuilt at the consumer; published across
  joins only when needed (lazy, with selective eager publication).
- **x87/SSE**: precision control honoured (24-bit under D3D), **a 66-bit pi
  for trigonometric reduction and the Pentium III's trig results
  modelled**, `fprem`, `fscale`, `f2xm1`, `fyl2xp1`; MXCSR modelled,
  `cvtss2si` by RC, **the `rcp`/`rsqrt` estimates modelled**.
- **Indirect calls**: a generated dispatch table plus manual overrides; a
  trace ring of indirect calls; call sites whose targets were all observed
  at run time become guarded direct calls on the next generation.
  Unsupported instructions emit `RECOMP_UNIMPL` (logged at first hit).
  SEH prologues detected per title.
- **Verification**: a **conformance suite** — snippets assembled, lifted,
  and run against the real CPU as oracle (6 368 vectors, no mismatch on an
  AMD host); every unit test has a **negative control** that must fail on
  the faulty expression; `fpdiff` compares lifted and native x87/SSE; the
  oracle must be 32-bit x86, so Linux runs MSVC under Wine in Docker.
- **Scale**: millions of lines of C per title; `--split 250` because 1 000
  functions per file did not build in 15 GB.

### M-HT/SR — DOS and Windows executables ([github.com/M-HT/SR](https://github.com/M-HT/SR), MIT, also GPL/LGPL)

Long-running: Albion, X-Com 1 and 2, Warcraft, Septerra Core, Battle Isle 3
on Windows, Linux (x86, ARM, RISC-V) and macOS. Takes the executable plus
a hand-maintained description per game, outputs assembler (x86, ARM, or
`llasm`, turned into LLVM IR); game-specific code beside it.

### nfs-recompiled — Need for Speed II SE and III, Win32 to C++ ([README](https://raw.githubusercontent.com/motor-dev/nfs-recompiled/HEAD/README.md), "a toy project", licence not stated)

Racing games of the same era. Capstone-based Python generator emitting C++
on a virtual CPU; 18 Win32 modules reimplemented on SDL2 (kernel32, user32,
gdi32, DirectDraw, DirectInput, DirectSound, Glide 2x → OpenGL). **An
optional strict 80-bit FPU mode is "required for NFS3 software renderer
glitches on Linux"**: in another racing game of the period, x87 precision
was visible on screen — a reason to keep the parity mode exact and to
judge the portable mode on pictures too, not only on traces.

### "Practical and portable binary recompilation" (2014, [mp2.dk](https://mp2.dk/blog/blog/2014/04/14/practical-and-portable-binary-recompilation/))

An x86 Win32 executable to C++ by a Python converter: flags computed only
for the instructions that read them, right after the producer (lazy
EFLAGS); `.data`/`.rdata` as arrays with the relocation table redirecting
absolute addresses; a short list of known dynamic call targets; the CRT
and statically linked libraries replaced by hand-written native versions;
labels tracked because short jumps land inside what looks like a finished
subroutine.

### FEX (x86 on ARM emulator), on x87 ([release notes 2408](https://newreleases.io/project/github/FEX-Emu/FEX/release/FEX-2408))

Old games are "filled with x87"; the two problems are 80-bit precision and
the register stack. FEX offers 64-bit doubles in place of 80-bit floats
("the game won't notice") and resolves the stack layout statically per
block so stack accesses become plain registers.

### What we take

| From | Lesson | Where it goes |
|---|---|---|
| xboxrecomp, pcrecomp | instruction conformance against the **real CPU**, with a negative control per test | level 1 of recomp-tests.md (already planned; the negative control becomes a rule of the generator) |
| xboxrecomp | FunctionID and ABI recovery **before** lifting; closed-body proof; gap sweep | level 0 and `analysis/`; our run-time seed harvest complements it |
| xboxrecomp | indirect targets observed at run time turn into guarded direct calls | the dispatch table design (src/runtime) |
| xboxrecomp | P3 trig results and rcp/rsqrt estimates are modelled in another x86 recompiler: our parity mode will need the same for the sites x87.md finds in the simulation | x87.md decision |
| FEX | 64-bit in place of 80-bit is accepted practice for old games | supports the portable mode, to be confirmed by x87.md's runs |
| nfs-recompiled | a period racing game needed strict 80-bit x87 to avoid visible renderer glitches | the portable mode is also judged on pictures (level 4 RMSE), not only traces |
| pcrecomp `native32` | the recompiled program can call the **real** Win32 imports: under Wine, a whole recompiled exe can be checked against the oracle before our DirectX layer exists | candidate path for M2 (level 3 of recomp-tests.md at the scale of the whole exe) |
| pcrecomp `win32hle` | a POSIX/SDL2 Win32 layer exists up to DirectDraw 2 / DirectSound 1 | our src/win32 and src/dx6 cover DirectDraw 4 and Direct3D 3, beyond it |
| all | split output files; `UNIMPL` markers logged at first hit | lifter output conventions |

### pcrecomp on our exe — evaluation, 2026-10-24 ✅

`study/tools/pcrecomp_eval.py` (commit `944e296f` pinned by setup.py; all
output in `generated/pcrecomp/`, never committed), on the patched exe,
this PC, ~3 min end to end:

| Step | Result |
|---|---|
| Function recovery (`disasm32.py`) | 21 s; 2 834 function starts + 1 279 aliases (EH funclets, labels); 96 % of `.text` bytes covered |
| Against Ghidra (2 258 non-thunk functions) | 1 874 starts in both; 960 found by pcrecomp only, 384 by Ghidra only (the union is the better seed list) |
| **Against execution** (151 caller sites the hook saw on the stack in SALU and probe) | **151/151 inside a pcrecomp function**, 113/151 inside a Ghidra function |
| Lift (`translator.py --split 250`) | 27 s; 18 files, 590 561 lines of C, dispatch table of 4 113 entries |
| Left unimplemented | 39 instructions: `fnop` 18, `int` 16 and `iretd` 1 (probably data decoded as code), `fnstenv`/`fldenv` 2+2 (the CRT's FP exception code) |
| mingw i686 `-O2` | 18/18 files compile, 0 error, 126 s |
| FP semantics of `lift32` | x87 in `double` with libm (`fsincos` → `cos`/`sin`), `rcpss`/`rsqrtps` as exact `1/x`, `1/sqrtf` — what x87.md calls the **portable mode**; `lift32_cpu` has 80-bit x87 for a parity mode |

**With the seeds** (2026-10-25, `analysis/exe/seeds.txt`, 607 exception
entry points; patch PCR-7 lets `translator.py` take them): pcrecomp 3 442
starts, Ghidra 2 482 non-thunk; 2 481 in both, 961 pcrecomp only, 1 Ghidra
only; 166/166 executed caller sites inside a pcrecomp function (124 for
Ghidra); lift 591 128 lines, 18/18 files compile. Catalog
(`study/tools/catalog.py`): 2 509 verified, 934 candidates; with the
vtable and direct-call proofs (same day) 2 922 verified, 521 candidates;
with the candidates seen running (cover.py on probe, SALU, attract) 2 989
verified, 454 candidates — **wrong**: running proves code, not an entry
(below); since then 2 921 verified, 522 candidates.

**What each function count counts** (the numbers that appear in the notes):

| Count | What it counts | Source |
|---|---|---|
| 2 258 | Ghidra, non-thunk functions, **no** seeds | `ghidra_functions.json` (first run) |
| 2 482 | Ghidra, non-thunk functions, **with** the 607 exception seeds | same, seeded run |
| 2 834 | pcrecomp starts, **no** seeds (+ 1 279 aliases: EH funclets, labels) | `functions.json` (first run) |
| 3 442 | pcrecomp starts, **with** the seeds (+ 674 aliases = 4 116 entries) | `functions.json`, seeded |
| 1 874 | starts found by both tools, exception seeds apart | catalog, proof `pcrecomp+ghidra` |
| 2 481 | starts found by both tools, seeds included (1 874 + 607) | |
| 2 509 | **verified** catalog before the vtable and call proofs: both tools, eh-table, ran | catalog, 2026-10-25 morning |
| 2 922 | **verified** catalog = 2 509 + 381 vtable-only + 32 called-only | catalog, 2026-10-25 afternoon |
| 2 989 | **verified** catalog now = 2 922 + 67 candidates seen running (`analysis/exe/executed.txt`: 23 in probe, 56 in SALU, 36 in attract); every line of `analysis/exe/functions.txt` | catalog, current |
| 2 921 | **verified** catalog now: 2 989 minus the 68 whose only proof was `ran`. Execution (a return address inside, or the first byte run) shows the code runs, not that the start is an entry: `0x444468`, entered by a jump inside its function, was "verified" that way and crashed the game when substituted (M2a, 2026-10-25). `ran` is now information only | catalog, 2026-10-25 evening |
| 2 932 | **verified** catalog now: 2 921 + 11 entries proven by an indirect call seen at run time (proof `icall`, `analysis/exe/icall_targets.txt`, from sr2sub.dll's fallback hits on probe: 19 call targets, 10 of them among the demoted `ran`-only functions) | catalog, current |
| 934 → 521 → 454 → 522 → 511 | **candidates** (🔶): 453 pcrecomp only, 1 Ghidra only, the rest seen running only | `study/candidates/exe.txt` |

Verified + candidates = 3 443 = pcrecomp's 3 442 seeded starts + the one
Ghidra-only start (2 932 + 511). A "function" in level 0, level 1 and the progress
report is a verified one (2 932).

Not yet done: running it. Its `native32` host (real Win32 imports) is
MSVC-only (5 inline-asm blocks: the import bridge, two trampolines, the
x87 result hand-over); to run under Wine with our cross toolchain it needs
a GCC port (a patch file in `patches/`, rules.md #16) or MSVC under Wine,
and a host `main` for this game (map the exe, bind its imports to the
real DLLs, trace with `src/trace`). Its hybrid notes (docs/HYBRID.md:
routed vtables, reentrant trampolines, `ebp` for frameless funclets,
`edx:eax` returns, bisection by two dials) match our level-3 plan.
