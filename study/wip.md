# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## PS Vita build (owner's request, 2026-10-31; M6)

**For:** the game on the owner's Vita at full speed (platform/vita/README.md).
**Where it stands (2026-11-12):** boots, plays every screen; race on the console
(bench, lockstep, run23): champ10_1 15.04 ms a frame, core 0 binds. Two apps: release
and diagnostics (`scripts/build_vita.py`; vitaGL by `scripts/setup_vita.py`). **Next, in
order:** TODO.md « NEXT — on the console », then « The PS Vita's speed » and M6's Vita
list (picture, menus cut, Device Settings with the pad). The measurements:
study/vita-optimisation.md; the history: the logs of 2026-10-31 on and study/findings.md.

## The frozen copies' check made unnecessary: find the model vertices' writers (owner, 2026-11-14)

**For:** the check (core 1 compares every frozen copy with the game's bytes each frame: 1-2 ms of
core 1, 0.2-0.45 ms of core 0 through the shared L2, run55) and the one-frame glitches when a frozen
mesh changes. **The approach (owner): not a proof per course: the code that rewrites model vertices
is the same on every course, only the data differ.** Find every writer once, make each tell the
freeze (as the colour fades do, d3d_fade_hint), and the per-frame check is no longer needed (a slow
round-robin check kept as a net). Plan: platform/vita/performance-facts.md §4e.
**Where it stands:** the PC's freeze log over six scenarios: 0 changes in probe and menus, 14 in
arcade_v2, 8 in arcade, 2 in SALU, 29 in champ10_1, of three kinds: texture coordinates only (8
vertices: an animated texture), positions and texture coordinates of a few vertices (12-20: a small
animated object), a whole mesh rewritten (171-208 vertices, positions and colours: a recycled
buffer). **Next:** each kind's writer found (a hardware watchpoint on the PC at the logged address
and frame), then the static search of every write through the models' vertex pointers (course.md,
objects.md, mesh.md: a type-0xa mesh's vertices at [mesh], count +0xc), then the Vita audit build
(a build flag of its own: the full check kept, every change logged with its mesh, course, frame and
writer) for the owner to play every course.
