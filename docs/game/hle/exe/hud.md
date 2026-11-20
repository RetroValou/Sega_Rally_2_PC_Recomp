# The HUD (exe)

What the routines compute ([how to read these pages](../README.md)).

The race's head-up display: a frame of state calls around a list of element callbacks that
fill three vertex buckets, then the buckets drawn by texture. Read on the patched exe
(objdump of `SEGA RALLY 2.exe`, 2026-11-20); sr2-patcher's widescreen code sits in the list
walk (`0x4010d0` jumps to its `.sr2` section at 0x63c0ef for each callback).

## `exe:0x429d70` — `hud_draw`

**Computes** ✅ (read on the patched exe, 2026-11-20; GAMEHLE=check below) — plain `ret`,
no argument, once a race frame (from 0x63b9f5, sr2-patcher's frame code). Frame: `sub esp,
0x10`, then ebx, ebp, esi, edi pushed; locals at esp+0x10 (a saved state), esp+0x14 (another),
esp+0x18 a qword for `fild`. D is the state device `[0x50b118]` (MGameD3D), re-read before
every call; each call pushes its arguments, then D, through D's vtable (stdcall).

1. Saved: D's +0xa8 (0x1d, &local14), +0xa8 (4, &local10). Set: +0xf0 (1), +0xe8 (1), +0xe4
   (0), +0x108 (0), +0xfc (0), +0xf8 (0), +0xf4 (0), +0x124 (0). ebx 0 from here.
2. The renderer `[0x50b110]`: +0xf688 = 0; its `[+8]`'s +0x18 (0) (through that object's
   vtable).
3. D's +0x94 (0x1c4, 8). The buckets emptied: [0x5b23e0] = −16; [0x5b2454] = [0x5b2450],
   [0x5b245c] = [0x5b2458], [0x5b2464] = [0x5b2460]. `0x4010d0` (cdecl, 0x4e6948): the
   elements' callbacks fill the buckets. D's +0x94 (0x1c4, 8) again.
4. Three buckets, each two ranges of 32-byte vertices (begin, end) and a texture:
   ([0x5b2460], [0x5b2464]) and ([0x5b2448], [0x5b244c]) with [0x5b23e8];
   ([0x5b2458], [0x5b245c]) and ([0x5b2440], [0x5b2444]) with [0x5b23ec];
   ([0x5b2450], [0x5b2454]) and ([0x5b2438], [0x5b243c]) with [0x5b23f0]. Counts a, b =
   (end − begin) >> 5. Either non-zero: D's +0xac (texture); a non-zero: D's +0xc4 (begin,
   a, [0x5b2434] the shared index list, __ftol(a × 1.5 (the double at 0x49b688))), then the
   same for b. The fild's qword is the count, high word 0.
5. When [0x5b2250] is 4 or 5: the quad Q = [0x4e6a60]: +0x40 = +0 = 0; +0x60 = +0x20 =
   [0x4e6a50] + [0x4e699c]; +0x24 = +4 = [0x4e696c] + [0x4956f8]; +0x64 = +0x44 =
   [0x4e6a5c] − [0x4956f8] (each an x87 sum stored as float); +0x68/+0x48/+0x28/+8 =
   0x398a697b, +0x6c/+0x4c/+0x2c/+0xc = 0x44340000, +0x70/+0x50/+0x30/+0x10 and
   +0x74/+0x54/+0x34/+0x14 = 0xff000000; D's +0xac (−1); D's +0xc4 (Q, 4, [0x5b2434], 6).
6. Restored: D's +0xf4 (local10), +0xf8, +0xfc, +0x108 ([0x50b108]'s +0x34, +0x28, +0x30),
   +0xe4 (local14), +0xe8 (0), +0xf0 ([0x50b108]'s +0x2c).

Registers: ebx, ebp, esi, edi restored; eax, ecx, edx as the last call leaves them; flags of
`add esp, 0x10`. The x87 window: each fild / __ftol and each sum a push and a pop.

**Native** (fast builds, 2026-11-20): every call as the lifted code makes it (its arguments,
the registers it sets), the MGameD3D methods natively through `method_at` when they are
routines, `0x4010d0` through its lifted code (sr2-patcher's hook inside), __ftol inline.
Why: its lifted code is 13.6 KB on the PS Vita for 378 instructions run once a frame,
out of the instruction cache every frame (run78: 0.022 ms light, 0.091 ms heavy,
platform/vita/docs/performance-facts.md §4p). NEON: nothing to vectorise (state calls).

## `exe:0x42d5d0` — `hud_glyphs`

**Computes** ✅ (read on the patched exe, 2026-11-20) — `(out, items, n, x, y, glyphs)`,
cdecl, `ret`. n = 0: eax = out, nothing else (ecx pushed and popped). Else ecx's slot is the
counter, ebx, ebp, esi, edi pushed; for each item (0x34 bytes) and glyph index (4 bytes):
x0 = x + item+4 (kept on the x87 stack), y0 = y + item+8, x1 = x + item+0xc, y1 = y +
item+0x10 (each sum stored as float, y0, x1, y1 into the argument slots of n, out and
glyphs: the function's scratch); four vertices at out: (x0, y0), (x1, y0), (x0, y1), (x1, y1),
z 0x397ba882, rhw 800.0 (0x44480000); u, v from the glyph table T = 0x5aa820 + 0x14 ×
(item+0 + glyph), or 0x5ac274 for glyph 0x7fffffff: v0 (T+4, T+8), v1 (T+0xc, T+8), v2 (T+4,
T+0x10), v3 (T+0xc, T+0x10); the colours: vertex k's +0x10 = item+0x14+8k, its +0x14 =
item+0x18+8k − 0x1000000. out += 0x80. At the end eax = out, ecx = 0 (the counter popped),
edx the last colour word written, flags of the last `dec` (CF that of the last subtraction).

**Calls**: run78 Riviera heavy: 7 a frame, 0.051 ms own lifted.
