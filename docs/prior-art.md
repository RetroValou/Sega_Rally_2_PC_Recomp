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
| **reccmp**: per-function match percentage, a verbose diff of one function, an HTML report, a JSON base and `--diff base.json` | every change shows what got better and what got worse | a **progress report** per function and level, with a stored base and a diff against it in every commit's check (`tools/report`, 🔨) |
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

## Static recompilation projects

N64Recomp (MIPS) and XenonRecomp (PowerPC, Xbox 360) show that whole-game
static recompilation works with a thin runtime and native re-implementation
of the system layer. Both targets have fixed-width instructions; x86 is
harder (variable length, flags, x87 stack, data in code), which is why our
levels 0 and 1 (coverage, decoder consensus, instruction tests) come
first. Not read in detail yet.
