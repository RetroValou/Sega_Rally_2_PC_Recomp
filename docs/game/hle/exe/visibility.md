# What is drawn: sphere tests and the scene list (exe)

What the routines compute ([how to read these pages](../README.md)).

The scene list's entries and objects tested against the view by the 3D device, the visible ones drawn. The batch of the loop's tests is in [MGameGL/cull.md](../MGameGL/cull.md).

## `exe:0x452570` — `scene_list_draw`

**Computes** ✅: (ecx the scene list, mode), once a frame: the list's entries with a model through 0x452af0 (its routine called directly, not through the dispatch), counted; none, nothing more; else the draw's float (0.8) and flags from [0x50b108], the device's +0x28 (0), `0x46d240` (thiscall [0x50b110]: the list's +8, the float, [0x505200], the flags, the count), +0x28 again. ret 4, the pushed ecx slot holding the float (2026-11-05, fast builds and check builds: when the device's +0x100 is MGameGL's lifted test and the table cannot overlap what the loop reads, every entry but the last tested gets only MGameGL's verdict, `e30_verdict`, the same float operations with comiss as C compares, and its table slot; the last runs the whole way, so registers, flags, xmm, frames and the scratch are the lifted loop's; 0x10003bf0's return slot written when an earlier test reached it; the table touched as one block, so the check compares it)

**Calls**: 1 a frame, its loop 1 420 calls (console run7: 0.84 ms own, 4.15 incl)

**Check** ✅: arcade 12 874 calls, SALU 8 490: 0 differ; GAMEHLE=1 arcade, SALU traces equal and shots 0 px (2026-11-04)

**Gain**: check with the loop in one go (2026-11-05): arcade 12 568 calls, SALU 7 501, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU traces and shots equal, gate 1

## `exe:0x4527c0` — a wheel mark's entry rewritten ([[outside]] notice, fast builds)

**What it is** ✅ (gdb watch, champ10_1, 2026-11-30; MGameGL/cull.md « vis_direct »): thiscall, ecx an
entry of the scene list; called by 0x4524f0 (from 0x44a8f0, under the wheels' effects 0x449db0) when a
car lays a mark: the entry's sphere, its +0x14 (1) and its quad's four vertices (at its +0x10) written;
a path returns 0 and writes nothing. The only writer of the entries during a race. The notice notes ecx
for MGameGL's `e30_defer` (`sr2_vis_marks`, emptied when core 2's job is posted) and declines.

## `exe:0x46d240` — the scene list's quads

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx this = [0x50b110]; list, f, a, flags, count)`, thiscall, `ret 0x14`,
once a frame from 0x452570 (its arguments `f`, `a` and `flags` are not read). The frame:
`sub esp, 0x30` and four pushes.
- Before: the state calls, each a method called through its vtable with its arguments
  pushed: `[this+4]`'s +0xe8 (1), +0xe4 (0), `[this+8]`'s +0x18 (0), `[this+4]`'s +0xac
  (−1); `[this+0x9a80]` = 0x1b00 and `[this]`'s +0x54 with a pointer to a local holding
  0x1b00; `[0x50b114]`'s +0x94, `[0x50b118]`'s +0x13c (1, 0x508608), `[0x50b114]`'s
  +0x8c (0x508648), `[0x50b118]`'s +0x148 (0x508648), `[0x50b114]`'s +0x98,
  `[this+4]`'s +0x94 (0x1e2, 8).
- The batch: its vertices at `[this+0x5670]`, its indices 0x1f400 bytes on. Each of the
  `count` entries of `list` (a pointer each, null skipped) is four 32-byte vertices; each
  goes through `[this]`'s method +0xe8 (MGameGL 0x1000fa80: the point through the
  current matrix, 16 bytes) into the batch, and is kept while its depth (+8, an x87
  compare) is below the float at 0x49e010 and not below the float at 0x49533c
  (unordered refuses). All four kept: their colours (+0x10) copied into the batch, 4
  vertices and 6 indices more; at 4 000 vertices the batch is drawn by `[this+4]`'s
  +0xc4 (batch, count, indices, index count) and starts again. One refused: the write
  position goes back to the quad's first vertex. The count of vertices, of indices,
  the entries left and the list pointer live in the frame and the argument slots.
- After: the rest of the batch drawn the same way, then `[0x50b118]`'s +0x148
  (0x508608), `[this+4]`'s +0xe4 (1) and +0xe8 (0), `[this+8]`'s +0x18 (1).

**The shim** (src/hle/exe/visibility.c `hle_46d240`): the state calls and the batch's
draws through their methods as the lifted code makes them (`method_at`); the
vertices' 0x1000fa80 by MGameGL's own routine (`sr2_hle_gl_method_at`, gfx_native.h)
when the method is that one, else through its method; the depth tests and the colour
copies natively. Registers, flags, frames, the x87 window (each `fld`/`fcomp` pair
zeroes st(7)) as the lifted code leaves them.

**Calls**: 1 a frame. **Check** ✅: arcade 6 798, SALU 8 522, champ10_1 18 547 calls, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*). The first check (traces/w2c_*) differed in 40 % of the calls: the count's argument slot, reused as the quads' counter, lies outside the window the check puts back, so its second run read a rewritten count; named by hle_touch since.


### The native draw (fast builds, docs/design.md D14, 2026-11-11) ✅

Option `native_quads` (on by default in fast builds; src/hle/exe/visibility.c `sq_loop`). The state
calls before and after stay as the shim makes them. In between, on the game's thread, per entry:
its four vertices' depth as MGameGL 0x1000fa80 makes it (lane 2 of (x r0 + r3) + (y r1 + z r2), the
matrix [MGameGL+0x12c68], each operation rounded to float), kept below the float at 0x49e010 and
not below the one at 0x49533c (unordered refused); the kept entries listed; at 4 000 vertices and at
the end the batch drawn through MGameD3D's draw path as its routine (hle_5170) leaves memory (the
vertex total [+0x12764] += the index count, the result [+0x11fc4] = 0, the draw counter
[+0x12d64] + 1), its DrawIndexedPrimitive replaced by `d3d_draw_gen_indexed`. On the render thread
(`sq_gen`): each vertex's 16 bytes through the matrix, the entry's colour (+0x10), and the 12 bytes
the batch's buffer holds at that slot at the call (0x46d240 writes neither), then the buffer's
indices. Taken only when [self] is MGameGL's device (+0xe8 0x1000fa80, +0x100 0x10003e30) and
[self+4] MGameD3D's (+0xc4 0x10005170, +0xb8 0x10004fe0), the format 0x1e2, no overlay or debug text
of sr2-patcher's hook, src/dx6's own device and no ddraw record (as the grid pass, grid.c). Not
written, unlike the lifted code: the batch's vertices in guest memory, the frame's scratch and the
count's slot as the loop leaves them: read by nothing but the draw (traces equal below).

**Proof** (Linux, fast build): `quads_verify` (the lifted path, each of its draws' vertices and
indices against sq_gen's): arcade 4 096+ draws, champ10_1 8 192+ draws (558 527 quads), **0 differ**
(traces/sqv_*). Native: probe 7/7, menus 9/9, arcade 5/5, champ10_1 6/6, SALU 5/5 shots and
traces identical to vdf_*, gate 1 24/24 (traces/sqf_*). PC instructions of the game thread
(champ10_1, the Vita's -O2 flags, generated/study/opt2/vd1 → sq1): hle_46d240 1 308 → 412 M,
gl_method_at 992 → 627 M: −1 262 M, ~−2.5 % (the whole run −5.1 %, the rest run-to-run noise in
functions not touched).


**The depth tests on the render thread too** (`quads_depth`, tried 2026-11-11, removed
2026-11-12): core 0 handed every entry of the list to the render thread, which made the depth
tests itself. Exact (`quads_verify` 0 differ over arcade, champ10_1, SALU, traces/sdw_*), but
**core 0 slower** (PC instructions, champ10_1, Vita flags: hle_46d240 + sq_fill 507 → 562 M):
every entry's vertices are copied for the render thread, the refused ones too, and a copy of 28
bytes a vertex costs more than the ten operations of its test. Off by default, then taken out.

### Who reads the draw counters (2026-11-11) ✅

MGameD3D's draw paths count: [+0x12764] the vertex total (the indexed draws add their index
count), [+0x12d64] the draws, [+0x12d68] and [+0x12d6c] two other counts (the state methods
around 0x10005300-0x10005cea). BeginScene (0x10004f70, device slot +0x9c) zeroes the four;
EndScene (0x10004fa0, +0xa0) turns the vertex total into triangles (÷ 3: [+0x12d60] this frame,
[+0x12d78] added up). Their only reader besides those is the stats method 0x10007880 (+0x50),
which copies them out with two more ([+0x12d58], [+0x12d5c]). Read in the lift (every absolute
access, `study/tools/dead_readers.py`; sr2-patcher's hook at 0x1001722a reads [ebp+0x12764] only
to make the same addition). Its one caller is the exe's debug overlay 0x428140 (« Total: … FPS:
… TPF: … »), which runs only when [0x4e68f8] is 1; the one write of that flag (0x427376) follows
a successful load of `DebugDLL.DLL` and its `NagaSp` (0x427340), a file the installed game does
not have. The effects probe saw no call of 0x10007880 in its twelve runs (traces/fxall/*).
**Measured**: the native draw leaving both counters unwritten (`quads_nocount`, removed 2026-12-05): arcade,
champ10_1 and SALU traces and shots identical, gate 1 (traces/sqn_*). So a native draw need
not keep them.

## `exe:0x47bed0` — the scene drawn

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx the scene; three arguments)`, thiscall, `ret 0xc`, a method (vtables
0x49dba8, 0x49dcd0, 0x4a13f0), once a frame. The frame: `sub esp, 0x18`, `push esi`; the
scene kept in a local.
- `[0x50b118]`'s +0x108 (1); 0x470ff0, 0x47b170 (thiscall, the scene); `[0x5530f8]` = 0;
  0x47b470; then 0x47bdb0 (arguments 1 and 3) when the scene's +0x22e4 is not zero and
  bit 4 of `[[0x50b108]+0x44]` is clear, else 0x47b8b0 (the same arguments). These fill
  the list of `[0x5530f8]` entries of 0x14 bytes at 0x54e2c0, each starting with an
  object pointer.
- The sort: each entry against every later one, the two swapped (through a 20-byte
  local) when the first's object's +0xc is above the second's (unsigned): an exchange
  sort, so the order of equal keys is the one this procedure gives.
- `[0x50b118]`'s +0xfc (1); when `[0x553504]` is not zero, `[0x50b118]`'s +0xe4 (1)
  around the next call and +0xe4 (0) after; 0x46cfc0 (thiscall `[0x50b110]`; 0x54e2c0,
  the count, `[0x50afd8]`); 0x47b610 (thiscall the scene; argument 2).

**The sort is needed** (2026-11-13, owner's question): its key is each item's material; the
trackside banners are layers drawn in one plane (background, then text), and the material order
is what draws them right. Skipped (a test, fast build), arcade's s11000 differed in 16 633 pixels
on the banners (traces/nos_arcade), the traces equal. Kept.

**The shim** (src/hle/exe/scene.c `hle_47bed0`): the calls as the lifted code makes
them; the sort natively on a copy of the keys and entries (`bed0_sort`, the same
exchange, so the same order), written back with the frame's swap slot as its last swap
left it; the loop's registers as it ends.

**Calls**: 1 a frame; ~100 entries (🔶, from the PC's instruction count).
**Check** ✅: arcade 8 867, SALU 9 261, champ10_1 20 994 calls, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*).

## `exe:0x47b610` — `scene_second_pass`, the scene's second pass

**Computes** ✅ (read on the patched exe's lifted code, 2026-11-13; check below) —
`(ecx the scene; arg)`, thiscall, `ret 4`, called last by 0x47bed0 (its third argument).
The frame: `push ecx`, `push esi`, the scene stored over the pushed ecx; that slot later
holds the buckets' count.
- Skipped (`pop esi`, `pop ecx`, `ret 4`) when the race block `[0x50b108]`'s +0x38 is 4 and
  bit 5 of its +0x44 is set.
- `push ebx, ebp, edi`; the device `[0x50b118]`'s +0xf0 (1) and +0xe8 (1); the batch
  `[0x5530e0]`'s +0x10 and +0xc = 0; the renderer `[0x50b110]`'s +0xf688 = 0 and its
  `[+8]`'s +0x18 (0); edi = −2 (no material yet).
- **The sorted items**: 0x47b810 (cdecl, the scene's `[+0x22d8]`'s +4) lists every piece of
  that chain of chains (outer +8, inner +4) into the array at 0x5530fc and sorts it by the
  piece's `[+0xc]`'s +0xc (the material key, descending order of the exchange it makes),
  returning the count. Per item: when its key differs from the last one, 0x47b7a0 (the batch
  `[0x5530e0]` drawn when it holds anything: +0xf688 = 0, `[+8]`'s +0x18 (0), the device
  `[0x50b114]`'s +0x94, 0x46d050 (thiscall `[0x50b110]`, the batch), +0x98, the batch's +0xc
  and +0x10 = 0), then the item's +0x14 and +0x20 (arg); every piece along its +8 chain
  through +0x18; the item's +0x1c.
- 0x47b7a0 again; +0xf688 = 1 and `[+8]`'s +0x18 (1).
- **The 12 buckets** at the scene's `[+0x22d8]` + 0x10, 0xc bytes apart: in each, every node
  of the chain (+8) and every piece of the node (+4, chained by +8); the bucket's first piece
  gets +0x14 and +0x20 (arg); each piece +4 (a test: non-zero draws it) then +0x18; the first
  piece's +0x1c at the bucket's end.
- The device's +0xf0 (0) and +0xe8 (0); `pop edi, ebp, ebx, esi, ecx` (ecx then 0, the
  count); `ret 4`. Registers otherwise as the last method leaves them, flags too.

What it shows of the course 🔶: the scene's second half of the drawing, items grouped by
material (the batch flushed between materials: the alpha-blended or sorted pieces), then
12 ordered buckets (a draw order by layer). The hot probe's draw note (traces/hd_champ10_1):
14.8 % of champ10_1's draws, 51 % of them from the frozen scenery.

**The shim** (src/hle/exe/scene.c `hle_47b610`): the lists walked natively, every
method and both callees (0x47b810, 0x47b7a0) called as the lifted code calls them, with its
registers at each call; dec's flags with the carry kept.

**Calls**: 1 a frame. **Check** (2026-11-13): arcade 13 797 calls, 10 509 differ: 9 611 in the flags alone, the rest in edx, the flags and one stack word below esp. The device's state methods keep their state outside what the check puts back, so its second (lifted) run finds them already set and they leave by their early path; a draw counter's `inc` counted twice gives the flags. All three are dead: 0x47bed0 ends with `add esp` (flags) and its caller 0x47c280 reloads edx at once. 0x47bed0's own check now shows the same 898 (0x47b610 checked inside its native run). Proof: GAMEHLE=1 arcade, champ10_1, SALU traces and shots identical to the fast baselines (traces/b6f_*, rff_*); the console's runs 31 and 32 (this shim on) give champ10_1's trace exactly.

## `exe:0x47c050` — the scene's nodes collected

**Computes** ✅ (the check below; read on the patched exe's lifted code,
2026-11-11) — `(ecx kept; node)`, thiscall, `ret 4`, from the scene's passes and
recursively. For the node and its siblings (+0x64), while not null: when its level (+0x6c)
is not above `[[0x50afdc]+0x4c]` (unsigned), the next entry of the list at 0x54e2c0
(`[0x5530f8]` entries of 0x14 bytes) gets its centre (+0x10) through the device
`[0x50b114]`'s +0xe8 (MGameGL 0x1000fa80, 16 bytes at the entry's +4) and its radius
(+0x1c) at the entry's +0x10; the device's +0xf8 (0x10003da0, the view-space sphere
test) on it; passed, the entry's +0 = the node, the count + 1. Then the node's
children (+0x60) the same way. Flags of `test edi, edi` (zero) at the end.

**The shim** (src/hle/exe/scene.c `hle_47c050`): the recursion natively (each
level's frame written as the lifted code's), the two methods by MGameGL's routines
(`sr2_hle_gl_method_at`) when they are those, else through their calls.

**Calls**: ~20 a frame (the top-level and recursive entries), each walking its siblings.
**Check** ✅: arcade 94 669, SALU 153 304, champ10_1 235 920 calls, 0 differ; GAMEHLE=1 probe, menus, arcade, SALU, champ10_1 traces and shots identical to the fast baselines, gate 1 (2026-11-11, traces/w3c_*, w3f_*).

## `exe:0x452af0` — `scene_entry_cull`

**Computes** ✅: (ecx an entry, index): the entry's sphere tested by the 3D device's method +0x100 (MGameGL `0x10003e30`, far 75.0), called as the lifted code calls it but with the indirect call's target looked up once and kept while the modules stay as they are (`sr2_modules_gen`, platform/common/modules.c); when the method is MGameGL's lifted 0x10003e30 its routine is called straight away (published by MGameGL_hle.c, gfx_native.h `SR2_HLE_DIRECT`; not in check builds), without the lifted entry and the module's dispatcher (2026-11-05: probe, menus, arcade, SALU traces and shots equal, gate 1); visible, the entry's +0x10 into the table at [0x4d6a40]+8 at the index, else 0. ret 4

**Calls**: ~1 420 a race frame (console run7: 2.27 ms own)

**Check** ✅: arcade 18.8 M calls, SALU 75.9 M: 0 differ; GAMEHLE=1 probe, arcade, SALU, menus shots and traces equal

## `exe:0x45e2f0` — `object_cull_draw`

**Computes** ✅: (ecx an object) thiscall, a method (0x49db90): [this+0x5c] = [[this+0xc]+0x1c]; the device [0x50b114]'s +0x100 on the sphere this+0x50, far 10000.0 (MGameGL's sphere test, its routine straight away as from 0x452af0); visible: +0x90, +0xa0 (this+0x10), 0x46cef0 (thiscall [0x50b110], [this+0xc]), +0x98

**Calls**: ~30 a race frame

**Check** ✅: check: arcade 278 960, SALU 540 138 calls, 0 differ; GAMEHLE=1 traces as above

**Gain**: console ❓

## `obj_view` — « Increase object view » (an enhancement, 2026-11-22)

The owner saw objects pop near the camera in 16:9 and the cars passed vanish too early, their
lamps with them. What was measured (Linux fast build with temporary prints, arcade and champ10_1
at 1280x720, traces/ws1_arcade, traces/ws1_champ):

- **The sphere tests' side planes are not the cause** ✅. MGameGL 0x10002ab0 makes them from the
  viewport rect, the centre and the focal [0x100128e8]: per edge, (edge − centre) × scale over the
  focal. sr2-patcher scales the rect to the picture's pixels (0, 0, 1280, 720) but the focal stays
  in units of a 640-wide picture (261.95 at the race's angle). The planes' tangents came out
  2.44 across and 1.37 up, the picture's 1.22 and 0.69: twice too wide at 1280x720 (W / 640: 1.5
  at the Vita's 960). 0x10003e30 and 0x10003da0 (the cars', the sections') never drop what is in
  the picture. Widening them would change nothing.
- **The scene list's quads** (0x46d240): a quad is dropped when one of its four vertices is
  nearer than the float at 0x49533c (0.1). champ10_1: of 65 536 quads dropped, 18 453 had a vertex
  in front, 3 750 a vertex in the 16:9 picture, 2 787 in the 4:3 picture.
- **The cars** (0x44c430): a car not the player's is hidden when its centre's view depth is below
  the float at 0x4bc3b4 (1.2), even though its sphere passed 0x10003da0. Its effects (the lamps'
  sprites, 0x485e30) are drawn only on the full path, so they go too. The other two tests stay:
  the view's distance threshold and the sphere test (behind the near plane or outside the planes). arcade: 64 such frames, in
  59 the sphere reached the 16:9 picture (55 the 4:3 one).

In 4:3 those objects had mostly left the picture when they were dropped. The 16:9 view is 34 %
wider near the camera, so they are seen to go.

**The option** (`obj_view`, 0 or 1; 1 by default in enhanced builds, 0 otherwise; fast builds
only, never in check builds; src/hle/exe/visibility.c `obj_view_on`):
- sq_loop (the native quads' draw) keeps a quad whose four vertices are nearer than 0x49e010 and
  of which at least one is not nearer than 0x49533c; the GPU clips the rest. Picture only. The
  lifted path (native_quads off, quads_verify) stays the game's.
- 0x44c430 (src/hle/exe/cardraw.c): the depth test against 0x4bc3b4 is not applied, so a car whose
  sphere passed 0x10003da0 goes the full way: +0x174 0, its level in +0x220, its effects, +0x248.
  **This changes the game's state** (owner, 2026-11-22: a car the logic believes hidden but drawn
  could be updated as a hidden one, which may show; the state is to follow the picture). The
  cars' +0x174 and +0x220 feed their update (cardraw.md, bridge 3 of study/graphics-vs-logic.md),
  so traces with obj_view on may differ from the game's. Rules.md « Enhancements »: allowed when
  on; parity and regression checks run with it off (the default of every non-enhanced build).

**Why not « drawn but hidden for the logic »** ✅ (2026-11-22, arcade at 1280x720, shots at the
steps where a car is hidden for its depth: traces/ov3_off, ov3_log, ov3_pic2, steps from
traces/ov3_nearlog). The logic reads +0x174 = 2 in two places that matter for the picture: the
cars' body draw exe 0x442b30 returns at once for a car marked 2 (0x442b6f), and the wheel effects
0x449db0 (wheelfx.md, step 8) emit no dust or spray for it. A variant that drew the car with
+0x174 left at 2 (the model through +0xcc, its effects, +0x248 put back; even with +0x174 set to 0
around that draw) drew nothing: its 11 shots equal the plain run's to the pixel, because the body
is drawn later by 0x442b30, which reads 2 again. So a car cannot be shown while the game holds it
hidden without faking its state up to that later draw. The variant kept (the car not hidden at
all) shows the car passed at the picture's edge (steps 4623, 8240: the car at the bottom left,
absent from the plain run) and drawn whole.

The cars' state then follows the picture: arcade's RNG differs from step 2753 (the first such
car), car0 from 2790; champ10_1's car1 from 4551 (traces/ov2_*). With obj_view off the traces are
the baselines' (traces/ov2off_arcade, ov2off_replay_salu). The quads' half alone leaves the state
as it was: probe, menus, arcade, arcade_v2, SALU, champ10_1 traces and shots identical to cn_*
(traces/ov_*, with the earlier car variant, picture only); champ10_1 at 1280x720 one shot of six
differs (s19000, 5 955 px: the road's markings under the player's car).

Correction (same day): +0xcc is not the body but the car's lamps (cardraw.md « The method +0xcc »):
the variant added the lamps (nothing to see by day in arcade), the body stayed undrawn because
0x442b30 skips a car marked 2. `view_far` likewise adds a far car's lamps, not its body.

**The lamps of a car out of view** (owner, 2026-11-22: the cars passed were better, their light on
the road still popped). A car whose sphere fails the view test is hidden and its lamps are not
added, though a lamp's light can reach the picture from behind the camera. With obj_view, such a
car gets the game's « already hidden » calls (cardraw.c `cd_lamps`): its matrix and +0xcc, so each
lamp is offered to the light manager, which keeps it only when its reach meets the view (MGameGL
0x1000b330's own test). The car stays hidden, no body is drawn. Checked: arcade and champ10_1
traces identical to the obj_view runs before it (traces/lp_* against ov2_*); champ10_1 shots
s3000 (dusk) and s19000 (rain) differ: the player's car lit by the lamps of the car behind it, out
of view (before, that light went at once when the car left the view).
