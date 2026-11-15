# Save files used for testing

The game's progress (unlocked cars, records, options) is in
`SR2_SAVE.DAT` (29 456 bytes). Save files are game data (rules.md #8):
they live in `games/Replays/`, are never committed, and a scenario puts
one in the run's game folder with `#!put games/Replays/<file> SR2_SAVE.DAT`.
Every run starts from a copy: what the game writes back is not kept.

| File | MD5 | What | Source |
|---|---|---|---|
| (the install's own) `games/Raw_Comparison/.pristine/SR2_SAVE.DAT` | `541d80a175b0a2a332dc1bf121e4c693` | the save `scripts/patch_game.py` installs; the CAR PROFILES carousel shows 7 cars (COROLLA, CELICA, IMP_99, LANEVO6, STRATOS0, DELTA, PGT306; `traces/carpos`, 2026-10-26) | install |
| `games/Replays/SR2_SAVE_ALL.DAT` | `f866e101949ecd79cd4e041bf2206633` | **full unlock**: every car unlocked, according to its provider; used to reach the 19 CAR demos and the cars of the selection screens | given by the owner, 2026-10-26 (a save found on the web); same size as the install's, 117 bytes differ |
| `games/Replays/SR2_SAVE_vita.DAT` | `8228c577282e42c8ada50fc521fa0eab` | **the owner's console save** (2026-11-15, 10:25): championship years 2 to 4 played; the base of `record_base_vita.txt` (the freeze audit's two colour writers) | copied from the PS Vita's ux0:data/sr2 |

With the full-unlock save the CAR PROFILES carousel holds the 19 cars,
one `BINDATA/CAR` demo per position (2026-10-26, `traces/carpos_all`; the
table is in docs/game/replays.md § CAR PROFILES): the save does unlock
every car shown there.
