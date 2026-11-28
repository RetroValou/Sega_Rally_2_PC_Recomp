/* exe/course.c — the course's drawing, routine by routine, written for reading (owner,
 * 2026-11-13: the course is a 3D model that hardly moves; readable, it can be optimised).
 * Part of exe_hle.c, included there after raceframe.c (rf_push, rf_method): one translation
 * unit per module, never compiled alone. Spec: docs/game/hle/exe/course.md. */

/* exe:0x46d050 (ecx the renderer; batch), thiscall ret 4: the renderer's [this]'s +0x64 with
 * the batch (the method that draws a batch of the scene's pieces). */
static int hle_46d050(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    g_edx = MEM32(E + 4);
    g_eax = MEM32(g_ecx);
    g_ecx = MEM32(g_eax);
    rf_push(g_edx);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x64));
    g_esp += 8;                                 /* ret 4 */
    return 1;
}

/* draw_far for the course's detail buckets (the walks 0x47b8b0, 0x47bb00): bucket k's limit
 * [0x54e2bc] times draw_far's factor. Buckets 1, 2, 3, 7, 9, 10, 11 leave the game's state alone;
 * 4, 5 and 6 drawn farther make the RNG diverge (arcade from steps 2831, 3400, 1761; traces/df4_k*,
 * 2026-11-22), taken all the same (owner, 2026-11-22: the gap accepted, as obj_view's). The mask
 * keeps the split, should a picture-only draw_far be wanted again (0xE8E). */
#define COURSE_DETAIL_FAR 0xEFEu
static float course_detail_limit(uint32_t k)
{
    const float lim = hle_f32(0x54E2BCu);
#ifndef SR2_GAME_HLE_CHECK
    if (d3d_far_on() && k < 32 && (COURSE_DETAIL_FAR >> k & 1))
        return (float)(lim * d3d_far_factor());
#endif
    return lim;
}

/* exe:0x47b170 (ecx the scene), plain ret: the scene's distances from the camera's zoom.
 * z = the renderer [0x50b110]'s +0x564c (its +0x5648 first stored at 0x5530e4, then
 * overwritten: eax and edx keep them); the scene's +0x226c = z × its +0x28; [0x54de3c] =
 * [0x553500] × z; [0x54e2bc] = z × the float at 0x4956fc. Each product an x87 multiply
 * stored to float. */
static int hle_47b170(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    g_eax = MEM32(0x50B110u);
    g_edx = MEM32(g_eax + 0x5648u);
    hle_touch(0x5530E4u, 4);
    MEM32(0x5530E4u) = g_edx;
    g_eax = MEM32(g_eax + 0x564Cu);
    MEM32(0x5530E4u) = g_eax;
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5530E4u));
    g_st[0] *= (double)hle_f32(self + 0x28);
    hle_touch(self + 0x226C, 4);
    hle_put_f32(self + 0x226C, (float)fp_pop_impl(g_st, &g_fp_top));
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x553500u));
    g_st[0] *= (double)hle_f32(0x5530E4u);
    hle_touch(0x54DE3Cu, 4);
    hle_put_f32(0x54DE3Cu, (float)fp_pop_impl(g_st, &g_fp_top));
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5530E4u));
    g_st[0] *= (double)hle_f32(0x4956FCu);
    hle_touch(0x54E2BCu, 4);
    hle_put_f32(0x54E2BCu, (float)fp_pop_impl(g_st, &g_fp_top));
#ifndef SR2_GAME_HLE_CHECK
    if (d3d_far_on()) {                         /* draw_far: the sections' buckets drawn farther (picture only) */
        const double k = (double)d3d_far_factor();
        hle_put_f32(0x54DE3Cu, (float)(hle_f32(0x54DE3Cu) * k));
        static int said;
        if (!said)
            said = 1, fprintf(stderr, "[hle] exe 0x47b170: the course's bucket distances by draw_far (%g)\n", k);
    }
#endif
    g_esp += 4;                                 /* ret */
    return 1;
}

/* exe:0x46cec0 (ecx the renderer), plain ret: after the scene's items, the 3D device
 * [this+4]'s +0xf0 (0) and +0xe8 (0), and the current material [this+0x9a80] = -1. */
static int hle_46cec0(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    rf_push(g_esi);
    g_esi = g_ecx;
    g_eax = MEM32(g_esi + 4);
    g_ecx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0xF0));
    g_eax = MEM32(g_esi + 4);
    g_edx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_edx + 0xE8));
    hle_touch(g_esi + 0x9A80, 4);
    MEM32(g_esi + 0x9A80) = 0xFFFFFFFFu;
    g_esi = rf_pop();
    g_esp += 4;                                 /* ret */
    return 1;
}

/* exe:0x46cdd0 (ecx the renderer; item), thiscall ret 4: an item's states before its draw.
 * Its material (+0xc) of 0x78 or more (and not -1) is made -1 in the item. When it is not the
 * renderer's current one (+0x214): that becomes it, the 3D device [this+4]'s +0xac (material);
 * then by the material's flags ([this+0x18][material]): none (or no material) the device's
 * +0xf0 (0) and +0xe8 (0); bit 1 +0xf0 (1) and +0xe8 (0); else bit 3 +0xf0 (0) and +0xe8 (1);
 * else nothing. Then when the item's mesh (+4) has another first word than the current
 * texture [this+0x9a80]: that word becomes it and [this]'s +0x54 (the mesh). */
static int hle_46cdd0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    rf_push(g_esi);
    rf_push(g_edi);
    g_edi = MEM32(E + 4);
    g_eax = MEM32(g_edi + 0xC);
    flags_cmp(g_eax, 0xFFFFFFFFu);
    g_esi = g_ecx;
    if (g_eax < 0xFFFFFFFFu) {
        flags_cmp(g_eax, 0x78);
        if (!(g_eax < 0x78)) {
            hle_touch(g_edi + 0xC, 4);
            MEM32(g_edi + 0xC) = 0xFFFFFFFFu;
        }
    }
    g_eax = MEM32(g_edi + 0xC);                 /* 0x46cdec */
    flags_cmp(MEM32(g_esi + 0x214), g_eax);
    if (MEM32(g_esi + 0x214) != g_eax) {
        hle_touch(g_esi + 0x214, 4);
        MEM32(g_esi + 0x214) = g_eax;
        g_edx = MEM32(g_edi + 0xC);
        g_eax = MEM32(g_esi + 4);
        g_ecx = MEM32(g_eax);
        rf_push(g_edx);
        rf_push(g_eax);
        rf_method(MEM32(g_ecx + 0xAC));
        g_eax = MEM32(g_edi + 0xC);
        flags_cmp(g_eax, 0xFFFFFFFFu);
        int a = 0, b = 0, act = 1;              /* +0xf0 (a), +0xe8 (b) */
        if (g_eax != 0xFFFFFFFFu) {
            g_ecx = MEM32(g_esi + 0x18);
            g_eax = MEM32(g_ecx + g_eax * 4);
            hle_flags_test(g_eax);
            if (g_eax) {
                flags_narrow_test8(g_eax, 2);
                if (g_eax & 2)
                    a = 1;
                else {
                    flags_narrow_test8(g_eax, 8);
                    if (g_eax & 8)
                        b = 1;
                    else
                        act = 0;
                }
            }
        }
        if (act) {
            g_eax = MEM32(g_esi + 4);
            g_edx = MEM32(g_eax);
            rf_push((uint32_t)a);
            rf_push(g_eax);
            rf_method(MEM32(g_edx + 0xF0));
            g_eax = MEM32(g_esi + 4);
            g_ecx = MEM32(g_eax);
            rf_push((uint32_t)b);
            rf_push(g_eax);
            rf_method(MEM32(g_ecx + 0xE8));
        }
    }
    g_edx = MEM32(g_edi + 4);                   /* 0x46ce63: the mesh's texture */
    g_eax = MEM32(g_edx);
    flags_cmp(MEM32(g_esi + 0x9A80), g_eax);
    if (MEM32(g_esi + 0x9A80) != g_eax) {
        hle_touch(g_esi + 0x9A80, 4);
        MEM32(g_esi + 0x9A80) = g_eax;
        g_ecx = MEM32(g_edi + 4);
        g_esi = MEM32(g_esi);
        g_eax = MEM32(g_esi);
        rf_push(g_ecx);
        rf_push(g_esi);
        rf_method(MEM32(g_eax + 0x54));
    }
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_esp += 8;                                 /* ret 4 */
    return 1;
}

/* exe:0x46cef0 (ecx the renderer; item), thiscall ret 4: an item drawn. When its material
 * (+0xc, not -1) has bit 3 in the flags table [this+0x18]: 0x46d8f0 (the item) does it all.
 * Else: when the mesh's (+4) first word is not the current texture [this+0x9a80], [this]'s
 * +0x54 (the mesh) and that word becomes it; when the material is not the current one
 * (+0x214), the device [this+4]'s +0xac (material) and it becomes it; then [this]'s +0x64 with
 * the item's +0 (its draw). */
static int hle_46cef0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    rf_push(g_esi);
    rf_push(g_edi);
    g_edi = MEM32(E + 4);
    g_eax = MEM32(g_edi + 0xC);
    flags_cmp(g_eax, 0xFFFFFFFFu);
    g_esi = g_ecx;
    if (g_eax != 0xFFFFFFFFu) {
        g_ecx = MEM32(g_esi + 0x18);
        const uint32_t f = MEM8(g_ecx + g_eax * 4);
        flags_narrow_test8(f, 8);
        if (f & 8) {
            rf_push(g_edi);
            g_ecx = g_esi;
            RECOMP_CALL_SITE(0x0046CF0Cu);
            call_atn(g_esp, 0x0046D8F0u, sub_0046D8F0);
            g_edi = rf_pop();
            g_esi = rf_pop();
            g_esp += 8;
            return 1;
        }
    }
    g_ecx = MEM32(g_edi + 4);                   /* 0x46cf16 */
    g_edx = MEM32(g_esi + 0x9A80);
    flags_cmp(g_edx, MEM32(g_ecx));
    if (g_edx != MEM32(g_ecx)) {
        g_eax = MEM32(g_esi);
        g_edx = MEM32(g_eax);
        rf_push(g_ecx);
        rf_push(g_eax);
        rf_method(MEM32(g_edx + 0x54));
        g_eax = MEM32(g_edi + 4);
        g_ecx = MEM32(g_eax);
        hle_touch(g_esi + 0x9A80, 4);
        MEM32(g_esi + 0x9A80) = g_ecx;
    }
    g_ecx = MEM32(g_edi + 0xC);                 /* 0x46cf37 */
    flags_cmp(MEM32(g_esi + 0x214), g_ecx);
    if (MEM32(g_esi + 0x214) != g_ecx) {
        g_eax = MEM32(g_esi + 4);
        g_edx = MEM32(g_eax);
        rf_push(g_ecx);
        rf_push(g_eax);
        rf_method(MEM32(g_edx + 0xAC));
        g_eax = MEM32(g_edi + 0xC);
        hle_touch(g_esi + 0x214, 4);
        MEM32(g_esi + 0x214) = g_eax;
    }
    g_edx = MEM32(g_edi);                       /* 0x46cf58: the draw */
    g_esi = MEM32(g_esi);
    g_ecx = MEM32(g_esi);
    rf_push(g_edx);
    rf_push(g_esi);
    rf_method(MEM32(g_ecx + 0x64));
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_esp += 8;                                 /* ret 4 */
    return 1;
}

/* exe:0x46d8f0 (ecx the renderer; item), thiscall ret 4: a transparent item kept for later
 * (0x47b610 draws the kept ones by material). Nothing when 0x100 are kept already
 * ([this+0x9a84]). Else: the item's centre (+0x10, three words) through the 3D device
 * [this]'s +0xe8, in place in a local; its depth z (lane 2) against the near plane
 * [this+0x5640] (x87 fcomp): not beyond it, the key 0.0; else the device's +0x40 on z (a float
 * in st0), 1.0 when it is not below the float at 0x495314. The entry [this + 0x9a88 + 0x58·n]:
 * +0 = 1, +4 = the key's low 24 bits, +8 = the mesh's (+4) first word, +0xc = the material,
 * +0x10.. the device's +0x8c (its current matrix), +0x50 = [this+0xf688], +0x54 = the item;
 * [this + 0xf288 + 4n] = the entry; n + 1. The key lives in the argument's slot meanwhile. */
static int hle_46d8f0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    flags_cmp(g_esp, 0x10);
    g_esp -= 0x10;
    rf_push(g_esi);
    g_esi = g_ecx;
    flags_cmp(MEM32(g_esi + 0x9A84), 0x100);
    if ((int32_t)MEM32(g_esi + 0x9A84) >= 0x100) {   /* 0x46da4f */
        g_esi = rf_pop();
        flags_add(g_esp, 0x10);
        g_esp += 0x10 + 8;
        return 1;
    }
    rf_push(g_ebx);
    rf_push(g_edi);
    const uint32_t S = g_esp;                   /* E - 0x1c */
    g_edi = MEM32(S + 0x20);                    /* the item */
    g_eax = g_edi + 0x10;
    g_ecx = MEM32(g_eax);
    g_edx = MEM32(g_eax + 4);
    g_eax = MEM32(g_eax + 8);
    MEM32(S + 0x10) = g_edx;
    g_edx = S + 0xC;
    rf_push(g_edx);
    MEM32(g_esp + 0x18) = g_eax;
    g_eax = MEM32(g_esi);
    g_edx = g_esp + 0x10;
    rf_push(g_edx);
    MEM32(g_esp + 0x14) = g_ecx;
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0xE8));            /* the centre through the device, in place */
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x14));
    {
        const double z = g_st[0], near = (double)hle_f32(g_esi + 0x5640);
        (void)fp_pop_impl(g_st, &g_fp_top);
        g_eax = fnstsw_ax(g_eax, z, near);
    }
    flags_narrow_test8(g_eax >> 8, 0x41);
    hle_touch(E + 4, 4);
    if ((g_eax >> 8) & 0x41)                    /* not beyond the near plane */
        MEM32(g_esp + 0x20) = 0;
    else {
        g_edx = MEM32(g_esp + 0x14);
        g_eax = MEM32(g_esi);
        g_ecx = MEM32(g_eax);
        rf_push(g_edx);
        rf_push(g_eax);
        rf_method(MEM32(g_ecx + 0x40));        /* the distance, in st0 */
        hle_put_f32(g_esp + 0x20, (float)g_st[0]);   /* fst */
        {
            const double d = g_st[0], lim = (double)hle_f32(0x495314u);
            (void)fp_pop_impl(g_st, &g_fp_top);
            g_eax = fnstsw_ax(g_eax, d, lim);
        }
        flags_narrow_test8(g_eax >> 8, 1);
        if (!((g_eax >> 8) & 1))
            MEM32(g_esp + 0x20) = 0x3F800000u;  /* 1.0 */
    }
    /* 0x46d979: the entry */
    const uint32_t n = MEM32(g_esi + 0x9A84), ent = g_esi + n * 0x58 + 0x9A88;
    hle_touch(ent, 0x58);
    hle_touch(g_esi + n * 4 + 0xF288, 4);
    hle_touch(g_esi + 0x9A84, 4);
    g_ecx = MEM32(g_esp + 0x20);
    MEM32(ent) = 1;
    g_ecx &= 0xFFFFFFu;
    hle_flags_test(g_ecx);
    MEM32(ent + 4) = g_ecx;
    g_ecx = MEM32(MEM32(g_edi + 4));
    MEM32(ent + 8) = g_ecx;
    g_ecx = MEM32(g_edi + 0xC);
    MEM32(ent + 0xC) = g_ecx;
    g_eax = ent + 0x10;
    g_ecx = MEM32(g_esi);
    g_edx = MEM32(g_ecx);
    g_ebx = n + n * 4;
    rf_push(g_eax);
    rf_push(g_ecx);
    rf_method(MEM32(g_edx + 0x8C));            /* the current matrix into the entry */
    g_eax = MEM32(g_esi + 0xF688);
    MEM32(ent + 0x50) = g_eax;
    MEM32(ent + 0x54) = g_edi;
    g_eax = MEM32(g_esi + 0x9A84);
    g_ecx = ent;
    g_edx = g_eax + (g_eax + g_eax * 4) * 2;
    MEM32(g_esi + g_eax * 4 + 0xF288) = g_ecx;
    g_eax = MEM32(g_esi + 0x9A84);
    g_flag_k = FK_INC, g_flag_a = g_eax, g_flag_b = 1;
    g_eax++;
    g_edi = rf_pop();
    MEM32(g_esi + 0x9A84) = g_eax;
    g_ebx = rf_pop();
    g_esi = rf_pop();
    flags_add(g_esp, 0x10);
    g_esp += 0x10 + 8;                          /* add esp, 0x10; ret 4 */
    return 1;
}

/* exe:0x47b470 (ecx the scene), plain ret: the scene's collection reset at each frame. Bit 1
 * of each section's +0x14 cleared (the [this+0x18] sections, 0x60 bytes apart from
 * [this+0x20]); then the 13 buckets at [this+0x22d8] (0xc bytes apart): a bucket's first node
 * (+4) has its chain (+8) handed to 0x47b510 (thiscall the bucket) and cut, the node cut from
 * the bucket (a node still there: 0x45de70 on it, then its deleting destructor (vtable +0,
 * argument 1)); its second chain (+8) deleted from the tail, node by node, with the same
 * destructor. Then [0x5534fc] = 0. The check build runs it natively only (exe_hle.c
 * HLE_TRACE_ONLY_VAS): run twice it would delete the same nodes twice. */
static int hle_47b470(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    cn_n = 0;                                   /* course_native's queue: this frame's only (objects.c) */
#endif
    g_eax = MEM32(g_ecx + 0x20);
    g_edx = MEM32(g_ecx + 0x18);
    rf_push(g_ebx);
    rf_push(g_ebp);
    rf_push(g_esi);
    rf_push(g_edi);
    flags_add(g_eax, 0x14);
    g_eax += 0x14;
    do {                                        /* each section: bit 1 of +0x14 cleared */
        MEM32(g_eax) &= 0xFFFFFFFDu;
        flags_add(g_eax, 0x60);
        g_eax += 0x60;
        flags_dec(g_edx);
        g_edx--;
    } while (g_edx);
    g_esi = MEM32(g_ecx + 0x22D8);
    g_ebp = 0xD;
    g_ebx = 0;
    do {                                        /* 0x47b493: a bucket */
        g_edi = MEM32(g_esi + 4);
        flags_cmp(g_edi, g_ebx);
        if (g_edi) {
            g_eax = MEM32(g_edi + 8);
            flags_cmp(g_eax, g_ebx);
            if (g_eax) {
                rf_push(g_eax);
                g_ecx = g_esi;
                RECOMP_CALL_SITE(0x0047B4A4u);
                call_atn(g_esp, 0x0047B510u, sub_0047B510);
                MEM32(g_edi + 8) = g_ebx;
            }
            MEM32(g_esi + 4) = g_ebx;           /* 0x47b4ac */
        }
        g_ecx = MEM32(g_esi + 4);               /* 0x47b4af */
        flags_cmp(g_ecx, g_ebx);
        if (g_ecx) {
            RECOMP_CALL_SITE(0x0047B4B6u);
            call_atn(g_esp, 0x0045DE70u, sub_0045DE70);
            g_ecx = MEM32(g_esi + 4);
            flags_cmp(g_ecx, g_ebx);
            if (g_ecx) {
                g_eax = MEM32(g_ecx);
                rf_push(1);
                rf_method(MEM32(g_eax));        /* its deleting destructor */
            }
            MEM32(g_esi + 4) = g_ebx;
        }
        flags_cmp(MEM32(g_esi + 8), g_ebx);     /* 0x47b4cb: the second chain, from its tail */
        while (MEM32(g_esi + 8)) {
            g_ecx = MEM32(g_esi + 8);
            g_eax = MEM32(g_ecx + 8);
            flags_cmp(g_eax, g_ebx);
            g_edi = g_esi;
            while (g_eax) {
                g_edi = g_ecx;
                g_ecx = g_eax;
                g_eax = MEM32(g_ecx + 8);
                flags_cmp(g_eax, g_ebx);
            }
            flags_cmp(g_ecx, g_ebx);
            if (g_ecx) {
                g_edx = MEM32(g_ecx);
                rf_push(1);
                rf_method(MEM32(g_edx));
            }
            MEM32(g_edi + 8) = g_ebx;
            flags_cmp(MEM32(g_esi + 8), g_ebx);
        }
        flags_add(g_esi, 0xC);
        g_esi += 0xC;
        flags_dec(g_ebp);
        g_ebp--;
    } while (g_ebp);
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_ebp = rf_pop();
    MEM32(0x5534FCu) = g_ebx;
    g_ebx = rf_pop();
    g_esp += 4;                                 /* ret */
    return 1;
}

static uint32_t course_zone_mask_wide(uint32_t k, uint32_t point, uint32_t mask);   /* below */

/* exe:0x47bdb0 (ecx the scene; section index, camera point), thiscall ret 8: one section of
 * the course collected, the pass 0x47bed0 takes when the scene's +0x22e4 is set and bit 4 of
 * the race block's +0x44 clear. Nothing for a negative index. The section s =
 * [[this+0x22dc] + 4·index] (0x60 bytes each from [this+0x20]), its first word w; the variant v
 * = [this+0x22e4], replaced, by the race block's +0x54 (k): k = 2 and its mode (+0x38) 1, 2 or 3:
 * the byte after w in the pairs at 0x4a13b0 (ended by 0xff), when w is there; k = 3:
 * [0x54e244] = 0, then the point's x below the float at 0x49debc → [0x54e244] = 1 and v = 0x10;
 * else its z below the float at 0x495a40 and its x below the float at 0x4a144c → v = 5. Bit 2 of
 * the race block's +0x44: v + 6. Then 0x485210 (k, the point) and 0x47bb00 (the section, v, that
 * result). v lives in the first argument's slot. The check build runs it natively only: the
 * passes allocate the frame's nodes. */
/* draw_far's walk by the longest path (2026-11-25, owner: at 1000 % mountains and trees pop in by
 * pieces). 0x47bb00 is a depth-first walk that marks a section visited (bit 1 of +0x14) on entry,
 * even when it arrives with depth 0 and draws nothing; a section already marked is not walked
 * again. With the game's depth (5 or 10) the walk stays near the camera. With the depth times
 * draw_far's factor, on a course that loops the walk ahead and the walk behind meet on the far
 * side: the section where the walk ahead runs out (depth 0) is marked but not drawn, and the walk
 * behind, which still had 20 levels or more, stops there. A gap of one section (its mountain, its
 * trees) moves along the far side as the camera passes each section (champ10_1's snow stage,
 * steps 12961-13267: a section with depth 23 gone at 489, then 78 units; secwalk.md « draw_far
 * and the visited mark »). Under draw_far (fast builds, never in check builds) the shim walks by
 * the longest path: a depth-0 arrival leaves no mark, and a section reached again with more depth
 * than its first visit has its children walked again (not drawn again). The guest's marks stay
 * as the game sets them for every section drawn. */
static int sw_wide;                             /* this frame's 0x47bb00 is the wide walk */
static uint32_t sw_base, sw_count, sw_gen, sw_cap;
static uint32_t *sw_stamp;                      /* per section: sw_gen when visited this frame */
static int32_t *sw_best;                        /* per section: the depth of its deepest visit */

static void sw_wide_begin(int on, uint32_t scene)
{
    sw_wide = 0;
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    static int opt = -1;                        /* option draw_far_walk (1 by default): 0 the game's walk */
    if (opt < 0) {
        opt = hal_option("draw_far_walk", 1) != 0;
        if (!opt)
            fprintf(stderr, "[hle] draw_far: the section walk's visited marks as the game's (draw_far_walk=0)\n");
    }
    if (!on || !opt)
        return;
    const uint32_t n = MEM32(scene + 0x18);
    if (n == 0 || n > (1u << 20))
        return;
    if (n > sw_cap) {
        uint32_t *st = realloc(sw_stamp, n * sizeof *st);
        int32_t *b = realloc(sw_best, n * sizeof *b);
        if (!st || !b) {
            sw_stamp = st ? st : sw_stamp, sw_best = b ? b : sw_best;
            return;
        }
        sw_stamp = st, sw_best = b;
        memset(sw_stamp + sw_cap, 0, (n - sw_cap) * sizeof *st);
        sw_cap = n;
    }
    if (++sw_gen == 0) {                        /* wrapped: no stale stamp may equal the new one */
        memset(sw_stamp, 0, sw_cap * sizeof *sw_stamp);
        sw_gen = 1;
    }
    sw_base = MEM32(scene + 0x20), sw_count = n;
    sw_wide = 1;
#else
    (void)on, (void)scene;
#endif
}

/* B (2026-11-28, owner; study/draw-chain-review.md « B »; fast builds, never in check builds; option
 * `draw_far_scan`, 1 by default, 0 the wide walk of 2026-11-25): with draw_far not 100 %, 0x47bb00 walks
 * the section graph with the game's depth and the game's zones, and then every section it did not
 * reach, in the wider zones and within draw_far's distance of the camera, goes through the walk's
 * own body once (its sphere test, its level of detail, its models and buckets, buckets 4-6 among
 * them: the RNG may part, owner: « ne te prends pas trop la tête sur la RNG »), its children not
 * walked: secwalk.c sw_scan. What is drawn no longer depends on the walk's path or depth. */
static int scan_now;
static uint32_t scan_mask, scan_point;
static void sw_scan(uint32_t scene, uint32_t mask, uint32_t point);
static int scan_on(void)
{
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    static int on = -1;
    if (on < 0) {
        on = hal_option("draw_far_scan", 1) != 0;
        fprintf(stderr, "[hle] draw_far: the sections past the game's walk %s\n",
                on ? "added by a scan of the course (draw_far_scan)" : "reached by the wide walk (draw_far_scan=0)");
    }
    return on && d3d_far_on();
#else
    return 0;
#endif
}

static int hle_47bdb0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(E + 4);
    g_edx = 0;
    flags_cmp(g_eax, g_edx);
    rf_push(g_esi);
    g_esi = g_ecx;
    if ((int32_t)g_eax < 0) {                   /* 0x47bec7 */
        g_esi = rf_pop();
        g_esp += 12;                            /* ret 8 */
        return 1;
    }
    g_ecx = MEM32(g_esi + 0x22DC);
    g_eax = MEM32(g_ecx + g_eax * 4);
    g_ecx = MEM32(g_esi + 0x22E4);
    rf_push(g_ebx);
    rf_push(g_ebp);
    rf_push(g_edi);
    const uint32_t S = g_esp;                   /* E - 0x10 */
    g_edi = (g_eax * 3) << 5;
    g_eax = MEM32(g_esi + 0x20);
    g_ebp = MEM32(g_eax + g_edi);
    g_eax = MEM32(0x50B108u);
    g_ebx = MEM32(g_eax + 0x54);
    flags_cmp(g_ebx, 2);
    hle_touch(E + 4, 4);
    MEM32(S + 0x14) = g_ecx;                    /* v */
    if (g_ebx == 2) {
        g_eax = MEM32(g_eax + 0x38);
        flags_cmp(g_eax, 1);
        int look = g_eax == 1 || g_eax == g_ebx;
        if (!look) {
            flags_cmp(g_eax, 3);
            look = g_eax == 3;
        }
        if (look) {                             /* 0x47be05: w in the pairs at 0x4a13b0 */
            g_eax = MEM32(0x4A13B0u) & 0xFFu;
            hle_flags_test(g_eax);
            flags_cmp(g_eax, g_ebp);
            int found = g_eax == g_ebp;
            if (!found) {
                g_ecx = 0x4A13B0u;
                for (;;) {
                    g_flag_k = FK_INC, g_flag_a = g_edx, g_flag_b = 1;
                    g_edx++;
                    flags_add(g_ecx, 2);
                    g_ecx += 2;
                    flags_cmp(g_eax, 0xFF);
                    if (g_eax == 0xFF)
                        break;
                    g_eax = MEM8(g_ecx);
                    flags_cmp(g_eax, g_ebp);
                    if (g_eax == g_ebp) {
                        found = 1;
                        break;
                    }
                }
            }
            if (found) {
                g_eax = MEM8(g_edx * 2 + 0x4A13B1u);
                MEM32(S + 0x14) = g_eax;
            }
        }
    } else {
        flags_cmp(g_ebx, 3);
        if (g_ebx == 3) {
            g_ecx = MEM32(S + 0x18);            /* the point */
            hle_touch(0x54E244u, 4);
            MEM32(0x54E244u) = g_edx;
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_ecx));
            double x = g_st[0];
            (void)fp_pop_impl(g_st, &g_fp_top);
            g_eax = fnstsw_ax(g_eax, x, (double)hle_f32(0x49DEBCu));
            flags_narrow_test8(g_eax >> 8, 1);
            if ((g_eax >> 8) & 1) {
                MEM32(0x54E244u) = 1;
                MEM32(S + 0x14) = 0x10;
            } else {
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_ecx + 8));
                x = g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_eax = fnstsw_ax(g_eax, x, (double)hle_f32(0x495A40u));
                flags_narrow_test8(g_eax >> 8, 1);
                if ((g_eax >> 8) & 1) {
                    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_ecx));
                    x = g_st[0];
                    (void)fp_pop_impl(g_st, &g_fp_top);
                    g_eax = fnstsw_ax(g_eax, x, (double)hle_f32(0x4A144Cu));
                    flags_narrow_test8(g_eax >> 8, 1);
                    if ((g_eax >> 8) & 1)
                        MEM32(S + 0x14) = 5;
                }
            }
        }
    }
    g_ecx = MEM32(0x50B108u);                   /* 0x47be93 */
    flags_narrow_test8(MEM8(g_ecx + 0x44), 4);
    if (MEM8(g_ecx + 0x44) & 4) {
        flags_add(MEM32(S + 0x14), 6);
        MEM32(S + 0x14) += 6;
    }
    g_edx = MEM32(S + 0x18);
    rf_push(g_edx);
    rf_push(g_ebx);
    g_ecx = g_esi;
    RECOMP_CALL_SITE(0x0047BEACu);
    {
        const uint32_t zk = MEM32(g_esp), zp = MEM32(g_esp + 4);   /* k and the point, as pushed */
        call_atn(g_esp, 0x00485210u, sub_00485210);
        const uint32_t game_mask = g_eax;
        g_eax = course_zone_mask_wide(zk, zp, g_eax);                /* draw_far: the zones nearby too */
        scan_mask = g_eax, scan_point = zp;
        if (scan_on())                          /* B: the walk keeps the game's zones, the scan takes the rest */
            g_eax = game_mask;
    }
    g_ecx = MEM32(g_esi + 0x20);
    rf_push(g_eax);
    g_eax = MEM32(g_esp + 0x18);                /* v */
    {
        /* draw_far: the walk's depth v (0x47bb00 stops v sections from this one) by its factor
         * (2026-11-24, owner: scenery missing at 1000 %: Riviera's walk reached 21-32 of the 59
         * sections at depth 10, all of them at 40; course.md « The walk's depth »). The pushed
         * argument only: the slot keeps the game's v */
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
        const float k = d3d_far_on() ? d3d_far_factor_max() : 1.0f;   /* as set: not the adaptive one */
#else
        const float k = 1.0f;
#endif
        scan_now = k != 1.0f && scan_on();
        if (k != 1.0f && !scan_now)
            g_eax = (uint32_t)ceilf((float)g_eax * k);
        sw_wide_begin(k != 1.0f && !scan_now, g_esi);   /* the walk by the longest path (secwalk.c) */
    }
    flags_add(g_ecx, g_edi);
    g_ecx += g_edi;
    rf_push(g_eax);
    rf_push(g_ecx);
    g_ecx = g_esi;
    RECOMP_CALL_SITE(0x0047BEBFu);
    call_atn(g_esp, 0x0047BB00u, sub_0047BB00);
    sw_wide = 0;
    if (scan_now) {                             /* B: the sections the game's walk left, within draw_far */
        scan_now = 0;
        sw_scan(g_esi, scan_mask, scan_point);
    }
    g_edi = rf_pop();
    g_ebp = rf_pop();
    g_ebx = rf_pop();
    g_esi = rf_pop();
    g_esp += 12;                                /* ret 8 */
    return 1;
}

/* a bucket's chain (+4, then +8 from node to node) with `node` at its end */
static void course_chain_append(uint32_t bucket, uint32_t node)
{
    g_ecx = MEM32(bucket + 4);
    hle_flags_test(g_ecx);
    if (!g_ecx) {
        hle_touch(bucket + 4, 4);
        MEM32(bucket + 4) = node;
        return;
    }
    g_eax = MEM32(g_ecx + 8);
    hle_flags_test(g_eax);
    while (g_eax) {
        g_ecx = g_eax;
        g_eax = MEM32(g_ecx + 8);
        hle_flags_test(g_eax);
    }
    hle_touch(g_ecx + 8, 4);
    MEM32(g_ecx + 8) = node;
}

/* exe:0x485210 (k, point), ret 8: the mask of the course's zone the point is in (2026-11-28, owner;
 * spec docs/game/hle/exe/course.md « exe:0x485210 »). The table at 0x4d0150 (12 bytes a course: a
 * function, a list of circles, their count) names the course's test; none → 1. The tests:
 *   0x484d30 (point, list, n): the first circle (x, z, r², mask; 16 bytes) whose r² the squared
 *            distance on x/z is below gives its mask, else 1;
 *   0x484d80: in the race modes 1 and 2 ([[0x50b108]+0x38]) the list at 0x4a29a0 (6 circles), else
 *            the table's;
 *   0x484dd0: [0x54e2b8] = 100.0, then the table's list;
 *   0x484e00 (courses whose race block +0x54 is 14 or 15 have their own zones): [0x54e2b8] = 50.0
 *            (120.0 when the point is in the circle at 0x4d0028 and the device's +0xec of the point
 *            at 0x4d00b8 gives a first lane above the float at 0x4952f4); then a circle and three boxes
 *            on x/z (course 14) or a circle and, for 15, three boxes, each with its mask, else the
 *            table's list.
 * Every « below » is the x87's C0 after fcomp: below or unordered. The x87 code goes four deep and
 * comes back balanced. The registers, the stack slots and the flags as the lifted code leaves them;
 * declines a return slot that is not the lift one, a function not among these four, an empty list. */
static inline int zn_below(double a, double b)
{
    return !(a >= b);
}

static inline int zn_circle(uint32_t c, double px, double pz)
{
    const double dx = px - hle_f(c), dz = pz - hle_f(c + 4);
    return zn_below(dz * dz + dx * dx, hle_f(c + 8));
}

static inline int zn_box(uint32_t b, double px, double pz)   /* A < x < B and C < z < D */
{
    return zn_below(hle_f(b), px) && zn_below(px, hle_f(b + 4)) && zn_below(hle_f(b + 8), pz) &&
           zn_below(pz, hle_f(b + 0xc));
}

/* 0x484d30's walk: the mask, and ecx (the circle reached) and edx (the count left) as it ends */
static uint32_t zn_list(uint32_t L, uint32_t n, double px, double pz, uint32_t *ecx, uint32_t *edx)
{
    uint32_t c = L, k = n;
    for (;;) {
        if (zn_circle(c, px, pz)) {
            *ecx = c, *edx = k;
            return MEM32(c + 0xc);
        }
        c += 16;
        if (--k == 0) {
            *ecx = c, *edx = 0;
            return 1;
        }
    }
}

/* 0x484e00's tests after its first circle: the mask, the registers it sets (`reg` 0 none, else the
 * last box entered: 1 edx, 2 eax, 3 ecx, each holding z's bits), and whether it ended in 0x484d30 */
typedef struct { uint32_t mask; int boxes, fallback; } zn_e00_out;

static zn_e00_out zn_e00_tail(uint32_t race_k, uint32_t la, uint32_t lb, double px, double pz,
                              uint32_t *ecx, uint32_t *edx)
{
    static const uint32_t b14[3] = {0x4D0088u, 0x4D0098u, 0x4D00A8u}, m14[3] = {0x80u, 0x100u, 0x40000u};
    static const uint32_t b15[3] = {0x4D0058u, 0x4D0068u, 0x4D0078u}, m15[3] = {8u, 8u, 0x10u};
    zn_e00_out o = {0, 0, 0};
    const uint32_t *bx, *mk;
    if (race_k == 0xE) {
        if (zn_circle(0x4D0038u, px, pz))
            return o.mask = MEM32(0x4D0044u), o;
        bx = b14, mk = m14;
    } else {
        if (zn_circle(0x4D0048u, px, pz))
            return o.mask = MEM32(0x4D0054u), o;
        if (race_k != 0xF)
            goto list;
        bx = b15, mk = m15;
    }
    for (int i = 0; i < 3; i++) {
        o.boxes = i + 1;
        if (zn_box(bx[i], px, pz))
            return o.mask = mk[i], o;
    }
list:
    o.fallback = 1;
    o.mask = zn_list(la, lb, px, pz, ecx, edx);
    return o;
}

#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
/* the mask alone, nothing written (draw_far's wider mask asks it around the camera): 0x484e00's
 * device test changes only [0x54e2b8], never the mask */
static int zn_mask_pure(uint32_t k, double px, double pz, uint32_t *mask)
{
    const uint32_t t = 0x4D0150u + 12u * k, fn = MEM32(t), la = MEM32(t + 4), lb = MEM32(t + 8);
    uint32_t c, d;
    if (fn == 0)
        return *mask = 1, 1;
    if (fn == 0x484D80u) {
        const uint32_t mode = MEM32(MEM32(0x50B108u) + 0x38);
        if (mode == 1 || mode == 2)
            return *mask = zn_list(0x4A29A0u, 6, px, pz, &c, &d), 1;
    }
    if (fn == 0x484D30u || fn == 0x484D80u || fn == 0x484DD0u)
        return lb ? (*mask = zn_list(la, lb, px, pz, &c, &d), 1) : 0;
    if (fn == 0x484E00u && lb) {
        *mask = zn_e00_tail(MEM32(MEM32(0x50B108u) + 0x54), la, lb, px, pz, &c, &d).mask;
        return 1;
    }
    return 0;
}
#endif

static int hle_485210(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t k = MEM32(E + 4), p = MEM32(E + 8);
    const uint32_t t = 0x4D0150u + 12u * k, fn = MEM32(t), la = MEM32(t + 4), lb = MEM32(t + 8);
    if (fn == 0) {
        g_eax = 1, g_ecx = la, g_edx = lb;
        hle_flags_test(0);
        g_esp = E + 12;                         /* ret 8 */
        return 1;
    }
    const uint32_t race = MEM32(0x50B108u);
    const int m12 = fn == 0x484D80u && (MEM32(race + 0x38) == 1 || MEM32(race + 0x38) == 2);
    if ((fn != 0x484D30u && fn != 0x484D80u && fn != 0x484DD0u && fn != 0x484E00u) || (!m12 && lb == 0))
        return 0;
    {
        static unsigned said;                   /* which course tests a run reached (coverage) */
        const unsigned bit = fn == 0x484D30u ? 1u : fn == 0x484D80u ? 2u : fn == 0x484DD0u ? 4u : 8u;
        if (!(said & bit))
            said |= bit, fprintf(stderr, "[hle] exe 0x485210: course %u's zone test 0x%x\n", k, fn);
    }
    MEM32(E - 4) = lb, MEM32(E - 8) = la, MEM32(E - 12) = p, MEM32(E - 16) = RECOMP_RETADDR;
    uint32_t c, d;
    if (fn == 0x484E00u) {
        const uint32_t S = E - 24, esi0 = g_esi, edi0 = g_edi, rk = MEM32(race + 0x54);
        MEM32(E - 20) = esi0, MEM32(E - 24) = edi0;
        hle_touch(0x54E2B8u, 4);
        MEM32(0x54E2B8u) = 0x42480000u;         /* 50.0 */
        uint32_t ecx = p, edx = lb;             /* as 0x485210 called it */
        if (zn_circle(0x4D0028u, hle_f(p), hle_f(p + 8))) {
            /* the device's +0xec (this, out 0x553530, in 0x4d00b8), stdcall */
            hle_x87_clear_from(4);
            g_esi = p, g_edi = rk;
            g_eax = MEM32(0x50B114u);
            g_ecx = MEM32(g_eax);
            g_esp = S;
            rf_push(0x4D00B8u);
            rf_push(0x553530u);
            rf_push(g_eax);
            rf_method(MEM32(g_ecx + 0xEC));
            if (zn_below(hle_f(0x4952F4u), hle_f(0x553530u))) {
                hle_touch(0x54E2B8u, 4);
                MEM32(0x54E2B8u) = 0x42F00000u; /* 120.0 */
            }
            ecx = g_ecx, edx = g_edx;
            g_esi = esi0, g_edi = edi0;
        }
        const double px = hle_f(p), pz = hle_f(p + 8);
        const uint32_t zb = MEM32(p + 8);
        zn_e00_out o = zn_e00_tail(rk, la, lb, px, pz, &c, &d);
        if (o.boxes) {
            MEM32(S + 0xc) = zb;                /* each box keeps z in the point's slot */
            edx = zb;
            if (o.boxes >= 3)
                ecx = zb;
        }
        if (o.fallback) {
            /* push [esp+0x14], [esp+0x10], esi; call 0x484d30; its push esi */
            MEM32(S - 4) = lb, MEM32(S - 8) = la, MEM32(S - 12) = p, MEM32(S - 16) = RECOMP_RETADDR;
            MEM32(S - 20) = p;
            ecx = c, edx = d;
        }
        g_eax = o.mask, g_ecx = ecx, g_edx = edx;
    } else {
        uint32_t L = la, n = lb, top = E - 20;  /* 0x484d30's push esi */
        if (fn == 0x484D80u) {
            if (m12)
                L = 0x4A29A0u, n = 6;
            MEM32(E - 20) = n, MEM32(E - 24) = L, MEM32(E - 28) = p, MEM32(E - 32) = RECOMP_RETADDR;
            top = E - 36;
        } else if (fn == 0x484DD0u) {
            MEM32(E - 20) = lb, MEM32(E - 24) = la, MEM32(E - 28) = p, MEM32(E - 32) = RECOMP_RETADDR;
            hle_touch(0x54E2B8u, 4);
            MEM32(0x54E2B8u) = 0x42C80000u;     /* 100.0 */
            top = E - 36;
        }
        MEM32(top) = g_esi;
        g_eax = zn_list(L, n, hle_f(p), hle_f(p + 8), &c, &d);
        g_ecx = c, g_edx = d;
    }
    hle_x87_clear_from(4);
    g_flag_k = FK_ADD, g_flag_a = E - 12, g_flag_b = 0xC, g_flag_cf = (uint32_t)(E < E - 12);  /* add esp, 0xc */
    g_esp = E + 12;                             /* ret 8 */
    return 1;
}

/* The course's visibility zones (2026-11-23, owner: « the map loads by pieces »): exe 0x485210 (k,
 * point) gives the sections' mask for the camera's place: per course a function of the table at
 * 0x4d0150 (0x484d30 and its variants: the first of the course's circles on x/z holding the point
 * gives its mask; none, 1); 0x47b8b0 and 0x47bdb0 keep a section only when its +0x14 shares a bit
 * with it. So the pieces of the other zones are never drawn, however far draw_far reaches: they
 * are not dimmed by the fog, they are absent. With draw_far above 100 % (fast builds, never in
 * check builds), the mask also takes those of every zone whose circle lies within draw_far's extra
 * distance (zone_list_union, below; 0x484e00's courses by asking it around the camera). The extra distance: bucket 0's
 * limit [0x54de3c] (already times draw_far) less the game's own. Picture and the objects drawn
 * (the buckets' pieces may draw the RNG: draw_far not 100 % already changes the state). eax the
 * wider mask; ecx and edx as the game's call left them. */
/* a course's list of zone circles (16 bytes each: x, z, r², mask; 0x484d30's form): the masks of every
 * circle within `extra` of the point on x/z, whichever holds the point first (a superset) */
static uint32_t zone_list_union(uint32_t list, uint32_t n, double px, double pz, double extra)
{
    uint32_t m = 0;
    for (uint32_t i = 0; i < n && i < 256; i++) {
        const uint32_t e = list + 16u * i;
        const double dx = px - (double)hle_f32(e), dz = pz - (double)hle_f32(e + 4), r2 = (double)hle_f32(e + 8);
        const double r = r2 > 0.0 ? sqrt(r2) : 0.0;
        if (sqrt(dx * dx + dz * dz) < r + extra)
            m |= MEM32(e + 0xC);
    }
    return m;
}

static uint32_t course_zone_mask_wide(uint32_t k, uint32_t point, uint32_t mask)
{
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    if (!d3d_far_on() || k >= 64)
        return mask;
    /* the zones by draw_far as set, not the adaptive factor (2026-11-26: under it whole zones came and
     * went with the pressure); [0x54de3c] holds the game's limit times the adaptive factor */
    const double fa = (double)d3d_far_factor(), f = (double)d3d_far_factor_max();
    const double game = fa > 0.0 ? (double)hle_f32(0x54DE3Cu) / fa : (double)hle_f32(0x54DE3Cu);
    const double extra = f > 1.0 ? game * (f - 1.0) : 0.0;
    if (!(extra > 1.0))
        return mask;
    const uint32_t t = 0x4D0150u + 12u * k, fn = MEM32(t), la = MEM32(t + 4), lb = MEM32(t + 8);
    const double px = (double)hle_f32(point), pz = (double)hle_f32(point + 8);
    /* the circle lists, read natively and exactly (2026-11-23: 24 points of the game's function left
     * small zones between them at 1000 %, seen as spheres of missing scenery): 0x484d30 and 0x484dd0
     * take the table's list; 0x484d80 the list at 0x4a29a0 (6 circles) in the race modes 1 and 2 */
    if (fn == 0x484D30u || fn == 0x484DD0u)
        return mask | zone_list_union(la, lb, px, pz, extra);
    if (fn == 0x484D80u) {
        const uint32_t mode = MEM32(MEM32(0x50B108u) + 0x38);
        return mask | (mode == 1 || mode == 2 ? zone_list_union(0x4A29A0u, 6, px, pz, extra) : zone_list_union(la, lb, px, pz, extra));
    }
    if (fn != 0x484E00u)
        return mask;
    /* 0x484e00 (its own circles and boxes): asked at points around the camera, 8 rings of 32, by
     * 0x485210's native test, which writes nothing (2026-11-28: it was the lifted 0x485210, a device
     * call each, 256 a frame; its device test changes only [0x54e2b8], never the mask) */
    const float x = hle_f32(point), z = hle_f32(point + 8);
    for (int ring = 1; ring <= 8; ring++) {
        const double r = extra * ring / 8.0;
        for (int i = 0; i < 32; i++) {
            const double a = 6.283185307179586 * i / 32;
            uint32_t m;
            if (zn_mask_pure(k, (double)(float)(x + r * cos(a)), (double)(float)(z + r * sin(a)), &m))
                mask |= m;
        }
    }
#else
    (void)k, (void)point;
#endif
    return mask;
}

/* `course_lod` (fast builds; percent of the game's switch distance, 100 by default, 200 in
 * the enhanced build; owner 2026-11-13 « max le niveau de détail », as draw_far and lod_far):
 * a section keeps its detailed node (+4) up to this percent of the scene's [this+0x226c], where
 * the game takes its simpler node (+8). A huge value (10000) keeps every section detailed. Only
 * the comparison is scaled: guest memory keeps the game's value. Picture only: what is collected
 * is drawn and nothing else reads it (the traces say). */
static double course_lod_scale(void)
{
#ifdef SR2_FAST_INACCURACY
    static int pct = -1;
    if (pct < 0) {
        pct = hal_option("course_lod", SR2_ENH(100, SR2_ENH_DIST));
        pct = pct < 1 ? 1 : pct;
        fprintf(stderr, "[hle] the course's detailed sections up to %d %% of the game's distance (course_lod)\n", pct);
    }
    return (double)d3d_course_lod_k();         /* course_lod's, or the adaptive detail's (d3d.c) */
#else
    return 1.0;
#endif
}

/* exe:0x47b8b0 (ecx the scene; k, the camera point), thiscall ret 8: the course collected,
 * section by section (the pass 0x47bed0 takes unless the scene's +0x22e4 is set). Spec:
 * docs/game/hle/exe/course.md. The x87 pushes and pops as the lifted code makes them. */
/* The sections' exact pre-test (2026-11-28, study/draw-chain-review.md §9 lever 2; fast builds, never
 * in check builds; option `sec_pretest`, 1 by default): before the device's +0xe8 (the centre through
 * MGameGL's current matrix) and +0xf8 (the sphere test, MGameGL 0x10003da0), the view depth z of the
 * centre is made as 0x1000fa80 makes its third lane (each product and sum rounded to float, in its
 * order), and the test's first two comparisons as 0x10003da0 makes them: z + r not above the near
 * plane, or z − r not below the far one (draw_far's as the walk sets it): the test would answer 0, so
 * neither call is made. Only when the device's methods are MGameGL's (sprites.c sp_gl_base). What the
 * calls would have left and nothing reads is not written: the centre's view point in the walk's local,
 * xmm0-2, ecx and edx (the loop reloads what it reads). */
static unsigned long pre_tested, pre_culled;
static int sec_pre_culled(uint32_t glb, uint32_t centre, uint32_t rad_bits)
{
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    static int on = -1;
    if (on < 0)
        on = hal_option("sec_pretest", 1) != 0;
    if (!on || !glb)
        return 0;
    const float *row = (const float *)ADDR(MEM32(glb + 0x12C68u));
    const float X = hle_f32(centre), Y = hle_f32(centre + 4), Z = hle_f32(centre + 8);
    const float xk = (float)(X * row[2]), yk = (float)(Y * row[6]), zk = (float)(Z * row[10]);
    const float x3 = (float)(xk + row[14]), yz = (float)(yk + zk), z = (float)(x3 + yz);
    float r;
    memcpy(&r, &rad_bits, 4);
    const float x0 = (float)(z + r), x1 = (float)(z - r);
    float far = hle_f32(glb + 0x128E4u);
    if (d3d_far_on())
        far = (float)(far * d3d_far_factor());
    pre_tested++;
    const int cull = !(x0 > hle_f32(glb + 0x128E0u)) || !(x1 < far);
    pre_culled += (unsigned long)cull;
    if (!(pre_tested & 0xFFFFF))
        fprintf(stderr, "[hle] sec_pretest: %lu sections tested, %lu culled before the device's calls\n", pre_tested, pre_culled);
    return cull;
#else
    (void)glb, (void)centre, (void)rad_bits;
    return 0;
#endif
}

static int hle_47b8b0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    flags_cmp(g_esp, 0x1C);
    g_esp -= 0x1C;
    g_edx = MEM32(E + 8);                       /* the point */
    rf_push(g_ebx);
    rf_push(g_ebp);
    rf_push(g_esi);
    rf_push(g_edi);
    const uint32_t S = g_esp;                   /* E - 0x2c */
    g_edi = g_ecx;
    g_eax = MEM32(g_edi + 0x18);
    g_ecx = MEM32(0x50B108u);
    g_ebp = MEM32(g_edi + 0x20);
    MEM32(S + 0x14) = g_eax;                    /* sections left */
    g_eax = MEM32(g_ecx + 0x54);
    rf_push(g_edx);
    rf_push(g_eax);
    g_ecx = g_edi;
    RECOMP_CALL_SITE(0x0047B8D4u);
    {
        const uint32_t zk = MEM32(g_esp), zp = MEM32(g_esp + 4);   /* k and the point, as pushed */
        call_atn(g_esp, 0x00485210u, sub_00485210);                  /* the sections' mask for this mode */
        g_eax = course_zone_mask_wide(zk, zp, g_eax);                /* draw_far: the zones nearby too */
    }
    g_esi = g_ebp + 0x18;
    MEM32(S + 0x18) = g_eax;
    MEM32(S + 0x10) = g_esi;
    hle_touch(E + 8, 4);                        /* the distance lives in the point's slot */
    const double lod_scale = course_lod_scale();
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    const uint32_t pre_glb = sp_gl_base();
#else
    const uint32_t pre_glb = 0;
#endif
    do {
        g_eax = MEM32(S + 0x18);
        hle_flags_test(MEM32(g_esi - 4) & g_eax);
        if (!(MEM32(g_esi - 4) & g_eax))
            goto next;
        if (sec_pre_culled(pre_glb, g_esi, MEM32(g_esi + 0xC))) {
            g_eax = 0;                          /* as the sphere test answers */
            hle_flags_test(0);
            goto next;
        }
        /* the section's centre (+0x18) through the device +0xe8 into S+0x1c, its radius
         * (+0x24) after it, the sphere test +0xf8 */
        g_eax = MEM32(0x50B114u);
        g_ecx = MEM32(g_eax);
        rf_push(g_esi);
        g_edx = g_esp + 0x20;
        rf_push(g_edx);
        rf_push(g_eax);
        rf_method(MEM32(g_ecx + 0xE8));
        g_eax = MEM32(g_esi + 0xC);
        MEM32(S + 0x28) = g_eax;
        g_eax = MEM32(0x50B114u);
        g_ecx = MEM32(g_eax);
        g_edx = S + 0x1C;
        rf_push(g_edx);
        rf_push(g_eax);
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = d3d_far_on();
#endif
        rf_method(MEM32(g_ecx + 0xF8));
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = 0;
#endif
        hle_flags_test(g_eax);
        if (!g_eax)
            goto next;
        /* its distance less its radius (a floor when inside it) */
        g_eax = S + 0x1C;
        rf_push(g_eax);
        RECOMP_CALL_SITE(0x0047B92Cu);
        call_atn(g_esp, 0x0046B7A0u, sub_0046B7A0);                  /* |point|, in st0 */
        {
            const double r = (double)hle_f32(S + 0x28);
            g_eax = fnstsw_ax(g_eax, g_st[0], r);   /* fcom */
            flags_add(g_esp, 4);
            g_esp += 4;
            flags_narrow_test8(g_eax >> 8, 1);
            if ((g_eax >> 8) & 1) {
                (void)fp_pop_impl(g_st, &g_fp_top);
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x4952F4u));
            } else
                g_st[0] -= r;
        }
        hle_put_f32(S + 0x34, (float)g_st[0]);   /* fst: the distance */
        {
            const double d = g_st[0];
            (void)fp_pop_impl(g_st, &g_fp_top);
            const double sw = (double)hle_f32(g_edi + 0x226C);
            g_eax = fnstsw_ax(g_eax, d, lod_scale == 1.0 ? sw : sw * lod_scale);
        }
        flags_narrow_test8(g_eax >> 8, 1);
        /* the detail: near, the detailed node (+4); far, the simpler one (+8) if any */
        if (!((g_eax >> 8) & 1)) {
            g_eax = MEM32(g_esi - 0x10);
            hle_flags_test(g_eax);
            if (!g_eax)
                g_eax = MEM32(g_esi - 0x14);
        } else
            g_eax = MEM32(g_esi - 0x14);
        rf_push(g_eax);
        g_ecx = g_edi;
        RECOMP_CALL_SITE(0x0047B96Bu);
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = d3d_far_on();       /* the nodes' sphere tests (+0xf8) at draw_far too */
#endif
        call_atn(g_esp, 0x0047C050u, sub_0047C050);
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = 0;
#endif
        /* the section's lateral offset (lane 0) against the scene's +0x22f0, radius included */
        int lateral_in;
        {
            const double x = (double)hle_f32(S + 0x1C), r = (double)hle_f32(S + 0x28);
            fp_push_impl(g_st, &g_fp_top, x);
            (void)fp_pop_impl(g_st, &g_fp_top);
            const uint32_t st = fnstsw_ax(0, x, (double)hle_f32(0x4952F4u));
            fp_push_impl(g_st, &g_fp_top, x);
            g_eax = (g_eax & 0xFFFF0000u) | (st & 0xFFFFu);
            flags_narrow_test8(g_eax >> 8, 1);
            if (!((g_eax >> 8) & 1)) {          /* x not below 0: x - r against +0x22f0 */
                g_st[0] -= r;
                const double a = g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_eax = fnstsw_ax(g_eax, a, (double)hle_f32(g_edi + 0x22F0));
                flags_narrow_test8(g_eax >> 8, 0x41);
                lateral_in = ((g_eax >> 8) & 0x41) != 0;
            } else {                            /* x + r against -[+0x22f0] */
                g_st[0] += r;
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_edi + 0x22F0));
                g_st[0] = -g_st[0];
                const double a = g_st[0], b = g_st[1];
                (void)fp_pop_impl(g_st, &g_fp_top);
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_eax = fnstsw_ax(g_eax, a, b);
                flags_narrow_test8(g_eax >> 8, 0x41);
                lateral_in = ((g_eax >> 8) & 0x41) != 0;
            }
        }
        const double dist = (double)hle_f32(S + 0x34);
        if (!lateral_in) {                      /* 0x47b99e: the section's own list, near enough */
            fp_push_impl(g_st, &g_fp_top, dist);
            (void)fp_pop_impl(g_st, &g_fp_top);
            g_eax = fnstsw_ax(g_eax, dist, (double)hle_f32(0x54DE3Cu));
            flags_narrow_test8(g_eax >> 8, 0x41);
            if (!((g_eax >> 8) & 0x41))
                goto next;
            g_edx = MEM32(g_ebp);
            fp_push_impl(g_st, &g_fp_top, dist);
            g_eax = MEM32(g_edi + 0x22E0);
            g_eax = MEM32(g_eax + g_edx * 4);
            g_ecx = MEM32(0x5534FCu);
            hle_touch(g_ecx * 4 + 0x54DE44u, 4);
            hle_put_f32(g_ecx * 4 + 0x54DE44u, (float)fp_pop_impl(g_st, &g_fp_top));
            flags_inc(g_ecx);
            g_ecx++;
            hle_touch(0x5534FCu, 4);
            MEM32(0x5534FCu) = g_ecx;
            g_edx = MEM32(g_edi + 0x2270);
            g_ecx = g_eax * 3;
            g_eax = MEM32(g_edx + g_ecx * 4 + 4);
            hle_flags_test(g_eax);
            g_edx = g_edx + g_ecx * 4;
            if (!g_eax)
                goto next;
            g_eax = MEM32(g_edi + 0x22D8);
            course_chain_append(g_eax, g_edx);
            goto next;
        }
        /* 0x47ba31: the 13 buckets, each within its distance */
        g_edx = MEM32(g_edi + 0x22E0);
        g_ecx = MEM32(g_ebp);
        g_ebx = MEM32(g_edx + g_ecx * 4);
        g_edx = 0;
        do {
            hle_flags_test(g_edx);
            int take;
            if (!g_edx) {
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x54DE3Cu));
                const double c = g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_eax = fnstsw_ax(g_eax, c, dist);
                flags_narrow_test8(g_eax >> 8, 1);
                take = !((g_eax >> 8) & 1);
                if (take) {
                    g_eax = MEM32(0x5534FCu);
                    fp_push_impl(g_st, &g_fp_top, dist);
                    hle_touch(g_eax * 4 + 0x54DE44u, 4);
                    hle_put_f32(g_eax * 4 + 0x54DE44u, (float)fp_pop_impl(g_st, &g_fp_top));
                    flags_inc(g_eax);
                    g_eax++;
                    hle_touch(0x5534FCu, 4);
                    MEM32(0x5534FCu) = g_eax;
                }
            } else {
                flags_cmp(g_edx, 8);
                take = g_edx == 8;
                if (!take) {
                    flags_cmp(g_edx, 0xC);
                    take = g_edx == 0xC;
                }
                if (!take) {
                    fp_push_impl(g_st, &g_fp_top, (double)course_detail_limit(g_edx));
                    const double c = g_st[0];
                    (void)fp_pop_impl(g_st, &g_fp_top);
                    g_eax = fnstsw_ax(g_eax, c, dist);
                    flags_narrow_test8(g_eax >> 8, 1);
                    take = !((g_eax >> 8) & 1);
                }
            }
            if (take) {                         /* 0x47ba87 */
                g_ecx = MEM32(g_edi + g_edx * 4 + 0x2270);
                g_eax = g_ebx * 3;
                g_esi = g_ecx + g_eax * 4;
                g_eax = MEM32(g_esi + 4);
                hle_flags_test(g_eax);
                if (g_eax) {
                    g_ecx = MEM32(g_edi + 0x22D8);
                    g_eax = g_ecx + g_edx * 12;
                    course_chain_append(g_eax, g_esi);
                }
            }
            flags_inc(g_edx);
            g_edx++;
            flags_cmp(g_edx, 0xD);
        } while ((int32_t)g_edx < 0xD);
        g_esi = MEM32(S + 0x10);
    next:                                       /* 0x47bad9 */
        g_eax = MEM32(S + 0x14);
        flags_add(g_esi, 0x60);
        g_esi += 0x60;
        g_ebp += 0x60;
        flags_dec(g_eax);
        g_eax--;
        MEM32(S + 0x10) = g_esi;
        MEM32(S + 0x14) = g_eax;
    } while (g_eax);
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_ebp = rf_pop();
    g_ebx = rf_pop();
    flags_add(g_esp, 0x1C);
    g_esp += 0x1C + 12;                         /* add esp, 0x1c; ret 8 */
    return 1;
}
