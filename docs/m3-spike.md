# M3 spike — the lifted game natively on Linux (2026-10-26)

The owner's re-plan (design §7) bounded a spike at two weeks: a Linux
executable running the lifted code to the title screen, with a trace
compared to the oracle, or a report of the blockers ranked by cost. It
reached the title on its first day, and further: the replays' traces
equal the oracle's, natively. This page is the report: what was built,
what was measured, what blocks the rest of M3, and the estimate.

## What was built

| Part | Where | Size | What |
|---|---|---|---|
| Win32 | pcrecomp `runtime/win32hle` (MIT, `extern/`) + PCR-16, PCR-17 | 119 changed lines | the 156 exe imports and every DLL's; PE loader; threads under one machine lock; COM; files |
| Host | `platform/linux/` (`main.c`, `modules.c`, `module_glue.c`, `shims.c`) | 364 lines | the 31 DLL lifts as `.so` files loaded with their DLL, DllMain, COM classes from the patcher's manifest, 7 imports win32hle lacked |
| DirectInput | `src/dx6/dinput.c` (written in platform/linux at the spike, moved since) | 240 lines | DirectInput 5 / 2A, keyboard and mouse, the scenario's keys |
| DirectX 6 | `src/dx6/dx6.c` | 605 lines | DirectDraw 4 / Direct3D 3 facade: every method with its exact argument count, surfaces in guest memory, the enumerations; draws nothing |
| Test harness | `platform/common/harness.c` | 203 lines | the hook's work natively: scenario, trace (`src/trace`, shared), lockstep clock on the exe's IAT, step at `0x470fd0` from the gate, counters |

Build: `make -C platform/linux` → `build/linux/sr2` and `build/linux/mods/`
(game-derived, never committed). Run: `tests/oracle/run.py <scenario>
--target recomp` (a slot's game folder, as the oracle).

## Measured ✅ (2026-10-26, this PC, no rendering)

| Scenario | Steps | Native | Under Wine | Trace against the oracle |
|---|---|---|---|---|
| probe | 2 401 | 1 s | ~3 min | identical |
| SALU (gate 1, 2) | 12 111 | 10 s | ~8 min (alone) | identical; **24/24 sector times, gate 1 met** |
| menus | 4 901 | 1 s | ~7 min | identical |
| attract | 31 701 | 39 s | ~60 min | RNG identical every step; cars 0 and 1 differ from 12139: **heap pointers only** (dumps at 12140) |
| arcade (owner's) | 16 418 | 17 s | ~40 min | RNG identical every step; cars 1–3 and the car table differ from 1418: **heap pointers only** |
| champ10_1 (owner's) | 24 374 | 33 s | ~52 min | the same, from 1429 |

Since 2026-10-27, with the noise map over whole races (688 car + 1 834
data masks, `docs/testing/oracle.md` § Noise map), **all six traces
equal the oracle's baselines natively** (`baseline.py check`, state
only; `traces/native3`): attract, arcade and champ10_1 included. The
differences above were heap pointers and one heap-dependent field
(car `+0x104` at the start of champ10_1's second race).

Attract at step 12140 (`traces/spike/att12140_*`): cars 0 and 1 equal
but 25 and 26 pointer dwords. Car 0's noise masks come from probe and
SALU; the attract's third demo uses pointer fields they do not list.
This also suggests 🔶 that question #18 (the attract "depends on the
environment" under Wine) is the same thing: unmasked pointers that follow
the heap layout, not a read that changes behaviour; not re-measured under
Wine with two environments.

Proofs: `traces/spike/*_native` against `traces/qual/` and `traces/requal/`
(`replay_metrics.py`, `baseline.py check`, `gate_salu.py`). Arcade and
champ10_1 at step 3000 (`traces/spike/{arc,ch}3000_*`, dumps of the four
cars): every dword equal but the heap pointers (25–30 per car, the
allocator's addresses: `0x017e…` under Wine, `0x1067…` natively) and
`car0+0x6f8` (noise already masked, question #13). The noise map masks
those pointer fields for car 0 only (`*0x4d64bc`); cars 1–3 and the table
exist only in races with opponents, which no noise-map scenario had.

Nothing else showed in the six runs: 0 `RaiseException`, 0 unimplemented
import, 0 unresolved indirect call or jump. The only class without an
answer is DirectPlay's lobby (`{2FE8F810-…}`): the network, "no network"
until M7 (rules.md #14).

## Blockers met and passed (in order)

DLLs mapped as data (PCR-16 hooks); COM classes (the manifest
`MUSASHI\MUSASHI.manifest`: probing every DLL handed MGInput's object to 16
classes); `CPUID` a no-op outside MSVC ("CPU Version error", PCR-16);
MGAudio's `.sr2` music thread start missed by the catalog (seed +
run-time proof); DirectInput (a facade; MGInput reads the device type from
GetCapabilities); IDirectDraw4 (the dx6 facade); DirectSound (answered as
the oracle's has no device, measured with `+dsound`); MGameD3D's `.sr2`
jump back `0x1000443a` (seed; a sweep of every `.sr2` found no other);
`QueryPerformanceFrequency` (win32hle 1 MHz, Wine 10 MHz: the exe derives
its frame budget from it); `VirtualLock`, `DisableThreadLibraryCalls`,
`TerminateThread`, `mixerGetNumDevs`. Detail: study/log/2026-10-26.md.

## SEH, C++ exceptions, threads, COM

- **Guest C++ exceptions:** the modules have exception tables (catalog
  seeds), but no scenario raised one natively (a throw would stop the run:
  win32hle's `RaiseException` ends it with a message). pcrecomp has the
  answer, `runtime/native32/eh32.c`: the throw dispatched from the guest's
  own fs:[0] chain and FuncInfo, landing pads generated by the lifter
  (`extern/pcrecomp/tools/lift/eh32.py`, `RECOMP_EH_ENTER`). Cost when a scenario needs it:
  port eh32.c to win32hle (it barely touches Windows) and relift with its
  option: ~3–5 days.
- **SEH (`__try/__except`):** frames are built (miscdll's CheckKatmai, the
  CRT) and never entered: no fault is raised by lifted code. eh32.c skips
  them; nothing to do until a run faults on purpose.
- **Threads:** MGAudio's music thread runs under win32hle's machine lock
  (one guest thread at a time, handed over at imports and loop back-edges),
  which keeps runs deterministic. `TerminateThread` leaves it running.
  Nothing blocks.
- **COM:** in-process servers from the manifest, through each DLL's lifted
  `DllGetClassObject`; DirectX objects are ours. Nothing blocks.

## What blocks the rest of M3, by cost

| # | Blocker | Why | Cost |
|---|---|---|---|
| 1 | **Rendering**: `src/dx6` on OpenGL (D11) | the facade draws nothing; ~90 methods, the fixed-function pipeline as our shaders, textures (1555 with bit 15 opaque), present; checked against the ddraw recorder's corpus and the oracle's screenshots | 4–6 weeks |
| 2 | **Input**: keyboard and **gamepad** from SDL (the game takes both, owner 2026-10-26) | **done after the spike (2026-10-26)**: SDL3 keyboard as DIK codes, gamepads as DirectInput joysticks (a virtual pad created and polled by MGInput), the scenario's keys also as window messages; a real pad in a race still to try | (1 week estimated, 1 day spent) |
| 3 | **Comparison hygiene**: the noise map for cars 1–3 and the car table; the attract's heap-dependent read (question #18) | without it arcade, championship and attract cannot pass `baseline.py check` natively although their behaviour matches; needs new masks, hence new baselines (rules.md #19, #20) | 2–4 days |
| 4 | **Window and present** | SDL window, 640x480 logical scaled; win32hle uses SDL2, D11 says SDL3: the choice of D9 below | 2–3 days (with #1) |
| 5 | **Sound** (M5) | answered "no device" as the oracle; win32hle's DirectSound path corrupted the exe's sound set-up (ebp wrong after a vtable call: a stack imbalance not located); MStream unknown | 1–2 weeks (M5) |
| 6 | Guest C++ exceptions | above; not met yet | 3–5 days when met |
| 7 | Fixed DLL bases (D12) | DLLs are relocated where win32hle finds room; works; the constant bases are an optimisation | 1–2 days, optional |

## Estimate

M3's exit criterion (title and menus natively on Linux, traces equal) is
met for the traces; what remains is the picture and the controls: **5–8
weeks**, dominated by `src/dx6` on OpenGL. M4 (replays match natively) is
already met for SALU (gates 1 and 2); it needs #3 and the `.REP` demos
(gate 3) on top: **1–2 weeks** after M3. These are estimates for one
person at this pace, not measurements.

## For D9 (win32hle or our own `src/win32`)

Measured in favour of keeping it: it answered all 156 exe imports at once;
two local patches (119 lines) were needed; its threads model is
deterministic; the traces match the oracle. Against: it calls SDL2 directly
(not through `src/hal`, D11's SDL3), and its DirectX and sound are not ours
to use (DirectDraw 2, software). Recommendation: keep win32hle for the Win32
base; `src/dx6`, input and sound stay ours; isolate its SDL use when the
window is done (#4). The owner decides (design D9).
