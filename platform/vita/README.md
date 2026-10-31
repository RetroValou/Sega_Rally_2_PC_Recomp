# platform/vita — the PS Vita test build

The owner's early test of the port (2026-10-31; docs/design.md §7 M6, an
exception to the milestone order). The same lifted game as `platform/linux`;
`src/` is unchanged.

```bash
make -C platform/vita -j8        # build/vita/sr2.vpk (VitaSDK in /usr/local/vitasdk)
```

| File | What |
|---|---|
| `main.c` | starts in `ux0:data/sr2` (the game's files, copied there by the user from their own install), stderr to `ux0:data/sr2/sr2.log`, the newlib heap (192 MB) and an 8 MB main stack |
| `hal_vita.c` | the buttons as the game's keyboard (bindings of the test install), vitaGL's context for `platform/gl/gfx_gl.c` |
| `Makefile` | the exe's lift, each DLL's lift as one relocatable object (no dlopen), win32hle with the guest window (pcrecomp PCR-20, 128 MB) and PCR-21, `src/dx6`, the shared files of `platform/linux` (modules, shims, harness), the `.vpk` |

`--undefined=pthread_cancel` in the link is required: without it
libgcc's emulated TLS shares every `__thread` between threads (main.c
checks it at start and refuses to run otherwise).

How it differs from Linux: the guest's memory is a heap window (PCR-20),
the DLL lifts are linked in, the float mode is portable (design D10: no
SSE estimate of the host, so replays are "close", not bit-exact), no
network (PCR-21: Winsock answers nothing), no sound yet, no joystick
offered to the game.

**Licence:** this binary links vitaGL, vitaShaRK (LGPL-3.0) and
SceShaccCgExt (GPL-3.0), the owner's exception to rules.md #11: it is
GPL-3.0 when distributed. It also holds the lifted game code
(game-derived, rules.md #8): the `.vpk` is for the owner's own console,
never published.

On the console: VitaShell to install the `.vpk`, `ur0:data/libshacccg.suprx`
(vitaGL's shader compiler), the game folder copied to `ux0:data/sr2`:
the contents of `games/Raw_Comparison/` (the patched game, the
recompilation target), `SEGA RALLY 2.exe` directly in `ux0:data/sr2/`;
the `*.bak` can be left out; `music/` (394 MB) must be there, or the
`music` patch falls back to the CD (MCI: answered "no device", PCR-22, a
path no test has run). The
application writes `ux0:data/sr2/sr2.log` from its first instruction on
(it creates the folder): a missing exe is said there.

Controls: d-pad arrows (UP gear down, DOWN gear up in a race), cross and
START enter, circle escape, R accelerate, L brake, triangle view, left
stick steers.
