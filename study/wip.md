# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## PS Vita build (owner's request, 2026-10-31; M6)

**For:** the game on the owner's Vita at full speed (platform/vita/README.md).
**Where it stands (2026-11-02):** boots, plays; the bench in lockstep gives a race
frame of 24.1 ms (step 4.2, drawing 19.1) before the GL state cache. Built by
`scripts/build_vita.py`, vitaGL by `scripts/setup_vita.py`. Two packages the owner
uses: `--fast-inaccuracy` (to play) and `--fast-inaccuracy --diagnostics --bench`
(runs alone, timed). **Next, in order:** TODO.md « M6 » (the console's runs of
those two, the menus cut, the stick's travel, then the speed list of
study/vita-optimisation.md). The history of the section that stood here (first
boot, profiles, the render thread's freezes, the speed of 2026-11-01): the logs
of 2026-10-31 to 2026-11-02 and study/findings.md.

