# The Game HLE routines: what they compute

One page per subsystem, as `src/hle/` and (later) `src/game/` are split
(src/hle/README.md « Files »). Each page is the written specification a
readable kernel is written from (rules.md « Readable layer » 5): what the
routine computes, its inputs and outputs, the contract its shim keeps, the
checks that prove the description, its measured weight. The list of the
routines, their cores and short lines: `analysis/hle/registry.toml` and the
table generated from it in src/hle/README.md.

How to read a page: written from our analysis (addresses, offsets, the
computation in words; no instruction or listing of the target). ✅ on a
« Computes » means the shim written from that description gives the lifted
code's registers, flags, memory and x87 window call by call (`GAMEHLE=check`)
over the runs its « Check » names. « Calls » is how often it runs (🔶 an
estimate); measured weight and gain are in the registry.

| module | pages |
|---|---|
| exe | [terrain](exe/terrain.md), [matrix](exe/matrix.md), [visibility](exe/visibility.md), [crt](exe/crt.md), [grid](exe/grid.md), [objects](exe/objects.md), [fade](exe/fade.md), [sprites](exe/sprites.md) |
| MGameGL | [lighting](MGameGL/lighting.md), [cull](MGameGL/cull.md), [mesh](MGameGL/mesh.md), [widescreen](MGameGL/widescreen.md) (sr2-patcher) |
| MGameD3D | [draw](MGameD3D/draw.md) (sr2-patcher) |
| MGInput | [pad](MGInput/pad.md) |
| Title | [bgrow](Title/bgrow.md) (sr2-patcher) |

## Checks over several routines

Check of the MGameGL pair (2026-11-03, with `sse_cvt_i32` first): probe more than
1 048 576 calls, arcade more than 20 971 520, SALU more than 17 825 792: 0 differ.

All five with `hle_cvt_i32` (2026-11-03, `GAMEHLE=check`; the log's counts are per
routine): arcade 42 991 616 calls, SALU 97 517 568 (`0x10003e30` 20.7 M and 76.8 M,
`0x1000c850` 14.5 M and 18.4 M, `0x10003bf0` 1.0 M and 2.1 M, `0x1000c5f0` alone
6.7 M and 0.2 M; `0x478390` as above): 0 declined, 0 differ. With `GAMEHLE=1`: the
traces of arcade, SALU and menus equal to the exact build's and every shot equal
(5/5, 5/5, 9/9).

The round of 2026-11-06 (exe 0x4810b0's fast loop, 0x4547b0, 0x45d4a0, 0x454cf0's
helpers inline): check champ10_1 0x4547b0 5 941, 0x45d4a0 95 502, 0x4810b0 1 026 580
calls, 0 differ (0x454cf0 and 0x46cfc0 only their known check artefacts); arcade
3.1 M and SALU 2.1 M checked calls, 0 differ; GAMEHLE=1 (build/linux_fast, FAST=1):
probe, menus, arcade, SALU traces equal to gc_* and shots 7/7, 9/9, 5/5, 5/5 equal to
h4_*, gate 1 24/24; champ10_1 trace equal to h4 and 6/6 shots (traces/f5_*, fc5_*,
f4_champ10_1).
