# sr2-patcher: what it changes, and what the project uses

[sr2-patcher](https://github.com/pairomaniac/sr2-patcher) 0.9.1 (MIT,
pinned in `extern/sr2-patcher`, tag `v0.9.1`, commit `6a13f59`) makes the
game run on modern systems by patching the original binaries. **Its
output is our recompilation target** (rules.md, goal; design D1, D8): the
game as patched with the list below is what we recompile, patcher code
included. It is not a
reimplementation; its notes are the main second-hand source of this
project (rules.md #12: leads, not facts, until checked on the `.bak`).

The project uses it for two things only:

1. **Building `games/Raw_Comparison`** (`scripts/patch_game.py`): install from
   the discs (`--install`), rip the music (`--rip`), then `--patch` with the
   keys of [`manifest/raw-comparison.toml`](../../manifest/raw-comparison.toml).
   `--patch` restores every other file from its `.bak`, so the folder holds
   the stock game plus exactly those patches ✅ (patcher output: only the
   exe, MGameD3D, MGAudio, Title and ReplayGallery are written; MGInput,
   MGSound, MGameGL, MGNetWk, Options, Record, AdvTelop stay stock).
2. **Reading its notes and code** for addresses and behaviour (MIT: may be
   lifted with its notice, rules.md #11; only its documentation has been
   used so far).

## Patches applied in games/Raw_Comparison

Allowed: what the game needs to start and draw under Wine on Xvfb, and
crash fixes. Each key's reason is in the manifest. No diagnostic: they would
be recompiled as part of the target (design D8), and the test hook already
observes what they log.

`nodisc nocardwarn anymode anydepth zdetach texrange replayfree altab
restoreall texfmt textcolor surfmem noregistry windowed bgrow titlebg music
cdlevel`, and `-borderless` (forced by default, left out so the
game uses its own 640x480 window).

Excluded on purpose, because they change behaviour, timing, input path or
rendering logic: `widescreen*`, `resolution`, `hudlast` (draw order),
`loadhold` (holds the loading card 3 s: shifts every later step), `xinput`,
`dinput8`, `nogeneric`, `devices`, `pad*`, `replaypad`, `erasekey`,
`sortpad`, `tabmenu`, `mix`, `sfxlevel`, `sfxoptions`, `voldefault`,
`netplay`, `lobby`, `starting`, `depth32`, `altenter`, `clearsize`,
`win9x`, `mixerless`, and every diagnostic: `frametrace` (removed
2026-10-24: it patches the frame gate `0x4287f0`/`0x42890b` and reads the
clock once more per frame, rules.md #18), `d3dtrace*` (they need
`widescreen2d`), `gltrace` (needs `widescreen3d`), `voltrace`, `d3dinit`.

Caveat ❓: the allowed patches are believed not to change the simulation
(they touch start-up checks, surfaces, text colour, the CD and logging), but
this is not proven. `texfmt` changes the texture format order, so pixel
comparisons against a stock game on real hardware would differ; all our
comparisons are against this same folder.

## Diagnostics

None is in the target. For the record: `frametrace` writes
`logs\frames.log` (header `budget <ticks> qpc <0|1>`, then one line per
drawn frame) by hooking the gate's entry and exit; the other diagnostics log
to the debugger (`WINEDEBUG=+debugstr`). Frame and step counts come from the
test hook instead (`count frame 0x4280a0`).

Effect on the exe, measured 2026-10-24 (patched vs `.bak`): with
`frametrace` 159 bytes differed in the original image and `.sr2` was
`0xb75` bytes; without it, **150 bytes** differ (15 in the PE header, 135 in
the sections), `.sr2` is **`0x7ee`** bytes, and no byte of the gate
`0x4287f0`–`0x428912` is patched. The four patched DLLs are unchanged by
the removal (same MD5). SALU before/after (lockstep, 12 110 steps): RNG,
`car0b`, screenshots and every time identical; only heap addresses moved
(140 of the 144 differing `.data` dwords) and `car0a` (pointers, 🔶).

## Patch inventory (all builds) 🔶

| Group | Keys |
|---|---|
| start-up | `nodisc`, `nocardwarn`, `anymode`, `anydepth`, `win9x` |
| crashes | `zdetach` (DeleteAttachedSurface(NULL)), `texrange` (texture −128), `replayfree` (double free) |
| ALT+TAB | `altab`, `restoreall` |
| device scan | `dinput8`, `nogeneric` |
| window | `windowed`, `borderless`, `altenter`, `bgrow`, `titlebg`, `depth32`, `clearsize` |
| text | `texfmt`, `textcolor`, `surfmem` |
| HUD | `hudlast` |
| sound | `mix`, `sfxlevel`, `sfxoptions`, `mixerless`, `voldefault`, `music`, `cdlevel` |
| settings | `noregistry` (always) |
| widescreen | `widescreen`, `widescreen2d`, `widescreen3d`, `resolution` |
| gamepad | `xinput`, `devices`, `padmenu`, `replaypad`, `pagepad`, `erasekey`, `sortpad`, `padprompts`, `padtitle`, `padattract`, `padgallery`, `padoptions`, `tabmenu` |
| online | `netplay`, `lobby`, `starting` |
| loading | `loadhold` |
| diagnostics | `frametrace`, `voltrace`, `gltrace`, `d3dtrace`, `d3dtrace2d`, `d3dinit`, `netlog` |

The patcher refuses any file whose size and MD5 it does not know, and always
patches from the `.bak`: patching twice is patching once ✅ (observed).
