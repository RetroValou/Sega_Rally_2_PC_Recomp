# Runtime behaviour: start-up, files, frame loop, determinism

Marks as in [overview.md](overview.md). Addresses: European P3 exe.

## Start-up contract 🔶

1. `0x427450`: opens `SR2.CFG` beside the exe (`GetModuleFileNameA`); **the
   file must exist**.
2. `0x4274e0`: scans drives (`GetDriveTypeA == DRIVE_CDROM`, volume label
   `SEGARALLY2`, file `X:\DISKID.2`); `0x4273c0` wraps it and shows "insert
   the disc" on failure. Bypassed by the `nodisc` patch.
3. `0x444be0`: CPU check, `LoadLibrary("MISCDLL.DLL")` → `CheckKatmai`
   (CPUID FPU+MMX+FXSR+SSE, then an SSE instruction under SEH). Any x86 since
   1999 passes.
4. `0x426ea0` / `0x427240`: picks the DirectDraw device named in `SR2.CFG`;
   warns under 4 MB free video memory (`nocardwarn` skips it).
5. `0x440370` 🔶: mutex `SEGA RALLY 2`, `CoInitialize`, 128 KB work block.
6. MGInput is created during init: the test hook (proxy `dinput.dll`) is
   loaded **before the first simulation step** ✅ (hook event at step 0).

The 9 `CoCreateInstance` sites of the exe are `0x421399` (MGameD3D),
`0x4215b3` (MGameGL), `0x43ff91` (MGNetWk), `0x46de05` (MGAudio), `0x46e7a5`
(MGSound), `0x47ee37`, `0x47ef4b`, `0x47ef87` (MGInput, MGameReg),
`0x484b84` (MGLBackground) ✅ (proof: verify_facts for the addresses; the
mapping to servers is 🔶). Without COM registration every call fails; the
patcher writes an external manifest (`SEGA RALLY 2.exe.manifest` +
`MUSASHI\MUSASHI.manifest`), which is what lets one Musashi DLL be swapped
for another (or for a proxy) without touching the exe ✅ (used by the hook).

## What start-up leaves ✅

The code before the first step runs before the hook exists, so it is compared by
what it leaves (`tests/oracle/startstate.py`, 2026-11-02, patched exe): the exe's
writable sections at step 1, 411 648 words, two oracle runs and one native run of
`probe`. Differing words: 5 differ between the two oracle runs, 642 are in the noise
map, 3 look like pointers on both sides, 27 are read below, none is left.

| Words | What they hold (🔶 from the code that touches them) |
|---|---|
| `0x4d5e18`, `0x5088ac`, `0x5a2434` | the window handle |
| `0x4e67e8`, `0x5088b0` | hook and accelerator handles |
| `0x5a26fc` | the previous IME context: `0x428a20` gives it back to `ImmAssociateContext` only if it is not 0 |
| `0x4d6ac8` | free video memory |
| `0x4e687c`, `0x4e68e0` | a surface description's flags and caps |
| `0x59fc3c`–`0x59fc48` | the Windows version, read by the CRT: 6.2 under Wine, 5.1 natively |
| `0x59fd90`, `0x59fdd8`, `0x59fe04` | the CRT's choice of wide or ANSI string calls: the two builds take different paths here |
| `0x505234` and 5 more; `0x4efa44` and 4 more | stack words never set, copied into tables: the values are whatever was on the stack |

Not covered: the heap, the DLLs' data, code that leaves nothing in these sections, and
what these words change later other than through the traces, which stay equal.

The CPU check `0x444be0`: when `CheckKatmai` does not answer 1 it shows a message and
returns -1. Native runs go on to their race, so the lifted `miscdll` answers 1 on this
CPU. The exe names neither `CheckCab` nor `CheckUK`.

## Configuration and saves 🔶

- `SR2.CFG` (100-byte block, original): device name at `0x00`, capability
  flags `0x20..0x34`, frame-budget multiplier at `settings+0x40` (1 or 2,
  copied to `0x4b2354`), resolution choice at `+0x50` (640x480 / 800x600),
  disc flag `+0x5c`, language `+0x60` (from `GetUserDefaultLangID`).
  Read at `0x427740` into `[0x50afe0]`, written back at `0x427880`.
- With `noregistry` (forced by the patcher, used in `games/Raw_Comparison`)
  the block moves to `SR2.DSP` and `SR2.CFG` becomes text.
- `SR2_SAVE.DAT`: settings and records, obfuscated (routine `0x44f710`).
- `MPDATA.DAT`: network profiles; `MPDATA.TMP`: lobby surface save.
- These five files are what the game writes; the test harness restores them
  before every run ✅ (`tests/oracle/common.py`, `MUTABLE`).

## File loader 🔶

`0x476a50` opens `<dir>\<file>` in three tries: loose
`<exe dir>BINDATA\<dir>\<file>`, then `<exe dir>BINDATA\<dir>.CAB`, then the
disc's `BINDATA\<dir>.CAB` (`cabinet.dll`, FDI). **A loose file always wins**:
a full install never opens the disc for data. Format strings at
`0x4cf1f8`–`0x4cf304`. Object built at `0x476260` (`+0x108` exe folder, `+0x4`
disc root), kept at `0x54d188`.

## Frame loop ✅

Read on the binary 2026-10-24 (proof: verify_facts and capstone listings of
`0x4280a0`, `0x4287f0`).

```
0x4280a0  one drawn frame (no direct call site: called indirectly)
  [obj+0xc]->vtbl[+8]()          input update
  0x428000()
  0x4287f0  frame gate (its only caller is 0x4280b4)
     if not RUNNING [0x4d6a3c]:   step 0x470fd0                     (menus)
     else: if not PAUSED [0x4d6a6c] and not DEBUG [0x5a2660]: step 0x470fd0
           Present: MGameD3D vtbl+0x80, then +0x88
           catch-up: while elapsed > k·budget and k < 5 and CATCHUP [0x4d6930]:
                input update, step 0x470fd0                         (≤ 4 extra)
           network: one extra step if [0x4eaca8] (machine behind)
     spin on the clock (0x4287a0: QPC, timeGetTime fallback) until elapsed > n·budget
     last = now
  [obj+0xc]->vtbl[+4](); [0x50b124]->vtbl[+0x14]()
  draw: root tree 0x470ff0, HUD …, end (MGameD3D +0xa0)
```

- **Step = `0x470fd0`**, the scene-tree update: walks the task list at
  `[root+0x10]` (`0x471010`), calling each node's `vtbl[+4]`. It is called
  directly at 6 sites ✅: four in the gate (`0x428805`, `0x428820`, `0x428888`,
  `0x4288ca`) and two in the race code (`0x417da2`, `0x417dd5`). The race
  manager updates **its own subtrees** with it: during a race there are about
  three calls per gate step ✅ (measured: with only gate calls counted, the pad
  update runs exactly once per step). The test clock counts gate calls only.
- Budget: `QueryPerformanceFrequency / 60` (166 666 ticks at Wine's 10 MHz ✅,
  read in the `frametrace` log header before that patch was removed from
  the target), times `n` = `[0x4b2354]` (1 or 2).
- The patched target leaves the gate `0x4287f0`–`0x428912` as stock ✅
  (`docs/game/patcher.md`).
- Up to 4 catch-up steps per drawn frame (`cmp ebx, 5` at `0x4288b0`) ✅; they
  run without drawing. The research notes' "up to 5 steps per frame" and the
  patcher's "up to four extra" say the same thing.
- On Wine with software rendering (llvmpipe) a race frame takes longer than
  1/60 s to draw: in real time the gate catches up about two steps out of
  three during races ✅ (counters: 2 400 steps, 850 drawn frames).

The gate is rewritten in C in every build by default (`SR2_GATE`, owner 2026-11-13):
docs/game/hle/exe/gate.md, with the smooth pacing of options `catchup=2` (the game's own
pacing in every lockstep run).

### Frame pacing changes the state ✅

Measured 2026-10-24 (`tests/oracle/compare.py` on runs of the SALU replay):

- With the wall clock at 1x and at 4x (catch-up pattern differs), the menus
  and the first 2 000 race steps are identical, but the **RNG diverges at step
  2072** and the car object at 2073.
- The extra RNG draws come from one call site, `0x424edb` in the particle
  update `0x424e90` (vtable slot at `0x49b4e0`, called from `0x4242c6`): it
  moves 20 particles of `0x28` bytes at `this+0x440` and adds
  `(rand()-0.5)·k` to each. The number of live particles depends on which
  steps were drawn.
- `car+0x248` is a flag written by drawing (0/1 depending on whether the step
  was drawn) ✅ (byte diff of two dumps).
- **The car physics does not depend on pacing** ✅ (2026-10-24, current
  target, `tests/oracle/scenarios/study/salu_pacing_1x.txt` / `_4x.txt`: the
  whole SALU replay, 12 110 steps, wall clock 1x = 5 116 drawn frames vs 4x
  = 3 005, i.e. 2.37 vs 4.03 steps per frame). Identical on **every** step:
  position `car+0x24` (x y z), velocity per step `car+0x2c4`, the 8 wheel
  values `car+0x24c`, the block `car+0x440..+0x700`, the race time, laps
  and sectors. Different: the RNG from step 2072 (10 039 steps), the draw
  flag `car+0x248` (90 steps from 1435) and the whole car object (10 041
  steps from 1435: other fields, not located ❓).
- Car fields found ✅ (dumps of steps 3000, 3001, 3060): `+0x24` position,
  `+0x40` the previous step's position, `+0x2c4` velocity per step (=
  position difference), `+0x158` and `+0x2b4` copies of the position,
  `+0x7b0` the sector record (`docs/game/replays.md`).
- 🔶 The particle block is said to be at `this+0x440` of the particle
  update; `car+0x440..+0x700` is identical at 1x and 4x, so that `this` is
  probably not the car object.

Consequence (design D6): all comparisons run in **lockstep** — one step per
drawn frame, which is what the original does on a machine that draws at
60 Hz: the RNG is part of the compared state and depends on pacing. With
lockstep, three runs of the SALU replay are identical over 12 110 steps ✅.
Because the physics does not depend on pacing, a replay recorded in real
time (SALU under Proton) still plays to the same times in lockstep ✅.

## Random generator ✅

One linear congruential generator, `x = x·0x41C64E6D + 0x3039`, state at
`0x4cdc20`, initial value 1 in `.data`, never reseeded (proof:
verify_facts). `0x46b5f0` returns `(x >> 16) & 0x7fff`; `0x46b610` returns a
float in [0,1) from bits 8–22. 44 direct call sites to the first, 18 to the
second ✅. Drawn once before the first step ✅. Consumers include the particle
update (`0x424e90`) ✅ and the AI or effects code at `0x404e1c`, `0x4063b0`,
`0x414963` 🔶.

## Threads 🔶

The exe has one thread of its own, low priority, interpolating a colour
gradient (`0x428420` → `0x428510`, `0x4709d0` `CreateThread`); it does not
call the RNG. `MGAudio` creates a thread per CD command; `MStream` and
`MGNetWk` have their own. No thread in the game logic.

Measured 2026-10-25 (hook counters on `0x451c80`, `0x41f230`, `0x4709d0`,
probe and SALU; `traces/threads/`): none of the exe's two `CreateThread`
sites runs after the hook is installed (at the first DirectInput call);
the second start routine, `0x41f230`, created by `0x451c80` when
`[[0x50afdc]+0x2c]` is 0, ends with `ExitThread` (probably the network
side, not reached). Wine's `+thread` log of probe: every line from the
game's main thread but Wine's own (rpcrt4, dinput worker, `wined3d_cs`).
A thread created before the hook is installed would not be counted: the
substitution bridge's second-thread counter checks it at run time.

Measured 2026-10-26 (that counter, probe with every module substituted,
`traces/ts_all/`): the exe, 0 entries from another thread; MUSASHI's DLLs
are entered from threads other than the first that entered them: MGAudio
2 446, MGInput 6, MGameReg 5, MGameD3D 5, MGameGL, MGSound, MGNetWk and
MGLBackground 2 each. The bridge gives each thread its own block
(docs/testing/recomp-tests.md level 3); a native build (M3) must say on
which thread each of these runs.

## Code integrity ✅

Neither the exe nor the DLLs checked write their known code at run time
(`tests/oracle/integrity.py`, patched build, 2026-11-02, oracle runs of `menus`, `arcade`,
`attract` and `champ10_1`; DLLs relocated to their base and compared at the end of each stay). The
exe's `.text` (603 850 bytes) and 19 DLLs show no change in any function of `analysis/`
or `study/candidates/`, the hook's int3 sites left out.

What changes lies outside those functions, in the patcher's `.sr2` sections, so 🔶 its
variables: exe 109-117 bytes (the first ones at `0x63c3b0`, past its last function, which
ends at `0x63b6aa`), MGAudio 207, MGInput 1 130, MGameD3D 38-82, MGameGL 7-23. Code in
`.sr2` that no list knows would be counted as data here.

Modules not covered: those these four scenarios do not load, and those gone before the
hook (`miscdll`, compared by what it leaves: § What start-up leaves).

## Floating point 🔶

- The game code (`0x401000`–`0x47ffff`) only stores `float`: ~5 300 `fld/fstp
  DWORD`, no QWORD/TBYTE, no `fldcw`; 9 transcendental instructions
  (`0x46b568`, `0x479670`–`0x47a303`). The C runtime part uses doubles.
- The game asks `DDSCL_FPUSETUP` (24-bit x87 precision on Windows); **Wine
  ignores it** and computes at 53 bits. The `.REP` demos (recorded at 24 bits)
  play normally under Wine (by eye). Measured sensitivity: ❓
  (study/questions.md).
- The P3 build also has an SSE work buffer, section `MGAMEMAT` (512 KB) ✅.

## Other facts 🔶

- No code generated at run time: `VirtualProtect` has one caller
  (`0x4699e0`, car loading, data protection).
- `RaiseException` only in the C runtime; `__CxxThrowException@8` has no
  caller; no `setjmp/longjmp`. SEH frames only clean up.
- `cabinet.dll` is loaded by the file loader but no `MSCF` file exists in an
  installed `BINDATA`.
- `RallyDebug.ini` and the debug overlay (`0x428140`, `NagaSp` of
  `DebugDLL.DLL`) are unreachable in retail. ✅ for the overlay and the debug pause
  (2026-11-11, read in the lift): [0x4e68f8] (the overlay, a branch of 0x4216a0) is written
  only at 0x427376, after `DebugDLL.DLL` and `NagaSp` load (0x427340); [0x5a2660] (0 in the
  exe; set, the frame gate 0x4287f0 skips the step: a pause) only by 0x426df0, which needs
  `NagaSp`; the installed game has no `DebugDLL.DLL`
  (docs/game/hle/exe/visibility.md « Who reads the draw counters »).
