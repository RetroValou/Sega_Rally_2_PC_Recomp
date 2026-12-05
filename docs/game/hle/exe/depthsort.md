# The deferred list's depth sort (exe)

What the routine computes ([how to read these pages](../README.md)). Read on the patched exe's
code (capstone listing and the lift, 2026-11-14); its stock bytes.

## `exe:0x46c510` — `deferred_depth_sort`

Called by 0x46c210 (the flush of the scene's deferred draw lists, race_frame_draw's step 8,
docs/game/hle/exe/raceframe.md) on its third list (`this + 0x23c`, count `this + 0x238`), and by
itself. Hot in the town course only (arcade_v2's race 4, champ10_1's race 4: the console's hot
probe 0.15 ms own a frame there, 0 elsewhere; study/arcade-v2-town.md).

**Computes** ✅ (the check below) — `(array, lo, hi)`, thiscall (`this` kept in the frame, passed
on), `ret 0xc`: the items `lo..hi` of `array` (0x54 bytes each) sorted by the float at +0x4c,
**largest first**: a quicksort, the pivot the key of the middle item (`(lo + hi) / 2`, rounded
toward zero) copied to the frame; `i` from `lo` up while its key is above the pivot, `j` from
`hi` down while the pivot is above its key (x87 `fcomp`, `fnstsw ax`, `test ah, 0x41`: an
unordered compare stops both); when `i <= j` the two items are exchanged (`i` saved in the frame:
its first 64 bytes by `rep movsd`, +0x40..+0x48 by words, its key loaded on the x87 stack and
stored to the frame by `fst`; `j` copied over `i` word by word; the saved bytes over `j`, its key
by `fstp`), `i` up, `j` down, and on while `i <= j`. Then, when `i < hi`, a call on `(array, i,
hi)`; when `lo < j`, the same call's work on `(array, lo, j)` as a loop (`hi`'s argument slot
rewritten with `j`).

Registers at the return: ebx, ebp, esi, edi as at entry; eax `hi` (or the inner call's eax), ecx
and edx as the last partition or the inner call left them; the flags of `add esp, 0x60`. The frame
(0x70 bytes below the return slot): the four saved registers, the pivot (+0x10), the copy loop's
counter (+0x14, 0 after an exchange), `this` (+0x18), the saved item (+0x1c..+0x6b), and each inner
call's frame below it. The x87 stack: every load popped; the window's st7 zero after the last pop.

**The shim** (src/hle/exe/depthsort.c): the same partitions, exchanges and recursion in C, the
compares as the lift's (`FPU_CMP` on the double of each float), the frames written as the lifted
code writes them, the x87 window moved once at the end by a push and a pop of the last value
loaded.
