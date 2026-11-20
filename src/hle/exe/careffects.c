/* exe/careffects.c — the cars' effects: 0x4855f0, then 0x4856a0 and 0x485920 under it. Spec:
 * docs/game/hle/exe/cardraw.md. Split from carparts.c (2026-11-20): part of exe_hle.c, included
 * there after cardraws.c, one translation unit per module, never compiled alone. */

/* ---- the cars' effects (0x4855f0, then 0x4856a0 and 0x485920 under it) ---- */

/* exe:0x4855f0 (ecx the effect; a, b, c) thiscall ret 0xc: the effect's +0x4c = c; with a model
 * (+0x28): its direction +0x50 = (0, 0, 1) turned by +0x44 and +0x40 (0x46b880, 0x46b820), then by
 * -b[1] and -b[0] (the camera's angles); MGameGL's +0x90 (push), the effect's tree 0x4856a0 (this;
 * a, b, +0x28, +0x2c, &n) with a counter n = 1 in the frame, MGameGL's +0x98 (pop). edi, ebx, esi
 * saved; frame 0x10 bytes. */
static int hle_4855f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(sp + 0xC);
    g_esp = sp - 0x10;
    rf_push(g_edi);
    g_edi = g_ecx;
    hle_touch(g_edi + 0x4C, 4);
    MEM32(g_edi + 0x4C) = g_eax;
    g_eax = MEM32(g_edi + 0x28);
    hle_flags_test(g_eax);
    if (g_eax) {
        g_ecx = MEM32(g_edi + 0x44);
        rf_push(g_ebx);
        rf_push(g_esi);
        g_esi = g_edi + 0x50;
        rf_push(g_ecx), rf_push(g_esi), rf_push(g_esi);
        hle_touch(g_edi + 0x50, 12);
        MEM32(g_edi + 0x54) = 0;
        MEM32(g_esi) = 0;
        MEM32(g_edi + 0x58) = 0x3F800000u;
        cp_calln(0x0046B880u, sub_0046B880, 0x0048562Cu);
        g_edx = MEM32(g_edi + 0x40);
        rf_push(g_edx), rf_push(g_esi), rf_push(g_esi);
        cp_calln(0x0046B820u, sub_0046B820, 0x00485637u);
        g_ebx = MEM32(g_esp + 0x3C);
        g_eax = 0u - MEM32(g_ebx + 4);
        rf_push(g_eax), rf_push(g_esi), rf_push(g_esi);
        cp_calln(0x0046B880u, sub_0046B880, 0x00485648u);
        g_ecx = 0u - MEM32(g_ebx);
        rf_push(g_ecx), rf_push(g_esi), rf_push(g_esi);
        cp_calln(0x0046B820u, sub_0046B820, 0x00485654u);
        g_eax = MEM32(0x50B114u);
        g_edx = MEM32(g_eax);
        flags_add(g_esp, 0x30), g_esp += 0x30;
        rf_push(g_eax);
        cp_icall(MEM32(g_edx + 0x90), 0x0048565Fu, 0x00485665u);
        g_ecx = MEM32(g_edi + 0x2C);
        g_edx = MEM32(g_edi + 0x28);
        g_eax = g_esp + 0xC;
        rf_push(g_eax);
        g_eax = MEM32(g_esp + 0x24);
        rf_push(g_ecx), rf_push(g_edx), rf_push(g_ebx), rf_push(g_eax);
        g_ecx = g_edi;
        MEM32(g_esp + 0x20) = 1;
        cp_calln(0x004856A0u, sub_004856A0, 0x00485687u);
        cp_dev0(0x50B114u, 0x98, 1, 0x0048568Fu, 0x00485695u);
        g_esi = rf_pop();
        g_ebx = rf_pop();
    }
    g_edi = rf_pop();
    flags_add(g_esp, 0x10), g_esp += 0x10;
    g_esp += 4 + 0xC;                           /* ret 0xc */
    return 1;
}

/* « fld dword [src]; fstp dword [dst] » */
static inline void cp_fmove(uint32_t src, uint32_t dst)
{
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(src));
    hle_put_f32(dst, (float)fp_pop_impl(g_st, &g_fp_top));
}

/* exe:0x4856a0 (ecx the effect E; a, b, node, other, &n) thiscall ret 0x14, frame 0x58 and four
 * registers. Spec: docs/game/hle/exe/cardraw.md « The effects ». */
static int hle_4856a0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_esp = sp - 0x58;
    rf_push(g_esi);
    rf_push(g_edi);
    const uint32_t F = g_esp;                   /* sp - 0x60 */
    g_edi = MEM32(F + 0x6C);
    hle_flags_test(g_edi);
    g_esi = g_ecx;
    MEM32(F + 0x10) = 0, MEM32(F + 0x14) = 0, MEM32(F + 0x18) = 0;
    if (g_edi) {
        rf_push(g_ebx);
        rf_push(g_ebp);
        const uint32_t G = g_esp;               /* sp - 0x68: a +0x6c, b +0x70, node +0x74, other +0x78, &n +0x7c */
        do {
            g_ebp = MEM32(G + 0x6C);
            g_eax = g_ebp;
            g_ecx = MEM32(g_eax);
            g_edx = MEM32(g_eax + 4);
            MEM32(G + 0x38) = g_ecx;
            g_ecx = MEM32(g_eax + 8);
            MEM32(G + 0x3C) = g_edx;
            g_edx = MEM32(g_eax + 0xC);
            g_eax = G + 0x38;
            rf_push(g_eax);
            MEM32(g_esp + 0x44) = g_ecx;
            g_ebx = g_esi + 0x30;
            g_ecx = g_esp + 0x3C;
            rf_push(g_ebx), rf_push(g_ecx);
            MEM32(g_esp + 0x50) = g_edx;
            cp_calln(0x0046B730u, sub_0046B730, 0x00485701u);
            cp_fmove(g_esp + 0x44, g_esp + 0x54);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x48));
            g_edx = g_esp + 0x54;
            hle_put_f32(g_esp + 0x58, (float)fp_pop_impl(g_st, &g_fp_top));
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x4C));
            rf_push(g_edx);
            hle_put_f32(g_esp + 0x60, (float)fp_pop_impl(g_st, &g_fp_top));
            cp_calln(0x0046B770u, sub_0046B770, 0x00485723u);
            g_eax = MEM32(g_esp + 0x58), g_ecx = MEM32(g_esp + 0x5C), g_edx = MEM32(g_esp + 0x60);
            MEM32(g_esp + 0x28) = g_eax;
            g_eax = MEM32(g_esp + 0x64);
            MEM32(g_esp + 0x34) = g_eax;
            g_eax = MEM32(0x4D03E0u);
            flags_add(g_esp, 0x10), g_esp += 0x10;
            hle_flags_test(g_eax);
            MEM32(g_esp + 0x1C) = g_ecx;
            MEM32(g_esp + 0x20) = g_edx;
            if (g_eax) {                        /* v turned by the camera's angles */
                g_ecx = MEM32(g_esp + 0x70);
                g_edx = 0u - MEM32(g_ecx + 4);
                rf_push(g_edx);
                g_eax = g_esp + 0x1C;
                rf_push(g_eax);
                g_ecx = g_esp + 0x20;
                rf_push(g_ecx);
                cp_calln(0x0046B880u, sub_0046B880, 0x00485768u);
                g_edx = MEM32(g_esp + 0x7C);
                g_eax = 0u - MEM32(g_edx);
                rf_push(g_eax);
                g_ecx = g_esp + 0x28;
                rf_push(g_ecx);
                g_edx = g_esp + 0x2C;
                rf_push(g_edx);
                cp_calln(0x0046B820u, sub_0046B820, 0x00485780u);
                flags_add(g_esp, 0x18), g_esp += 0x18;
            }
            cp_dev0(0x50B114u, 0x90, 1, 0x0048578Bu, 0x00485791u);
            g_eax = g_esi + 0x50;
            rf_push(g_eax);
            g_edx = g_esp + 0x1C;
            rf_push(g_edx);
            cp_calln(0x0046B670u, sub_0046B670, 0x0048579Fu);
            hle_put_f32(g_esp + 0x7C, (float)fp_pop_impl(g_st, &g_fp_top));
            g_eax = MEM32(g_esi + 0x24);
            flags_add(g_esp, 8), g_esp += 8;
            flags_cmp(g_eax, 1);
            int twice = g_eax == 1;
            if (!twice) {
                flags_cmp(g_eax, 4);
                twice = g_eax == 4;
            }
            if (twice) {
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x74));
                g_st[0] *= (double)hle_f32(0x4952DCu);
                hle_put_f32(g_esp + 0x74, (float)fp_pop_impl(g_st, &g_fp_top));
            }
            g_eax = MEM32(g_ebp), g_ecx = MEM32(g_ebp + 4), g_edx = MEM32(g_ebp + 8);
            MEM32(g_esp + 0x2C) = g_ecx;
            g_ecx = g_esp + 0x28;
            rf_push(g_ecx);
            MEM32(g_esp + 0x34) = g_edx;
            MEM32(g_esp + 0x2C) = g_eax;
            g_eax = MEM32(g_ebp + 0xC);
            g_edx = g_esp + 0x2C;
            rf_push(g_ebx), rf_push(g_edx);
            MEM32(g_esp + 0x40) = g_eax;
            cp_calln(0x0046B730u, sub_0046B730, 0x004857EDu);
            g_ecx = MEM32(g_esp + 0x38), g_eax = MEM32(g_esp + 0x34), g_edx = MEM32(g_esp + 0x3C);
            MEM32(g_esp + 0x68) = g_ecx;
            MEM32(g_esp + 0x64) = g_eax;
            g_eax = MEM32(g_esp + 0x40);
            g_ecx = g_esp + 0x64;
            rf_push(g_ecx);
            MEM32(g_esp + 0x70) = g_edx;
            MEM32(g_esp + 0x74) = g_eax;
            cp_calln(0x0046B7A0u, sub_0046B7A0, 0x00485817u);
            hle_put_f32(g_esp + 0x20, (float)fp_pop_impl(g_st, &g_fp_top));
            g_edx = MEM32(0x50B110u);
            g_eax = MEM32(g_edx + 0x564Cu);
            g_ecx = g_eax;
            rf_push(g_ecx);
            MEM32(g_esp + 0x28) = g_eax;
            cp_calln(0x0046B5A0u, sub_0046B5A0, 0x00485833u);
            g_st[0] *= (double)hle_f32(g_esp + 0x24);
            flags_add(g_esp, 0x14), g_esp += 0x14;
            hle_put_f32(g_esp + 0x10, (float)fp_pop_impl(g_st, &g_fp_top));
            {                                   /* fld d; fcomp 0.0; fnstsw ax; test ah, 1 */
                const double d = (double)hle_f32(g_esp + 0x74);
                fp_push_impl(g_st, &g_fp_top, d);
                fp_pop_impl(g_st, &g_fp_top);
                g_eax = fnstsw_ax(g_eax, d, (double)hle_f32(0x4952F4u));
            }
            flags_narrow_test8(g_eax >> 8, 1);
            if ((g_eax >> 8) & 1) {             /* facing: the sprites */
                g_ecx = MEM32(g_edi + 0x28);
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x74));
                g_eax = MEM32(0x50B114u);
                g_st[0] *= (double)hle_f32(0x4952DCu);
                g_edx = MEM32(g_eax);
                rf_push(g_ecx);
                g_ecx = MEM32(g_edi + 0x24);
                hle_put_f32(g_esp + 0x78, (float)fp_pop_impl(g_st, &g_fp_top));
                rf_push(g_ecx);
                g_ecx = MEM32(g_edi + 0x20);
                rf_push(g_ecx), rf_push(g_eax);
                cp_icall(MEM32(g_edx + 0xA8), 0x00485871u, 0x00485877u);
                g_eax = MEM32(g_esp + 0x7C);
                g_ecx = MEM32(g_esi + 0x24);
                g_edx = MEM32(g_esi + 0x48);
                g_ebx = MEM32(g_esp + 0x74);
                g_ebp = MEM32(g_esp + 0x10);
                rf_push(g_eax), rf_push(g_ecx), rf_push(g_edi), rf_push(g_ebx);
                g_edx = 0u - g_edx;
                rf_push(g_ebp);
                g_ecx = g_esi;
                hle_touch(g_esi + 0x18, 4);
                MEM32(g_esi + 0x18) = g_edx;
                cp_calln(0x00485920u, sub_00485920, 0x0048589Au);
                g_eax = MEM32(g_esi + 0x24);
                hle_flags_test(g_eax);
                if (!g_eax) {
                    g_edx = MEM32(g_esp + 0x7C);
                    g_eax = MEM32(g_esp + 0x78);
                    rf_push(g_edx), rf_push(2), rf_push(g_eax), rf_push(g_ebx), rf_push(g_ebp);
                    g_ecx = g_esi;
                    cp_calln(0x00485920u, sub_00485920, 0x004858B6u);
                }
            }
            g_ecx = MEM32(g_edi + 0x60);
            hle_flags_test(g_ecx);
            g_ebx = MEM32(g_esp + 0x78);
            if (g_ecx) {                        /* the child, with the other list's */
                hle_flags_test(g_ebx);
                g_eax = g_ebx ? MEM32(g_ebx + 0x60) : 0;
                g_edx = MEM32(g_esp + 0x7C);
                rf_push(g_edx), rf_push(g_eax);
                g_eax = MEM32(g_esp + 0x78);
                rf_push(g_ecx);
                g_ecx = MEM32(g_esp + 0x78);
                rf_push(g_eax), rf_push(g_ecx);
                g_ecx = g_esi;
                cp_calln(0x004856A0u, sub_004856A0, 0x004858E4u);
            }
            cp_dev0(0x50B114u, 0x98, 2, 0x004858ECu, 0x004858F2u);
            hle_flags_test(g_ebx);
            g_edi = MEM32(g_edi + 0x64);
            MEM32(g_esp + 0x78) = g_ebx ? MEM32(g_ebx + 0x64) : g_ebx;
            if (g_ebx)
                g_eax = MEM32(g_ebx + 0x64);
            hle_flags_test(g_edi);
        } while (g_edi);
        g_ebp = rf_pop();
        g_ebx = rf_pop();
    }
    g_edi = rf_pop();
    g_esi = rf_pop();
    flags_add(g_esp, 0x58), g_esp += 0x58;
    g_esp += 4 + 0x14;                          /* ret 0x14 */
    return 1;
}

/* exe:0x485920 (ecx the effect E; r, d, node, kind, &n) thiscall ret 0x14: a node's sprite
 * (docs/game/hle/exe/cardraw.md « The effects »). kind 0: nothing. Else the node's model
 * ([node]: its vertices [model], count +0xc) is made from the node's template (+0x70, 16 bytes
 * a vertex):
 *  - kind 2 (the corners): first the four edges of the quad named by the model's +4 (four
 *    indices) measured, the shortest kept in a frame slot (0x46b580's square root: xmm0 lane 0
 *    and [0x5085c4]; nothing reads the result but those slots), the table value at 0x888 kept
 *    once in [0x553544] (0x46b510, guarded by bit 0 of [0x553540]); the size s = r × [0x4d03e4]
 *    raised to [0x4d03ec] then × d lowered to [0x4d03f0]; the fade f = 2 (d − [0x4953b0]), or
 *    (d − [0x49acec]) × [0x49acd0] in the race block's modes 0, 4, 5, raised to [0x4952f4];
 *    d = f × [0x4d03f4]; each vertex x, y × s, z copied; the colour slot from E+0x4c's table;
 *  - other kinds: d = 2 (d − [0x4953b0]), 0 below [0x4952f4]; each vertex x × [0x4956c0], y, z
 *    copied; kind 4: d × [0x4d03fc]; the colour slot 0.
 * Then the sprite [E+8]: E+0x20 = the colour [0x553548 + 4 slot]; its rectangle from the model's
 * vertices 0 and 3 and the table at 0x4d0284 (0x20 bytes for E+0x24); its colour = (__ftol(the
 * effect's +4 method () as an integer × d × [0x4958e8] × [0x4956bc]) << 24) | 0xffffff, +0xc = 1;
 * the zero point through the 3D device's +0xe8 (MGameGL 0x1000fa80); 0x46d560 (the renderer; the
 * sprite, E+0xc, the point's depth). 0x46b580, 0x46b510 and __ftol inline. Every x87 push and pop
 * as the lifted code makes them (the window as it leaves it), each operation in double as the
 * lifted x87 code; the frame slots, the stack below esp, registers and flags as it leaves them.
 * NEON: no lanes for double precision on ARMv7; the vertex loops are 1 to 4 vertices. */
/* the x87 work in locals (2026-11-20: through the window's slots it cost as much as the lifted
 * code, run84): each value the double the x87 holds, every compare on it; the window as the
 * lifted pushes and pops leave it is set once at the end (hle_x87_clear_from: a sequence of
 * pushes and pops reaching depth m leaves st(8-m)..st7 zero, the rest as they were) */
static float fx_sqrt_at(uint32_t ret)           /* 0x46b580 (f): its return slot at ret, f above it */
{
    const float v = sqrtf(hle_f32(ret + 4));    /* sqrtss: correctly rounded, as sqrtf */
    memcpy(&g_xmm[0].u32[0], &v, 4);
    hle_touch(0x5085C4u, 4);
    hle_put_f32(0x5085C4u, v);                  /* movss [0x5085c4]; fld [0x5085c4] */
    return v;
}

static int hle_485920(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t kind = MEM32(sp + 0x10), E = g_ecx;
    if (!kind) {                                /* sub esp, 0x2c; push esi; ... pop esi; add esp, 0x2c */
        MEM32(sp - 0x30) = g_esi;
        g_eax = 0;
        flags_add(sp - 0x2c, 0x2c);
        g_esp = sp + 0x18;
        return 1;
    }
    const uint32_t vfn = MEM32(MEM32(E) + 4);
    if (!icall_fn4(vfn) && !SR2_HLE_LIST(vfn))
        return 0;                               /* before anything is written */
    const uint32_t B = sp - 0x3c;               /* esp in the body */
    MEM32(B + 0xc) = g_esi, MEM32(B + 8) = g_ebx, MEM32(B + 4) = g_ebp, MEM32(B) = g_edi;
    const uint32_t node = MEM32(B + 0x48);
    uint32_t idx, ebx, ebp = g_ebp;
    int depth;                                  /* the x87 depth the lifted code reaches */
    if (kind != 2) {
        depth = 1;
        double t = (double)hle_f32(B + 0x44) - (double)hle_f32(0x4953B0u);
        t += t;
        hle_put_f32(B + 0x44, (float)t);        /* fst; fcomp [0x4952f4] */
        if (!(t >= (double)hle_f32(0x4952F4u)))
            MEM32(B + 0x44) = 0;
        const double k = (double)hle_f32(0x4956C0u);
        uint32_t src = MEM32(node + 0x70);
        ebx = 0;
        if ((int32_t)MEM32(MEM32(node) + 0xc) > 0) {
            uint32_t off = 0;
            src += 8;
            do {
                const double v = (double)hle_f32(src - 8) * k;
                ebx++, src += 0x10, off += 0x20;
                const uint32_t dst = MEM32(MEM32(node));
                hle_touch(dst + off - 0x20, 12);
                hle_put_f32(dst + off - 0x20, (float)v);
                ebp = MEM32(src - 0x14);
                MEM32(dst + off - 0x1c) = ebp;
                ebp = MEM32(src - 0x10);
                MEM32(MEM32(MEM32(node)) + off - 0x18) = ebp;
            } while ((int32_t)ebx < (int32_t)MEM32(MEM32(node) + 0xc));
        }
        if (MEM32(B + 0x4c) == 4)
            hle_put_f32(B + 0x44, (float)((double)hle_f32(0x4D03FCu) * (double)hle_f32(B + 0x44)));
        idx = 0;                                /* xor eax, eax */
    } else {
        depth = 5;                              /* the edges' dz, dy, dx and two products */
        const uint32_t model = MEM32(node), tbl = MEM32(model + 4), src = MEM32(node + 0x70);
        ebp = src;
        MEM32(B + 0x10) = 0x501502F9u;          /* the shortest so far: 1e10 */
        MEM32(B + 0x14) = tbl, MEM32(B + 0x4c) = tbl;
        for (ebx = 1;; ) {
            const uint32_t cur = MEM32(B + 0x4c);
            const uint32_t pa = src + (MEM32(cur) << 4), pb = src + (MEM32(MEM32(B + 0x14) + 4u * (ebx & 3)) << 4);
            const double dx = (double)hle_f32(pa) - (double)hle_f32(pb);
            const double dy = (double)hle_f32(pa + 4) - (double)hle_f32(pb + 4);
            const double dz = (double)hle_f32(pa + 8) - (double)hle_f32(pb + 8);
            const double s2 = dz * dz + dy * dy + dx * dx;   /* (dz² + dy²) + dx², as the faddp's */
            hle_put_f32(B + 0x48, (float)s2);
            MEM32(B - 4) = MEM32(B + 0x48), MEM32(B - 8) = RECOMP_RETADDR;
            const double len = (double)fx_sqrt_at(B - 8);
            if (!(len > (double)hle_f32(B + 0x10))) {   /* fcomp: below, equal or unordered */
                MEM32(B - 4) = MEM32(B + 0x48), MEM32(B - 8) = RECOMP_RETADDR;
                hle_put_f32(B + 0x10, fx_sqrt_at(B - 8));
            }
            MEM32(B + 0x4c) = cur + 4;
            ebx++;
            if ((int32_t)(ebx - 1) >= 4)
                break;
        }
        const uint8_t once = MEM8(0x553540u);
        if (!(once & 1)) {
            hle_touch(0x553540u, 8);
            MEM8(0x553540u) = (uint8_t)(once | 1);
            MEM32(B - 4) = 0x888u, MEM32(B - 8) = RECOMP_RETADDR;
            hle_put_f32(0x553544u, hle_f32(0x5BA004u + 8u * 0x888u));   /* 0x46b510 (0x888); fstp */
        }
        double size = (double)hle_f32(0x4D03E4u) * (double)hle_f32(B + 0x40);
        if ((double)hle_f32(0x4D03ECu) > size)  /* fcomp st(1): neither below nor equal nor unordered */
            size = (double)hle_f32(0x4D03ECu);
        size *= (double)hle_f32(B + 0x44);
        if (!((double)hle_f32(0x4D03F0u) >= size))   /* C0: below or unordered */
            size = (double)hle_f32(0x4D03F0u);
        double fade = (double)hle_f32(B + 0x44) - (double)hle_f32(0x4953B0u);
        fade += fade;
        const uint32_t mode = MEM32(MEM32(0x50B108u) + 0x54);
        if (mode == 0 || mode == 4 || mode == 5)
            fade = ((double)hle_f32(B + 0x44) - (double)hle_f32(0x49ACECu)) * (double)hle_f32(0x49ACD0u);
        if (!(fade >= (double)hle_f32(0x4952F4u)))   /* fcom: C0 */
            fade = (double)hle_f32(0x4952F4u);
        hle_put_f32(B + 0x44, (float)((double)hle_f32(0x4D03F4u) * fade));
        ebx = 0;
        if ((int32_t)MEM32(MEM32(node) + 0xc) > 0) {
            uint32_t a = src + 8, off = 0;
            do {
                const double vx = (double)hle_f32(a - 8) * size;
                ebx++, a += 0x10;
                uint32_t dst = MEM32(MEM32(node));
                hle_touch(dst + off, 12);
                hle_put_f32(dst + off, (float)vx);
                const double vy = (double)hle_f32(a - 0x14) * size;
                off += 0x20;
                dst = MEM32(MEM32(node));
                hle_put_f32(dst + off - 0x1c, (float)vy);
                ebp = MEM32(a - 0x10);
                MEM32(MEM32(MEM32(node)) + off - 0x18) = ebp;
            } while ((int32_t)ebx < (int32_t)MEM32(MEM32(node) + 0xc));
        }
        idx = MEM32(0x4D0368u + 4u * MEM32(E + 0x4c));
    }
    /* the sprite */
    const uint32_t model = MEM32(node), k = MEM32(E + 0x24) << 5;
    hle_touch(E + 0x20, 4);
    MEM32(E + 0x20) = MEM32(0x553548u + 4u * idx);
    {
        const uint32_t P = MEM32(E + 8), S = MEM32(P), dst = MEM32(model);
        hle_touch(S, 0x20);
        MEM32(S) = MEM32(dst), MEM32(S + 4) = MEM32(dst + 4);
        MEM32(S + 8) = MEM32(0x4D0284u + k), MEM32(S + 0xc) = MEM32(0x4D0288u + k);
        MEM32(S + 0x10) = MEM32(dst + 0x60), MEM32(S + 0x14) = MEM32(dst + 0x64);
        MEM32(S + 0x18) = MEM32(0x4D029Cu + k), MEM32(S + 0x1c) = MEM32(0x4D02A0u + k);
        g_eax = MEM32(0x4D02A0u + k);
    }
    g_ecx = E, g_edx = MEM32(E), g_esi = E, g_edi = model, g_ebx = ebx, g_ebp = ebp;
    hle_flags_test(0);                          /* (the flags the method starts from: not read) */
    hle_x87_clear_from(8 - depth);              /* the window as the pushes and pops so far leave it */
    RECOMP_CALL_SITE(0x00485C12u);
    method_at(B, vfn);                          /* the effect's +4: its level */
    MEM32(B + 0x14) = g_eax, MEM32(B + 0x18) = 0;
    {
        const int64_t q = (int64_t)(uint64_t)g_eax;   /* fild qword: the level, high word 0 */
        fp_push_impl(g_st, &g_fp_top, (double)q), g_st_i64[0] = q;
    }
    g_st[0] *= (double)hle_f32(B + 0x44);
    g_st[0] *= (double)hle_f32(0x4958E8u);
    g_st[0] *= (double)hle_f32(0x4956BCu);
    MEM32(B - 4) = RECOMP_RETADDR;
    ftol_at(B - 4);                             /* __ftol: eax, edx, its frame and flags */
    {
        const uint32_t P = MEM32(E + 8);
        hle_touch(P + 4, 12);
        MEM32(P + 4) = (g_eax << 24) | 0xFFFFFFu;
        MEM32(P + 0xc) = 1;
    }
    const uint32_t dev = MEM32(0x50B114u);
    MEM32(B - 4) = B + 0x1c, MEM32(B - 8) = B + 0x2c;
    MEM32(B + 0x1c) = 0, MEM32(B + 0x20) = 0, MEM32(B + 0x24) = 0, MEM32(B + 0x28) = 0;
    MEM32(B - 0xc) = dev;
    g_eax = dev, g_ecx = MEM32(dev), g_edx = B + 0x2c;
    RECOMP_CALL_SITE(0x00485C87u);
    method_at(B - 0xc, MEM32(g_ecx + 0xE8));   /* the zero point through the matrix */
    {
        const uint32_t P = MEM32(E + 8);
        g_eax = MEM32(B + 0x34), g_edx = P;
        MEM32(B - 4) = g_eax, MEM32(B - 8) = E + 0xc, MEM32(B - 0xc) = P;
        g_ecx = MEM32(0x50B110u);
        RECOMP_CALL_SITE(0x00485C9Fu);
        call_atn(B - 0xc, 0x0046D560u, sub_0046D560);
    }
    g_edi = MEM32(B), g_ebp = MEM32(B + 4), g_ebx = MEM32(B + 8), g_esi = MEM32(B + 0xc);
    flags_add(B + 0x10, 0x2c);
    g_esp = sp + 0x18;
    return 1;
}
