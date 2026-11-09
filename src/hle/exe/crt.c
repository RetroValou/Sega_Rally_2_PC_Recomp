/* exe/crt.c — the MSVC library's floor (0x488a77) with its x87 rounding,
 * and the calls of __ftol and of the floor the grid code makes.
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* x87 rounding of a double to an integral value under the control word's
 * rounding (fp_round_cw's answer), and fistp's chop to 64 bits
 * (fp_st0_to_i64's): the same results, without libm's floor/trunc and the
 * 64-bit conversion (library calls on the Cortex-A9) when |v| < 2^31: the
 * hardware's conversion to 32 bits chops, the rest follows from it. -0.0 and
 * the other cases go to the general helpers. */
static inline double hle_round_cw(double v, uint16_t cw)
{
    const int rc = (cw >> 10) & 3;
    if (rc != 0 && v > -2147483648.0 && v < 2147483647.0 && v != 0.0) {
        const double t = (double)(int32_t)v;        /* toward zero */
        if (rc == 3 || t == v)
            return t == 0.0 ? (v < 0 ? -0.0 : 0.0) : t;
        if (rc == 1)                                /* down */
            return v < 0 ? t - 1.0 : (t == 0.0 ? 0.0 : t);
        return v > 0 ? t + 1.0 : (t == 0.0 ? -0.0 : t);   /* up */
    }
    return fp_round_cw(v, cw);
}

static inline int64_t hle_st0_to_i64(double v0, int64_t shadow, uint16_t cw)
{
    if (v0 == (double)shadow)
        return shadow;
    if (((cw >> 10) & 3) == 3 && v0 > -2147483648.0 && v0 < 2147483647.0)
        return (int64_t)(int32_t)v0;                /* chop */
    return fp_st0_to_i64(v0, shadow, cw);
}

/* exe:0x488a77, the library's floor (cdecl, a double at [esp+4], the result
 * in st0): the control word set from [0x4d0430] (0x173f, round down) by
 * _ctrlfp 0x48bca8 (mask 0xffff), the value rounded by __frnd 0x48bb35
 * (frndint), compared with the argument, the control word put back by
 * _ctrlfp. The common path only: a NaN or infinity (the exponent all ones)
 * and an inexact result with the precision exception unmasked in the old
 * control word (bit 0x20 of it clear: _except1) are declined. Everything as
 * the lifted code leaves it, in its order: the three frames' stack slots,
 * the x87 pushes and pops (the window's slots), eax the control word the
 * second _ctrlfp found, ecx the last word it wrote, the flags of its `or`.
 * ~220 calls a race frame (console hot probe run15: 0.61 ms with its callees). */
static int hle_488a77(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t xlo = MEM32(E + 4), xhi = MEM32(E + 8);
    const uint16_t cw0 = g_fpu_cw;
    if ((xhi & 0x7FF00000u) == 0x7FF00000u || !(cw0 & 0x20))
        return 0;
    double x;
    memcpy(&x, (const void *)ADDR(E + 4), 8);
    const uint32_t C = MEM32(0x4D0430u), ecx0 = g_ecx;
    /* push ebp, ecx, ecx, ebx, esi; push 0xffff, [0x4d0430]; call _ctrlfp */
    MEM32(E - 4) = g_ebp, MEM32(E - 8) = ecx0, MEM32(E - 0xc) = ecx0;
    MEM32(E - 0x10) = g_ebx, MEM32(E - 0x14) = g_esi;
    MEM32(E - 0x18) = 0xFFFFu, MEM32(E - 0x1c) = C, MEM32(E - 0x20) = RECOMP_RETADDR;
    MEM32(E - 0x24) = E - 4;
    MEM32(E - 0x28) = (ecx0 & 0xFFFF0000u) | cw0;           /* push ecx; fnstcw [ebp-4] */
    const uint32_t w1 = (ecx0 & 0xFFFF0000u) | (C & 0xFFFFu);
    MEM32(E - 0x18) = w1;                                    /* the mask's slot: the new word */
    g_fpu_cw = (uint16_t)w1;
    const uint32_t old = (uint32_t)(int32_t)(int16_t)cw0;   /* eax, then ebx */
    /* fld x; pop ecx; mov ebx, eax; ...; pop ecx; push ecx; push ecx; fstp [esp] */
    fp_push_impl(g_st, &g_fp_top, x);
    (void)fp_pop_impl(g_st, &g_fp_top);
    memcpy((void *)ADDR(E - 0x1c), &x, 8);
    /* call __frnd: push ebp, ecx, ecx; fld; frndint; fstp [ebp-8]; fld */
    MEM32(E - 0x20) = RECOMP_RETADDR, MEM32(E - 0x24) = E - 4, MEM32(E - 0x28) = w1, MEM32(E - 0x2c) = w1;
    fp_push_impl(g_st, &g_fp_top, x);
    g_st[0] = hle_round_cw(g_st[0], g_fpu_cw);
    const double r = fp_pop_impl(g_st, &g_fp_top);
    memcpy((void *)ADDR(E - 0x2c), &r, 8);
    fp_push_impl(g_st, &g_fp_top, r);
    /* fstp [ebp-8]; fld [ebp-8]; fcomp x; pop ecx, ecx: x's two words */
    (void)fp_pop_impl(g_st, &g_fp_top);
    memcpy((void *)ADDR(E - 0xc), &r, 8);
    fp_push_impl(g_st, &g_fp_top, r);
    (void)fp_pop_impl(g_st, &g_fp_top);
    /* equal, or inexact with PM masked: push esi, ebx; call _ctrlfp */
    MEM32(E - 0x18) = 0xFFFFu, MEM32(E - 0x1c) = old, MEM32(E - 0x20) = RECOMP_RETADDR;
    MEM32(E - 0x24) = E - 4;
    MEM32(E - 0x28) = (xhi & 0xFFFF0000u) | g_fpu_cw;       /* push ecx (x's high word); fnstcw */
    const uint32_t w2 = (xhi & 0xFFFF0000u) | cw0;
    MEM32(E - 0x18) = w2;
    const uint32_t found = (uint32_t)(int32_t)(int16_t)g_fpu_cw;
    g_fpu_cw = cw0;
    hle_flags_test(w2);                                      /* or ecx, eax */
    /* fld [ebp-8]; pop ecx, ecx; pop esi, ebx; leave; ret */
    fp_push_impl(g_st, &g_fp_top, r);
    (void)xlo;
    g_eax = found, g_ecx = w2;
    g_esp = E + 4;
    return 1;
}

/* exe:0x488630, the library's __ftol (`sp` holds the return address): st0
 * popped into a 64-bit integer with the control word's rounding set to
 * chop for the store, the word put back; eax:edx the integer. Its frame: ebp
 * at sp-4, the word at sp-6, the chopping word at sp-8, the integer at
 * sp-0x10; the flags of `or ah, 0xc`. */
static void ftol_at(uint32_t sp)
{
    const uint16_t cw = g_fpu_cw, chop = (uint16_t)(cw | 0x0C00u);
    MEM32(sp - 4) = g_ebp;
    MEM16(sp - 6) = cw;
    MEM16(sp - 8) = chop;
    const int64_t q = hle_st0_to_i64(g_st[0], g_st_i64[0], chop);
    (void)fp_pop_impl(g_st, &g_fp_top);
    MEM64(sp - 0x10) = (uint64_t)q;
    g_flag_a = g_flag_b = (uint32_t)((cw >> 8) | 0xCu) << 24, g_flag_cf = 0, g_flag_k = FK_NARROW(FK_TEST, 24);
    g_eax = (uint32_t)(uint64_t)q, g_edx = (uint32_t)((uint64_t)q >> 32);
}

/* a call of the floor (0x488a77) whose return address goes at sp: its
 * routine, or the lifted function when the routine declines */
static void floor_at(uint32_t sp)
{
    MEM32(sp) = RECOMP_RETADDR;
    g_esp = sp;
    if (!hle_488a77()) {
        g_esp = sp + 4;
        call_at(sp + 4, sub_00488A77);
    }
}
