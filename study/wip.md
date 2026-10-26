# Work in progress

One section per task that is started and not finished: what it is for,
exactly where it stopped, what is known, what is still sought, and how to
resume. Read it at the start of a session (with HANDOFF.md). When a task is
finished, its section is removed and the results live in docs/.

---

## Requalification after the hook changes — TO DO

**For.** rules.md #19, #20: the hook changed after `73a33052` (record
mode, `capture`, `capture @<list>` with DLL lines, the capture lock).

**Plan.** When the hook stops changing: `qualify.py --write` (probe ×3,
SALU ×3, gate 1), then one run per other scenario (menus, attract, arcade,
champ10_1) compared with its baseline and rewritten from it when only
`hook_md5` differs; arcade and champ10_1 get their first baselines. 8
slots, longest first (~50 min). The uncommitted probe/SALU/menus
baselines in the working tree (an interrupted pass with the record-mode
hook) are replaced by it. Then rerun one substituted scenario
(`subst.py --list traces/m2b_all2.list`) against the new baselines.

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
