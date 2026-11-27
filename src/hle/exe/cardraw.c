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
/* the view's distance threshold [[0x50afdc]+0x88] as the game computes it: exe 0x418f30's shim
 * (view.c) scales the stored one by draw_far for the objects (their wake and draw distances,
 * 2026-11-23); the cars keep the game's, view_far being theirs */
static float vw_game_threshold;
static int vw_scaled;
static inline double cd_view_threshold(void)
{
    return vw_scaled ? (double)vw_game_threshold : hle_f(MEM32(0x50AFDCu) + 0x88);
}

static double cd_lod_far(double c)
{
#ifndef SR2_GAME_HLE_CHECK
    static int pct = -1;
    if (pct < 0) {
        pct = hal_option("lod_far", SR2_ENH(100, SR2_ENH_DIST));
        if (pct <= 0)
            pct = 100;
        if (pct != 100)
            fprintf(stderr, "[hle] exe 0x44c430: the cars' detail distances at %d %% (lod_far)\n", pct);
    }
    if (pct != 100 || d3d_adapt_on)
        return (double)(float)(c * (double)d3d_car_lod_k());   /* lod_far's, or the adaptive detail's (d3d.c) */
#endif
    return c;
}

static int cd_view_far(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static int pct = -1;
    if (pct < 0) {
        pct = hal_option("view_far", SR2_ENH(100, SR2_ENH_DIST));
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

/* The hidden cars' lamps (obj_view's cd_lamps, view_far's cd_draw_far) left out on the courses where
 * they over-light the night (owner, 2026-11-26: the special course of the complete save, 16 cars' lamps
 * on the player's car and the ground; tests/oracle/scenarios/study/special.txt). The course: the race
 * block's +0x54 (as 0x485210 takes it). Logged at each new course. */
static int cd_hidden_lamps_ok(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static uint32_t last = 0xFFFFFFFFu;
    const uint32_t k = MEM32(MEM32(G_RACE_BLOCK) + 0x54u), mode = MEM32(MEM32(G_RACE_BLOCK) + 0x38u);
    static int skip = -2;
    if (skip == -2)
        skip = hal_option("hidden_lamps_off", 16);   /* the course left out; -1 none */
    if (k != last) {
        last = k;
        fprintf(stderr, "[hle] exe 0x44c430: course %u (mode %u)%s\n", k, mode,
                (int)k == skip ? ": the hidden cars' lamps left out (hidden_lamps_off)" : "");
    }
    return (int)k != skip;
#else
    return 1;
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
    call_va(sp, MEM32(MEM32(self) + slot), site);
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
    call_va(sp - 4, va, site);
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
static unsigned long cd_n_lod, cd_n_far, cd_n_near, cd_n_lamps;        /* the enhancements' work, logged at powers of two */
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

/* obj_view (visibility.c): a car out of the view keeps its lamps, as the game's own « already
 * hidden » path does: the car's matrix, its lamps' part through +0xcc (0x44bf80: each lamp added
 * to the light manager, which keeps it only when its reach meets the view, MGameGL 0x1000b330),
 * no body. The car stays hidden (+0x174 2): what the lamps light no longer pops when it leaves
 * the view (owner, 2026-11-22: the light of the cars passed) */
static void cd_lamps(uint32_t S, uint32_t self, double d)
{
    const int lv = cd_dist_level(d, cd_lod_far(hle_f(0x49BAC4u)), cd_lod_far(hle_f(0x49BAC8u)));
    cd_log(&cd_n_lamps, "cars out of view keeping their lamps (obj_view)");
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
        g_eax = fnstsw_ax(g_eax, d, cd_view_threshold());
        hle_flags_test((g_eax >> 8) & 0x41u);
        if (!((g_eax >> 8) & 0x41u)) {          /* farther than the view's threshold: not drawn */
            hle_touch(self + 0x174, 4);
            MEM32(self + 0x174) = 2;
            const int vf = cd_view_far();
            if (vf != 100 && d <= cd_view_threshold() * vf / 100.0 && cd_hidden_lamps_ok())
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
            call_va(S - 4, MEM32(MEM32(mo)), 0x0044C575u);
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
                /* obj_view (visibility.c): a car this near but in view is not hidden, for the logic
                 * too (owner, 2026-11-22: the game's state may then differ from the game's) */
                if (hidden && obj_view_on()) {
                    hidden = 0;
                    cd_log(&cd_n_near, "cars near the camera kept visible (obj_view)");
                }
            }
            if (hidden) {
                hle_touch(self + 0x174, 4);
                MEM32(self + 0x174) = 2;
                if (obj_view_on() && cd_hidden_lamps_ok())
                    cd_lamps(S, self, d);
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
        call_atn(S, 0x0046B3C0u, sub_0046B3C0);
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
            call_atn(S - 8, 0x00485E30u, sub_00485E30);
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

/* exe:0x44c3f0 (ecx this; node, arg) thiscall ret 8: a car's parts tree drawn: for each node of
 * the list (+0x64 the next), 0x46d050 (ecx [0x50b110], the node's +0 mesh), then, when the node
 * has a child (+0x60), 0x44c3f0 (this; the child, arg) on it. esi, edi, ebx saved and restored;
 * the flags of the last test of the list's link (0); the other registers as the last callee left
 * them. Spec: docs/game/hle/exe/cardraw.md. */
static int hle_44c3f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t node = MEM32(sp + 4), arg = MEM32(sp + 8), self = g_ecx;
    const uint32_t esi0 = g_esi, edi0 = g_edi, ebx0 = g_ebx;
    MEM32(sp - 4) = esi0, MEM32(sp - 8) = edi0;     /* push esi; test esi, esi; push edi; mov edi, ecx */
    g_edi = self;
    if (node) {
        const uint32_t e = sp - 0xC;
        MEM32(e) = ebx0;                            /* push ebx; mov ebx, arg */
        g_ebx = arg;
        for (uint32_t n = node; n; n = MEM32(n + 0x64)) {
            g_esi = n;
            g_eax = MEM32(n), g_ecx = MEM32(0x50B110u);
            MEM32(e - 4) = g_eax;                   /* push eax; call 0x46d050 */
            RECOMP_CALL_SITE(0x0044C40Fu);
            call_atn(e - 4, 0x0046D050u, sub_0046D050);
            g_eax = MEM32(n + 0x60);
            hle_flags_test(g_eax);
            if (g_eax) {                            /* push ebx; push eax; mov ecx, edi; call 0x44c3f0 */
                MEM32(e - 4) = arg, MEM32(e - 8) = g_eax;
                g_ecx = self;
                RECOMP_CALL_SITE(0x0044C41Fu);
                call_atn(e - 8, 0x0044C3F0u, sub_0044C3F0);
            }
            g_esi = MEM32(n + 0x64);
            hle_flags_test(g_esi);
        }
        g_ebx = ebx0;
    } else
        hle_flags_test(0);
    g_edi = edi0, g_esi = esi0;
    g_esp = sp + 0xC;
    return 1;
}

/* exe:0x4436b0 (ecx this; parts, a, b) thiscall ret 0xc: a car's lit parts drawn with their own
 * states: MGameD3D's device [0x50b118] +0xf0 (0: colour key off) and +0xe8 (1: alpha blend on),
 * MGameGL's [0x50b114] +0x50 (0: the light for the current matrix) and +0x54 (parts +4: their
 * material), then 0x443720 (this; parts, a, b) and 0x46cec0 (ecx [0x50b110]: the renderer's state
 * back). esi, edi saved and restored; the rest as the last callee leaves it. Spec:
 * docs/game/hle/exe/cardraw.md. */
static int hle_4436b0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, parts = MEM32(sp + 4), a = MEM32(sp + 8), b = MEM32(sp + 0xC);
    const uint32_t esi0 = g_esi, edi0 = g_edi, E = sp - 8;
    MEM32(sp - 4) = esi0, MEM32(sp - 8) = edi0;     /* push esi; push edi */
    g_esi = self;
    static const struct { uint32_t obj, slot, arg, site; } st[3] = {
        {0x50B118u, 0xF0, 0, 0x004436C4u}, {0x50B118u, 0xE8, 1, 0x004436D4u}, {0x50B114u, 0x50, 0, 0x004436E1u}};
    for (int k = 0; k < 3; k++) {
        const uint32_t o = MEM32(st[k].obj), vt = MEM32(o);
        MEM32(E - 4) = st[k].arg, MEM32(E - 8) = o;
        g_eax = o;
        if (k == 1)
            g_edx = vt;
        else
            g_ecx = vt;
        RECOMP_CALL_SITE(st[k].site);
        call_va(E - 8, MEM32(vt + st[k].slot), st[k].site - 6);
    }
    g_edi = parts;
    {                                               /* push [parts+4]; push dev; call [edx+0x54] */
        const uint32_t o = MEM32(0x50B114u), vt = MEM32(o);
        g_ecx = MEM32(parts + 4), g_eax = o, g_edx = vt;
        MEM32(E - 4) = g_ecx, MEM32(E - 8) = o;
        RECOMP_CALL_SITE(0x004436F4u);
        call_va(E - 8, MEM32(vt + 0x54), 0x004436F1u);
    }
    g_edx = b, g_eax = a;                           /* push b; push a; push parts; mov ecx, esi; call 0x443720 */
    MEM32(E - 4) = b, MEM32(E - 8) = a, MEM32(E - 0xC) = parts;
    g_ecx = self;
    RECOMP_CALL_SITE(0x00443706u);
    call_atn(E - 0xC, 0x00443720u, sub_00443720);
    g_ecx = MEM32(0x50B110u);                       /* mov ecx, [0x50b110]; call 0x46cec0 */
    RECOMP_CALL_SITE(0x00443711u);
    call_atn(E, 0x0046CEC0u, sub_0046CEC0);
    g_edi = edi0, g_esi = esi0;                     /* pop edi; pop esi; ret 0xc */
    g_esp = sp + 0x10;
    return 1;
}

/* ---- a car's body by its level of detail (0x44beb0 and the table at 0x4bc398) ----
 * Each step is a method of a device the lifted code calls as: the object's address in eax, its
 * vtable in ecx or edx (the other register the pushed argument, when one comes from memory),
 * push the argument, push the object, call [vt + slot]. cd_call makes that call from esp E (its
 * return slot at E - 0xc). */
enum { CD_VT_ECX = 0, CD_VT_EDX = 1 };
static void cd_call(uint32_t E, uint32_t obj, uint32_t slot, uint32_t arg, int vt_in, int arg_in_reg, uint32_t site)
{
    const uint32_t vt = MEM32(obj);
    g_eax = obj;
    if (vt_in == CD_VT_ECX) {
        g_ecx = vt;
        if (arg_in_reg)
            g_edx = arg;
    } else {
        g_edx = vt;
        if (arg_in_reg)
            g_ecx = arg;
    }
    MEM32(E - 4) = arg, MEM32(E - 8) = obj;
    RECOMP_CALL_SITE(site);
    call_va(E - 8, MEM32(vt + slot), site);
}
#define CD_D3D() MEM32(0x50B118u)                   /* MGameD3D's device */
#define CD_GL() MEM32(0x50B114u)                    /* MGameGL's device */

/* « mov eax, [0x50b110]; [eax+0xf688] = 0; eax = [eax+8] (the light manager); push 0; call +0x18 »:
 * no light for the next draws */
static void cd_lights_off(uint32_t E, uint32_t site)
{
    const uint32_t r = MEM32(0x50B110u);
    hle_touch(r + 0xF688u, 4);
    MEM32(r + 0xF688u) = 0;
    cd_call(E, MEM32(r + 8), 0x18, 0, CD_VT_ECX, 0, site);
}

/* a mesh of the car: its texture (+0xc: MGameD3D +0xac), its material (+4: MGameGL +0x54), its
 * draw (+0: MGameGL +0x64), the registers as the lifted code sets them (vt_mat, vt_draw: which
 * register holds the vtable at those two calls) */
static void cd_mesh(uint32_t E, uint32_t m, int tex, int vt_tex, int vt_mat, int vt_draw, uint32_t s_tex, uint32_t s_mat, uint32_t s_draw)
{
    if (tex)
        cd_call(E, CD_D3D(), 0xAC, MEM32(m + 0xC), vt_tex, 1, s_tex);
    if (s_mat)
        cd_call(E, CD_GL(), 0x54, MEM32(m + 4), vt_mat, 1, s_mat);
    cd_call(E, CD_GL(), 0x64, MEM32(m), vt_draw, 1, s_draw);
}

/* the fourth mesh after a node: node's +0x60, then +0x64 thrice */
static uint32_t cd_fourth(uint32_t n)
{
    return MEM32(MEM32(MEM32(MEM32(MEM32(n + 0x60) + 0x64) + 0x64) + 0x64) + 0x64);
}

/* exe:0x44ba10 (node, tex, colour) cdecl: level 0: no light; node drawn (texture, material, mesh);
 * the texture `tex`; the fourth mesh after it: material and mesh (its texture not set) */
static int hle_44ba10(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t n = MEM32(sp + 4), esi0 = g_esi, E = sp - 4;
    MEM32(E) = esi0;
    hle_flags_test(n);
    if (n) {
        g_esi = n;
        cd_lights_off(E, 0x0044BA37u);
        cd_mesh(E, n, 1, CD_VT_EDX, CD_VT_EDX, CD_VT_EDX, 0x0044BA49u, 0x0044BA58u, 0x0044BA66u);
        cd_call(E, CD_D3D(), 0xAC, MEM32(sp + 8), CD_VT_EDX, 1, 0x0044BA79u);
        const uint32_t m = cd_fourth(n);
        g_esi = m;
        cd_mesh(E, m, 0, 0, CD_VT_ECX, CD_VT_ECX, 0, 0x0044BA97u, 0x0044BAA5u);
    }
    g_esi = esi0;
    g_esp = sp + 4;
    return 1;
}

/* exe:0x44bab0 (node, tex, colour) cdecl: level 1: no light; node drawn; the fourth mesh after it
 * drawn (its mesh alone); the projection's x set to [0x4efecc], then [0x4efec8]; alpha blend on;
 * the texture `tex`; the next mesh: material and mesh; alpha blend off */
static int hle_44bab0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t n = MEM32(sp + 4), esi0 = g_esi, E = sp - 4;
    MEM32(E) = esi0;
    hle_flags_test(n);
    if (n) {
        g_esi = n;
        cd_lights_off(E, 0x0044BAD7u);
        cd_mesh(E, n, 1, CD_VT_EDX, CD_VT_EDX, CD_VT_EDX, 0x0044BAE9u, 0x0044BAF8u, 0x0044BB06u);
        uint32_t m = cd_fourth(n);
        g_esi = m;
        cd_call(E, CD_GL(), 0x64, MEM32(m), CD_VT_ECX, 1, 0x0044BB23u);
        cd_call(E, CD_GL(), 0x3C, MEM32(0x4EFECCu), CD_VT_ECX, 1, 0x0044BB35u);
        cd_call(E, CD_GL(), 0x3C, MEM32(0x4EFEC8u), CD_VT_ECX, 1, 0x0044BB47u);
        cd_call(E, CD_D3D(), 0xE8, 1, CD_VT_ECX, 0, 0x0044BB57u);
        cd_call(E, CD_D3D(), 0xAC, MEM32(sp + 8), CD_VT_EDX, 1, 0x0044BB6Au);
        m = MEM32(m + 0x64);
        g_esi = m;
        cd_mesh(E, m, 0, 0, CD_VT_EDX, CD_VT_EDX, 0, 0x0044BB7Cu, 0x0044BB8Au);
        cd_call(E, CD_D3D(), 0xE8, 0, CD_VT_EDX, 0, 0x0044BB9Au);
    }
    g_esi = esi0;
    g_esp = sp + 4;
    return 1;
}

/* exe:0x44bba0 (node, tex, colour) cdecl: level 2: node drawn; no light; the projection's x set to
 * [0x4efecc]; the fourth mesh after node's +0x60 drawn; the projection's x [0x4efec8]; alpha blend
 * on; the texture `tex`; the next mesh: the colour's 16 bytes into its material's +8, material and
 * mesh; the next: unless its +0x68 is 1, its texture and material (unless its material's flags
 * have bit 4) and its mesh; alpha blend off */
static int hle_44bba0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t n = MEM32(sp + 4), esi0 = g_esi, E = sp - 4;
    MEM32(E) = esi0;
    hle_flags_test(n);
    if (n) {
        g_esi = n;
        cd_mesh(E, n, 1, CD_VT_ECX, CD_VT_ECX, CD_VT_ECX, 0x0044BBBFu, 0x0044BBCEu, 0x0044BBDCu);
        const uint32_t next = MEM32(n + 0x60);
        g_esi = next;
        cd_lights_off(E, 0x0044BBF9u);
        cd_call(E, CD_GL(), 0x3C, MEM32(0x4EFECCu), CD_VT_EDX, 1, 0x0044BC0Bu);
        uint32_t m = MEM32(MEM32(MEM32(MEM32(next + 0x64) + 0x64) + 0x64) + 0x64);
        g_esi = m;
        cd_mesh(E, m, 1, CD_VT_EDX, CD_VT_EDX, CD_VT_EDX, 0x0044BC29u, 0x0044BC38u, 0x0044BC46u);
        cd_call(E, CD_GL(), 0x3C, MEM32(0x4EFEC8u), CD_VT_EDX, 1, 0x0044BC58u);
        cd_call(E, CD_D3D(), 0xE8, 1, CD_VT_EDX, 0, 0x0044BC68u);
        cd_call(E, CD_D3D(), 0xAC, MEM32(sp + 8), CD_VT_ECX, 1, 0x0044BC7Bu);
        m = MEM32(m + 0x64);
        g_esi = m;
        {                                           /* the colour's 16 bytes into the material's +8 */
            const uint32_t c = MEM32(sp + 0xC), dst = MEM32(m + 4) + 8;
            hle_touch(dst, 16);
            MEM32(dst) = MEM32(c), MEM32(dst + 4) = MEM32(c + 4), MEM32(dst + 8) = MEM32(c + 8), MEM32(dst + 0xC) = MEM32(c + 0xC);
            g_eax = dst, g_ecx = c, g_edx = MEM32(c + 8);
        }
        cd_mesh(E, m, 0, 0, CD_VT_EDX, CD_VT_EDX, 0, 0x0044BCADu, 0x0044BCBBu);
        m = MEM32(m + 0x64);
        g_esi = m;
        const uint32_t whole = MEM32(m + 0x68);
        g_flag_k = FK_CMP, g_flag_a = whole, g_flag_b = 1, g_flag_cf = (uint32_t)(whole < 1u);
        if (whole != 1) {
            const uint32_t mat = MEM32(m + 4);
            g_edx = mat;
            hle_flags_test(MEM8(mat) & 0x10);
            if (!(MEM8(mat) & 0x10)) {
                cd_call(E, CD_D3D(), 0xAC, MEM32(m + 0xC), CD_VT_ECX, 1, 0x0044BCDEu);
                cd_call(E, CD_GL(), 0x54, MEM32(m + 4), CD_VT_ECX, 1, 0x0044BCEDu);
            }
            cd_call(E, CD_GL(), 0x64, MEM32(m), CD_VT_ECX, 1, 0x0044BCFBu);
        }
        cd_call(E, CD_D3D(), 0xE8, 0, CD_VT_ECX, 0, 0x0044BD0Bu);
    }
    g_esi = esi0;
    g_esp = sp + 4;
    return 1;
}

/* exe:0x44beb0 (ecx car; model, x) thiscall ret 8, the car class's +0x64: its body drawn. The
 * model's +0xc = the car's +0x17c when +0x188 is set, else its +0x184 (the colour's texture). The
 * projection's two x values: with the race block [0x50b108]'s +0x44 & 0x94, [0x4efecc] = 0 and
 * [0x4efec8] = (float)(car +0x244 × the float at 0x49bbe0); else [0x4efecc] = (float)(+0x244 ×
 * the float at 0x4953b0) and [0x4efec8] = +0x244 (x87, 53 bits); then, unless the car's slot
 * (+0x170 × 0x30 + 0x100 in the race block) holds 2 and +0x44 has no bit 4, [0x4efec8] =
 * [0x4efecc]. The light for the current matrix (MGameGL's +0x50, 0), then the table's draw of
 * the level +0x220 (cdecl: model, [0x4bc1c0], car + 0x200). esi, edi saved and restored. */
static int hle_44beb0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t car = g_ecx, model = MEM32(sp + 4), esi0 = g_esi, edi0 = g_edi, E = sp - 8;
    MEM32(sp - 4) = esi0, MEM32(sp - 8) = edi0;     /* push esi; push edi */
    g_esi = car, g_edi = model;
    hle_touch(model + 0xC, 4);
    g_eax = MEM32(car + 0x188);
    if (g_eax)
        g_eax = MEM32(car + 0x17C), MEM32(model + 0xC) = g_eax;
    else
        g_ecx = MEM32(car + 0x184), MEM32(model + 0xC) = g_ecx;
    const uint32_t rb = MEM32(0x50B108u);
    g_ecx = rb;
    hle_touch(0x4EFEC8u, 8);
    const double v = hle_f(car + 0x244);
    if (MEM8(rb + 0x44) & 0x94) {
        MEM32(0x4EFECCu) = 0;
        hle_put_f32(0x4EFEC8u, (float)(v * hle_f(0x49BBE0u)));
    } else {
        hle_put_f32(0x4EFECCu, (float)(v * hle_f(0x4953B0u)));
        g_edx = MEM32(car + 0x244);
        MEM32(0x4EFEC8u) = g_edx;
    }
    hle_x87_clear_from(7);                          /* fld, fmul, fstp */
    const uint32_t slot = MEM32(car + 0x170) * 0x30u, held = MEM32(rb + slot + 0x100);
    g_eax = slot;
    g_flag_k = FK_CMP, g_flag_a = held, g_flag_b = 2, g_flag_cf = (uint32_t)(held < 2u);
    if (held == 2)
        hle_flags_test(MEM8(rb + 0x44) & 0x10);
    if (held != 2 || (MEM8(rb + 0x44) & 0x10)) {
        g_ecx = MEM32(0x4EFECCu);
        MEM32(0x4EFEC8u) = g_ecx;
    }
    cd_call(E, CD_GL(), 0x50, 0, CD_VT_EDX, 0, 0x0044BF57u);
    {                                               /* push car+0x200; push [0x4bc1c0]; push model; call [table + 4 level] */
        const uint32_t level = MEM32(car + 0x220), tex = MEM32(0x4BC1C0u);
        g_eax = level, g_ecx = tex, g_esi = car + 0x200;
        MEM32(E - 4) = car + 0x200, MEM32(E - 8) = tex, MEM32(E - 0xC) = model;
        RECOMP_CALL_SITE(0x0044BF73u);
        call_va(E - 0xC, MEM32(0x4BC398u + level * 4u), 0x0044BF6Cu);
        const uint32_t e = g_esp;                   /* add esp, 0xc */
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xC, g_flag_cf = (uint32_t)(e + 0xCu < e);
    }
    g_edi = edi0, g_esi = esi0;                     /* pop edi; pop esi; ret 8 */
    g_esp = sp + 0xC;
    return 1;
}
