# Address map (European P3 exe, and DLLs at base 0x10000000)

Marks as in [overview.md](overview.md). ✅ entries are also machine data in
[`analysis/exe/symbols.toml`](../../analysis/exe/symbols.toml), with their
proof. 🔶 entries come from the sr2-patcher notes
(`extern/sr2-patcher/docs/MAP.md`, digest §13) or the research notes, not re-checked by us.
`FUN_xxxxxxxx` names of Ghidra are labels, not knowledge.

## Exe layout ✅

Image base `0x400000`, entry `0x488b46`, no relocations, linked 21 Oct 1999
(proof: verify_facts).

| Section | VA | Virtual size | Raw offset | Raw size |
|---|---|---|---|---|
| `.text` | `0x401000` | `0x936ca` | `0x400` | `0x93800` |
| `.rdata` | `0x495000` | `0x12df0` | `0x93c00` | `0x12e00` |
| `.data` | `0x4a8000` | `0xf91bc` | `0xa6a00` | `0x29400` |
| `STATUSDA` | `0x5a2000` | `0xaad` | `0xcfe00` | `0xc00` |
| `METERDAT` | `0x5a3000` | `0x10323` | `0xd0a00` | `0x10400` |
| `MYDATA` | `0x5b4000` | `0x3faf` | `0xe0e00` | `0x4000` |
| `ALIGN16D` | `0x5b8000` | `0x15a6` | `0xe4e00` | `0x1600` |
| `MGAMEMAT` | `0x5ba000` | `0x80000` | `0xe6400` | `0x80000` |
| `.rsrc` | `0x63a000` | `0x980` | `0x166400` | `0xa00` |

File offset in `.text` = VA − `0x401000` + `0x400`.

## Verified functions and data ✅

| Address | What | Proof |
|---|---|---|
| `0x4280a0` | one drawn frame: input update, `0x428000`, gate, draw | capstone listing; hook counter |
| `0x4287f0` | frame gate: steps, Present, catch-up (≤ 4), spin; only caller `0x4280b4` | verify_facts |
| `0x470fd0` | scene-tree update = **simulation step** when called by the gate; also nested from `0x417da2`, `0x417dd5` | verify_facts; hook (return address) |
| `0x471010` | walks a task list, calls each node's vtbl `+4` | capstone listing |
| `0x46b5f0` / `0x46b610` | RNG: 15-bit integer / float | verify_facts |
| `0x4cdc20` | RNG state (initial 1) | verify_facts |
| `0x444340` | pad update (virtual, pointer at `0x49b9d4`): replay or DirectInput | verify_facts; disassembly; hook counter |
| `0x483790` | read one replay frame (called by `0x444340` when replaying) | disassembly; hook counter |
| `0x444500` | DirectInput read into the pad object | disassembly (called from `0x444395`) |
| `0x424e90` | particle update (virtual, pointer at `0x49b4e0`); draws the float RNG at `0x424ed6` | verify_facts; hook `logcalls` |
| `0x4242b0` | calls `0x424e90` (at `0x4242c6`); first slot seen of vtable around `0x49b4c0` | hook `logcalls` |
| `0x4d64bc` | car table, one pointer per slot; car 0 non-null during races | hook trace |
| `car+0x248` | flag written by drawing (render state) | dumps at two clock speeds |
| `0x50b108` `+0x44` | race flags: bit 2 = replay, bit 3 = pad disabled | disassembly of `0x444340` |
| `0x4d6a3c`, `0x4d6a6c`, `0x5a2660`, `0x4d6930` | gate flags: running, paused, debug, catch-up allowed | disassembly of `0x4287f0` |
| `0x4b2354` | frame-budget multiplier n | disassembly of `0x4287f0` |
| `0x4eaca8` | network: one extra step requested | disassembly of `0x4287f0` |
| `0x5088ac` | game window (HWND) — used by the hook to post keys | hook (keys reach the game) 🔶 address from patcher, works ✅ |

## From the notes 🔶

Window and init: `0x426af0` RegisterClass, `0x426b80` window procedure,
`0x426bc5` WM_ACTIVATEAPP, `0x427600` main init (`0x427e05` → error box
`0x4404b0`), `0x427450`/`0x4274e0`/`0x4273c0` config and disc checks,
`0x427740`/`0x427880` SR2.CFG read/write, `0x4272b0` language,
`0x444be0` CPU check, `0x421330` D3D start (`0x421380` MGameD3D, `0x4215a0`
MGameGL, `0x4214f0` init struct at `0x4d5e18`), `0x4219f0` mode setter,
`0x421450` texture reload, `0x4216a0` viewport and FOV, `0x440370` WinMain
or equivalent.

Files: `0x476260` loader object (kept at `0x54d188`), `0x476a50` open,
`0x476b50` loose, `0x476bb0` cabinet, `0x4764e0` path, `0x476780` local
cab, `0x476ef0`/`0x476f00` disc root / exe folder, `0x474e80` `.mdl` load,
`0x476f40` resource loader.

Race: `0x4187b0` race draw state (`0x418b00` scene pass, `0x429d70` HUD),
`0x470ff0` root tree draw, `0x426930` fade node, `0x419af0` end of race
(sub-state 8), `0x41c8d0` start line, `0x417bd0`/`0x417d87` race network
exchange and the call that the patcher believed was MainMode's Exec,
`0x419306`/`0x41932d` pause, `0x41a9e0` two-frame transition (class
`0x49b138`), `0x448c70` sky and sea, `0x4261e0` remote car state,
`0x44b0c0`/`0x442b30` player / opponent car draw, `0x469f12` car creation.
Replays: `0x444860`/`0x444a50` record / play start, `0x44f530`/`0x44f6a0`
block copy / restore, `0x41b720`/`0x417990` demo load, `0x483570`/`0x483630`
container write / read.

Input and sound: `0x47eff0` input init, `0x47ef5e` MGameReg open,
`0x47f2d0` input wrapper update (vtbl `0x4a158c`), `0x47f5c0` keyboard,
`0x43f8e0` menu mask, `0x41fe20` WM_KEYDOWN text handler, `0x46e160` CD
volume, `0x46e210`/`0x46e260` sound pause/resume.

Data: `0x50afdc`/`0x50afe0` settings pointer / block, `0x50b108` current race
block (`+0x38` mode: 5 split screen, 6 network; `+0x54`/`+0x58` course
indices), `0x4d5e1c`/`0x4d5e20` width/height, `0x4d5e54` resolution mode,
`0x4d6e08` this machine's slot in network, car fields `+0x24c` physics block,
`+0x270` airborne, `+0x6d8`/`+0x6dc` frames since last hit, `0x4b12f0`
viewport rects, `0x4cfe90` scancode per menu bit, `0x4ef7c4`/`d4`/`e4` pad
level/previous/edge, `0x4edcb4`/`0x4d5e08` menu flags pad/keyboard,
`0x4eac0c`/`10`/`14`/`20` network objects, `0x4cc400` car name table,
`0x4bc398` LOD table, `0x49e078`–`0x49ed78` Musashi CLSIDs.

Correction: the notes put `SEGARALLY2`, `DISKID.2`, `SR2.CFG` at
`0x5a2978`–`0x5a29c0`; at `0x5a2978` the exe holds the string
`BINDATA\TENYEAR\11_1\11_1.dat`, `DISKID.2` follows a few bytes later ✅
(read 2026-10-24). The range is roughly right, the start is not.

MGameD3D (at `0x10000000`): `0x10002090` Init, `0x100025d0` cooperative
level and mode, `0x10003cf0` texture formats callback, `0x10004430` texture
release (no range check), `0x10004d50` Present (`+0x80`), `0x10007710`
surface restore (slot 16), `0x10007b30` off-screen surfaces. MGInput:
`0x10002300` device enumeration callback, `0x10003910` device init,
`0x10005390` keyboard poll ✅ (disassembly), `0x100056c0` device poll,
`0x10007100` config update, `0x100078b0` GetActionState.

## Other builds 🔶

| Item | European | American | Australian | DigiCube |
|---|---|---|---|---|
| Disc check (file offset) | `0x267c0` | `0x26a80` | `0x4b420` | `0x267c0` |
| `HANDLER` | `0x41fe20` | `0x41feb0` | `0x43fb50` | `0x41fe20` |
| `GAMED3D` | `0x50b118` | `0x50b218` | `0x575ae8` | `0x50b118` |
| `HWND` | `0x5088ac` | `0x5089ac` | `0x57327c` | `0x5088ac` |
| `SETTINGS` | `0x50afdc` | `0x50b0dc` | `0x5759ac` | `0x50afdc` |

DigiCube: European address − `0x10` for code after `0x444130`, European for
code before `0x442180` and for all data. None of this is trusted before it
is checked on that build's own bytes (rules.md #26).
