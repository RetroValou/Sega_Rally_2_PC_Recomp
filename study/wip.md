# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## The CAR PROFILES demos (replay gate 3, CAR half) — STARTED 2026-10-26

**Known** (docs/game/replays.md § CAR PROFILES): mode select's 9th entry
loads mselect.dll; RETURN on a car plays `BINDATA/CAR/<car>.REP`; a demo
ends by itself and comes back to the carousel (COROLLA: 4 890 replay
reads, back at step 6805). With the install's save the carousel holds 7
cars (COROLLA, CELICA, IMP_99, LANEVO6, STRATOS0, DELTA, PGT306;
`traces/carpos`: one short run per position, `+file`); RIGHT presses are
lost while the carousel turns (one every 80 steps is safe).

**Next.** The same position runs with the full-unlock save
(`games/Replays/SR2_SAVE_ALL.DAT`, study/test-saves.md: `#!put` it as
`SR2_SAVE.DAT`) to map all 19 cars; then one scenario per car (RIGHT ×k,
RETURN, until mselect.dll is loaded again), two identical runs → baseline;
then each with every module substituted.
