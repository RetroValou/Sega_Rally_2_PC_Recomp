# The exe's trivial functions, folded into native callers (exe)

What the functions compute ([how to read these pages](../README.md)). They are not Game HLE
routines: they have no shim of their own and no entry in the registry. The Game HLE routines that
call them compute them in place (`triv_exe`, src/hle/exe/exe_shim.h, through `nat_at` and
`call_atn`). The lifted code still calls the lifted functions.

Why ✅ (the edges probe, `scripts/build_hotprobe.py --fast --edges` (removed 2026-12-05), traces/ed2_champ10_1,
2026-12-04): the Game HLE routines make ~560 calls a frame into lifted code. Each costs ~20 ns
more than the body (performance-facts §4h), and these 22 functions take ~150 of them.

Each one leaves the machine as its lifted code does: eax (and ecx or edx where they change), the
flags, the memory it writes, and esp after its `ret`. Read on the patched exe on 2026-12-04.

| va | computes (ecx `this`, `i` the stack argument) | pops |
|---|---|--:|
| 0x455840 | eax = ([this+0x2c] & [0x4a1728]) != 0; flags of `0 − (−eax)` | 0 |
| 0x456e10 | the same on [this+0x28] & [0x49d440] | 0 |
| 0x401380, 0x43f990 | nothing | 0 |
| 0x47d810 | nothing | 4 |
| 0x47ed20, 0x459fe0 | eax = 0, flags of `test 0` | 0 |
| 0x459f00, 0x483970 | eax = 0, flags of `test 0` | 0xc |
| 0x455850 | [this+0x2c] keeps its high 16 bits; flags of `test` on the result | 0 |
| 0x41f050 | eax = [this + 0x280 + 4 i] | 4 |
| 0x455830 | ecx = [[0x4d64b8]+0x10], eax = [ecx] | 0 |
| 0x410db0, 0x410da0 | eax = this + 0x10, this + 4 | 0 |
| 0x413970, 0x413990, 0x485360 | eax = [this+0x270], [this+0x278], [this+0x64] | 0 |
| 0x441fe0 | eax = 1 | 0 |
| 0x4139a0, 0x41f060 | edx = 3 i, eax = [this + 52 i + 0x304] (0x6e0 for 0x41f060) | 4 |
| 0x486160 | i outside 0..2 becomes 3; eax = [this + 0xc + 4 i], flags of `test` on it; if it is 0, eax = [this+0x14] | 4 |
| 0x488630 | the library's `__ftol` (crt.md: its frame below esp, st0 popped) | 0 |

**Check** ✅ (2026-12-04):
- GAMEHLE=check over arcade and SALU (traces/vk_*): only the differences the registry already
  explains.
- GAMEHLE=1 FAST=1 with fx_rng=0 and strip_c2=0 (traces/va_*): probe, menus, arcade, arcade_v2,
  SALU and champ10_1 give traces and shots identical to the fast baselines gc0_*.
- Most callers of these functions are trace-only in the check build (0x449db0), so the shots are
  the proof. A first version of 0x41f050 that was wrong showed only there (the tyre marks).

## Other folds (2026-12-04)

- **0x47b810, the scene's piece sort**, inline in `scene_second_pass` 0x47b610 (`inl_47b810`,
  src/hle/exe/scene.c). It is a selection sort of the pieces at 0x5530fc by the key [[p+0xc]+0xc],
  unsigned, and it swaps on each improvement, as the routine does. It leaves the frame and the
  registers as the lifted code leaves them (the comment in scene.c lists them).
- **MGInput**: the patcher's query 0x100056c0 now answers the codes 0x400-0x4ff and jumps to the
  game's query by itself ([xinput.md](../MGInput/xinput.md)). `input_action_update` 0x10008630
  polls its sources natively ([pad.md](../MGInput/pad.md)).
