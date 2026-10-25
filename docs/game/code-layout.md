# Code layout of the modules: game code, library, exception funclets

What part of each module's `.text` is the game's own code, the statically
linked MSVC library, or compiler-generated exception code. Machine-readable
results: `analysis/<module>/regions.toml`, `library.txt`, `seeds.txt`,
written by `study/tools/crt_tag.py` (~4 s, all modules). Marks: ✅ verified,
🔶 deduced, ❓ open.

## The exe ✅ (2026-10-25, patched eu-p3)

| Range | What | Proof |
|---|---|---|
| `0x401000`–`0x488100` | the game's code | — |
| `0x488100`–`0x4924c0` (41 920 bytes, 7 %) | MSVC run-time and C++ library | no direct call from inside it lands below `0x488100`, except the CRT entry `0x488b46` calling WinMain `0x440340`; the 30 FunctionID names of `analysis/exe/functions.txt` are all inside |
| `0x4924c0`–`0x4946ca` | C++ exception funclets of the game (`.text$x`) | 224 handler stubs `mov eax, <FuncInfo>; jmp 0x48829a` (`__CxxFrameHandler`), each FuncInfo with the magic `0x19930520` |

- The linker places the game's objects first, then the library, then the
  funclets. The library never calls the game directly; the funclets do
  (unwind actions call destructors, e.g. `0x4017d0`, 113 calls).
- `0x488100` itself (19 bytes, a leaf) has the game's unoptimised style
  (`push ebp; mov ebp, esp; push ecx`, like `0x4880d0` before it): 🔶 game
  code. The method cannot place a leaf; the library proper starts at
  `0x488120` (a static initialiser and its `atexit` registration, then
  `operator new` at `0x4881f0`).
- 224 game functions use C++ exception handling. Their FuncInfo lists 607
  entry points (stubs, unwind actions, catch blocks) reached only through
  the exception tables: `analysis/exe/seeds.txt`. Unseeded, pcrecomp's
  recovery has 606 of them as aliases (not function starts) and Ghidra 383
  as functions. ✅ Seeded (2026-10-25: `disasm32.py` and `translator.py
  --seed-functions`, patch PCR-7; Ghidra through `ListFunctions.py`), all
  607 are function starts in both, nothing else is lost, and one function
  (`0x491a10`) ends at the seed `0x491b69` instead of running over it.
  The catalog gives them the proof `eh-table`.

## The DLLs ✅ by signature, conservative

The call-graph method does not work for the screen DLLs: their game part is
small and loosely connected, so unspanned addresses exist inside it. They
are tagged function by function instead: the first 64 bytes of each exe
library function, with 32-bit immediates, displacements and branch targets
zeroed (≥ 32 bytes, equal to no exe game function), matched in the DLL,
plus everything a matched function calls directly, never below the start of
the densest run of matches (matches outside it are template
instantiations or helpers inside the game code: 2 such in Title, at
index 22 of 317).

| Module | Functions | Library (by signature) | % of `.text` | EH funclets |
|---|---|---|---|---|
| AdvTelop | 303 | 203 (153) | 56 % | 12 FuncInfo, 35 entry points |
| Champagn | 500 | 209 (156) | 36 % | 9, 18 |
| MSelect | 567 | 205 (151) | 21 % | 40, 242 |
| MainMode | 326 | 199 (149) | 47 % | 7, 15 |
| Options | 355 | 199 (149) | 39 % | 6, 20 |
| Record | 383 | 200 (149) | 34 % | 15, 65 |
| ReplayGallery | 371 | 199 (149) | 39 % | 12, 45 |
| SegaLogo | 298 | 199 (149) | 59 % | 4, 8 |
| Title | 317 | 200 (149) | 49 % | 5, 11 |
| VendorLogo | 290 | 202 (151) | 61 % | 4, 8 |
| MSG_* (7 files), PASSWORD | 87 / 144 | 32 / 31 (21) | 52 % / 30 % | — |
| miscdll, spcArcdll | 94 / 215 | none recognised | — | — |

- Every screen DLL carries its own copy of the library, about 200
  functions and often half of its code: the game part of a screen DLL is
  small.
- ❓ Just before the last library functions of the screen DLLs, the same
  ~40 functions match nothing in the exe and are not called by library
  code (study/questions.md #16).

## For the recompilation

- Library functions are recompiled like the rest (design D2); the tag
  tells where a bug is unlikely to be the game's and lets tests and the
  progress report weigh game code first.
- Funclets are only entered by the exception dispatcher: the lifter needs
  their addresses (seeds), and the host needs the SEH/C++ exception
  semantics (`__CxxFrameHandler` reading FuncInfo) to work on lifted code.
