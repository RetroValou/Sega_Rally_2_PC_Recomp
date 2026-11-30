# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## PS Vita build (owner's request, 2026-10-31; M6)

**For:** the game on the owner's Vita at full speed (platform/vita/README.md).
**Where it stands (2026-11-29):** boots, plays every screen; the champ10_1 bench (enhanced
diagnostics, lockstep) 11.69 ms a frame, 4.47 % of frames over 16.67 ms (run130; run23 15.04 ms).
Apps: release, diagnostics, enhanced, bench, hot probe (`scripts/build_vita.py`; vitaGL by
`scripts/setup_vita.py`). **Next, in order:** TODO.md « NEXT — the PS Vita's speed », then M6's
Vita list. The measurements:
study/vita-optimisation.md; the history: the logs of 2026-10-31 on and study/findings.md.

## The culling at the game's sphere tests, core 2's verdicts trusted (owner, 2026-11-30)

**For:** the culling of 9e04c39 (vis_box / vis_occ / draw_limit at d3d_draw) is slower on the console
(run141 E3 11.93 ms against A2 11.51): core 0 pays ~1.5 us a frozen draw for the lookup and the note
(+0.3 ms a frame) and saves almost nothing (the game already built the draw); core 1 gains, but it is not
the bound. **Owner:** apply the verdicts in place of the game's sphere tests, and trust core 2's verdict
with no per-object check on core 0; only a violent camera cut (a change of place, not the camera's
motion) falls back to the exact test.
**The three sites** (run138, draws a frame, mean / heavy frames over 250): the scene list (exe 0x452570
→ e30_defer, far 75: 42 / 59; its sphere verdicts are already core 2's, vis_defer); the course's sections
(+0xf8 0x10003da0 in 0x47b8b0 / 0x47bb00, then 0x47c050's nodes: 110 / 157); the single 0x10003e30
tests (crowd, billboards, ~200 a frame: 85 / 123).
**Plan:** (1) the scene list: core 2's job adds « hidden » (the sphere's screen rectangle and nearest
depth against occ.c's depth of the frame before) and the draw limit to its verdict; core 0 drops
e30_defer's per-entry compare (`same`) and its per-frame motion bound, keeps one camera-cut test a
frame (the view's translation or rotation jumping past a threshold, the list replaced), core 2's margin
covering the normal motion. (2) the course's sections and nodes. (3) the single tests. Occluders: only
those core 2 kept are noted at the draw (a bit a mesh). vis_box / vis_occ at d3d_draw off by default.
**Proofs needed:** traces equal to all off (the state must not read these verdicts:
analysis/exe/visibility_logic.md for the scene list ✅; 0x414840, 0x458cd0, 0x459720 ❓), shots close
(champ_occ_shots), then the console against A3.
**Where it stands (2026-12-01):** site 1a done on the PC (`vis_direct`: the list is the cars' wheel
marks, rewritten in place by exe 0x4527c0 alone; core 2 reads it, core 0 copies the verdicts and tests
only the entries appended or rewritten, 0x4527c0's notice; 0 missed, traces and shots equal;
MGameGL/cull.md). Next 1b: hidden and the limit in core 2's verdict for the scene list, then sites 2, 3.
Console: A3 (all off, run142) on the card; no package of vis_direct yet.

## The frozen copies' check made unnecessary: find the model vertices' writers (owner, 2026-11-14)

**For:** the check (core 1 compares every frozen copy with the game's bytes each frame: 1-2 ms of
core 1, 0.2-0.45 ms of core 0 through the shared L2, run55) and the one-frame glitches when a frozen
mesh changes. **The approach (owner): not a proof per course: the code that rewrites model vertices
is the same on every course, only the data differ.** Find every writer once, make each tell the
freeze (as the colour fades do, d3d_fade_hint), and the per-frame check is no longer needed (a slow
round-robin check kept as a net). Plan: platform/vita/docs/performance-facts.md §4e.
**Where it stands:** the PC's freeze log over six scenarios: 0 changes in probe and menus, 14 in
arcade_v2, 8 in arcade, 2 in SALU, 29 in champ10_1, of three kinds: texture coordinates only (8
vertices: an animated texture), positions and texture coordinates of a few vertices (12-20: a small
animated object), a whole mesh rewritten (171-208 vertices, positions and colours: a recycled
buffer).
**The writers found (2026-11-14, gdb hardware watchpoints on the fast build, build/gdb_wrap.sh with
a scratch gdb script; study/av2_q6300.txt, study/champ_q8000.txt):**
- **A. memory freed and reused, not a mesh modified** (every « whole mesh » change): arcade_v2's
  0x11c3f260 lay in a DLL's image (mapped at step 998 by LoadLibraryA), reused by MGameGL 0x10003B50
  after that DLL's unload (211 writes from step 2137); champ10_1's 0x11b00040 (100 vertices) in the
  area where each screen's DLL is mapped (26 LoadLibraryA writes); the 20- and 16-vertex meshes
  reused for new surfaces (hle_heap_alloc's memset) and texture loads (tex_Load). Fix in our own code,
  exact: when a DLL is unloaded or a heap block freed, the freeze forgets the meshes inside.
- **B. real writers of model vertices:** exe **0x482080** (texture coordinates: at the race's start
  from 0x4820d0 / 0x482140 / 0x418290, then under the step from 0x44e6a0 / 0x44e020); exe **0x414840**
  (a 3-vertex mesh rewritten every step, 15 956 writes to 8 000 steps, from 0x414e40 in the step's
  tasks; first filled by 0x414be0's copy from 0x448e20); MGameGL **0x100189F0** (block copies into
  mesh buffers from 0x10019310, at loads); and the colour fades (exe 0x4810b0, already telling the
  freeze).
**Done (2026-11-14):** PCR-44 (hle_memory_freed) and a generation per 4 KB page in the freeze: a mesh
on a page freed since it was taken is a new mesh. Today's « whole mesh » changes turn out harmless
(the mesh's last draw, then its memory freed and reused, then core 1's check a frame late: nothing
wrong is drawn; 0 meshes made new over six scenarios); the generations matter once the per-frame
check goes. The visible one-frame glitches come from the real writers (B).
**Done (2026-11-14):** the two real writers told to the freeze, Game HLE notices that always decline
(src/hle/exe/writers.c, docs/game/hle/exe/writers.md, 75 of 100): exe 0x482080 raises the page
generations of the gate mesh it is about to retexture (sent whole at its next draw, no frame from
the old copy), exe 0x414840's 3-vertex mesh is never frozen. Changes the check still finds (fast,
traces/wr_*): arcade_v2 14 → 10, arcade 8 → 6, SALU 2 → 0, champ10_1 29 → 21; traces and shots
identical, gate 1. Left: the 16-vertex mesh (14 positions, 16 texture coordinates) at races' start
and end (its writer not yet caught: the watch covered 8 bytes only), champ10_1's 20-, 50-, 120-vertex
ones, and the whole meshes at loads (harmless, freed memory).
**Done (2026-11-14):** two more writers, exe 0x484a50 (a key-framed mesh blended every step: the
16-vertex « 14 positions, 16 texture coordinates » change) and 0x459610 (texture coordinates from
pairs), both never frozen (77 of 100). Changes found: arcade_v2 10 → 8, arcade 6 → 4. The audit
build (AUDIT=1): over champ10_1 on the PC 8 changes left, by course: 10 (20 vertices all fields;
208 whole), 14 (200 whole), 2 (171 whole), 3 (179 whole; 16 vertices UVs+positions; 12; a
4-vertex UV-only). The whole ones are freed memory (harmless); the small ones' writers to find.
 each kind's writer found (a hardware watchpoint on the PC at the logged address
and frame), then the static search of every write through the models' vertex pointers (course.md,
objects.md, mesh.md: a type-0xa mesh's vertices at [mesh], count +0xc), then the Vita audit build
(a build flag of its own: the full check kept, every change logged with its mesh, course, frame and
writer) for the owner to play every course.

**Done (2026-11-15):** the podium's champagne drops (Champagn 0x10004cb0: the shared quad's alpha
rewritten per drop) found by the audit's colour-only log; a fade notice (84 of 100). The PC audit
over arcade_v2, arcade, champ10_1 now finds 0 changes, colour-only ones included.

**The owner's Vita audit of years 2, 3 and 4 (2026-11-15, traces/vita_audit_2026-11-15, package
600f485+changes):** 12 courses, no geometry change; 3 colour-only changes: the podium's champagne
drop (frame 26892, fixed since by Champagn 0x10004cb0), and two unknown: course 3 (14 vertices,
24 indices, frame 44840, ~365 frames into the race; the 4th race of year 3 by the loads' order 🔶)
and course 11 (22 vertices, 36 indices, frame 57991, ~1 900 frames in; year 3's 2nd race: the owner
played years 3 then 4, the first reading had them swapped). Not
0x4811e0's (its three branches are covered). To find: a replay of those races saved on the
console (the game writes .SR2 there), played on the PC under the audit and gdb.

**The console's one-frame glitches (owner, 2026-11-15):** nonsense polygons for one frame and the
crowd flickering, on some courses (year 2's first snow), in the release and the audit packages and
before today. The audit's check found nothing there: not the freeze's copies. With `static_vbo=0`,
`merge_draws=0`, `vis_defer=0` together the polygons are gone, the crowd still flickers (the owner
remembers the Dreamcast version flickering: maybe the game's own). Next: which of the three (one at
a time, static_vbo first: a GPU buffer replaced while the GPU still draws from it).
**Afternoon (2026-11-15):** static_vbo is removed, yet flashes remain (Riviera at night, textures
suddenly dark: the owner reads them as a lighting jump). Audit run5: one `[guard]` (a 2D NaN at a
change of screen), so not the vertices. The town has lit loops with more than 16 point lights,
lit on the CPU instead of the shader; on the PC both paths agree (shots, traces/ls_town*), so the
Vita's GPU 🔶. The shader's `e * inversesqrt(d2)` and the fog's `/ (end - start)` can make an
infinity or NaN, which the GPU turns black or white: both guarded (release 6d28e5e5 on the card).
Then the whole code read for host-dependent extremes (PCR-45, FPSCR, NaN draws dropped:
study/log/2026-11-15.md). Waiting for the owner's test.
**Solved (2026-11-15 evening, owner on the console, release 5228bef):** the owner placed it on the
crowd. The standing crowd is 2D quads in MGameGL's batch, whose vertices live in the array
[MGameGL+0x12920] that our deferred lighting (its output and stamp) and the freeze also watch.
With the batch made natively (exe 0x4562a0 / 0x456f90 / 0x456710, quads on the render thread from a
snapshot, nothing written in that array) the owner sees no crowd flicker and no broken polygon any
more ✅. Which of our paths misread that array was not isolated (the bypass removes them all) ❓.
The owner's first replay saved on the console (it overwrote SALU.SR2 there, no name entry; the
original put back): games/Replays/vita_2026-11-15_1.SR2.

**Done (2026-11-15):** course 11's colour writer found with the owner's console recording (the
audit build records the keys; vita_run2 replayed on the PC: the same change at step 10004): exe
0x4579d0, a course object's method capping its mesh's colours by the race block's +0x10 colour; a
fade notice when the cap changes (85 of 100). The PC audit of vita_run2 (to step 13409, where the
replay leaves the console's run) and of the three scenarios: 0 changes. Left: Riviera in year 4
(4th race), and five colour changes at step 4122 on the console (before the first race) that the
PC's replay does not show.

**The owner's year 5 (2026-11-15, vita_run4):** no unknown writer. Its colour-only changes
(course 4 step 7983: each mesh's last vertex; course 11 step 14265: ~30 meshes whole) appear on the
PC only with the render thread (SR2_GFX_THREAD=1, as the console): the fades handed over
(d3d_fade_defer) leave the colours unwritten but the last vertex, which 0x4810b0's shim makes at
once; the render thread, a frame late, checks a draw made before the fade against guest memory
already changed. Harmless (the next draw carries the fade); the audit now counts the fades as
notices (« known colour change »). Steps 4122 of the console's earlier runs are likely the same (commit 6ffc3ee).

## The mid-race slow frames (owner, 2026-11-25)

**For:** the 1-2 frames of 36-68 ms in each race (run110, performance-facts §4v). **Where it stands
(run111, §4w):** start + 2 = texture uploads on the render thread; a texture made = fz_reset on a
texture release; start + 180 = unknown (no lifted code ~45 ms, MGAudio's CreateThread). **Next:** a
texture release that does not clear the whole freeze (only what used that texture; exact); the
uploads of a race's start spread or made before it; a timer on the guest threads' hand-overs and
CreateThread on the Vita for start + 180.

## Podium's remaining routines as Game HLE (2026-11-26, started, paused for Riviera's popping)

Read on the patched Champagn.dll (capstone, build/w2d/w2ddis.py):
- 0x10009760 (thiscall obj, model; ret 4): eax = [obj], ecx = [eax]; push model, eax; call [ecx+0x64]
  (stdcall): a trampoline to the device's +0x64.
- 0x10003010 (node, flag) cdecl, recursive: per sibling (edi, +0x14 next): S = [node]; device +0x54
  ([S+4]); [S+0x68] == 3: +0x94, +0x50(0), 0x10009760([S]), +0x98, then the epilogue (no sibling);
  else +0x90, 0x10002f60(node, flag), +0x50(0), 0x10009760([S]), [S+0x70] set: +0x128([S+0x70],
  [S+0x74]), child [node+0x10]: recurse (child, flag), +0x98.
- 0x10002f60 (node, flag&0x7fffffff index): position (node+4 table or [node]+0x20), angles (node+8
  table or [node]+0x30); [[node]+8] != 6: +0xa8 (x, y, z floats via fld/fstp); +0xdc, +0xd4, +0xcc when
  non-zero.
- 0x10003c30: if [B+0xa67d4]: 0x10007650([B+0xa68f0]) thiscall, [B+0xa68f8] = 0, +0x54(B+0xa2428),
  +0x90, 0x10003850 (+0xa8 with x + [B+0xa67d8], +0xd4(0x7fff) when [[[B+0xa6128]+0x10]+4] == 2),
  0x10003db0(...), +0x98, +0x90, 0x100038e0, 0x10003db0, +0x98, tail jmp 0x10003cf0 (sort of
  [B+0xa68f8] items of 0x40 by +0x38, +0x94, +0x74 each, +0x98).
- 0x1000fa80 (model, P, D) cdecl: 0x1000fa30 sphere pre-test, then each face (0x20 bytes from
  [model+0x38], count +0x3c) through 0x1000fb10 (indices, verts, P, D): the nearest t in [0, 1].
  0x1000fb10: 3 edges in xz (table 0x100a4c9c {0,1,2,0}), constants 0.0 0x1001c414, 1.0
  0x1001c19c, -1.0 0x1009d1f8; returns st0.

## Loading on the Vita (2026-11-26, measured, nothing changed yet)

- Console run111 hotframes (traces/vita_card_2026-11-25b/hotframes.txt, xh lines, samples): the 1.7 s
  frame between races ReadFile 823 of 1318, LoadLibraryA 103, CreateFileA 50; Riviera's start (348 ms)
  ReadFile 955, CreateFileA 760 of 3868.
- PC strace of champ10_1 to step 16400 (build/fogc/strace.txt, traces/st_load, HLE_FILETRACE): 1 246
  CreateFileA, 582 directory scans of game folders (a name not found as spelled, e.g. fire.txr for
  FIRE.TXR: win32hle hle_path.c join_component lstat then opendir/readdir, every time), 6 673 stats
  under the game folder (21 676 in all: each component of the guest's Z:\ path lstat'ed from /),
  reads mostly 4096, 8, 832 bytes; some files opened and closed unread; oc_eng.wav opened 15 times.
- Proposed (pcrecomp patch, same bytes to the game by construction): a cache of each game folder's
  listing and of resolved paths (writes, creates, deletes, renames update it); a read-only file up
  to a few MB read whole at its open, ReadFile / SetFilePointer served from memory; later a
  prefetch on core 2. Waiting for the owner's go.
