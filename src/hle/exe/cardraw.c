/* exe/cardraw.c — a car's draw and its level of detail (0x44c430, with 0x46b7a0 and 0x46b5a0
 * inlined). Spec: docs/game/hle/exe/cardraw.md.
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* The enhancements (rules.md « Enhancements are off by default »; fast builds only, never in
 * check builds), picture only: the game's own values are written as the game computes them,
 * since the logic reads them (+0x220 the level, +0x174 the hidden state, [[0x50afdc]+0x88] the
 * threshold: with them changed, arcade's cars diverged, traces/lod_arcade, vfar_arcade):
 * - `lod_far` (percent, 100: none) scales the two distances that choose the level, `lod_bias`
 *   (0: none) is added: the model drawn is the one of the game's level plus that difference;
 * - `view_far` (percent, 100: none): a car the game hides for being past the view's threshold
 *   but within view_far of it is still drawn, as the game draws a hidden car (its model, no
 *   effect: the « already hidden » path), +0x174 left at 2. */
static double cd_lod_far(double c)
{
#ifndef SR2_GAME_HLE_CHECK
    static int pct = -1;
    if (pct < 0) {
        pct = hal_option("lod_far", SR2_ENH(100, 200));
        if (pct <= 0)
            pct = 100;
        if (pct != 100)
            fprintf(stderr, "[hle] exe 0x44c430: the cars' detail distances at %d %% (lod_far)\n", pct);
    }
    if (pct != 100)
        return (double)(float)(c * pct / 100.0);
#endif
    return c;
}

static int cd_view_far(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static int pct = -1;
    if (pct < 0) {
        pct = hal_option("view_far", SR2_ENH(100, 150));
        if (pct <= 0)
            pct = 100;
        if (pct != 100)
            fprintf(stderr, "[hle] exe 0x44c430: the cars drawn up to %d %% of the view's threshold (view_far)\n", pct);
    }
    return pct;
#else
    return 100;
#endif
}

static int cd_lod_bias(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static int b = -1000;
    if (b == -1000)
        b = hal_option("lod_bias", 0);
    return b;
#else
    return 0;
#endif
}

/* a method of the object at this (ecx), its arguments already pushed below sp */
static void cd_method(uint32_t sp, uint32_t self, uint32_t slot, uint32_t site)
{
    g_ecx = self;
    call_at(sp, icall_must(MEM32(MEM32(self) + slot), site));
}

/* a method of the 3D device [0x50b114] (this pushed last, stdcall): its args pushed by the
 * caller below sp, the device pushed here; eax the device, the vtable in `vreg` (1 ecx, 2 edx) */
static void cd_dev(uint32_t sp, uint32_t slot, int vreg, uint32_t site)
{
    const uint32_t dev = MEM32(G_MGAMEGL_DEVICE), vt = MEM32(dev);
    g_eax = dev;
    if (vreg == 1)
        g_ecx = vt;
    else
        g_edx = vt;
    MEM32(sp - 4) = dev;
    const uint32_t va = MEM32(vt + slot);
#ifdef SR2_HLE_DIRECT
    MEM32(sp - 8) = RECOMP_RETADDR;
    g_esp = sp - 8;
    if (sr2_hle_gl_method_at && sr2_hle_gl_method_at(va, sp - 8))
        return;
#endif
    call_at(sp - 4, icall_must(va, site));
}

/* the model for the level: the object's model set ([[this+0x18]+0xc]) +0x24 + 4 x level
 * (a level outside 0-3: 2), its +0x2c when that slot is empty; ecx the set, edx [this+0x18] */
static uint32_t cd_model(uint32_t self, uint32_t lv)
{
    const uint32_t ms = MEM32(self + 0x18), set = MEM32(ms + 0xC);
    g_edx = ms, g_ecx = set;
    if ((int32_t)lv >= 4 || (int32_t)lv < 0)
        lv = 2;
    uint32_t m = MEM32(set + lv * 4 + 0x24);
    if (!m)
        m = MEM32(set + 0x2C);
    return m;
}

/* the first of the model's parts (a list through +0x64) of kind 1 (+0x68): its draw, the
 * object's +0xcc (part); 0 none */
static void cd_part(uint32_t S, uint32_t self, uint32_t p, uint32_t site)
{
    for (; p; p = MEM32(p + 0x64)) {
        g_edi = p;
        if (MEM32(p + 0x68) == 1) {
            g_edx = MEM32(self);
            MEM32(S - 4) = p;
            cd_method(S - 4, self, 0xCC, site);
            return;
        }
    }
    g_edi = 0;
}

/* fld a; fcomp b; fnstsw ax: eax's low word the compare's status */
static void cd_fcomp(double a, double b)
{
    fp_push_impl(g_st, &g_fp_top, a);
    g_eax = fnstsw_ax(g_eax, g_st[0], b);
    (void)fp_pop_impl(g_st, &g_fp_top);
}

/* the level the model is drawn at: the game's, plus `delta` (the level the scaled distances
 * give less the game's) and lod_bias, within 0-3; the game's as it is when both are off */
static unsigned long cd_n_lod, cd_n_far;        /* the enhancements' work, logged at powers of two */
static void cd_log(unsigned long *n, const char *what)
{
    ++*n;
    if (!(*n & (*n - 1)))
        fprintf(stderr, "[hle] exe 0x44c430: %lu %s\n", *n, what);
}

static uint32_t cd_draw_level(uint32_t game, int delta)
{
    const int b = cd_lod_bias() + delta;
    if (!b)
        return game;
    int l = (int)game + b;
    l = l < 0 ? 0 : l > 3 ? 3 : l;
    if ((uint32_t)l != game)
        cd_log(&cd_n_lod, "cars drawn at another level than the game's (lod_far, lod_bias)");
    return (uint32_t)l;
}

/* the level of the distance d against the two distances (scaled or not): 0 past the first,
 * 1 past the second, else 2 (unordered: 2, as the x87 compares go) */
static int cd_dist_level(double d, double c1, double c2)
{
    if (d > c1)
        return 0;
    return d > c2 ? 1 : 2;
}

/* a car the game hides, drawn all the same (view_far): the « already hidden » path's draw,
 * its model at the level the distance gives */
static void cd_draw_far(uint32_t S, uint32_t self, double d)
{
    const int lv = cd_dist_level(d, cd_lod_far(hle_f(0x49BAC4u)), cd_lod_far(hle_f(0x49BAC8u)));
    cd_log(&cd_n_far, "cars the game hides drawn (view_far)");
    cd_dev(S, 0x90, 1, 0x0044C46Eu);
    MEM32(S - 4) = self + 0x128;
    g_ecx = self + 0x128;
    cd_dev(S - 4, 0xA0, 2, 0x0044C483u);
    const uint32_t m = cd_model(self, cd_draw_level((uint32_t)lv, 0));
    cd_part(S, self, MEM32(m + 0x64), 0x0044C4D1u);
    cd_dev(S, 0x98, 1, 0x0044C7B9u);
}

/* exe:0x44c430 (ecx a car, the camera's position, arg2), thiscall ret 8 */
static int hle_44c430(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, S = E - 0x38;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(E - 0x2C) = ebx0, MEM32(E - 0x30) = ebp0, MEM32(E - 0x34) = esi0, MEM32(E - 0x38) = edi0;
    g_esi = self, g_ebx = 2;
    const uint32_t state = MEM32(self + 0x174);
    g_eax = state;
    flags_cmp(state, 2);
    g_esp = S;
    if (state == 2) {
        /* drawn as it is: its level kept */
        g_eax = MEM32(G_RACE_BLOCK);
        flags_cmp(MEM32(g_eax + 0x38), 3);
        if (MEM32(g_eax + 0x38) == 3) {
            g_edx = MEM32(self);
            cd_method(S, self, 0x14, 0x0044C45Bu);
            hle_flags_test(g_eax);
            if (!g_eax)
                goto out;
        }
        cd_dev(S, 0x90, 1, 0x0044C46Eu);
        MEM32(S - 4) = self + 0x128;
        g_ecx = self + 0x128;
        cd_dev(S - 4, 0xA0, 2, 0x0044C483u);
        g_eax = MEM32(self + 0x220);
        uint32_t m = cd_model(self, cd_draw_level(MEM32(self + 0x220), 0));
        g_eax = m;
        m = MEM32(m + 0x64);
        g_eax = m;
        hle_flags_test(m);
        if (m) {
            g_ebp = 1;
            for (; m; m = MEM32(m + 0x64)) {
                g_eax = m;
                flags_cmp(MEM32(m + 0x68), 1);
                if (MEM32(m + 0x68) == 1) {
                    g_edx = MEM32(self);
                    MEM32(S - 4) = m;
                    cd_method(S - 4, self, 0xCC, 0x0044C4D1u);
                    break;
                }
                hle_flags_test(MEM32(m + 0x64));
            }
            if (!m)
                g_eax = 0;
        }
        goto last;
    }
    {
        /* the distance to the camera across the ground, over the camera's zoom */
        const uint32_t cam = MEM32(E + 4);
        g_eax = cam;
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(self + 0x24));
        g_st[0] -= (double)hle_f32(cam);
        g_edi = self + 0x24;
        g_edx = S + 0x18;
        MEM32(S - 4) = S + 0x18;
        hle_put_f32(S + 0x18, (float)fp_pop_impl(g_st, &g_fp_top));
        MEM32(S + 0x1C) = 0;
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(self + 0x2C));
        g_st[0] -= (double)hle_f32(cam + 8);
        hle_put_f32(S + 0x20, (float)fp_pop_impl(g_st, &g_fp_top));
        g_esp = S - 4;
        inl_len2(1);                            /* 0x46b7a0 */
        g_eax = MEM32(0x50B110u);
        hle_put_f32(S + 0x10, (float)fp_pop_impl(g_st, &g_fp_top));
        const uint32_t zoom = MEM32(g_eax + 0x564C);
        g_ecx = zoom, g_edx = zoom;
        MEM32(S - 8) = zoom;
        MEM32(S + 0x14) = zoom;
        g_esp = S - 8;
        inl_46b5a0();                           /* 0x46b5a0: st0 the zoom's reciprocal estimate */
        g_eax = MEM32(0x50AFDCu);
        g_st[0] *= (double)hle_f32(S + 0x10);
        flags_add(S - 8, 8);
        g_esp = S;
        hle_put_f32(S + 0x10, (float)g_st[0]);
        const double d = fp_pop_impl(g_st, &g_fp_top);
        g_eax = fnstsw_ax(g_eax, d, hle_f(g_eax + 0x88));
        hle_flags_test((g_eax >> 8) & 0x41u);
        if (!((g_eax >> 8) & 0x41u)) {          /* farther than the view's threshold: not drawn */
            hle_touch(self + 0x174, 4);
            MEM32(self + 0x174) = 2;
            const int vf = cd_view_far();
            if (vf != 100 && d <= hle_f(MEM32(0x50AFDCu) + 0x88) * vf / 100.0)
                cd_draw_far(S, self, d);
            goto ret;
        }
        g_edx = MEM32(self);
        cd_method(S, self, 0x14, 0x0044C554u);
        hle_flags_test(g_eax);
        if (!g_eax) {
            /* not the player's: its sphere through the view, against the frustum */
            const uint32_t dev = MEM32(G_MGAMEGL_DEVICE);
            g_eax = dev, g_ecx = MEM32(dev);
            MEM32(S - 4) = self + 0x24, MEM32(S - 8) = S + 0x28;
            g_edx = S + 0x28;
            cd_dev(S - 8, 0xE8, 1, 0x0044C569u);
            const uint32_t mo = MEM32(self + 0x10);
            g_ecx = mo, g_eax = MEM32(mo);
            MEM32(S - 4) = 2;
            call_at(S - 4, icall_must(MEM32(MEM32(mo)), 0x0044C575u));
            g_ecx = MEM32(g_eax + 0x1C);
            MEM32(S + 0x34) = g_ecx;
            g_ecx = S + 0x28;
            MEM32(S - 4) = S + 0x28;
            cd_dev(S - 4, 0xF8, 2, 0x0044C58Bu);
            hle_flags_test(g_eax);
            int hidden = !g_eax;
            if (!hidden) {
                cd_fcomp(hle_f(S + 0x30), hle_f(0x4BC3B4u));
                hle_flags_test((g_eax >> 8) & 1u);
                hidden = ((g_eax >> 8) & 1u) != 0; /* nearer than the constant */
            }
            if (hidden) {
                hle_touch(self + 0x174, 4);
                MEM32(self + 0x174) = 2;
                goto ret;
            }
        }
        /* the level from the distance: 0 past the first distance, 1 past the second, else 2 */
        const double dd = (double)hle_f32(S + 0x10);
        g_ecx = 0;
        hle_touch(self + 0x174, 4);
        MEM32(self + 0x174) = 0;
        g_ebp = 1;
        uint32_t lv;
        cd_fcomp(dd, hle_f(0x49BAC4u));
        if (!((g_eax >> 8) & 0x41u))
            lv = 0;
        else {
            cd_fcomp(dd, hle_f(0x49BAC8u));
            lv = ((g_eax >> 8) & 0x41u) ? 2u : 1u;
        }
        hle_flags_test((g_eax >> 8) & 0x41u);
        const int lod_delta = cd_dist_level(dd, cd_lod_far(hle_f(0x49BAC4u)), cd_lod_far(hle_f(0x49BAC8u))) - (int)lv;
        hle_touch(self + 0x220, 4);
        MEM32(self + 0x220) = lv;
        /* the settings and the mode */
        const uint32_t rb = MEM32(G_RACE_BLOCK), st = MEM32(0x50AFDCu);
        g_edx = rb;
        if (!(MEM8(rb + 0x44) & 6)) {
            g_eax = st;
            if (MEM32(st + 0x4C) == 0 && (int32_t)MEM32(self + 0x220) > 1)
                MEM32(self + 0x220) = 1;
        }
        g_ecx = rb, g_eax = MEM32(rb + 0x38), g_edi = 5;
        if (g_eax == 5) {
            g_edx = st;
            if ((int32_t)MEM32(st + 0x4C) < 2 && (int32_t)MEM32(self + 0x220) > 1)
                MEM32(self + 0x220) = 1;
        }
        g_eax = MEM32(rb + 0x44);
        g_ebx = 3;
        if (g_eax & 0x16) {
            MEM32(self + 0x220) += 1;
            g_edx = MEM32(self);
            cd_method(S, self, 0x14, 0x0044C665u);
            if (g_eax) {
                g_eax = MEM32(G_RACE_BLOCK);
                if (MEM32(g_eax + 0x38) == 5) {
                    const uint32_t cars = MEM32(0x4E67E4u), i = MEM32(self + 0x170);
                    g_ecx = cars, g_eax = i;
                    g_edx = MEM32(cars + 0x14);
                    if (MEM32(g_edx + i * 4) == 3) {
                        g_ecx = MEM32(cars + 0x20);
                        g_edx = MEM32(g_ecx + i * 4);
                        if (MEM32(g_edx + 0x84) == 1)
                            MEM32(self + 0x220) -= 1;
                    }
                }
            }
        }
        g_eax = MEM32(G_RACE_BLOCK);
        g_ecx = MEM32(g_eax + 0x38);
        if (!g_ecx || (MEM8(g_eax + 0x44) & 0x20))
            MEM32(self + 0x220) = 3;
        g_eax = MEM32(G_RACE_BLOCK);
        if (MEM32(g_eax + 0x38) == 3) {
            g_edx = MEM32(self);
            cd_method(S, self, 0x14, 0x0044C6C4u);
            hle_flags_test(g_eax);
            if (!g_eax)
                goto out;
        }
        /* the draw */
        cd_dev(S, 0x90, 1, 0x0044C6D7u);
        MEM32(S - 4) = self + 0x128;
        g_ecx = self + 0x128;
        cd_dev(S - 4, 0xA0, 2, 0x0044C6ECu);
        g_eax = MEM32(self + 0x220);
        uint32_t m = cd_model(self, cd_draw_level(MEM32(self + 0x220), lod_delta));
        g_ebx = 0;
        g_edi = MEM32(m + 0x64);
        g_eax = m;
        call_at(S, sub_0046B3C0);
        int parts = g_eax != 0;
        if (!parts) {
            g_eax = MEM32(self);
            MEM32(S - 4) = 0;
            cd_method(S - 4, self, 0x44, 0x0044C72Au);
            g_eax &= 0xF;
            parts = g_eax == 8 || g_eax == 9;
        }
        if (parts)
            cd_part(S, self, g_edi, 0x0044C751u);
        g_eax = MEM32(self + 0x218);
        if (g_eax)
            g_ecx = MEM32(g_eax + 0xC);
        if (g_eax && MEM32(g_ecx + 0x6C)) {
            g_eax = MEM32(E + 8), g_edx = MEM32(E + 4);
            MEM32(S - 4) = g_eax, MEM32(S - 8) = g_edx;
            call_at(S - 8, sub_00485E30);
            g_eax = MEM32(self);
            cd_method(S, self, 0x14, 0x0044C77Cu);
            hle_flags_test(g_eax);
            if (g_eax && MEM32(self + 0x248) == 0) {
                hle_touch(self + 0x248, 4);
                MEM32(self + 0x248) = 1;
            }
        } else {
            hle_touch(self + 0x248, 4);
            MEM32(self + 0x248) = 0;
        }
        g_ecx = MEM32(G_RACE_BLOCK);
        if (!(MEM8(g_ecx + 0x44) & 4)) {
            MEM32(S - 4) = 0;
            cd_dev(S - 4, 0x3C, 2, 0x0044C7AEu);
        }
    }
last:
    cd_dev(S, 0x98, 1, 0x0044C7B9u);
out:
ret:
    g_edi = MEM32(S), g_esi = MEM32(S + 4), g_ebp = MEM32(S + 8), g_ebx = MEM32(S + 0xC);
    flags_add(S + 0x10, 0x28);
    g_esp = E + 4 + 8;
    return 1;
}
