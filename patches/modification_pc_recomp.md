# Modifications to pcrecomp

pcrecomp (MIT, [github.com/sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp))
is pinned by `scripts/setup.py` (`PCRECOMP_COMMIT`, currently `944e296f`)
and patched with the files of `patches/pcrecomp/`, applied in name order;
`setup.py --check` verifies they are applied. `extern/pcrecomp` is never
edited by hand (rules.md #16).

**These patches are not sent upstream.** pcrecomp is still under
development; whether to offer them, or whether upstream has fixed the bugs
by then, is decided at the end of the recompilation (owner's decision,
2026-10-24, restated 2026-10-25).

The bugs were found 2026-10-24 on commit `944e296f` by
`study/tools/forms_difftest.py` (level 1 of docs/testing/recomp-tests.md:
every instruction form of the patched exe, lifted C against Unicorn and
against this machine's CPU), values checked one by one. "Uses" counts the
instructions of that form in the patched exe's function catalog. This file
also keeps the bug of pcrecomp's test tool and the differences that are
not bugs (below).

## Checking a pcrecomp version

```bash
extern/venv/bin/python study/tools/pcrecomp_bugs.py                    # pinned + patched: all "fixed"
git clone https://github.com/sp00nznet/pcrecomp /tmp/pc-new            # newer upstream, unpatched
extern/venv/bin/python study/tools/pcrecomp_bugs.py --pcrecomp /tmp/pc-new
```

`pcrecomp_bugs.py` replays one minimal case per bug (our own assembler, no
game bytes) and prints PRESENT or fixed. When moving to a newer commit:
drop the patches of the bugs it reports fixed, rebase the others, update
`PCRECOMP_COMMIT`, `THIRD_PARTY.md` and this file, then rerun
`study/tools/forms_difftest.py` and `study/tools/pcrecomp_eval.py`.

## Patches

| Patch | Bug | Example (lifted vs CPU) | Uses | Change | Upstream |
|---|---|---|---|---|---|
| `0001-imul-2-3-operands-set-CF-OF.patch` (PCR-1) | `imul` with 2 or 3 operands writes no flags: CF/OF stay those of the previous instruction | `imul eax, ecx, 0x10000`, ecx = 0x30000: CF/OF 0 vs 1 | 133 | 64-bit product (32-bit for 16-bit operands), CF = OF = truncation | present at `944e296f` |
| `0002-narrow-shift-PF-from-the-low-byte.patch` (PCR-2) | PF of an 8/16-bit shift always 1 (read off the left-aligned result) | `shr al, 4`, al = 0x78: PF 1 vs 0 | 34 | PF from the narrow result's low byte | present at `944e296f` |
| `0003-narrow-sbb-flags-at-the-operand-width.patch` (PCR-3) | 8/16-bit `sbb` flags computed at 32 bits: OF, SF wrong | `sbb al, 0x7f`, al = 0x80, CF = 0: OF 0 vs 1 | 6 | CF, OF, ZF, SF from left-aligned operands; PF, AF from the narrow result | present at `944e296f` |
| `0004-narrow-scas-cmps-compare-left-aligned.patch` (PCR-4) | byte/word `scas`/`cmps` compare zero-extended at 32 bits: SF, OF wrong | 0x90 vs 0x10: SF 0 vs 1 | 49 | elements left-aligned, `FK_NARROW(FK_CMP, …)` | present at `944e296f` |
| `0005-fsincos-leaves-cos-on-top.patch` (PCR-5) | `fsincos` leaves the sine on top; the CPU leaves the cosine (`lift32_cpu` was right) | `fld 0.5; fsincos`: ST0 0.479 vs 0.878 | 3 sites, the rotation-matrix builders (~43 000 runs per SALU race) | ST0 = sin, then push cos | present at `944e296f` |
| `0006-fprem1-is-the-IEEE-remainder.patch` (PCR-6) | `fprem1` lifted as `fmod`; it is the IEEE remainder | 8 rem 3: 2 vs −1 | 2 (CRT) | C `remainder` | present at `944e296f` |
| `0007-translator-takes-seed-functions.patch` (PCR-7) | not a bug, a missing option: `disasm32.py` takes `--seed-functions`, `translator.py` (the lifter) does not, so entry points reached only through the C++ exception tables are lifted as aliases at best | 607 entry points of `analysis/exe/seeds.txt`: 0 function starts unseeded, 607 seeded | — | `--seed-functions FILE` (repeatable): a JSON list as for `disasm32.py`, or one address per line with `#` comments; added to the entry point and exports | absent at `944e296f` |
| `0008-sse-estimates-through-a-runtime-helper.patch` (PCR-8) | not a bug, a parity option: `rcpss`/`rcpps`/`rsqrtss`/`rsqrtps` are always lifted as the exact `1/x`, `1/sqrtf(x)`; the CPU gives a 12-bit estimate, and the game's physics depends on its bits | the normalisation `0x46b770` substituted into probe: exact, both cars differ from step 1854; host instruction, equal to the baseline (`tests/oracle/subst.py --estimate host`) | 2 in the exe, 15 in MGameGL / MGLBackground | the lifter emits `sse_rcpf` / `sse_rsqrtf` (recomp_types.h): exact by default, the host's instruction with `RECOMP_SSE_ESTIMATE_HOST` on an SSE host | absent at `944e296f` |
| `0009-tail-jumps-to-a-function-are-calls.patch` (PCR-9) | a `jmp`/`jcc` to the start of another function is lifted as a `goto` into a copy of that function's blocks inside the jumping one: the target's code then also runs as part of its caller, so a host that swaps or watches single functions misses it | `0x427940` ends with `jmp 0x4280a0` (the frame function): with every exe function substituted, the frame counter (an int3 on `0x4280a0`) missed the frames run through the copy; SALU and attract diverged at step 0 | 668 tail jumps in the exe | `translator.py --tail-call-starts FILE` (entries known to be real functions; ours: `analysis/exe/functions.txt`): a jump to one of them becomes `RECOMP_FLAGS_OUT(); RECOMP_REGS_OUT(); sub_X(); RECOMP_REGS_IN(); return;`. Without the option nothing changes. First version used every start of pcrecomp's scan: 8 797 tail calls, and a jump to a "start" that is a jump target inside a function (`0x427145` in `0x426ea0`) ran as real code with a frame, not a return address, at esp: crash on the dummy return address `0xDEAD0000` | absent at `944e296f` |
| `0010-call-sites-for-hybrid-hosts.patch` (PCR-10) | not a bug, an option for hybrid hosts: a lifted call pushes a dummy return address, so when its callee runs as real code the return address the host sees on the stack is its own bridge's; nothing tells it where the original call returns | attract with every exe function substituted: the hook's `call demo from 0x00401615` became `from 0x7ad5cf33` (the bridge) | every call (11 896 direct, 4 649 indirect in the exe) | the lifter emits `RECOMP_CALL_SITE(<return address>)` before each call: nothing by default, `g_call_site = …` with `RECOMP_TRACK_CALL_SITES` | absent at `944e296f` |
| `0011-idiv-dividend-without-signed-shift.patch` (PCR-11) | the 32-bit `idiv` builds its dividend as `((int64_t)(int32_t)edx << 32) \| eax`: shifting a negative signed value left is undefined behaviour in C (edx = -1 after `cdq` of a negative eax) | `-fsanitize=shift` traps in `0x426820` at the first such division (probe, every function substituted) | every 32-bit `idiv` | `(int64_t)(((uint64_t)edx << 32) \| eax)` | present at `944e296f` |
| `0012-generated-files-include-the-prototypes.patch` (PCR-12) | the generated `recomp_NNNN.c` call functions defined in other files without including `recomp_funcs.h`, so each such call is an implicit declaration (`int f()`): gcc accepts it silently, clang 18 refuses it (C99 and later), and calling a `void` function through it is undefined | clang `-fsyntax-only` on the exe's lift: errors in every file | every call across files | each generated file includes `recomp_funcs.h`; clang then reports 3 cosmetic `-Wparentheses-equality` | present at `944e296f` |
| `0013-relocated-addresses-relative-to-the-module-base.patch` (PCR-13) | not a bug, the missing piece of design D12: pcrecomp lifts a DLL with the absolute addresses of its preferred base, so the code is right only where the module is not loaded elsewhere (Wine loads the game's DLLs at other, changing bases) | VendorLogo.dll: every global, IAT slot, jump table and function pointer at 0x10000000 | 1 574 relocation sites in VendorLogo | `translator.py --reloc-symbol BASE_<module>` parses the base relocation table; each imm32 / disp32 at a relocation site (matched by value, as for patch_sites) is written `(BASE_<module> + offset)`, and a switch on a jump table compares `_jt - BASE + preferred base`. get-EIP (`call next; pop reg`, sr2-patcher's position-independent code in ReplayGallery's `.sr2`): the translator now tells the lifter these calls (`call_pop`, only a call to the very next instruction: a helper that pops and pushes back its return address, like `__SEH_prolog`, stays an ordinary call), which pushes `(BASE + offset)` and goes on. Audit on VendorLogo: no module address left as a literal but return-address and entry markers; ReplayGallery on SALU: equal | absent at `944e296f` |
| `0014-jump-slot-for-hybrid-hosts.patch` (PCR-14) | not a bug, an option for hybrid hosts: an indirect jump (`RECOMP_ITAIL`) to an address with no lifted body leaves for real code, which returns with its own `ret` through the jumping function's return slot; a host that runs it as a call writes its return address one slot too low | MGameD3D, with the catalog extended by its vtables: sr2-patcher's `.sr2` code at `0x10017000` pushes esi and jumps back into the patched function (`jmp edx`, `0x1000443a`); run as a call, the real code popped the bridge's return address as esi and its `ret 4` took the dummy `0xDEAD0000`: probe crashed at start-up | every lifted function | the lifter writes `uint32_t _ret_slot = esp;` after `RECOMP_ENTER`; `RECOMP_ITAIL` hands it over in `g_jump_slot` during its lookups with `RECOMP_TRACK_CALL_SITES` (`RECOMP_JUMP_SLOT`, nothing by default). Bridge: tests/oracle/sub/sub_rt.c writes its return point into the slot and jumps with esp unchanged; bridge_test.c covers a jump from a function entered from real code and from lifted code (crashes without the slot) | absent at `944e296f` |
| `0015-fdivp-by-zero-is-an-infinity.patch` (PCR-15) | `fdivp` and `fdivrp` were lifted with a guard: a zero divisor returned the dividend (`fdiv`, `fdivr` had none); the x87 with its zero-divide exception masked (the game's control word) gives ±infinity, 0/0 a NaN | `study/tools/pcrecomp_bugs.py` PCR-15: 3 / 0 lifted 3.0, the CPU +infinity, for both forms | every `fdivp`/`fdivrp` (found reading level 2's MGLBackground case, question #20) | plain C division, as for `fdiv` | present at `944e296f` |
| `0016-win32hle-lifted-dlls-com-cpuid.patch` (PCR-16) | win32hle (the portable Win32 host) mapped a DLL as data and never ran its code; `GetProcAddress` answered only system modules; `CoCreateInstance` only classes registered ahead; `LoadLibraryA("PASSWORD")` did not append `.dll`; and outside MSVC `CPUID` did nothing (the registers kept their values) | the native host (M3 spike, `platform/linux/`): the game stopped on each in turn ("CPU Version error" was the CPUID one) | weak hooks `hle_lookup_more`, `hle_module_loaded`, `hle_com_server_create`; `hle_module_export` reads a mapped image's export table; `.dll` appended to a name without extension; `CPUID` runs the host's instruction with GCC/Clang, a Pentium III's leaves 0/1 elsewhere | none (generic) |
| `0017-function-entry-probe.patch` (PCR-17) | a host had no way to see a lifted function being entered (the native test harness needs the step, the drawn frame and call counters) | the native harness (`platform/common/harness.c`) | `RECOMP_ENTER` tests a host bitmap bit when the build defines `RECOMP_ENTER_WATCH_BASE`/`_SIZE`, calling `recomp_enter_watch(va, caller)`; off otherwise | none (opt-in) |
| `0018-gdidc-without-sdl2-ttf.patch` (PCR-18) | win32hle's GDI text needs SDL2_ttf, so SDL2, which cannot share a process with the SDL3 our platform layer uses (both export `SDL_*`) | the native host's SDL3 build (design D11) | `HLE_NO_TTF` selects `ttf_none.h`: every font fails to open, text is measured with default metrics and not drawn (as when no TrueType file is found) until GDI text moves to SDL3_ttf | none (opt-in) |
| `0019-win32hle-freelibrary-unloads.patch` (PCR-19) | win32hle's `FreeLibrary` never unloads (the count stops at 1), so a DLL loaded again keeps its data from the last time | the game frees each screen DLL when it leaves the screen and loads it again later (Wine: MainMode loaded at 804 and 1823 of `menus`); natively MODE SELECT came back with its texture manager's slots from the first visit: every texture one slot off, the menu text untextured (2026-10-31) | the last `FreeLibrary` of a DLL `LoadLibraryA` mapped calls the host's `hle_module_unloading` (weak; the native host runs DllMain's detach and forgets the lift), releases the image and drops the module, so the next `LoadLibraryA` maps the file again | none |
| `0020-win32hle-guest-window.patch` (PCR-20) | no bug: win32hle has two memory models, flat (any 32-bit host: a VA is the host address) and based (a 64-bit host: 4 GB of address space reserved), and neither fits a 32-bit host that cannot give the guest its own addresses nor mmap (PS Vita) | the game natively reserves 55.5 MB between `0x400000` and `0x13590000`, 21 MB touched (SALU, `/proc/<pid>/smaps`, 2026-10-31) | `RECOMP_GUEST_WINDOW` (bytes): the based model on a block of that size from the host's heap (`aligned_alloc`), "anywhere" packed from `RECOMP_GUEST_ANY_LO` (default `0x01000000`) to the window's end, a reservation zeroed when made, nothing inaccessible; `hle_va` checks against the window. Off by default: the Linux build is unchanged. With a 128 MB window on Linux (`make GUEST=...`): probe and SALU equal their baselines, SALU's gate 1 met (24/24) | none |
| `0021-win32hle-builds-on-vita.patch` (PCR-21) | no bug: win32hle does not build with the PS Vita's newlib: `sys/mman.h`, BSD sockets, `timegm`, `tm_gmtoff`, `st_mtim`, `/proc/self/exe` are missing | the first cross-compile of win32hle with VitaSDK (2026-10-31): `kernel32_ext.c` and `wsock32.c` fail, the rest builds | `kernel32_ext.c`: with the guest window, `MapViewOfFile` reads the file into the view (a shared writable view is a copy, logged); on `__vita__` file times in whole seconds, a `timegm` of ours (checked against glibc's over 1906–2096: 0 differences), local time is UTC. `wsock32.c` on `__vita__`: an empty table (every Winsock import a logging stub; no scenario calls one, the network waits for M7). `kernel32.c`: `hle_exe_path` unknown on `__vita__`. `gdidc.c`: no `fc-match` through `popen` on `__vita__`; `hle_ws_poll` empty there. `kernel32_crt.c`, `winmm.c`: on `__vita__` the threads that run lifted code get a 1 MB stack (pthread's default there is small; one C frame per guest call). Linux unchanged | none |
| `0022-win32hle-mci-no-cd.patch` (PCR-22) | win32hle has no `mciSendCommandA`: a guest calling it stops (FATAL, unimplemented import) | the PS Vita run without `music/` (2026-10-31): the `music` patch plays `music/trackNN.wav` and falls back to the CD through MCI when they are absent; MGAudio's thread called `mciSendCommandA`. Never called with `music/` present (the 25 census runs: no WINMM import of MGAudio) | `mciSendCommandA` answers 263 (MCIERR_INVALID_DEVICE_NAME), a machine without a CD-audio device, as `mciSendStringA` already fails. probe natively still equal to its baseline | none |
| `0023-lift32-local-registers.patch` (PCR-23) | no bug: the translator's lift (lift32.lift_function) keeps the eight registers as globals, which every guest store may alias, so the optimiser reloads them after each one; pcrecomp's other generator (generate.py) already emits them as locals under `RECOMP_LOCAL_REGS` | the PS Vita's profile (2026-10-31): the lifted code's own work is most of a frame | the function opens with `RECOMP_REGS_LOCALS` and every exit writes them back (`{ RECOMP_REGS_OUT(); return; }`, and before the closing brace), as generate.py does; the calls and tails already wrote them back and reloaded them. Empty unless `-DRECOMP_LOCAL_REGS`. Relift of the exe and the 31 DLLs: only those lines changed. With it on Linux (`build/linux_fast`): probe, SALU (gate 1 24/24), menus, attract equal their baselines, 16 shots pixel-identical | none |
| `0024-recomp-mem-plain.patch` (PCR-24) | no bug: every guest memory access is `volatile` | as PCR-23 | `-DRECOMP_MEM_PLAIN`: the accesses through types that alias everything and have no alignment, not volatile. Opt-in, **never measured** (the Vita work stopped until M6) | none |
| `0025-translator-computed-ret.patch` (PCR-25) | the translator does not expose lift32's `computed_ret`: a `ret` always returns from the C function, so code that writes its continuation over its return address and executes `ret` skips the continuation and leaves the stack one word off | the target with sr2-patcher's improvements (2026-11-01): MGameD3D's patched code at 0x10017273 (`mov [esp+8], ebp; pop ebx; pop ebp; ret`) crashed the native probe at step 4 | `--computed-ret`: at every `ret`, a return address other than `RECOMP_RETADDR` is jumped to through the dispatch table (`RECOMP_RET_JUMP`); `tools/lifter/lift.py` passes it for every module. The native probe then equals its baseline (2400 steps) | none |
| `0026-win32hle-xinput-system-modules.patch` (PCR-26) | win32hle's system modules have no XInput: `LoadLibraryA("xinput1_4.dll")` looks for a file and fails | the target with sr2-patcher's xinput patch (2026-11-01): MGInput's .sr2 code loads xinput1_4, xinput1_3 or xinput9_1_0 and takes `XInputGetState` / `XInputSetState` by name | the three names join `g_system`: `LoadLibraryA` answers a system handle, and `GetProcAddress` resolves the names the host registered (`src/dx6/xinput.c`) | none |
| `0027-lift32-div-32bit-fast-path.patch` (PCR-27) | no bug: a 32-bit `div`/`idiv` is lifted as a 64-by-32 division; a host without a 64-bit divide (the PS Vita's Cortex-A9 has no integer divide at all: `__aeabi_uldivmod`) pays several times a 32-bit one, and the game nearly always divides a 32-bit dividend (`xor edx, edx` / `cdq` first) | the Vita's profile (2026-11-01, owner: divisions are slow there); 990 such sites in the 32 lifts | a dividend that fits in 32 bits (edx 0 for div, the sign of eax for idiv) takes a 32-bit division, the rest the 64-bit one; INT32_MIN / -1 keeps the 64-bit path's answer. difftest.py gains six 32-bit div/idiv cases: 378/378; native probe and SALU (gate 1) equal | none |

Measured with all six (2026-10-24): `forms_difftest.py` 260/265 forms equal
to Unicorn and **258/265 equal to this machine's CPU** (`--reference cpu`,
`study/tools/cpu_runner.py`, a freestanding 32-bit runner; the x87 top of
stack and the XMM destination are stored after each instruction so their
values are compared); pcrecomp's own `difftest.py` 372/372; the whole exe
lifts and compiles (18/18 files). Every difference left against the CPU is
explained below.

With all eight (2026-10-25): pcrecomp's `difftest.py` 372/372; the exe
lifts (591 128 lines) and compiles (18/18 files); the lift calls
`sse_rcpf` / `sse_rsqrtf` at the exe's two estimate sites.
With all nine (2026-10-25): `difftest.py` 372/372; the exe lifts and
compiles (18/18), 668 tail calls; every verified exe function substituted
into the game: probe equal to its baseline.

PCR-5 and PCR-6 were invisible until the results of x87 instructions were
stored and compared: comparing registers, flags and stack depth only, as
the first version of the test did, let a swapped sine and cosine pass.
PCR-5 matters most: unpatched, every rotation matrix of the recompiled
game would be wrong (docs/game/x87.md).

## Bug of pcrecomp's test tool (not patched)

| Id | Bug | Effect | Our handling | Upstream |
|---|---|---|---|---|
| PCR-T1 | `extern/pcrecomp/tools/lift/difftest.py` runs all the cases of a run in one lifted process and does not reset the lifted FPU control word between them (Unicorn starts every case afresh) | a `fldcw` case leaks into a later `fnstcw` case: a false failure | `forms_difftest.py` runs each form in its own lifted program | present at `944e296f` |

## Differences that are not bugs (or not yet)

| What | Why it is kept | Watch |
|---|---|---|
| `fnstsw` (721 uses): the lifted status word has no TOP field and starts with C3 set (CPU 0x0000, then 0x3000 after two loads; lifted 0x4000) | after a real compare (`fcompp`) C0/C2/C3 are right, which is what the game's `fcom; fnstsw ax; test ah` and `sahf` read; TOP would only reach AF through `sahf` | a `sahf` followed by an AF reader, or code that reads TOP |
| `fnstcw` (14 uses): differed in the full run, matched alone | not a lifter bug: PCR-T1 | — |
| `lift32` x87 in `double` with libm | the portable semantics, bit-identical on SALU for the x87 (design D10); the SSE estimates go through PCR-8 | — |
| against the CPU: `fsincos` (1 state of 8), `fyl2x` (4/8), `f2xm1` (8/8) differ in the last bits of the double result; `rcpss` (7/8) exact vs estimate | expected: libm in double vs the x87's 64-bit result rounded; the game stores floats (D10). `f2xm1` is `pow(2, x) - 1`, which loses precision for small x: CRT `pow`/`exp` code, not executed in our scenarios | `f2xm1`/`fyl2x` if the CRT's `pow`/`exp` ever run in the simulation |
| x87 transcendentals and SSE estimates against Unicorn | Unicorn is not a reference for them (docs/game/x87.md); the CPU is | — |

## Adding a patch

1. Reproduce the bug with a minimal case in `study/tools/pcrecomp_bugs.py`
   (PRESENT on the unpatched checkout).
2. Fix it in a scratch clone, `git format-patch` it to
   `patches/pcrecomp/<NNNN>-short-name.patch`, rerun `scripts/setup.py
   --force` (or reapply) and check the case now reports fixed.
3. Add the row above, with the measurement, in the same commit.
