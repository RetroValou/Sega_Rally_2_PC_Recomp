# The co-driver (exe)

What the routines compute ([how to read these pages](../README.md)). Read on the patched exe
(objdump and Ghidra of `SEGA RALLY 2.exe`, 2026-12-05); nothing of it copied. Used by the
correction « the co-driver's sign held » (src/hle/exe/navi.c, docs/issues.md « Corrections »).

## The navigator object ✅ (code read)

One a player's view (constructor `0x4310c0`, vtable `0x49b7dc`; `0x431490` loads its pictures,
`BINDATA\NAVI.TXR`, into +0x18). Two queues of 10 entries, both popped together:

| field | what |
|---|---|
| +0x1c / +0x30 | the voices still to say: count / entries (sound numbers) |
| +0x20 | the voice playing now |
| +0x58 / +0x5c | the signs: count / entries, the head first (1 to 0x21 a sign, 0 nothing shown) |
| +0x84 | the clock when a voice last started (`GetTickCount`); 0 once the queues are emptied |
| +0x88 | the clock when the current wait began |
| +0xa4 | 1 when the calls are heard (sound on), else the signs only |

## `exe:0x431bd0` — a call starts ✅

Per step, for its car. When `0x431b70` finds a pace note reached (a record: +0x18 the sign,
+0x1c a second sign, +0x20 a list of word numbers ending below 0), both queues are emptied and
refilled: each word gives up to three sounds (a table of 12 bytes a word at `0x4b2410`; with
the sound off no voice is queued). The sign queue gets a leading 0 when the note has a sign,
another unless the first word's first sound is 0xc, then the sign, then the second sign when
there is one. Paused, finished or in the modes that silence the co-driver, `0x431800` empties
both queues (+0x84 and +0x88 back to 0) and stops the voice.

## `exe:0x431d90` — the next voice ✅

Sound on: nothing while the current voice plays; then, after 60 ms (30 for the sounds 0x26,
0x3a, 0x3b), the head voice becomes the current one and is played (`0x431070`), +0x84 = now,
and **both** queues lose their head. Sound off: the queues lose their head every 500 ms.

## `exe:0x431860` — the sign drawn ✅

`(view)`, this in ecx, `ret 4`; called by `0x4312e0` for each view (which reads nothing it
leaves in eax, ecx, edx or the flags). When the sign count is not 0 and the head is 1 to 0x21:
`0x431890(&rect[head], view)` (`ret 8`; the rectangles 16 bytes a sign at `0x4b28a8`) puts the
sign's quad in the HUD's buckets. Otherwise nothing.

**What follows** ✅ (from the two above): a call of three words queues the sign behind two
zeros, so it is the head only while the second word plays, and leaves the screen when the
third starts: « left, easy, maybe » shows the sign during « easy » alone, a few tenths of a
second. Without sound, 500 ms.

## The correction (`--corrected`)

exe 0x431860 hooked (game_hle.h `SR2_CORR_HAS`, with the gate's builds): while the head is a
sign it lets the lifted code draw it and remembers it, per view; once the head is no longer a
sign, it draws that sign itself (the same call to 0x431890, then `ret 4`) for `navi_hold` more
draws (options.txt, 40 by default since the owner found 60 a little long, 2026-12-05; 0 the game's). It forgets it when a new call fills the
queues (the count grows) or when they are emptied (count 0 and +0x84 = 0: pause, finish). Only
the HUD's buckets differ from the game's: the queues, the voices and the state are untouched.

**Checked** ✅ (PC, exact build, 2026-12-05): arcade to step 9000 in lockstep, navi_hold 60 and 0,
state traces equal and the 2 500 shots equal: in lockstep (GetTickCount 1 ms a read) the sound-off
queue never pops, the head stays 0 and no sign is drawn. In real time (study/arcade_navi.txt, a shot
every 6 steps from 600 to 2400): 54 shots show a sign with the hold, 5 without.
