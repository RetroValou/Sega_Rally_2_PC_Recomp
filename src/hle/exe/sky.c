/* exe/sky.c — the course's sky: the task that draws it (exe 0x462f50), its three layers
 * (0x4811e0) and each layer's draw (0x4804c0, 0x4807b0, 0x480d00). Part of exe_hle.c, included
 * there after raceframe.c (rf_push, rf_pop, rf_method): one translation unit per module, never
 * compiled alone. Spec: docs/game/hle/exe/sky.md.
 *
 * Each keeps the contract of rules.md « Game HLE »: the stack as the lifted code moves it (each
 * callee's way of cleaning its arguments followed, never assumed), the registers at each call as
 * the lifted code sets them, the frame's words and the slots below it written as it writes them,
 * the x87 window by the runtime's own push and pop, the flags of the last instruction.
 *
 * The layers' draws are told to src/dx6 (d3d_sky_layer, fast builds): with draw_far above 100 %
 * the sky goes to the far depth there, so the scenery drawn past its dome is no longer covered
 * by it (sky.md « draw_far: the sky at the far depth »). */

#ifdef SR2_SKY_FAR
#define SKY_MARK(k) d3d_sky_layer(k)
#else
#define SKY_MARK(k) ((void)0)
#endif

static inline void sky_fild(uint32_t a)         /* fild dword [a] */
{
    fp_push_impl(g_st, &g_fp_top, (double)(int32_t)MEM32(a));
}

static inline void sky_fstp(uint32_t a)         /* fstp dword [a] */
{
    hle_put_f32(a, (float)fp_pop_impl(g_st, &g_fp_top));
}

/* exe:0x4804c0 (ecx the layer, a, b) thiscall ret 8: the first layer (the dome). Nothing when
 * the layer's mesh [this + 0x14] is 0. When [0x553510] and [this + 0x20] are set, its colours
 * blended by 0x480460 (this; the mesh's vertices [mesh], b); 0x46cdd0 ([0x50b110]; the mesh);
 * the renderer [[0x50b110]]'s +0x64 (the vertices); the device [0x50b114]'s +0xb8 with
 * [0x5b9580] three times (the next layer's scale). */
static int hle_4804c0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    rf_push(g_esi);
    g_esi = MEM32(g_ecx + 0x14);
    hle_flags_test(g_esi);
    if (g_esi) {
        g_eax = MEM32(0x553510u);
        rf_push(g_edi);
        g_edi = MEM32(g_esi);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_eax = MEM32(g_ecx + 0x20);
            hle_flags_test(g_eax);
            if (g_eax) {
                g_eax = MEM32(g_esp + 0x10);
                rf_push(g_eax);
                rf_push(g_edi);
                RECOMP_CALL_SITE(0x004804E1u);
                call_atn(g_esp, 0x00480460u, sub_00480460);
            }
        }
        g_ecx = MEM32(0x50B110u);
        rf_push(g_esi);
        RECOMP_CALL_SITE(0x004804EDu);
        call_atn(g_esp, 0x0046CDD0u, sub_0046CDD0);
        g_eax = MEM32(MEM32(0x50B110u));
        g_ecx = MEM32(g_eax);
        rf_push(g_edi);
        rf_push(g_eax);
        rf_method(MEM32(g_ecx + 0x64));
        g_eax = MEM32(0x5B9580u);
        g_ecx = MEM32(0x50B114u);
        g_edx = MEM32(g_ecx);
        rf_push(g_eax);
        rf_push(g_eax);
        rf_push(g_eax);
        rf_push(g_ecx);
        rf_method(MEM32(g_edx + 0xB8));
        g_edi = rf_pop();
    }
    g_esi = rf_pop();
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* exe:0x480d00 (ecx the layer, a, b) thiscall ret 8: the third layer (the band at the horizon).
 * Nothing when the mesh [this + 0x14] is 0. When [0x553510] is set, its colours blended by
 * 0x480c60 (this; the vertices, a, b); the device's +0xb8 with [0x5b9580] three times; 0x46cdd0
 * (the mesh); [0x50b118]'s +0xe8 (1) and +0xf0 (0); the renderer's +0x64 (the vertices). */
static int hle_480d00(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    rf_push(g_esi);
    g_esi = MEM32(g_ecx + 0x14);
    hle_flags_test(g_esi);
    if (g_esi) {
        g_eax = MEM32(0x553510u);
        rf_push(g_edi);
        g_edi = MEM32(g_esi);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_eax = MEM32(g_esp + 0x10);
            g_edx = MEM32(g_esp + 0xC);
            rf_push(g_eax);
            rf_push(g_edx);
            rf_push(g_edi);
            RECOMP_CALL_SITE(0x00480D1Fu);
            call_atn(g_esp, 0x00480C60u, sub_00480C60);
        }
        g_eax = MEM32(0x5B9580u);
        g_ecx = MEM32(0x50B114u);
        g_edx = MEM32(g_ecx);
        rf_push(g_eax);
        rf_push(g_eax);
        rf_push(g_eax);
        rf_push(g_ecx);
        rf_method(MEM32(g_edx + 0xB8));
        g_ecx = MEM32(0x50B110u);
        rf_push(g_esi);
        RECOMP_CALL_SITE(0x00480D42u);
        call_atn(g_esp, 0x0046CDD0u, sub_0046CDD0);
        g_eax = MEM32(0x50B118u);
        g_ecx = MEM32(g_eax);
        rf_push(1);
        rf_push(g_eax);
        rf_method(MEM32(g_ecx + 0xE8));
        g_eax = MEM32(0x50B118u);
        g_edx = MEM32(g_eax);
        rf_push(0);
        rf_push(g_eax);
        rf_method(MEM32(g_edx + 0xF0));
        g_eax = MEM32(MEM32(0x50B110u));
        g_ecx = MEM32(g_eax);
        rf_push(g_edi);
        rf_push(g_eax);
        rf_method(MEM32(g_ecx + 0x64));
        g_edi = rf_pop();
    }
    g_esi = rf_pop();
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* the second layer's draw with one colour: 0x480790 (this = ebp; the vertices esi, colour), then
 * the renderer [0x50b114]'s +0x64 (the vertices) */
static void sky_draw_coloured(uint32_t colour, uint32_t site)
{
    (void)site;                                 /* RECOMP_CALL_SITE's, in the builds that track them */
    rf_push(colour);
    rf_push(g_esi);
    g_ecx = g_ebp;
    RECOMP_CALL_SITE(site);
    call_atn(g_esp, 0x00480790u, sub_00480790);
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    rf_push(g_esi);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x64));
}

/* exe:0x4807b0 (ecx the layer, s) thiscall ret 4: the second layer (the clouds). Spec: sky.md.
 * Its mesh m = [this + 0x10] (its +0xc set from [0x553524]'s), else [0x553524]; 0x46cdd0 (m);
 * [0x50b118]'s +0xe8 (1) and +0xf0 (0); a flag f = the race block's +0x44 bit 4 and its +0x60 =
 * 10. With [0x553510] clear: one draw of m's vertices as they are. Else A = 1.0 with f, else
 * [this + 0x14], and the colours of m made from s's words (+0x14, +0x18, +0x1c, +0x20) by
 * color_lerp (0x491670, by A) and an alpha by cvtss2si (0x46b660), drawn when the alpha's byte is not
 * 0; a second draw for [0x553514]'s light (when it is not -1 and [0x50afe8]'s +0xc has bit 24).
 * Then the device's +0xb8 with [0x5b9580] three times, [this + 0x20] = 0. */
static int hle_4807b0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t A = E - 8, B = E - 4, S = E + 4;   /* the two locals, the argument's slot */
    g_esp = E - 8;                              /* sub esp, 8 */
    rf_push(g_ebx);
    rf_push(g_ebp);
    rf_push(g_esi);
    g_ebp = g_ecx;
    g_esi = MEM32(g_ebp + 0x10);
    rf_push(g_edi);
    if (g_esi) {
        g_eax = MEM32(0x553524u);
        g_ecx = MEM32(g_eax + 0xC);
        hle_touch(g_esi + 0xC, 4);
        MEM32(g_esi + 0xC) = g_ecx;
    } else
        g_esi = MEM32(0x553524u);
    g_ecx = MEM32(0x50B110u);
    rf_push(g_esi);
    RECOMP_CALL_SITE(0x004807DAu);
    call_atn(g_esp, 0x0046CDD0u, sub_0046CDD0);
    g_eax = MEM32(0x50B118u);
    g_edx = MEM32(g_eax);
    g_esi = MEM32(g_esi);
    rf_push(1);
    rf_push(g_eax);
    rf_method(MEM32(g_edx + 0xE8));
    g_eax = MEM32(0x50B118u);
    g_ecx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0xF0));
    g_eax = MEM32(0x50B108u);
    g_ecx = (g_ecx & 0xFFFFFF00u) | (MEM32(g_eax + 0x44) & 0xFFu);
    g_ebx = 0;
    if ((g_ecx & 0x10) && MEM32(g_eax + 0x60) == 0xA)
        g_ebx = 1;
    g_eax = MEM32(0x553510u);
    if (!g_eax) {                               /* 0x4809b3: drawn as it is */
        g_eax = MEM32(0x50B114u);
        g_edx = MEM32(g_eax);
        rf_push(g_esi);
        rf_push(g_eax);
        rf_method(MEM32(g_edx + 0x64));
        goto scale;
    }
    g_edx = MEM32(g_ebp + 0x14);
    MEM32(A) = g_edx;
    if (g_ebx)
        MEM32(A) = 0x3F800000u;
    if (MEM32(0x553514u) != 0xFFFFFFFFu) {
        g_edi = MEM32(S);
        g_eax = MEM32(g_edi + 0x14);
        g_ecx = MEM32(A);
        g_edx = MEM32(g_edi + 0x20);
        g_eax = 0u - g_eax;
        MEM32(S) = g_eax;
        sky_fild(S);
        g_eax = MEM32(g_edi + 0x1C);
        rf_push(g_ecx);
        rf_push(g_edx);
        rf_push(g_eax);
        sky_fstp(S);
        RECOMP_CALL_SITE(0x0048086Au);
        call_atn(g_esp, 0x00491670u, sub_00491670);
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(S));
        g_st[0] *= (double)hle_f32(A);
        g_esp += 8;
        g_ebx = g_eax;
        g_st[0] += (double)(int32_t)MEM32(g_edi + 0x14);
        sky_fstp(g_esp);
        RECOMP_CALL_SITE(0x00480882u);
        call_atn(g_esp, 0x0046B660u, sub_0046B660);
        g_esp += 4;
        g_eax <<= 24;
        if (g_eax)
            sky_draw_coloured(g_eax | g_ebx, 0x00480895u);
        if (MEM32(0x553514u) == 0xFFFFFFFFu)
            goto scale;
        g_edx = MEM32(0x50AFE8u);
        if (!(MEM32(g_edx + 0xC) & 0x1000000u))
            goto scale;
        g_eax = MEM32(g_edi + 0x18);
        MEM32(B) = g_eax;
        g_eax = 0u - g_eax;
        MEM32(S) = g_eax;
        sky_fild(S);
        rf_push(g_ecx);
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x495314u));
        g_st[0] -= (double)hle_f32(A);
        g_st[0] *= g_st[1];
        g_st[0] += (double)(int32_t)MEM32(B);
        sky_fstp(g_esp);
        (void)fp_pop_impl(g_st, &g_fp_top);     /* fstp st(0) */
        RECOMP_CALL_SITE(0x004808EDu);
        call_atn(g_esp, 0x0046B660u, sub_0046B660);
        g_edi = g_eax;
        g_esp += 4;
        g_edi <<= 24;
        if (!g_edi)
            goto scale;
        g_eax = MEM32(0x553514u);
        g_ecx = MEM32(0x50B110u);
        rf_push(g_eax);
        RECOMP_CALL_SITE(0x0048090Cu);
        call_atn(g_esp, 0x0046BD40u, sub_0046BD40);
        g_edi |= g_ebx;
        sky_draw_coloured(g_edi, 0x00480917u);
        goto scale;
    }
    if (g_ebx) {                                /* 0x48092d */
        g_edx = MEM32(0x50AFE8u);
        if (!(MEM32(g_edx + 0xC) & 0x1000000u))
            goto scale;
    }
    g_edi = MEM32(S);                           /* 0x480940 */
    g_ecx = MEM32(g_edi + 0x14);
    g_eax = MEM32(g_edi + 0x18);
    g_edx = MEM32(g_edi + 0x20);
    g_eax -= g_ecx;
    g_ecx = MEM32(A);
    MEM32(S) = g_eax;
    sky_fild(S);
    g_eax = MEM32(g_edi + 0x1C);
    rf_push(g_ecx);
    rf_push(g_edx);
    rf_push(g_eax);
    sky_fstp(S);
    RECOMP_CALL_SITE(0x00480965u);
    call_atn(g_esp, 0x00491670u, sub_00491670);
    g_esp += 0xC;
    MEM32(B) = g_eax;
    if (g_ebx)
        g_eax = 0x20000000u;
    else {
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(S));
        rf_push(g_ecx);
        g_st[0] *= (double)hle_f32(A);
        g_st[0] += (double)(int32_t)MEM32(g_edi + 0x14);
        sky_fstp(g_esp);
        RECOMP_CALL_SITE(0x0048098Bu);
        call_atn(g_esp, 0x0046B660u, sub_0046B660);
        g_esp += 4;
        g_eax <<= 24;
        if (!g_eax)
            goto scale;
    }
    sky_draw_coloured(g_eax | MEM32(B), 0x004809A0u);   /* 0x480998 */
scale:                                          /* 0x4809bf */
    g_eax = MEM32(0x5B9580u);
    g_ecx = MEM32(0x50B114u);
    g_edx = MEM32(g_ecx);
    rf_push(g_eax);
    rf_push(g_eax);
    rf_push(g_eax);
    rf_push(g_ecx);
    rf_method(MEM32(g_edx + 0xB8));
    g_edi = rf_pop();
    g_esi = rf_pop();
    hle_touch(g_ebp + 0x20, 4);
    MEM32(g_ebp + 0x20) = 0;
    g_ebp = rf_pop();
    g_ebx = rf_pop();
    flags_add(g_esp, 8);
    g_esp += 8;
    g_esp += 4 + 4;                             /* ret 4 */
    return 1;
}

/* exe:0x4811e0 (ecx the sky's object [0x50afd8]) plain ret: its three layers between the device
 * [0x50b114]'s +0x90 and +0x98: 0x4804c0 (this + 0x10; [this + 0xc4], [this + 0xd4]), 0x4807b0
 * (this + 0x58; [this + 0xc4]), 0x480d00 (this + 0x7c; [this + 0xc4], [this + 0xd4]). Each
 * layer's draws marked for src/dx6 (SKY_MARK). */
static int hle_4811e0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(0x50B114u);
    rf_push(g_esi);
    rf_push(g_edi);
    g_esi = g_ecx;
    g_ecx = MEM32(g_eax);
    g_edi = MEM32(g_esi + 0xC4);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x90));
    g_edx = MEM32(g_esi + 0xD4);
    rf_push(g_edx);
    rf_push(g_edi);
    g_ecx = g_esi + 0x10;
    SKY_MARK(1);
    RECOMP_CALL_SITE(0x00481203u);
    call_atn(g_esp, 0x004804C0u, sub_004804C0);
    rf_push(g_edi);
    g_ecx = g_esi + 0x58;
    SKY_MARK(2);
    RECOMP_CALL_SITE(0x0048120Cu);
    call_atn(g_esp, 0x004807B0u, sub_004807B0);
    g_eax = MEM32(g_esi + 0xD4);
    rf_push(g_eax);
    rf_push(g_edi);
    g_ecx = g_esi + 0x7C;
    SKY_MARK(3);
    RECOMP_CALL_SITE(0x0048121Cu);
    call_atn(g_esp, 0x00480D00u, sub_00480D00);
    SKY_MARK(0);
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x98));
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_esp += 4;                                 /* ret */
    return 1;
}

/* exe:0x462f50 (ecx the course's sky task) plain ret: the sky drawn, when the race block's +0x44
 * has bit 9. Between the device's +0x90 and +0x98: the renderer [0x50b110]'s +0xf688 = 0 and its
 * fog off ([+8]'s +0x18 (0)), [0x50b118]'s +0x108 (0); when the camera [this + 0x64] is set, the
 * device's +0xa8 at the camera's position (+0x14's x, y + [0x5b7f68], z) and +0xb8 by its +0x28's
 * third word × [0x49b4b8] three times, and with the race block's +0x44 bit 2, 0x46bf90 (the
 * light's flash: [0x5a2334] × that scale, [0x5a2330], __ftol of [0x49dc04] × [0x4952bc]); the
 * three layers (0x4811e0); [0x50b118]'s +0x108 (the race block's +0x30), the fog back on
 * (+0xf688 = 1, +0x18 (1)); after +0x98, with bit 2, the camera's +0x24. */
static int hle_462f50(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(0x50B108u);
    g_esp = E - 0x14;                           /* sub esp, 0x14 */
    rf_push(g_esi);
    g_esi = g_ecx;
    g_ecx = MEM32(g_eax + 0x44);
    if (!(g_ecx & 0x200u)) {                    /* test ch, 2 */
        flags_narrow_test8(g_ecx >> 8, 2);
        goto out;
    }
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x90));
    g_eax = MEM32(0x50B110u);
    hle_touch(g_eax + 0xF688, 4);
    MEM32(g_eax + 0xF688) = 0;
    g_eax = MEM32(g_eax + 8);
    g_edx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_edx + 0x18));
    g_eax = MEM32(0x50B118u);
    g_ecx = MEM32(g_eax);
    rf_push(0);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x108));
    g_eax = MEM32(g_esi + 0x64);
    if (g_eax) {
        g_ecx = MEM32(g_eax);
        g_edx = MEM32(g_ecx);
        rf_push(g_edi);
        rf_method(MEM32(g_edx + 0x14));
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5B7F68u));
        g_edx = g_eax;
        g_eax = MEM32(g_edx);
        g_ecx = MEM32(g_edx + 4);
        MEM32(g_esp + 0x10) = g_ecx;
        g_st[0] += (double)hle_f32(g_esp + 0x10);
        g_ecx = MEM32(g_edx + 8);
        g_edx = MEM32(g_edx + 0xC);
        rf_push(g_ecx);
        rf_push(g_ecx);
        sky_fstp(g_esp);
        MEM32(g_esp + 0x20) = g_edx;
        g_edx = MEM32(0x50B114u);
        g_edi = MEM32(g_edx);
        rf_push(g_eax);
        rf_push(g_edx);
        rf_method(MEM32(g_edi + 0xA8));
        g_eax = MEM32(g_esi + 0x64);
        g_ecx = MEM32(g_eax);
        g_edx = MEM32(g_ecx);
        g_eax = g_esp + 0xC;
        rf_push(g_eax);
        rf_method(MEM32(g_edx + 0x28));
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_eax + 8));
        g_st[0] *= (double)hle_f32(0x49B4B8u);
        g_ecx = MEM32(0x50B114u);
        g_edx = MEM32(g_ecx);
        sky_fstp(g_esp + 8);
        g_eax = MEM32(g_esp + 8);
        rf_push(g_eax);
        rf_push(g_eax);
        rf_push(g_eax);
        rf_push(g_ecx);
        rf_method(MEM32(g_edx + 0xB8));
        g_eax = MEM32(0x50B108u);
        const int flash = (MEM32(g_eax + 0x44) & 4) != 0;
        g_edi = rf_pop();
        if (flash) {
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5A2334u));
            rf_push(g_ecx);
            g_st[0] *= (double)hle_f32(g_esp + 8);
            g_ecx = MEM32(0x5A2330u);
            sky_fstp(g_esp);
            rf_push(g_ecx);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x49DC04u));
            g_st[0] *= (double)hle_f32(0x4952BCu);
            RECOMP_CALL_SITE(0x00463045u);
            call_atn(g_esp, 0x00488630u, sub_00488630);
            g_ecx = MEM32(0x50B110u);
            rf_push(g_eax);
            RECOMP_CALL_SITE(0x00463051u);
            call_atn(g_esp, 0x0046BF90u, sub_0046BF90);
        }
    }
    g_ecx = MEM32(0x50AFD8u);                   /* 0x463056 */
    RECOMP_CALL_SITE(0x0046305Cu);
    call_atn(g_esp, 0x004811E0u, sub_004811E0);
    g_ecx = MEM32(MEM32(0x50B108u) + 0x30);
    g_eax = MEM32(0x50B118u);
    g_edx = MEM32(g_eax);
    rf_push(g_ecx);
    rf_push(g_eax);
    rf_method(MEM32(g_edx + 0x108));
    g_eax = MEM32(0x50B110u);
    hle_touch(g_eax + 0xF688, 4);
    MEM32(g_eax + 0xF688) = 1;
    g_eax = MEM32(g_eax + 8);
    g_edx = MEM32(g_eax);
    rf_push(1);
    rf_push(g_eax);
    rf_method(MEM32(g_edx + 0x18));
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    rf_method(MEM32(g_ecx + 0x98));
    g_edx = MEM32(0x50B108u);
    if (MEM32(g_edx + 0x44) & 4) {
        const uint32_t cam = MEM32(g_esi + 0x64);
        if (cam) {
            g_esi = cam;
            g_ecx = MEM32(g_esi);
            g_eax = MEM32(g_ecx);
            rf_method(MEM32(g_eax + 0x24));
        } else
            g_esi = 0;
    }
out:                                            /* 0x4630bb */
    g_esi = rf_pop();
    flags_add(g_esp, 0x14);
    g_esp += 0x14;
    g_esp += 4;                                 /* ret */
    return 1;
}
