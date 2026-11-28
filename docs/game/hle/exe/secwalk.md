# The course's section walk (exe 0x47bb00)

What the routine computes ([how to read these pages](../README.md)). Read on the patched exe (the
lift's listing, 2026-11-16). Called by the course's draw ([course.md](course.md)) and by itself:
ecx the scene T, (section S, depth, mask) ret 0xc.

✅ (listing):

1. S+0x14 |= 2 (seen). Depth ≤ 0: nothing more.
2. When mask & S+0x14: (the race block's +0x54 is 3: S's model `[S+4]`+0x10 tested against
   `[0x49debc]`, with `[0x54e244]` its +0 − its +0xc not above, else its +0xc + its +0 not below:
   else skipped) the centre S+0x18 through MGameGL's +0xe8 to 0x5530e8, the radius S+0x24 to
   0x5530f4, the sphere tested by +0xf8; seen: d = |0x5530e8| (0x46b7a0) − radius, 0 inside, stored
   over the section argument's slot; the model 0x47c050 gets: S+4 when d is below T+0x226c, else
   S+8 (S+4 when null).
3. z = `[0x5530e8]`: z ≥ 0: z − radius against T+0x22f0; z < 0 (or unordered): −T+0x22f0 against
   z + radius. Beyond: d kept in the list at 0x54de44 (count 0x5534fc) and S's entry of bucket 0
   (T+0x2270, 12 bytes an entry, index `[T+0x22e0 + 4 [S]]`) appended to bucket 0's chain
   (`[T+0x22d8]`: +4, then each +8) when set, only when d is within `[0x54de3c]`. Within: the
   13 buckets k: k 0 when `[0x54de3c]` is not below d (d kept), k 8 and 12 always, the others when
   `[0x54e2bc]` is not below d: the entry of bucket k's table (T+0x2270 + 4k) appended to chain k
   (`[T+0x22d8]` + 12 k) when its +4 is set.
4. The children (`[S+0x10]`, `[S+0xc]` of them) whose +0x14 low two bits are 1: walked with depth
   − 1 and the same mask.

The shim (src/hle/exe/secwalk.c) calls the device's methods (natively when the device is the
Game HLE's), 0x47c050 natively and itself directly; the x87 window, the overwritten argument
slot, the registers and the flags as the lifted code leaves them.

**Check**: ✅ (2026-11-17) `GAMEHLE=check` over arcade, arcade_v2, SALU and champ10_1 (traces/m9c_*), each routine's count in analysis/hle/registry.toml; `GAMEHLE=1` traces and shots identical to cn_* on probe, menus, arcade, arcade_v2, SALU, champ10_1, gate 1 24/24 (traces/m8f_*): 0 differ. Its writes outside the stack (the seen bit, 0x5530f4, the kept distances and their count, the chains) are told to the check (hle_touch): without them the check's lifted run appended each entry a second time, a chain looped and the game left at step 1418 (traces/m7c_*).

## draw_far and the visited mark ✅ (2026-11-25)

The owner, at 1000 % in Enhanced: mountains and trees appear by pieces, beside the smooth fade of
the fog. Measured on champ10_1 at 1000 % (draw_far, course_lod, lod_far, view_far; fast build, a
temporary log of the nodes listed at 0x54e2c0 and of each section's visit, traces/pl1000, ps1000,
pw1000):

- Step 1 marks S seen **before** the depth test, so a section reached with depth 0 is marked and
  draws nothing, and step 4 never walks a marked child again. The walk is depth-first: what it
  reaches depends on the order of the children, not only on the depth.
- With the game's depth (5 or 10, [course.md](course.md) « The walk's depth ») the walk stays near
  the camera. With the depth times draw_far's factor (50 or 100 at 1000 %) the snow stage's loop is
  covered from both sides: the walk ahead (depth 50 at the camera's section) and the walk behind
  meet on the far side. The full walk of steps 13090 and 13091 (traces/pw1000): at 13090 the walk
  ahead ends at section +0xc1e0 with depth 0 (marked, not drawn) and the walk behind, still at depth
  23 when it reaches +0xc0c0, stops there; at 13091 (the camera one section on) the walk ahead draws
  +0xc1e0 with depth 1 and marks +0xc0c0 with depth 0, which the walk behind then cannot draw. A gap
  of one section moves along the far side: its models (6 to 17 nodes: rock, trees) leave and come
  back at 489, 349, 273, 188, 132 and 78 units over steps 12961-13267, in the view.
- Over steps 1500-16000 of champ10_1 (no camera cut), nodes appearing or leaving within 850 units
  and well inside the view: **106 in 9 steps** with the game's walk, **0** with the walk below
  (traces/pl1000, plf1000). What is left (900-1100 units, in pairs at the same place) is
  course_lod's switch to the simpler model at 10 times the game's distance.
- At the game's depth the two walks do not meet on these courses: at 100 % no such event (pl100's
  node changes are all at the game's own distances, 100-300 units).

**The wide walk** (src/hle/exe/course.c `sw_wide_begin`, secwalk.c; fast builds, never in check
builds; only when the depth is scaled, i.e. draw_far not 100 %; option `draw_far_walk`, 1 by
default, 0 the game's walk): a section reached with depth 0 is left unmarked (another path may
draw it), and a marked section reached again by a deeper path (the parent's depth − 1 above the
depth of its last visit this frame) has its children walked again, without its own models queued
a second time. Each section's depth of visit is kept in a native table per frame, the guest's
mark as the game sets it for every section visited with depth. On the snow stage (steps
12900-15800) sections lost while in the view 18 → 0, sections first drawn at the walk's end 9 → 0
(traces/ps1000, pf1000). The pictures there do not change before the state diverges: those
sections lie past the fog's end, drawn in the fog's colour, the snow stage's white sky
(traces/snow_fix, snow_game, shots every 2 steps 12950-13300: 0 px until step 13224). Like
draw_far's other cuts it changes which pieces of the buckets are queued, so the game's state
(the RNG from step 13224 there, as docs/game/hle/exe/course.md says of buckets 4-6).
A section's depth of visit is its deepest this frame: a later shallower arrival does not lower it
(2026-11-26; it did in the first version, which let a path no deeper than the first walk the
children again, work and no picture). Over champ10_1 at 1000 % the shots every 500 steps are
equal with draw_far_walk 1 and 0 until the states part (step 13500; traces/fog_f1000,
fog_f1000g), and the build with that fix gives the same trace and shots as the first
(traces/fog_f17_1000). At 100 % the wide walk is off: fast traces and shots = cn_* (traces/f17_* on probe, menus, arcade, arcade_v2, SALU, champ10_1; gate 1 24/24).

## B: the scan past the game's walk (2026-11-28, owner; option `draw_far_scan`, 1 by default)

Fast builds, never in check builds, only when draw_far is not 100 % (study/draw-chain-review.md « B »).
0x47bdb0's shim (course.c) gives 0x47bb00 the game's depth and the game's zones (not the depth times
draw_far, not the wider mask, no wide walk); then secwalk.c `sw_scan` takes every section of the
scene the walk left unmarked, in the wider zones, whose sphere may come within MGameGL's far times
draw_far's factor (1.5 times that on the eye's distance, the device's test being on the view depth),
through the walk's own body with depth 1 and no children (`sw_nochild`): its sphere test, its level
of detail, its models (0x47c050) and its buckets, 4-6 among them. What is drawn no longer depends on
the walk's path or depth. The registers, flags and x87 window are put back as the walk left them.
`draw_far_scan=0` is the wide walk above.

Measured ✅ (PC, fast build linux_fast_scan; traces/bs_*, bs0_*): at 100 % arcade and champ10_1 traces
and shots = cn_*. At 1000 % against the wide walk: the RNG parts (arcade step 1829, champ10_1 step
12552: the buckets' pieces queued in another order; accepted, owner: « ne te prends pas trop la tête
sur la RNG »); every shot before that is identical (champ10_1 3 of 3), so the scan draws what the wide
walk drew. The special course takes 0x47b8b0 (a linear pass already): the scan does not run there
(its shots equal). At 1000 % no section in the zones is past the distance test (arcade 776 838 of
776 838 sections tested over 12 288 frames: ~63 a frame). Its speed against the wide walk: not
measured (the console).
