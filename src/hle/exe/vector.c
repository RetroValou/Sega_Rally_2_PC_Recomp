/* exe/vector.c — the exe's small vector helpers as entries of their own (owner, 2026-11-16: the
 * small lifted functions each object's draw calls). Spec: docs/game/hle/exe/vector.md. The same
 * helpers the bigger routines already run inline (exe_shim.h vec3_at).
 * Part of exe_hle.c, included there: one translation unit per module, never compiled alone. */

/* exe:0x46b660 (f) cdecl: eax = cvtss2si(f) (MXCSR's rounding, 0x80000000 out of range); plain ret */
static int hle_46b660(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = (uint32_t)hle_cvt_i32(hle_f(sp + 4));
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b730 (out, a, b) cdecl: out = a - b, three floats (subss each, all three made before
 * the stores); xmm0-2 the results, eax/ecx/edx the three pointers; plain ret */
static int hle_46b730(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    hle_touch(MEM32(sp + 4), 12);
    vec3_at(sp, 1);
    g_esp = sp + 4;
    return 1;
}

/* movss from memory: lane 0, the others zero */
static inline xmm_t xss(float f)
{
    xmm_t x;
    memset(&x, 0, sizeof x);
    x.f32[0] = f;
    return x;
}

/* the x87 window's stack ops as the lifted code makes them */
static inline void x87_push(double v)
{
    fp_push_impl(g_st, &g_fp_top, v);
}
static inline void x87_faddp1(void)              /* faddp st(1): st1 += st0, pop */
{
    const double v = fp_pop_impl(g_st, &g_fp_top);
    g_st[0] = g_st[0] + v;
}
static inline void x87_fxch(int i)
{
    const double t = g_st[0];
    g_st[0] = g_st[i], g_st[i] = t;
    const int64_t u = g_st_i64[0];
    g_st_i64[0] = g_st_i64[i], g_st_i64[i] = u;
}

/* exe:0x46b4f0 (a) cdecl: eax = a & 0xffff; st0 = the float at 0x5ba000 + 8 eax (the table's
 * first word); plain ret */
static int hle_46b4f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(sp + 4) & 0xFFFFu;
    g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 4), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and eax, 0xffff */
    x87_push(hle_f(0x5BA000u + g_eax * 8u));
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b580 (f) cdecl: xmm0 lane 0 = sqrtss(f) (its other lanes kept), stored at 0x5085c4,
 * loaded on the x87 (st0); plain ret */
static int hle_46b580(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    hle_touch(0x5085C4u, 4);
    g_xmm[0].f32[0] = (float)sqrtf(sse_f32(MEM32(sp + 4)));
    MEM32(0x5085C4u) = g_xmm[0].u32[0];
    x87_push(hle_f(0x5085C4u));
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b670 (a, b) cdecl: st0 = (ax bx + ay by) + az bz on the x87 (53 bits), eax a, ecx b;
 * three deep, two popped */
static int hle_46b670(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t a = MEM32(sp + 4), b = MEM32(sp + 8);
    g_eax = a, g_ecx = b;
    x87_push(hle_f(a) * hle_f(b));
    x87_push(hle_f(a + 4) * hle_f(b + 4));
    x87_push(hle_f(a + 8) * hle_f(b + 8));
    x87_fxch(2);
    x87_faddp1();
    x87_faddp1();
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b6f0 (out, a, b) cdecl: out = a + b (addss each, all three before the stores); xmm0-2
 * the results, eax/ecx/edx the pointers; plain ret */
static int hle_46b6f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    hle_touch(MEM32(sp + 4), 12);
    vec3_at(sp, 0);
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b7a0 (v) cdecl: st0 = sqrt((x² + y²) + z²) on the x87 (fsqrt, 53 bits), eax v */
static int hle_46b7a0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t v = MEM32(sp + 4);
    g_eax = v;
    double x = hle_f(v), y = hle_f(v + 4), z = hle_f(v + 8);
    x87_push(x * x);
    x87_push(y * y);
    x87_push(z * z);
    x87_fxch(2);
    x87_faddp1();
    x87_faddp1();
    g_st[0] = sqrt(g_st[0]);
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b820 / 0x46b880 (out, v, a) cdecl: v turned by the table's angle a (16 bits; c the
 * word at 0x5ba000 + 8a, s at +4), single precision: 0x46b820 about x: out = (vx, vy s - vz c,
 * vy c + vz s); 0x46b880 about y: out = (vz c + vx s, vy, vz s - vx c). eax out, ecx/edx the
 * table's two words' addresses, xmm0-4 as left; plain ret */
static int vturn_at(int about_y)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t out = MEM32(sp + 4), v = MEM32(sp + 8), a = MEM32(sp + 0xC) & 0xFFFFu;
    const uint32_t ec = 0x5BA000u + a * 8u, es = 0x5BA004u + a * 8u;
    const float c = hle_f32(ec), s = hle_f32(es), vx = hle_f32(v), vy = hle_f32(v + 4), vz = hle_f32(v + 8);
    float r0, r1, r2, x3, x4;
    if (!about_y) {
        x3 = (float)(vz * c), x4 = (float)(vz * s);
        r1 = (float)(vy * s), r2 = (float)(vy * c);
        r0 = vx;
        r1 = (float)(r1 - x3), r2 = (float)(r2 + x4);
    } else {
        r0 = (float)(vz * c), x3 = (float)(vx * s), r2 = (float)(vz * s), x4 = (float)(vx * c);
        r1 = vy;
        r0 = (float)(r0 + x3), r2 = (float)(r2 - x4);
    }
    g_xmm[0] = xss(r0), g_xmm[1] = xss(r1), g_xmm[2] = xss(r2), g_xmm[3] = xss(x3), g_xmm[4] = xss(x4);
    hle_touch(out, 12);
    hle_put_f32(out, r0), hle_put_f32(out + 4, r1), hle_put_f32(out + 8, r2);
    g_eax = out, g_ecx = es, g_edx = ec;
    g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 0xC), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
    g_esp = sp + 4;
    return 1;
}
static int hle_46b820(void) { return vturn_at(0); }
static int hle_46b880(void) { return vturn_at(1); }

/* exe:0x46b770 (v) cdecl: v's four lanes scaled by rsqrtps of their squares' sums (objview.c
 * vnorm_at); plain ret */
static int hle_46b770(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    vnorm_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* exe:0x46b5a0 (f) cdecl: xmm0 lane 0 = rcpss(f), stored at 0x5085cc, loaded on the x87
 * (exe_shim.h inl_46b5a0); plain ret */
static int hle_46b5a0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_esp = sp + 4;                             /* inl_46b5a0 reads its argument at esp */
    inl_46b5a0();
    return 1;
}
