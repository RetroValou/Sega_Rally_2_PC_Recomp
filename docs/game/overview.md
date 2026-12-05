# The game: architecture, builds, modules

Current knowledge, 2026-10-24. Marks: ✅ verified (proof given), 🔶 deduced or
taken from the sr2-patcher notes and not yet re-checked by us, ❓ open.
"proof: verify_facts" means `study/tools/verify_facts.py` checks it on the
original binaries (`*.bak` in `games/Raw_Comparison`); `verify_facts.py --patched`
re-checks the same facts on the patched files, the recompilation target
(they hold there too; the patched exe only adds the `.sr2` section).

Sources: [sources.md](sources.md).

## Architecture

The game is written on **MUSASHI**, Sega's middleware of in-process **COM
servers**, linked with MSVC 6 (linker 6.0), pure 32-bit x86. C++ with minimal
RTTI (`.?AVtype_info@@` only: no class names). No protection, no
obfuscation; the only debug path left is `D:\PROJECT\V005\MGNPC\Release\MGNetwk.pdb` 🔶.

```
SEGA RALLY 2.exe     main loop, file loader, Musashi glue, the RACE itself,
   │                 network lobby, results and records screens
   ├── screen DLLs   loaded by name, 4 exports _XxxInit/Exec/Draw/End@4
   │     SegaLogo, VendorLogo, Title, MainMode (MODE SELECT), MSelect,
   │     Options, Record, ReplayGallery, AdvTelop, Champagn (podium), …
   ├── MUSASHI\*.dll COM servers created by CLSID
   │     MGameD3D (DirectDraw 4 / Direct3D 3), MGameGL (3D library, not OpenGL),
   │     MGLBackground (sky, sea), MGInput (DirectInput), MGSound (DirectSound),
   │     MGAudio (CD audio via MCI), MGNetWk (DirectPlay), MGameReg, MEvent, MStream
   └── utility DLLs  SR2_MSG.dll (strings, one per language MSG_E/F/G/I/J/S),
         miscdll.dll (CheckKatmai, CheckCab, CheckUK), spcArcdll.dll (archives),
         PASSWORD.dll
```

- **Neither the exe nor the screen DLLs import DirectX** ✅ (proof:
  verify_facts; exe imports GDI32, IMM32, KERNEL32, OLE32, USER32, WINMM,
  WSOCK32). Graphics, sound, input and network go through Musashi vtables.
- **The exe is never relocated** (no `.reloc`) ✅; every DLL has base
  `0x10000000` and relocations ✅ (proof: verify_facts, 31 DLLs). In the
  process they are relocated: e.g. `SegaLogo.dll` at `0x02d90000`,
  `Title.dll` at `0x02df0000` ✅ (hook events, tests/oracle).
- **`MainMode.dll` is the MODE SELECT menu, not the race** ✅ (2026-10-24,
  hook load events: loaded at step 804 when MODE SELECT appears, freed when
  a mode is chosen). The sr2-patcher notes call it "the race"; that is
  wrong. **The race runs in the exe**: after the replay gallery frees
  `ReplayGallery.dll`, no DLL is loaded and the race plays ✅ (same proof).
- Fixed 60 Hz simulation step, no `Sleep`, spin on `QueryPerformanceCounter`
  ([runtime.md](runtime.md)) ✅.
- The three CPU builds (x87, SSE, 3DNow!) compute physics differently;
  replays are not portable between them 🔶. Only the Pentium III (SSE)
  build is targeted.

## Screen sequence at start-up ✅

Measured with the test hook (step = simulation step, lockstep clock),
`tests/oracle/scenarios/probe.txt`:

| Step | Event |
|---|---|
| 0 | first simulation step; the RNG has already been drawn once (state `0x41c67ea6` = 1·`0x41C64E6D`+`0x3039`) |
| 4 – 191 | `SegaLogo.dll` |
| 192 – 409 | `VendorLogo.dll` |
| 410 – 1626 | `Title.dll` ("PRESS ENTER KEY"); RETURN at 700 leads to MODE SELECT |
| 1666 → | `advtelop.dll`: attract demo, when nothing is pressed |
| 804 → | `MainMode.dll` = MODE SELECT, after RETURN at 700 |

MODE SELECT entries, top to bottom: ARCADE, 10YEAR CHAMPIONSHIP, TIME
ATTACK, 2PLAYER BATTLE, MULTI-PLAYER, RECORDS, REPLAY GALLERY, CAR SETTINGS,
CAR PROFILES, OPTIONS, EXIT ✅ (screenshot). REPLAY GALLERY (7th) loads
`ReplayGallery.dll`; it lists the `.SR2` files of the game folder ✅.

## Builds

`data1.cab` (InstallShield 5) holds the base build (x87) and two
replacement groups, *PentiumIII Modules* (SSE) and *AMD Modules* (3DNow!),
each replacing the same six files: the exe, `AdvTelop.dll`, `Champagn.dll`,
`MSelect.dll`, `MUSASHI\MGameGL.dll`, `MUSASHI\MGLBackground.dll` 🔶.

| Build | Disc (Redump) | Size | exe MD5 | Linked | Version |
|---|---|---|---|---|---|
| **European (target)** | EI-1183-1 | 1 469 952 | `51b3da97c3c73611d3516b65bb684cb5` ✅ | 21 Oct 1999 ✅ (timestamp `0x380e75fb`) | 2.0.0.8 = Japanese UPDATE250 🔶 |
| American | 40924-0919 | 1 472 000 | `90d1f25110781707a888475ca37e9240` | 3 Oct 2000 | 2.0.1.1; relink of the European, + 1024x768 behind `0x4efa1c` |
| Australian (= Japanese HCJ-0145) | MK-85078-40 | 1 754 624 | `84c95aed1b8cd8402fcff98f1687df7b` | 3 Jun 1999 | 2.0.0.2; +259 KB code, Win9x check |
| Japanese DigiCube/MediaKite | DWRPD-00081 | 1 469 952 | `5c0242443ea289d3d461b15eddb63388` | 29 Nov 1999 | 2.0.0.9; European recompiled, code after `0x444130` shifted −0x10 |

The non-target rows are 🔶 (sr2-patcher `BUILDS` table); they are
regression builds for later (rules.md #26). Address mapping between builds:
[address-map.md](address-map.md#other-builds).

## Files of the target build

All ✅ (proof: verify_facts, on the `.bak` originals of `games/Raw_Comparison`). These are the source build's hashes; the patched target's are in `manifest/builds.toml`.

| File | Size | MD5 |
|---|---|---|
| `SEGA RALLY 2.exe` | 1 469 952 | `51b3da97c3c73611d3516b65bb684cb5` |
| `MUSASHI\MGameD3D.dll` | 86 016 | `201a9cc68096231eebcd602a65b7af6e` |
| `MUSASHI\MGameGL.dll` | 601 600 | `3d095385ece996088381dd77a0f5f954` |
| `MUSASHI\MGLBackground.dll` | 579 584 | `e7cc2a9f084a39c6f119fa1a1d769e30` |
| `MUSASHI\MGAudio.dll` | 57 344 | `b05b9c8e84e8a5b051045e48ea9d6bab` |
| `MUSASHI\MGSound.dll` | 86 016 | `a9698c1d866a34cd632c8d6e7e8f5fbb` |
| `MUSASHI\MGInput.dll` | 90 112 | `7aa0b3aede10fd247835ad346c2ecee8` |
| `MUSASHI\MGNetWk.dll` | 121 344 | `0a9f86f51aa5b864bb56340cacd2b4a5` |
| `Options.dll` | 767 488 | `25c523277608e7cf2491ee8c67dd7fce` |
| `Title.dll` | 637 952 | `b1c6ea70b15cc41752c630ae0fb0cf0c` |
| `ReplayGallery.dll` | 792 576 | `f0db027aa72f43d146859eaef51d74f0` |
| `Record.dll` | 1 146 880 | `55c64552367b99ad246b7b3b3dbd5fa1` |
| `AdvTelop.dll` | 636 928 | `977dd8801a281e987c4503c9fb2f8778` |
| `Champagn.dll` | 699 392 | `b8dbfe718eef561f12c99223ba7b9ec4` |
| `MSelect.dll` | 1 137 152 | `1e6f713c39efb1558c79b795754d6e3a` |

The complete list (every module with base, role and MD5) is machine data:
[`analysis/modules.toml`](../../analysis/modules.toml). `BINDATA` of a stock
full install holds **3 554 files** ✅ (proof: verify_facts; the 3 583 quoted
in the research notes counted a patched install: +25 `.bak`, +4 lobby
BMPs). 31 `.REP` demos: 19 in `BINDATA/CAR`, 12 in `BINDATA/ADV` ✅.

## Modules and exports ✅

(proof: verify_facts and pefile, 2026-10-24)

| Module | Exports | Imports (DLLs) |
|---|---|---|
| `SEGA RALLY 2.exe` | — | WSOCK32, WINMM, KERNEL32, USER32, GDI32, ole32, IMM32 |
| `SegaLogo`, `VendorLogo`, `Title`, `MainMode`, `Options`, `Record` | `_SegaLogoInit@4`… `_TitleInit@4`… `_MainModeInit@4`… `_OptionsModeInit@4`… `_RecordModeInit@4`… (Init/Exec/Draw/End) | KERNEL32, USER32, (ole32) |
| `MSelect` | `_ModeSelectInit/Exec/Draw/End@4` (car and course selection) | KERNEL32, USER32 |
| `ReplayGallery` | `_GalleryModeInit/Exec/Draw/End@4` | KERNEL32, USER32, ole32 |
| `AdvTelop` | `_AdvTelopInit/Exec/Draw/End@4` | KERNEL32, USER32 |
| `Champagn` | `Init`, `Exec`, `Draw`, `Quit`, `CreateCamera` | KERNEL32, USER32 |
| `miscdll` | `CheckCab`, `CheckKatmai`, `CheckUK` | KERNEL32 |
| `spcArcdll` | `CheckArchiveFile`, `GetCmpFileList`, `GetCmpFileNum`, `ReadArchiveFile`, `ReadCompressedFile`, `spcAchiveEnd` | KERNEL32 |
| `PASSWORD` | `WritePassword` | KERNEL32 |
| `MSG_*`, `SR2_MSG` | — (resources only) | KERNEL32 |
| `MUSASHI\*` | `DllGetClassObject`, `DllCanUnloadNow`, `DllMain`, `DllRegisterServer`, `DllUnregisterServer` (+ `_CreateGameNetwork@4` in MGNetWk) | MGameD3D: DDRAW; MGInput: DINPUT; MGSound: DSOUND; MGAudio: WINMM; MGNetWk: DPLAYX |

Modules no game scenario executes ✅ (read 2026-10-26, patched build;
none of them was ever loaded during a substituted run):
- `miscdll.dll`: loaded by the exe's CPU check `0x444be0` at start-up
  (`CheckKatmai`), before the test hook exists (it is installed at the
  first DirectInput call): its code runs, but before any substitution can
  be installed. Its test is level 2 (Unicorn, recomp-tests.md).
- `spcArcdll.dll`: a Debug build (`E:\RallyRH\spcArcdll\Debug`); no other
  module names it: the game never loads it.
- `MUSASHI\SR2.dll`, `MEvent.dll`, `MStream.dll`: docs/game/musashi.md
  (the launcher's page; created by no code; streamed sound only).
All are catalogued, lifted and compiled like the others.

The message DLLs ✅ (read 2026-10-26, patched build): the seven have the
same `.text` (one SHA-256), a statically linked multithreaded C runtime
and no export; their strings are resources. The exe names only
`SR2_MSG.DLL` (`0x427340`, at start-up, before the hook is installed:
LoadLibraryA through `0x46cd80`, handle at `0x4d691c`); no module names
`MSG_E` … `MSG_S`, and SR2_MSG.dll is byte-equal to none of them (🔶 the
installer copies the chosen language over it). Its DllMain does not call
`DisableThreadLibraryCalls`: it runs at every thread start and end. The
seven are catalogued and lifted like every module (93 functions each);
only SR2_MSG's code can run.

Note the export names: `MainMode.dll` exports `_MainModeInit@4` but is the
mode-select screen, while `MSelect.dll` exports `_ModeSelectInit@4` and is
the car selection ✅ (seen running 2026-10-26: ARCADE, TIME ATTACK,
10YEAR CHAMPIONSHIP, 2PLAYER BATTLE, CAR SETTINGS and CAR PROFILES load
it, `traces/menus/`; its screens SELECT CAR, then SELECT TRANSMISSION,
`traces/menus/ta/shots/`).
