/* exe/secwalk.c — the course's section tree walked for the frame's draw (0x47bb00): each section's
 * sphere through the view and tested, its level of detail chosen, its models queued in the draw
 * buckets, its children walked. Spec: docs/game/hle/exe/secwalk.md. The registers, the x87 window
 * (the lift's own push and pop), the argument slot it overwrites and the flags as the lifted code
 * leaves them. Part of exe_hle.c, included there after wheelfx.c (its register helpers): one
 * translation unit per module, never compiled alone. */

/* a method of MGameGL's device: eax the device, ecx its vtable, the arguments and the device pushed */
static inline __attribute__((always_inline)) void sw_dev(wf_regs *r, uint32_t slot, uint32_t site)
{
    wf_callva(r, MEM32(MEM32(r->eax) + slot), site, site);    /* natively when it is one (nat_at) */
}

/* the section s's entry e (12 bytes) appended to bucket list b's chain (its +4, then each +8) */
static inline __attribute__((always_inline)) void sw_append(wf_regs *r, uint32_t b, uint32_t e)
{
    r->eax = b;
    r->ecx = MEM32(b + 4);
    if (!r->ecx) {
        hle_touch(b + 4, 4);
        MEM32(b + 4) = e;
        return;
    }
    r->eax = MEM32(r->ecx + 8);
    while (r->eax) {
        r->ecx = r->eax;
        r->eax = MEM32(r->ecx + 8);
    }
    hle_touch(r->ecx + 8, 4);
    MEM32(r->ecx + 8) = e;
}

/* the distance d (st0 dropped) kept in the list at 0x54de44 (its count at 0x5534fc) */
static inline __attribute__((always_inline)) void sw_keep(uint32_t a)
{
    const uint32_t n = MEM32(0x5534FCu);
    hle_touch(0x54DE44u + 4u * n, 4), hle_touch(0x5534FCu, 4);
    wf_fld(hle_f(a));
    wf_fstp(0x54DE44u + 4u * n);
    MEM32(0x5534FCu) = n + 1;
}

/* fld a; fcomp b; fnstsw ax: the window pushed and popped as the lifted code does */
static inline __attribute__((always_inline)) uint32_t sw_fcomp(uint32_t eax, double a, double b)
{
    wf_fld(a);
    fp_pop_impl(g_st, &g_fp_top);
    return fnstsw_ax(eax, a, b);
}

/* the section's slot in course.c's sw_stamp / sw_best (the wide walk), or -1 */
static inline int32_t sw_index(uint32_t S)
{
    const uint32_t o = S - sw_base;
    return o % 0x60u == 0 && o / 0x60u < sw_count ? (int32_t)(o / 0x60u) : -1;
}

static void sw_walk(wf_regs *r);
static int sw_nochild;                          /* sw_scan: a section's body only, its children not walked */

/* exe:0x47bb00 (ecx the scene; section, depth, mask) ret 0xc */
static int hle_47bb00(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    wf_regs r;
    wf_in(&r);
    sw_walk(&r);
    wf_out(&r);
    g_esp = r.esp;
    return 1;
}

static void sw_walk_body(wf_regs *r);

/* the walk with the registers in a local of its own: the structure passed down the recursion
 * escapes, and every guest store would make the compiler reload its fields (2026-11-18) */
static void sw_walk(wf_regs *rp)
{
    wf_regs r = *rp;
    sw_walk_body(&r);
    *rp = r;
}
static inline __attribute__((always_inline)) void sw_walk_sub(wf_regs *r)
{
    wf_regs t = *r;                             /* the caller's registers do not escape */
    sw_walk(&t);
    *r = t;
}

static inline __attribute__((always_inline)) void sw_walk_body(wf_regs *r)
{
    const uint32_t sp = r->esp;
    const uint32_t S = MEM32(sp + 4), depth = MEM32(sp + 8);
    MEM32(sp - 4) = r->ebx, MEM32(sp - 8) = r->ebp, MEM32(sp - 0xC) = r->esi, MEM32(sp - 0x10) = r->edi;
    r->esp = sp - 0x10;
    const uint32_t E = r->esp;                  /* E+0x14 the section's slot, +0x18 depth, +0x1c mask */
    r->ebx = S, r->ebp = depth, r->edi = r->ecx;
    const uint32_t T = r->edi;                  /* the scene */
    /* the wide walk (course.c sw_wide): a depth-0 arrival leaves no mark; a section visited again
     * (with more depth, the parent's test) walks its children only */
    int again = 0;
    if (sw_wide) {
        const int32_t i = sw_index(S);
        if ((int32_t)depth <= 0 && i >= 0 && !(MEM32(S + 0x14) & 2)) {
            hle_flags_test(depth);
            goto out;                           /* as the game's depth-0 exit, the mark left out */
        }
        if (i >= 0) {
            again = sw_stamp[i] == sw_gen;      /* the deepest visit kept: a later shallow one */
            if (!again || sw_best[i] < (int32_t)depth)  /* must not make a deeper path walk again */
                sw_best[i] = (int32_t)depth;
            sw_stamp[i] = sw_gen;
        }
    }
    r->edx = MEM32(S + 0x14) | 2;
    hle_touch(S + 0x14, 4);
    MEM32(S + 0x14) = r->edx;
    r->eax = r->edx;
    if ((int32_t)depth <= 0) {
        hle_flags_test(depth);
        goto out;
    }
    if (again)
        goto children;
    if (MEM32(E + 0x1C) & r->eax) {
        r->eax = MEM32(0x50B108u);
        if (MEM32(r->eax + 0x54) == 3) {
            /* the second view: a section whose model's height span is out of the limit skipped */
            r->eax = MEM32(S + 4) + 0x10;
            r->ecx = MEM32(0x54E244u);
            if (r->ecx) {
                wf_fld(hle_f(r->eax));
                g_st[0] -= hle_f(r->eax + 0xC);
                const double v = g_st[0];
                fp_pop_impl(g_st, &g_fp_top);
                r->eax = fnstsw_ax(r->eax, v, hle_f(0x49DEBCu));
                if (!((r->eax >> 8) & 0x41))
                    goto children;
            } else {
                wf_fld(hle_f(r->eax + 0xC));
                g_st[0] += hle_f(r->eax);
                const double v = g_st[0];
                fp_pop_impl(g_st, &g_fp_top);
                r->eax = fnstsw_ax(r->eax, v, hle_f(0x49DEBCu));
                if ((r->eax >> 8) & 1)
                    goto children;
            }
        }
        /* its centre through the view (+0xe8) at 0x5530e8, its radius at 0x5530f4, the sphere
         * tested (+0xf8) */
        r->eax = MEM32(0x50B114u), r->ecx = MEM32(r->eax);
        r->edx = S + 0x18;
        wf_push(r, r->edx), wf_push(r, 0x5530E8u), wf_push(r, r->eax);
        sw_dev(r, 0xE8, 0x47BB8Bu);
        r->eax = MEM32(S + 0x24);
        hle_touch(0x5530F4u, 4);
        MEM32(0x5530F4u) = r->eax;
        r->eax = MEM32(0x50B114u), r->ecx = MEM32(r->eax);
        wf_push(r, 0x5530E8u), wf_push(r, r->eax);
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = d3d_far_on();
#endif
        sw_dev(r, 0xF8, 0x47BBA6u);
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = 0;
#endif
        if (!r->eax)
            goto children;
        /* d = its distance less the radius (0 inside), kept in the section's slot */
        wf_push(r, 0x5530E8u);
        wf_native(r, hle_46b7a0);
        {
            const double rad = hle_f(0x5530F4u);
            r->eax = fnstsw_ax(r->eax, g_st[0], rad);
            r->esp += 4;
            if ((r->eax >> 8) & 1) {
                fp_pop_impl(g_st, &g_fp_top);
                wf_fld(hle_f(0x4952F4u));
            } else
                g_st[0] -= rad;
        }
        hle_put_f32(r->esp + 0x14, (float)g_st[0]);
        {
            const double v = g_st[0];
            fp_pop_impl(g_st, &g_fp_top);
            /* course_lod (fast builds, course.c course_lod_scale): the detailed node kept up to that
             * percent of the switch distance, as 0x47b8b0's shim does; the guest keeps the game's */
            const double lod = course_lod_scale();
            r->eax = fnstsw_ax(r->eax, v, lod == 1.0 ? hle_f(T + 0x226C) : hle_f(T + 0x226C) * lod);
        }
        /* its level of detail: the near model (+4) within the scene's +0x226c, else the far one
         * (+8, or +4 without one) */
        if (!((r->eax >> 8) & 1)) {
            r->eax = MEM32(S + 8);
            if (!r->eax)
                r->eax = MEM32(S + 4);
        } else
            r->eax = MEM32(S + 4);
        wf_push(r, r->eax);
        r->ecx = T;
        MEM32(r->esp - 4) = RECOMP_RETADDR;
        wf_out(r);
        g_esp = r->esp - 4;
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = d3d_far_on();       /* the nodes' sphere tests (+0xf8) at draw_far too */
#endif
        if (!hle_47c050()) {
            g_esp = r->esp;
            call_atn(r->esp, 0x0047C050u, sub_0047C050);
        }
#ifndef SR2_GAME_HLE_CHECK
        d3d_sections_test = 0;
#endif
        wf_in(r);
        /* in the depth range: the view depth z = [0x5530e8] against the scene's far +0x22f0 */
        int near_far;                           /* 1: within (all buckets), 0: beyond */
        wf_fld(hle_f(0x5530E8u));
        {
            const double z = g_st[0];
            fp_pop_impl(g_st, &g_fp_top);
            wf_fld(hle_f(0x5530E8u));
            r->eax = fnstsw_ax(r->eax, z, hle_f(0x4952F4u));
        }
        if ((r->eax >> 8) & 1) {
            g_st[0] += hle_f(0x5530F4u);
            wf_fld(hle_f(T + 0x22F0));
            g_st[0] = -g_st[0];
            const double a = g_st[0], b = g_st[1];
            fp_pop_impl(g_st, &g_fp_top), fp_pop_impl(g_st, &g_fp_top);
            r->eax = fnstsw_ax(r->eax, a, b);
            near_far = ((r->eax >> 8) & 0x41) != 0;
        } else {
            g_st[0] -= hle_f(0x5530F4u);
            const double v = g_st[0];
            fp_pop_impl(g_st, &g_fp_top);
            r->eax = fnstsw_ax(r->eax, v, hle_f(T + 0x22F0));
            near_far = ((r->eax >> 8) & 0x41) != 0;
        }
        if (!near_far) {
            /* beyond: only the first bucket, when d is within [0x54de3c] */
            wf_fld(hle_f(r->esp + 0x14));
            {
                const double v = g_st[0];
                fp_pop_impl(g_st, &g_fp_top);
                r->eax = fnstsw_ax(r->eax, v, hle_f(0x54DE3Cu));
            }
            if (!((r->eax >> 8) & 0x41))
                goto children;
            r->ecx = MEM32(S);
            r->edx = MEM32(T + 0x22E0);
            r->eax = MEM32(r->edx + r->ecx * 4);
            sw_keep(r->esp + 0x14);
            r->ecx = MEM32(0x5534FCu);
            r->ecx = MEM32(T + 0x2270);
            r->eax *= 3;
            r->edx = r->ecx + r->eax * 4;
            r->eax = MEM32(r->edx + 4);
            if (!r->eax)
                goto children;
            sw_append(r, MEM32(T + 0x22D8), r->edx);
            goto children;
        }
        /* within: each of the 13 buckets k: the section's entry in bucket k's table, when the
         * bucket's distance allows it (k 0: [0x54de3c], d kept; k 8 and 12: always; the others:
         * [0x54e2bc]) and the entry is set */
        r->edx = MEM32(S);
        r->eax = MEM32(T + 0x22E0);
        r->ebp = MEM32(r->eax + r->edx * 4);
        for (r->edx = 0; (int32_t)r->edx < 0xD; r->edx++) {
            if (r->edx == 0) {
                r->eax = sw_fcomp(r->eax, hle_f(0x54DE3Cu), hle_f(r->esp + 0x14));
                if ((r->eax >> 8) & 1)
                    continue;
                r->eax = MEM32(0x5534FCu);
                sw_keep(r->esp + 0x14);
                r->eax += 1;
            } else if (r->edx != 8 && r->edx != 0xC) {
                r->eax = sw_fcomp(r->eax, (double)course_detail_limit(r->edx), hle_f(r->esp + 0x14));
                if ((r->eax >> 8) & 1)
                    continue;
            }
            r->eax = MEM32(T + r->edx * 4 + 0x2270);
            r->ecx = r->ebp * 3;
            r->esi = r->eax + r->ecx * 4;
            r->eax = MEM32(r->esi + 4);
            if (!r->eax)
                continue;
            r->eax = MEM32(T + 0x22D8);
            r->ecx = r->edx * 3;
            r->eax += r->ecx * 4;
            const uint32_t b = r->eax;
            r->ecx = MEM32(b + 4);
            if (!r->ecx) {
                hle_touch(b + 4, 4);
                MEM32(b + 4) = r->esi;
                continue;
            }
            r->eax = MEM32(r->ecx + 8);
            while (r->eax) {
                r->ecx = r->eax;
                r->eax = MEM32(r->ecx + 8);
            }
            hle_touch(r->ecx + 8, 4);
            MEM32(r->ecx + 8) = r->esi;
        }
        r->ebp = MEM32(r->esp + 0x18);
    }
children:
    if (sw_nochild) {
        hle_flags_test(0);
        goto out;
    }
    /* its children (+0x10, +0xc of them) marked 1 (low two bits of +0x14) walked one level down */
    r->eax = MEM32(S + 0xC);
    r->esi = 0;
    if ((int32_t)r->eax <= 0) {
        hle_flags_test(r->eax);
        goto out;
    }
    do {
        r->edx = MEM32(S + 0x10);
        r->eax = MEM32(r->edx + r->esi * 4);
        r->ecx = MEM32(r->eax + 0x14) & 3;
        int walk = (r->ecx & 0xFF) == 1;
        if (!walk && sw_wide && (r->ecx & 0xFF) == 3 && (int32_t)r->ebp - 1 > 0) {
            const int32_t i = sw_index(r->eax);  /* visited: again when this path is deeper */
            walk = i >= 0 && sw_stamp[i] == sw_gen && sw_best[i] < (int32_t)r->ebp - 1;
        }
        if (walk) {
            r->edx = MEM32(r->esp + 0x1C);
            wf_push(r, r->edx);
            r->ecx = r->ebp - 1;
            wf_push(r, r->ecx), wf_push(r, r->eax);
            r->ecx = r->edi;
            MEM32(r->esp - 4) = RECOMP_RETADDR;
            r->esp -= 4;
            sw_walk_sub(r);
        }
        r->eax = MEM32(S + 0xC);
        r->esi++;
    } while ((int32_t)r->esi < (int32_t)r->eax);
    flags_cmp(r->esi, r->eax);
out:
    r->edi = MEM32(r->esp), r->esi = MEM32(r->esp + 4), r->ebp = MEM32(r->esp + 8), r->ebx = MEM32(r->esp + 0xC);
    r->esp += 0x10 + 4 + 0xC;
}

/* B (course.c scan_on): after the game's walk, each section of the scene (+0x18 of them, 0x60 bytes
 * from +0x20) not marked seen (+0x14 bit 1), in the zones of `mask`, whose sphere (centre +0x18,
 * radius +0x24) may come within MGameGL's far times draw_far's factor of the camera point (1.5 times
 * that on the eye's distance: the device's test is on the view depth, which is shorter to the side),
 * goes through the walk's body with depth 1 and no children. The registers, the flags and the x87
 * window are put back as the game's walk left them; the stack below esp is the walk's scratch. */
static void sw_scan(uint32_t T, uint32_t mask, uint32_t point)
{
    const uint32_t n = MEM32(T + 0x18), base = MEM32(T + 0x20);
    if (!n || n > (1u << 20) || !point)
        return;
    const uint32_t eax0 = g_eax, ecx0 = g_ecx, edx0 = g_edx;
    const uint32_t fk = g_flag_k, fa = g_flag_a, fb = g_flag_b, fc = g_flag_cf;
    const double px = hle_f(point), py = hle_f(point + 4), pz = hle_f(point + 8);
    const uint32_t glb = sp_gl_base();          /* MGameGL's far (sprites.c); another device: no distance cut */
    const double far = glb ? (double)hle_f32(glb + 0x128E4u) * (double)d3d_far_factor() * 1.5 : 1e30;
    const uint32_t sp = g_esp;
    static unsigned long scanned, added;
    sw_nochild = 1;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t S = base + 0x60u * i, f = MEM32(S + 0x14);
        if ((f & 2) || !(f & mask))
            continue;
        const double dx = hle_f(S + 0x18) - px, dy = hle_f(S + 0x1C) - py, dz = hle_f(S + 0x20) - pz;
        const double lim = far + hle_f(S + 0x24);
        scanned++;
        if (dx * dx + dy * dy + dz * dz > lim * lim)
            continue;
        added++;
        if (sec_pre_culled(glb, S + 0x18, MEM32(S + 0x24))) {   /* course.c: its sphere test would fail */
            hle_touch(S + 0x14, 4);
            MEM32(S + 0x14) = f | 2;            /* seen, as the walk's body marks it */
            continue;
        }
        MEM32(sp - 4) = mask, MEM32(sp - 8) = 1, MEM32(sp - 0xC) = S, MEM32(sp - 0x10) = RECOMP_RETADDR;
        g_esp = sp - 0x10;
        g_ecx = T;
        hle_47bb00();                           /* ret 0xc: esp back to sp */
        g_esp = sp;
    }
    sw_nochild = 0;
    g_eax = eax0, g_ecx = ecx0, g_edx = edx0;
    g_flag_k = fk, g_flag_a = fa, g_flag_b = fb, g_flag_cf = fc;
    static unsigned long frames;
    if (!(++frames & 4095))
        fprintf(stderr, "[hle] draw_far_scan: %lu frames, sections past the walk %lu in the zones, %lu tested\n", frames, scanned, added);
}
