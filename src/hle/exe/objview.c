/* exe/objview.c — an object's view check (0x45a310, with 0x46b730, 0x46b770, 0x46b670,
 * 0x46b660 and 0x46b7a0 inlined). Spec: docs/game/hle/exe/objects.md.
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* exe:0x46b730 (out, a, b) at its return slot: out = a - b, three floats in SSE
 * (movss, subss): xmm0-2 the differences (lanes 1-3 zero), eax/ecx/edx the pointers */
static void vsub_at(uint32_t sp)
{
    vec3_at(sp, 1);
}

/* exe:0x46b770 (v) at its return slot: v's four lanes scaled by the SSE estimate of
 * 1/√ of their squares' sums ((x²+y²)+z², (y²+z²)+x², (z²+x²)+y², (w²+x²)+x²): xmm0 the
 * result, xmm1 the estimates, xmm2 and xmm3 the squares shuffled (9 and 0x12) */
static void vnorm_at(uint32_t sp)
{
    const uint32_t v = MEM32(sp + 4);
    xmm_t x0, x1, x2, x3;
    memcpy(&x0, (const void *)ADDR(v), 16);
    for (int k = 0; k < 4; k++)
        x1.f32[k] = (float)(x0.f32[k] * x0.f32[k]);
    x2.u32[0] = x1.u32[1], x2.u32[1] = x1.u32[2], x2.u32[2] = x1.u32[0], x2.u32[3] = x1.u32[0];
    x3.u32[0] = x1.u32[2], x3.u32[1] = x1.u32[0], x3.u32[2] = x1.u32[1], x3.u32[3] = x1.u32[0];
    for (int k = 0; k < 4; k++) {
        x1.f32[k] = (float)(x1.f32[k] + x2.f32[k]);
        x1.f32[k] = (float)(x1.f32[k] + x3.f32[k]);
    }
    for (int k = 0; k < 4; k++)
        x1.f32[k] = (float)sse_rsqrtf(x1.f32[k]);
    for (int k = 0; k < 4; k++)
        x0.f32[k] = (float)(x0.f32[k] * x1.f32[k]);
    hle_touch(v, 16);
    memcpy((void *)ADDR(v), &x0, 16);
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2, g_xmm[3] = x3;
    g_eax = v;
}

/* exe:0x45a310 (ecx an object; p, q, a third argument), thiscall ret 0xc, ~70 a frame in
 * champ10_1's second race. d = p - the object's +0x30 (xyz; w p's), normalized by
 * 0x46b770; the object's +0x74 = cvtss2si((float)(dot(n, q) (x87) x the float at 0x49db34));
 * then, unless the race block's +0x38 is 5 or 6, the length of p - +0x30 (x87) against
 * [[0x50afdc]+0x88]: above it, the object's +0x2c gets bit 0x20000 with [0x4a1728]'s bits
 * cleared and eax 1; else eax 0. */
static int hle_45a310(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, F = E - 0x4c;
    const uint32_t ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    MEM32(E - 0x44) = ebx0, MEM32(E - 0x48) = esi0, MEM32(E - 0x4c) = edi0;
    const uint32_t p = MEM32(F + 0x50), q = MEM32(F + 0x54), ctr = self + 0x30;
    /* d = p - centre (p's four words copied first) */
    MEM32(F + 0xc) = MEM32(p), MEM32(F + 0x10) = MEM32(p + 4), MEM32(F + 0x14) = MEM32(p + 8);
    MEM32(F + 0x3c) = 0, MEM32(F + 0x40) = 0, MEM32(F + 0x44) = 0;
    MEM32(F + 0x2c) = 0, MEM32(F + 0x30) = 0, MEM32(F + 0x34) = 0;
    MEM32(F + 0x18) = MEM32(p + 0xc);
    MEM32(F - 4) = F + 0xc, MEM32(F - 8) = ctr, MEM32(F - 0xc) = F + 0xc, MEM32(F - 0x10) = RECOMP_RETADDR;
    vsub_at(F - 0x10);
    /* its xyz copied through the x87, then normalized */
    hle_put_f32(F + 0x1c, (float)hle_f(F + 0xc));
    hle_put_f32(F + 0x20, (float)hle_f(F + 0x10));
    MEM32(F - 0x10) = F + 0x1c;
    hle_put_f32(F + 0x24, (float)hle_f(F + 0x14));
    MEM32(F - 0x14) = RECOMP_RETADDR;
    vnorm_at(F - 0x14);
    /* dot(n, q) */
    MEM32(F + 0x40) = MEM32(F + 0x20), MEM32(F + 0x3c) = MEM32(F + 0x1c), MEM32(F + 0x44) = MEM32(F + 0x24);
    MEM32(F + 0x48) = MEM32(F + 0x28);
    MEM32(F + 0x2c) = MEM32(q), MEM32(F + 0x30) = MEM32(q + 4), MEM32(F + 0x34) = MEM32(q + 8);
    MEM32(F - 0x14) = F + 0x2c, MEM32(F - 0x18) = F + 0x3c;
    MEM32(F + 0x38) = MEM32(q + 0xc);
    MEM32(F - 0x1c) = RECOMP_RETADDR;
    const uint32_t a = F + 0x3c, b = F + 0x2c;
    const double p0 = hle_f(a) * hle_f(b), p1 = hle_f(a + 4) * hle_f(b + 4), p2 = hle_f(a + 8) * hle_f(b + 8);
    const double dot = p2 + (p1 + p0);
    hle_put_f32(F + 0x50, (float)(dot * hle_f(0x49DB34u)));   /* fmul; fstp into p's slot */
    MEM32(F - 0x1c) = MEM32(F + 0x50), MEM32(F - 0x20) = RECOMP_RETADDR;
    const int32_t i = sse_cvt_i32((double)sse_f32(MEM32(F + 0x50)), 0);   /* 0x46b660: cvtss2si, as the lift rounds it */
    hle_touch(self + 0x74, 4);
    MEM32(self + 0x74) = (uint32_t)i;
    hle_x87_clear_from(5);                      /* 0x46b670 went three deep; fstp back to none */
    const uint32_t race = MEM32(0x50B108u), mode = MEM32(race + 0x38);
    if (mode == 5 || mode == 6) {
        flags_cmp(mode, mode == 5 ? 5 : 6);
        g_eax = 0, g_ecx = race, g_edx = F + 0x3c;
        hle_flags_test(0);                      /* xor eax, eax */
        flags_add(E - 0x40, 0x40);
        g_esp = E + 4 + 0xc;
        return 1;
    }
    /* the length of p - centre against the limit */
    MEM32(F + 0x10) = MEM32(p + 4);
    MEM32(F - 4) = F + 0xc;
    MEM32(F + 0x14) = MEM32(p + 8), MEM32(F + 0xc) = MEM32(p);
    MEM32(F - 8) = ctr, MEM32(F - 0xc) = F + 0xc;
    MEM32(F + 0x18) = MEM32(p + 0xc);
    MEM32(F - 0x10) = RECOMP_RETADDR;
    vsub_at(F - 0x10);
    MEM32(F + 0x20) = MEM32(F + 0x10), MEM32(F + 0x1c) = MEM32(F + 0xc);
    const uint32_t w = MEM32(F + 0x18);
    MEM32(F - 0x10) = F + 0x1c;
    MEM32(F + 0x24) = MEM32(F + 0x14), MEM32(F + 0x28) = w;
    MEM32(F - 0x14) = RECOMP_RETADDR;
    const uint32_t v = F + 0x1c;
    const double s0 = hle_f(v) * hle_f(v), s1 = hle_f(v + 4) * hle_f(v + 4), s2 = hle_f(v + 8) * hle_f(v + 8);
    const double len = sqrt(s2 + (s1 + s0));    /* 0x46b7a0 */
    const uint32_t lim = MEM32(0x50AFDCu);
    const double l = hle_f(lim + 0x88);
    g_eax = fnstsw_ax(v, len, l);               /* fcomp; add esp, 0x10; fnstsw ax */
    if (len > l) {                              /* test ah, 0x41: neither below, equal nor unordered */
        const uint32_t old = MEM32(self + 0x2c), nv = (~MEM32(0x4A1728u) & old) | 0x20000u;
        hle_touch(self + 0x2c, 4);
        MEM32(self + 0x2c) = nv;
        g_eax = 1, g_ecx = old, g_edx = nv;
    } else
        g_eax = 0, g_ecx = lim, g_edx = w;
    flags_add(E - 0x40, 0x40);                  /* the pops; add esp, 0x40; ret 0xc */
    g_esp = E + 4 + 0xc;
    return 1;
}
