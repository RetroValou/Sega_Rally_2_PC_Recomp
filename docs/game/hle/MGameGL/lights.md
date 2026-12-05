# MGameGL's light manager

What the routines compute ([how to read these pages](../README.md)). Read 2026-11-16 on the
patched MGameGL.dll (capstone listings of 0x1000b190-0x1000b6f1 and 0x10003da0-0x10003fa4). The
point lights' use per vertex is [lighting.md](lighting.md) (0x1000c2d0).

## The manager

A COM-style object whose interface's vtable is at 0x10011330: +0 0x1000b190 (compares a 16-byte
id with two: a QueryInterface), +8 0x1000b230 (a count at +0x18 decremented, the object freed at
zero: a Release), +0x10 0x1000b290 (the lights' room allocated), +0x14 0x1000b6e0, +0x18
0x1000b6b0, +0x1c 0x1000b330, +0x20 0x1000b520, +0x24 0x1000b690, +0x28 0x1000b600 (one vertex
lit by the point lights: copied, 0x1000c2d0, its colours copied back). The object: +0x10 the
lights' room (the count given to +0x10, 0x1000b290), +0x14 the last method's result, +0x1c the
3D device (MGameGL's main object, whose vtable's +0xf8 is 0x10003da0 and +0x108 0x10003f40). The
state the draws read is in module globals ✅ (the listings):

| Address | What |
|---|---|
| `[0x10012964]` | the lights, 64 bytes each (the allocation rounded up to 32 bytes) |
| `[0x10012960]` | 64 bytes after the last light: the normal through the matrix, for 0x1000c2d0 |
| `0x1001295c` | the light count |
| `0x10012958` | the count of lights lit for the current mesh: 0 makes the draws 0x1000d290 / 0x1000d440 take their unlit path and 0x1000c2d0 return at once |
| `0x10012954` | 1 when a light has flag bit 2 (0x1000c2d0 then turns the normal) |
| `0x10012948` | the last squared distance 0x10003f40 measured (scratch) |

A light (64 bytes) ✅ (written by 0x1000b330, read by 0x1000b520 and 0x1000c2d0):

| Offset | What |
|---|---|
| +0x00 | the point through the current matrix (x, y, z), or for a directional light the matrix's translation |
| +0x0c | its reach (the description's +4) |
| +0x10 | a directional light's direction through the matrix's 3x3 (16 bytes) |
| +0x1c | the flags' low 24 bits; bit 31 « off for this mesh » (0x1000b520) |
| +0x20, +0x24, +0x28 | the colour's red, green, blue as floats (0-255) |
| +0x2c | the description's +8, copied |
| +0x30 | the reach squared; +0x34 its inverse |
| +0x38 | the weight 0x1000c2d0 computes per vertex |

## `MGameGL:0x1000b330` — light added (method +0x1c)

**Computes** ✅ (listing) — `(this, desc)` stdcall. The description: +0 a packed colour (blue in
the low byte), +4 the reach, +8 a word, +0xc the flags, +0x10 three floats. With no room (count
≥ this+0x10): this+0x14 = eax = 0x80070057. Else the next light L (L = lights + 64 x count):
flag bit 3, a direction: L+0 the current matrix's ([0x10012c68]) row 3 (16 bytes), L+0x10 the
three floats times rows 0-2, summed ((x row0 + y row1) + z row2, four lanes); else a point: L+0
(x row0 + row3) + (y row1 + z row2). Then L+0xc the reach, L+0x1c the flags & 0xffffff. Unless
flag bit 4, the device's +0xf8 (0x10003da0, the light's sphere against the near and far
distances, then the four side planes, 0x10003bf0) must answer non-zero; zero: this+0x14 = eax =
1, the light is left written but not counted. Then L+0x20..0x28 the colour's three bytes as
floats (x87 fild of a 64-bit integer), L+0x2c desc+8, L+0x30 = (float)(reach x reach) (x87),
L+0x34 = (float)(1 / that float) (x87, 53 bits), L+0x38 = 0; flag bit 2 sets [0x10012954]; the
count and the lit count one more; this+0x14 = eax = 0.

**Declines** a device whose +0xf8 is not 0x10003da0.

## `MGameGL:0x1000b520` — the lights chosen for a sphere (method +0x20)

**Computes** ✅ (listing) — `(this, sphere)` stdcall, `sphere` four floats x, y, z, radius. No
light: this+0x14 = eax = 0x80004005, nothing else. Else the lit count = 0, this+0x14 = 1, then
for every light (all of them, every call) the device's +0x108 (0x10003f40, inlined): the squared
distance d² = ((Lx - x)² + (Ly - y)²) + (Lz - z)² against (Lr + r)² (SSE, single precision);
beyond (d² > (Lr + r)², ordered) it returns -1.0, else stores d² at 0x10012948 and returns it
(x87). At or above 0.0, the light is on for this sphere: its +0x1c bit 31 cleared, the lit count
one more, this+0x14 = 0; below or unordered (a NaN d²), bit 31 set. eax this+0x14.

So every call rewrites **every** light's bit 31 and the lit count: what the next draw lights
with is the last call's choice, whoever made it.

**Declines** a device whose +0x108 is not 0x10003f40, more than 4 096 lights.

## `MGameGL:0x1000b690`, `0x1000b6b0`, `0x1000b6e0` — all on, set, cleared

**Compute** ✅ (listings):
- 0x1000b690 `(this)` (method +0x24): the lit count = the light count (the flags left as they
  are: a light left off by the last 0x1000b520 stays off for 0x1000c2d0), this+0x14 = 0, eax 0.
- 0x1000b6b0 `(this, on)` (method +0x18): the lit count = on ? the light count : 0; eax that.
- 0x1000b6e0 `(this)` (method +0x14): [0x10012954], the lit count and the light count = 0.

## The shims

src/hle/MGameGL/lights.c, core 0 (the state is read by the next draw on core 0). Registers,
flags, xmm and the x87 window as the lifted code leaves them (0x1000b520: xmm0-3 the last
light's d², dy², dz², (Lr + r)²; edx 0 or the device's vtable as the last light was on or off;
ecx the sphere; the flags of the loop's last compare). They also carry the hooks of the
LIGHTPROOF study build (platform/linux/lightproof.c, below; removed 2026-12-05, its findings kept).

## Who reads the state, and does a skipped scenery item change it?

The question of TODO.md NEXT 1 step (1): if exe 0x46cfc0's chain is skipped for an item, its
calls of these methods are skipped too; a later draw that reads the state without choosing again
would light with another choice.

Readers ✅ (listing references to 0x10012958 / 0x1001295c / 0x10012964): 0x1000c2d0 (the point
lights, from the lighting kinds 0x1000c810, c840, c870, c8b0, c950, ca40, caa0, caf0, de60 and
from 0x1000b600), 0x1000d290 and 0x1000d440 (both only from mesh_draw 0x1000db40), 0x1000d870
(the count only: which lighting kind; changed only by 0x1000b330 and 0x1000b6e0).

The measurement ✅ (2026-11-16, platform/linux/lightproof.c, a LIGHTPROOF=1 study build of the
fast build with these shims: 0x46cfc0's shim names the item whose four calls run; each method
reports its write, each draw (mesh_draw, the type-0xa draw, the vertex loop, the point lights,
the faces) its read; traces/lp_arcade_v2, lp_champ10_1, lp_arcade, whole runs, the totals of the
last report: the first 2^22 reads, 2^21 for arcade):

| | arcade_v2 | champ10_1 | arcade |
|---|---|---|---|
| 0x1000b520 inside items / outside | 658 575 / 23 808 | 685 912 / 17 361 | 381 436 / 11 455 |
| 0x1000b6b0 (all set), b690, b6e0, b330 inside items | 0 | 0 | 0 |
| mesh draws reading the state of their own item | 658 575 | 685 912 | 381 436 |
| draws reading the lit count another item set | 0 | 0 | 0 |
| mesh draws with lights lit: off bits from outside / their item / another item | 4 806 / 90 749 / 30 269 | 2 780 / 125 214 / 30 883 | 158 / 2 267 / 1 548 |
| of those from another item, the reader inside an item | 0 | 0 | 0 |

- The lit count is never read across items: each item's draws read the count its own
  0x1000b520 set, and every draw outside the items reads a count set outside (0x1000b6b0 and
  0x1000b690, half a million calls a run, all outside the items).
- **The off bits are**: a draw outside the items made after 0x1000b6b0(1) (every light counted)
  lights with the bits the last item's 0x1000b520 left (champ10_1: 30 883 of 158 877 lit mesh draws).
  0x1000b6b0 / 0x1000b690 rewrite the count, not the bits, and 0x1000c2d0 and the deferred
  lighting skip a light whose bit 31 is set. So the game lights those draws (outside the
  scenery pass; which models, the cars or other objects, ❓) with whatever lamps were in reach
  of the last scenery item: an oddity of the original, kept.
- Consequence for the short-circuit: **a skipped item keeps its 0x1000b520 call**. That is the
  chain's second call: 0x46cfc0 calls `[this+8]`'s method +0x20 with the entry's 16 bytes at +4
  (a sphere: x, y, z, radius) 🔶 (the call's shape; the light manager's +0x20 is 0x1000b520, and
  each item that draws chose its lights once: the counts above are equal). Its choice is not
  cached either: the lights are cleared and added again through the current matrix, outside the
  items (0x1000b6e0 then 0x1000b330: champ10_1's check counted 4 502 and 6 330 calls; how often
  per frame ❓), so a borderline light can change with the camera by rounding alone.

## Checks

GAMEHLE=check (build/linux_hlecheck, 2026-11-16, traces/lc_*), whole runs, 0 differ for each:

| | arcade | arcade_v2 | champ10_1 | SALU |
|---|---|---|---|---|
| 0x1000b330 | 12 244 | 347 918 | 380 588 | 264 |
| 0x1000b520 | 1 819 141 | 2 830 927 | 3 143 451 | 2 193 698 |
| 0x1000b690 | 29 139 | 44 711 | 35 448 | 10 775 |
| 0x1000b6b0 | 1 178 767 | 2 005 692 | 1 701 191 | 728 271 |
| 0x1000b6e0 | 29 041 | 43 880 | 46 072 | 22 886 |

The other routines' differences are the known ones (the draws counted twice by the check, the
MGameD3D draw counter's flags), as in the previous check runs (traces/cc_*).

## `MGameGL:0x1000b600` — one vertex lit (+0x28)

**Computes** ✅ (capstone listing 0x1000b600-0x1000b685, 2026-11-21) — `(this, v)`, `ret 8`: the
vertex v's first 24 bytes (position, normal) copied into the scratch vertex S = `[0x1001292c]`, its
two colours (v+0x18, v+0x1c) into S+0x30/+0x34; 0x1000c2d0 with esi = S, edi = S+0x20 (the point
lights added to S+0x30/+0x34); those two words copied back to v+0x10/+0x14; `[this+0x14]` = 0; eax 0.
Registers after: ebx, esi, edi, ebp restored; ecx the second colour; edx as 0x1000c2d0 leaves it.
**Never called** ✅ in arcade, arcade_v2, SALU, champ10_1 (a GAMEHLE=check build with a shim for it,
2026-11-21, traces/bpc_*: 0 calls): not a Game HLE routine (no gain, no proof); the shim was removed.
