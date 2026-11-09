/* exe/fade.c — vertex colours: the blend of two packed colours (0x491670),
 * an object's colours faded between two sets (0x4810b0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* fnstsw ax after an x87 compare, as the lift writes it: ax's C0/C2/C3 bits
 * (less 0x0100, equal 0x4000, unordered 0x4500), the TOP field left zero */
static inline uint32_t fnstsw_ax(uint32_t eax, double a, double b)
{
    const int c = FPU_CMP(a, b);
    return (eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
}

/* exe:0x491670 (c0, c1, t), cdecl: the two packed colours' red, green and
 * blue fields (c & 0xff0000, 0xff00, 0xff), c1's minus c0's converted to
 * float (cvtsi2ss: exact, under 2^24), times t, back to integers (cvtss2si),
 * added to c0's fields, masked and packed. ebx, esi, edi pushed and popped;
 * eax the result (the flags of its last or), ecx the blue field, edx the
 * red's scaled difference; xmm0-2's lane 0 the three products (cvtsi2ss and
 * mulss leave lanes 1-3). ~1 000 calls a frame in the 10-year championship's
 * courses (2026-11-05, console: up to 4.8 ms a frame). */
static void cblend_at(uint32_t sp)
{
    const uint32_t a = MEM32(sp + 4), b = MEM32(sp + 8);
    const float t = hle_f32(sp + 0xc);
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi, MEM32(sp - 0xc) = g_edi;   /* push ebx, esi, edi */
    const uint32_t r0 = a & 0xFF0000u, g0 = a & 0xFF00u, b0 = a & 0xFFu;
    const int32_t dr = (int32_t)((b & 0xFF0000u) - r0), dg = (int32_t)((b & 0xFF00u) - g0), db = (int32_t)((b & 0xFFu) - b0);
    const float pr = (float)dr * t, pg = (float)dg * t, pb = (float)db * t;
    g_xmm[0].f32[0] = pr, g_xmm[1].f32[0] = pg, g_xmm[2].f32[0] = pb;
    const uint32_t er = (uint32_t)hle_cvt_i32((double)pr), eg = (uint32_t)hle_cvt_i32((double)pg);
    const uint32_t eb = (uint32_t)hle_cvt_i32((double)pb);
    const uint32_t r = ((r0 + er) & 0xFF0000u) | ((g0 + eg) & 0xFF00u) | ((b0 + eb) & 0xFFu);
    g_eax = r, g_ecx = (b0 + eb) & 0xFFu, g_edx = er;
    hle_flags_test(r);                          /* or eax, ecx */
}

/* cvtss2si of a float in MXCSR's default rounding (nearest, ties to even),
 * without the double: the hardware's chop, then the fraction (exact in float
 * when |v| < 2^31) decides; anything else through hle_cvt_i32. All 2^32
 * floats equal to hle_cvt_i32 (2026-11-06, the PC, mode 0). */
static inline int32_t hle_cvtf_rne(float v)
{
    if (v > -2147483648.0f && v < 2147483648.0f) {
        const int32_t t = (int32_t)v;
        const float f = v - (float)t;
        if (f > 0.5f || (f == 0.5f && (t & 1)))
            return t + 1;
        if (f < -0.5f || (f == -0.5f && (t & 1)))
            return t - 1;
        return t;
    }
    return hle_cvt_i32((double)v);
}

/* 0x491670's colour alone (no register, flag or stack slot), MXCSR's
 * rounding mode 0 only */
static inline uint32_t cblend_value(uint32_t a, uint32_t b, float t)
{
    const uint32_t r0 = a & 0xFF0000u, g0 = a & 0xFF00u, b0 = a & 0xFFu;
    const int32_t dr = (int32_t)((b & 0xFF0000u) - r0), dg = (int32_t)((b & 0xFF00u) - g0), db = (int32_t)((b & 0xFFu) - b0);
    const uint32_t er = (uint32_t)hle_cvtf_rne((float)dr * t), eg = (uint32_t)hle_cvtf_rne((float)dg * t);
    const uint32_t eb = (uint32_t)hle_cvtf_rne((float)db * t);
    return ((r0 + er) & 0xFF0000u) | ((g0 + eg) & 0xFF00u) | ((b0 + eb) & 0xFFu);
}

#ifdef SR2_WORK
uint32_t sr2_work_scratch[4096];                 /* 0x4810b0's warm re-run writes here, never guest memory */
#endif

/* the same colour when |t| <= 100 (2026-11-06, the console: 753 ns a vertex,
 * 364 warm): no compare, no branch; each product (a float) rounded to the
 * nearest integer, ties to even, by the double addition of 1.5 x 2^52 (exact
 * below 2^51; |product| <= 0xff0000 x 100 < 2^31). 400 M random cases and
 * the edges equal to cblend_value (scratchpad test, the PC) */
static inline int32_t rne_d(double v)
{
    return (int32_t)((v + 6755399441055744.0) - 6755399441055744.0);
}
static inline uint32_t cblend_fast(uint32_t a, uint32_t b, float t)
{
    const uint32_t r0 = a & 0xFF0000u, g0 = a & 0xFF00u, b0 = a & 0xFFu;
    const int32_t dr = (int32_t)((b & 0xFF0000u) - r0), dg = (int32_t)((b & 0xFF00u) - g0), db = (int32_t)((b & 0xFFu) - b0);
    const uint32_t er = (uint32_t)rne_d((double)((float)dr * t)), eg = (uint32_t)rne_d((double)((float)dg * t));
    const uint32_t eb = (uint32_t)rne_d((double)((float)db * t));
    return ((r0 + er) & 0xFF0000u) | ((g0 + eg) & 0xFF00u) | ((b0 + eb) & 0xFFu);
}

static int hle_491670(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    cblend_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* exe:0x4810b0 (ecx an object, item), thiscall ret 4, per object from
 * 0x46cfc0: an object's vertex colours faded between two colour sets.
 * [0x553510] zero: nothing. Else [this+0xe4] = 0; d = (float)([this+0xd4] -
 * [item+0x70]) into the argument's slot, |d| (0x46b650, x87) against the float
 * at 0x495314: above it, a counter [this+0xd0] below [0x5b9584] with
 * [item+0x74] zero is incremented and the flag set to 1, else nothing more
 * (the x87 value popped). Then [item+0x70] = [this+0xd4], [item+0x74] = the
 * flag; |d| equal to the float at 0x4952f4 (or unordered): done. Else, the
 * mesh [[item]] (its vertices [mesh], count [mesh+0xc]): t = [this+0xd4]
 * equal to 0x495314's float with bit 4 of [[this+0xc4]]: each vertex's +0x14
 * set to 0x505050; otherwise each vertex's colour (+0x10) = 0x491670(the
 * colour set [this+0xd8]'s, [this+0xdc]'s, both rebased by [mesh] - [this],
 * t) | 0xff000000. The pushed ecx slot holds [this+0xd4] (popped into ecx);
 * eax as fnstsw leaves it on the early paths; the x87 two deep. Declines a
 * mesh of no vertex (the lifted loop would run 2^32 times). Writes the
 * object's +0xd0/+0xe4, the item's +0x70/+0x74 and the mesh's vertices. */
static int hle_4810b0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, item = MEM32(sp + 4), on = MEM32(0x553510u);
    WORK_ADD(WK_FADE_CALLS, 1);
    if (on) {                                   /* the mesh's count, checked before anything is written */
        const float d4 = hle_f32(self + 0xD4);
        const float df = (float)((double)d4 - (double)hle_f32(item + 0x70));
        const double ad = fabs((double)df);
        if (!(ad == (double)hle_f32(0x4952F4u)) && ad == ad && MEM32(MEM32(item) + 0xC) == 0)
            return 0;
    }
    const uint32_t ecx0 = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = ecx0, MEM32(sp - 8) = ebx0, MEM32(sp - 0xc) = ebp0, MEM32(sp - 0x10) = esi0, MEM32(sp - 0x14) = edi0;
    g_eax = on;
    if (!on) {                                  /* je: the pops; ret 4 */
        hle_flags_test(0);
        g_esp = sp + 8;
        return 1;
    }
    const uint32_t d4u = MEM32(self + 0xD4);
    const float d4 = hle_f32(self + 0xD4);
    hle_touch(self + 0xE4, 4);
    MEM32(self + 0xE4) = 0;
    MEM32(sp - 4) = d4u;                        /* mov [esp+0x10], eax */
    const float df = (float)((double)d4 - (double)hle_f32(item + 0x70));
    hle_put_f32(sp + 4, df);                    /* fstp [esp+0x18]: the argument's slot */
    uint32_t dfu;
    memcpy(&dfu, &df, 4);
    MEM32(sp - 0x18) = dfu, MEM32(sp - 0x1c) = RECOMP_RETADDR;   /* push ecx; call 0x46b650 (fld; fabs; ret) */
    const double ad = fabs((double)df), c1 = (double)hle_f32(0x495314u);
    uint32_t eax = fnstsw_ax(d4u, c1, ad);     /* fld c1; fcomp st(1); add esp, 4; xor ecx, ecx; fnstsw ax */
    uint32_t ecx = 0;
    if (eax & 0x100u) {                         /* c1 below |d| */
        const uint32_t cnt = MEM32(self + 0xD0), lim = MEM32(0x5B9584u);
        eax = cnt;
        int stop = lim <= cnt;
        if (stop) {
            g_flag_k = FK_CMP, g_flag_a = lim, g_flag_b = cnt, g_flag_cf = (uint32_t)(lim < cnt);
        } else {
            ecx = MEM32(item + 0x74);
            if (ecx) {
                hle_flags_test(ecx);
                stop = 1;
            }
        }
        if (stop) {                             /* fstp st(0); the pops; ret 4 */
            hle_x87_clear_from(6);
            g_eax = eax, g_ecx = MEM32(sp - 4), g_esp = sp + 8;
            return 1;
        }
        g_flag_k = FK_INC, g_flag_a = cnt, g_flag_b = 1, g_flag_cf = (uint32_t)(lim < cnt);   /* inc eax: the cmp's carry */
        eax = cnt + 1, ecx = 1;
        hle_touch(self + 0xD0, 4);
        MEM32(self + 0xD0) = eax;
    } else {
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = ((eax >> 8) & 0xFFu) << 24, g_flag_b = 1u << 24, g_flag_cf = 0;
    }
    const double c2 = (double)hle_f32(0x4952F4u);   /* fcomp [0x4952f4] */
    g_edx = d4u;
    hle_touch(item + 0x70, 8);
    MEM32(item + 0x70) = d4u, MEM32(item + 0x74) = ecx;
    eax = fnstsw_ax(eax, ad, c2);
    hle_x87_clear_from(6);                      /* two deep, balanced */
    if (eax & 0x4000u) {                        /* test ah, 0x40; jne: done */
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = ((eax >> 8) & 0xFFu) << 24, g_flag_b = 0x40u << 24, g_flag_cf = 0;
        g_eax = eax, g_ecx = MEM32(sp - 4), g_esp = sp + 8;
        return 1;
    }
    const uint32_t mesh = MEM32(item), verts = MEM32(mesh), base = MEM32(self);
    MEM32(sp - 4) = d4u;                        /* fld [esi+0xd4]; fst [esp+0x10] (the same bits) */
    const uint32_t delta = verts - base;
    uint32_t cA = MEM32(self + 0xD8) + delta, cB = MEM32(self + 0xDC) + delta;
    uint32_t n = MEM32(mesh + 0xC);
    eax = fnstsw_ax(delta, (double)d4, c1);    /* fcomp [0x495314]; ...; fnstsw ax */
    hle_touch(verts, n * 32u);
    WORK_ADD(WK_FADES, 1);
    WORK_ADD(WK_FADE_VERTS, n);
#ifdef SR2_FREEZE_SCENERY
    d3d_fade_hint(verts, n);                    /* before the writes: the same frame's draws come later */
#endif
    if ((eax & 0x4000u) && (MEM8(MEM32(self + 0xC4)) & 4)) {   /* t equal to c1, the flag bit: +0x14 = 0x505050 */
        uint32_t a = verts + 0x14;
        for (;;) {
            MEM32(a) = 0x505050u;
            const uint32_t cf = (uint32_t)(a + 0x20u < a);
            a += 0x20;
            if (!--n) {
                g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
                break;
            }
        }
        g_eax = a, g_ecx = MEM32(sp - 4), g_edx = MEM32(self + 0xDC) + delta;
        g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
        g_esp = sp + 8;
        return 1;
    }
    uint32_t dst = verts + 0x10;                /* add ebx, 0x10; lea esi, [ecx+0x10]; lea edi, [edx+0x10] */
    cA += 0x10, cB += 0x10;
    const uint32_t s = sp - 0x14;               /* the loop's esp */
    if (!((g_mxcsr >> 13) & 3)) {               /* every vertex but the last: its colour only (2026-11-06) */
        const float t = hle_f32(self + 0xD4);
#ifdef SR2_WORK
        static uint32_t tick;                   /* 1 fade in 16 of 16 vertices or more: timed, then again warm */
        const int samp = n >= 16 && n <= 4097 && !(++tick & 15);
        const uint32_t cA0 = cA, cB0 = cB, n0 = n;
        const uint64_t t0 = samp ? sr2_work_ns() : 0;
#endif
        if (fabsf(t) <= 100.0f) {               /* the same colours, faster; the streams fetched 4 vertices ahead */
            for (; n > 1; n--) {
                __builtin_prefetch((const void *)ADDR(cA + 0x80));
                __builtin_prefetch((const void *)ADDR(cB + 0x80));
                __builtin_prefetch((const void *)ADDR(dst + 0x80), 1);
                MEM32(dst) = cblend_fast(MEM32(cA), MEM32(cB), t) | 0xFF000000u;
                cA += 0x20, cB += 0x20, dst += 0x20;
            }
        } else
            for (; n > 1; n--) {
                MEM32(dst) = cblend_value(MEM32(cA), MEM32(cB), t) | 0xFF000000u;
                cA += 0x20, cB += 0x20, dst += 0x20;
            }
#ifdef SR2_WORK
        if (samp) {
            const uint64_t t1 = sr2_work_ns();
            for (uint32_t k = 0, a = cA0, b = cB0; k + 1 < n0; k++, a += 0x20, b += 0x20)
                sr2_work_scratch[k] = (fabsf(t) <= 100.0f ? cblend_fast(MEM32(a), MEM32(b), t) : cblend_value(MEM32(a), MEM32(b), t)) | 0xFF000000u;
            const uint64_t t2 = sr2_work_ns();
            WORK_ADD(WK_FADE_SVERTS, n0 - 1);
            WORK_ADD(WK_FADE_COLD_NS, t1 - t0);
            WORK_ADD(WK_FADE_HOT_NS, t2 - t1);
        }
#endif
    }
    for (;;) {
        const uint32_t ca = MEM32(cA), cb = MEM32(cB);
        MEM32(s - 4) = d4u, MEM32(s - 8) = cb, MEM32(s - 0xc) = ca, MEM32(s - 0x10) = RECOMP_RETADDR;
        g_ebx = dst, g_esi = cA, g_edi = cB, g_ebp = n;
        cblend_at(s - 0x10);
        const uint32_t col = g_eax | 0xFF000000u;
        MEM32(dst) = col;
        const uint32_t cf = (uint32_t)(dst + 0x20u < dst);
        cA += 0x20, cB += 0x20, dst += 0x20;
        if (!--n) {
            g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
            g_eax = col;
            break;
        }
    }
    g_ecx = MEM32(sp - 4);                      /* pop edi, esi, ebp, ebx, ecx; ret 4 */
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_esp = sp + 8;
    return 1;
}
