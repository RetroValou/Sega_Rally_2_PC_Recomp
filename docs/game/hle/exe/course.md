# The course drawn (exe)

What the routines compute ([how to read these pages](../README.md)). Written as Game HLE for
reading (owner, 2026-11-13: the course is a 3D model that hardly moves; once readable, its
drawing can be optimised). Read on the patched exe's lifted code, 2026-11-13. Where they sit:
[raceframe.md](raceframe.md) (0x418b00 → the tasks → 0x47c280 → 0x47bed0) and
[visibility.md](visibility.md) (0x47bed0, 0x47c050, 0x47b610).

The course's level of detail: 0x47c050 keeps a node whose level (+0x6c) is not above the
settings' `[[0x50afdc]+0x4c]`. Measured over champ10_1 (a temporary probe, 2026-11-13): that
threshold is 2 and the nodes' levels are 0, 1 and 2 only: every node is kept, the course is
drawn at its highest detail already.

## `exe:0x47b170` — `scene_distances`

**Computes** ✅ — `(ecx the scene)`, plain `ret`. z = the renderer `[0x50b110]`'s +0x564c (its
+0x5648 stored first at 0x5530e4, then overwritten by z; eax ends with z's bits, edx with
+0x5648's). Then, each an x87 product stored to float: the scene's +0x226c = z × its +0x28;
`[0x54de3c]` = `[0x553500]` × z; `[0x54e2bc]` = z × the float at 0x4956fc. Flags untouched.

## `exe:0x46d050` — `scene_batch_draw`

**Computes** ✅ — `(ecx the renderer; batch)`, thiscall, `ret 4`: `[this]`'s +0x64 with the
batch (`[this]` pushed as its `this`).

## `exe:0x46cec0` — `scene_items_end`

**Computes** ✅ — `(ecx the renderer)`, plain `ret`: `push esi`; the 3D device `[this+4]`'s +0xf0
(0) and +0xe8 (0); the current material `[this+0x9a80]` = −1; `pop esi`.

## `exe:0x46cdd0` — `scene_item_states`

**Computes** ✅ — `(ecx the renderer; item)`, thiscall, `ret 4`. `push esi, edi`. The item's
material (+0xc): 0x78 or more and not −1 → −1 in the item. When it differs from the renderer's
current one (+0x214): it becomes the current one, the 3D device `[this+4]`'s +0xac (material);
then, by the material's flags `[[this+0x18] + 4·material]` (−1 or 0: none): none → the
device's +0xf0 (0) and +0xe8 (0); bit 1 → +0xf0 (1), +0xe8 (0); else bit 3 → +0xf0 (0), +0xe8
(1); else nothing. Then the mesh `[item+4]`: when its first word is not the current texture
`[this+0x9a80]`, it becomes it and `[this]`'s +0x54 (the mesh). `pop edi, esi`.
🔶 +0xf0 and +0xe8 read as the blending and the depth writes (the transparent pieces).

## `exe:0x46cef0` — `scene_item_draw`

**Computes** ✅ — `(ecx the renderer; item)`, thiscall, `ret 4`. `push esi, edi`. A material
(not −1) with bit 3 in the flags table: 0x46d8f0 (the item) and return. Else: the mesh's first
word not the current texture → `[this]`'s +0x54 (the mesh), then it becomes the current one;
the material not the current one → the device's +0xac (material), then it becomes the current
one; `[this]`'s +0x64 with the item's +0 (its draw). `pop edi, esi`.

## `exe:0x46d8f0` — `scene_item_keep_transparent`

**Computes** ✅ — `(ecx the renderer; item)`, thiscall, `ret 4`. `sub esp, 0x10`, `push esi`;
nothing more when 0x100 items are kept (`[this+0x9a84]`, signed compare). Else `push ebx, edi`:
the item's centre (+0x10, three words) copied to a local and put through the 3D device
`[this]`'s +0xe8 in place; its depth (lane 2) compared with the near plane `[this+0x5640]`
(x87 `fcomp`, `test ah, 0x41`): not beyond it, the key 0; else the device's +0x40 on that depth
(a float in st0, `fst` to the argument's slot), 1.0 when it is not below the float at 0x495314.
The entry at `this + 0x9a88 + 0x58·n`: +0 = 1, +4 = the key's low 24 bits, +8 = the mesh's
(+4) first word (its texture), +0xc = the material, +0x10.. the device's +0x8c (its current
matrix), +0x50 = `[this+0xf688]`, +0x54 = the item; `[this + 0xf288 + 4n]` = the entry; n + 1.
These are the pieces 0x47b610 draws by material after the opaque ones.

**The shims** (src/hle/exe/course.c): the stack moved as the lifted code moves it
(raceframe.c's `rf_push`/`rf_pop`), the methods called with its registers, the x87 window by
the runtime's push and pop.

**Check** (2026-11-13, traces/crc_*, crf_*): 0x47b170 0 differ over arcade, SALU, champ10_1; 0x46d050 differs in ecx alone (MGameD3D's draw counter counted twice by the check, as 0x1000d440); 0x46cec0 in stack words below esp only (the device's state methods take their early path on the check's second run). GAMEHLE=1 arcade, champ10_1, SALU traces and shots identical to the fast baselines. 0x46cdd0, 0x46cef0, 0x46d8f0: pending.
