# The quad draw with sr2-patcher's wide2d (MGameD3D, `.sr2` section)

What the routine computes ([how to read these pages](../README.md)). MGameD3D's quad draw
0x10005120 as sr2-patcher 0.9.1 left it: its first six bytes jump into the patcher's own section
`.sr2` (0x10017000, wide2d.asm, MIT), which scales the 2D and returns into the original draw at
0x10005126. Origin « patcher », counted as the game's (rules.md « Game HLE »). Why it matters:
the podium's 166 quads a frame cost the console 1.77 ms (run75, performance-facts §4j); at 640x480
(the oracle) the scaling is skipped, on the console's 960x544 it always runs.

## The object

✅ (the patched MGameD3D's bytes, 2026-11-25, disassembled: the self-locating call at 0x1001740b
gives ebx = BASE+0x17040, ebp = BASE; each field read at the instructions that use it):

| offset | what |
|---|---|
| +0x142d, +0x1448 | the trace flag and its lines left (both set: every draw reported) |
| +0x1634 | a .bg picture composed and waiting to be stretched in (the next draw blits it) |
| +0x1f38 | the race-HUD flag of the frame (set by the exe, cleared at the present) |
| +0x1f4c, +0x1f50 | the bar (side margin, picture pixels) and the scale of the draw in hand |
| +0x1f54 | the span bits of a centred draw (0x10000 a vertex at x < 0.5, 0x20000 at x ≥ 639) with the count |
| +0x1f80..+0x1f90 | the quad's extent x0, x1, y0, y1 and its width x1 − x0 |
| +0x1f9c | set while the patcher's own bar is drawn through this entry |
| +0x2288, +0x2408 | this frame's table of quad widths (16 entries of 24 bytes: width, quads, x0, x1, y0, y1) and its count |
| +0x2590 | the copy the draw takes (2 048 vertices of 32 bytes) |

The asm's data layout, counted by hand from its source, put the width table 12 bytes early
(0x227c): wrong, the bytes say 0x2288.

## `MGameD3D:0x10005120` — the quad draw

**Computes** ✅ (read on the patched bytes and wide2d.asm, 2026-11-25), `this, verts`, `ret 8`:
1. A pending .bg picture is blitted first; the bar's own draw (+0x1f9c) goes straight to 4.; the
   trace reports the draw.
2. Only when the format [BASE+0x1121c] is 0x1c4 (pre-transformed 2D) and the buffer
   ([BASE+0x123fc] × [BASE+0x12400]) is not 640x480: the quad's width tallied (its extent; the
   table's entry whose width is within 1.0 counted and its extent widened, else a new entry while
   the table has fewer than 16), the four vertices copied to +0x2590.
3. scale = H / 480 and bar = (W − 640 · scale) / 2 in double, stored as floats. With vertices at
   both edges (x < 0.5 and x ≥ 639): x · W / 640, y · scale (a fade, a background). Else x · scale
   + bar, y · scale, the span bits stored, then the HUD anchoring (only with the HUD flag set) and
   the edge extension (only with vertices at one edge: tiles drawn out to the picture's edge, a
   picture's bar beside a strip). The draw's argument is replaced by the copy.
4. The original draw: [BASE+0x12764] += 6, the device [BASE+0x12564]'s DrawPrimitive (+0x70:
   device, 5, the format, verts, 4, the flags [BASE+0x11220]), its result into [BASE+0x11fc4],
   the draw counter [BASE+0x12d64] + 1.

Comparisons follow fcomp / sahf: unordered counts as below.

**Natively** (2026-11-25, owner: « occupe toi de la partie 2 »): src/hle/MGameD3D/wide2d.c
`hle_5120`, steps 2-4 for the plain draws and the centred or stretched quads; the stack words its
calls leave (tally's edi, find's return slot and ecx, bbox's ecx at esp − 0x20..−0x2c), the x87
three deep and back, registers and flags as the original draw leaves them. **Declines** a pending
.bg picture, the trace on, the bar's own draw, a quad at one edge only (extension), a centred quad
in a HUD frame (anchoring).

**Check** ✅ (2026-11-25, build linux_check15, traces/w2c_*): GAMEHLE=check arcade 64 632, SALU 71 427,
champ10_1 414 124 calls at 640x480 (the plain path) and champ10_1 424 524 at 1280x720
(tests/oracle/scenarios/study/champ10_1_1280x720.txt: SR2.CFG at 1280X720 through `#!put`, the
scaled path, the podium included): 0 differ. How many of the podium's quads it declines (one edge,
HUD frame) is not counted here: the console's probe shows what stays lifted.
