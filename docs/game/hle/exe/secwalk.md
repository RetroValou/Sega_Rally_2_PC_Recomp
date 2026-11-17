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
