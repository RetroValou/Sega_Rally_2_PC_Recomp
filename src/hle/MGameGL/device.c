/* MGameGL/device.c — the 3D device's small methods. Written first (2026-11-09) as helpers exe
 * 0x454cf0's sprite pass called through sr2_hle_gl_method_at (gfx_native.h); since 2026-11-16
 * 19 of them are routines of their own (entries, counted: the hle_* below), and
 * gl_method_at reaches every routine of the module from other modules' native code
 * (2026-11-18, HLE_MOD_AT). Each leaves the machine as the lifted function does (registers, flags, xmm, x87, the memory it writes,
 * the stack after its ret). Their effects, read on the patched module (study of 2026-11-09,
 * docs/game/hle/exe/sprites.md):
 * - 0x1000fa80 (this, out, in) ret 0xc: in through the current matrix [BASE + 0x12c68] (SSE,
 *   four lanes: (x row0 + row3) + (y row1 + z row2)), 16 bytes at out; in null: the
 *   matrix's translation, 12 bytes;
 * - 0x10003da0 (this, sphere) ret 8: the view-space sphere against near and far, then
 *   0x10003bf0 (bf0_at, cull.c), else 0;
 * - 0x10003970 / 0x10003990 (this, f) ret 8: st0 a size and a depth from the projection's
 *   globals (x87);
 * - 0x1000f1d0 (this) ret 4: the matrix stack pushed (the top copied 64 bytes up);
 *   0x1000f160 (this, m) ret 8: m copied into the top; 0x1000f250 (this) ret 4: popped.
 * Part of MGameGL_hle.c, included there: one translation unit per module. */

static uint32_t dev_ret(uint32_t sp, uint32_t pop)  /* ret n: esp past the return slot and n bytes */
{
    return sp + 4 + pop;
}

/* NEON forms of the SSE moves and packed operations (2026-11-18, TODO NEXT 0 (a3)): a guest row
 * loaded or stored, an xmm register written. The float ones only where hle_neon_exact() (the same
 * bits as the scalar lanes); the moves are bit copies whatever the mode (integer lanes). */
static inline float32x4_t n_row(uint32_t a)
{
    return vld1q_f32((const float *)ADDR(a));
}
static inline void n_put(uint32_t a, float32x4_t v)
{
    vst1q_f32((float *)ADDR(a), v);
}
static inline void n_xmm(int k, float32x4_t v)
{
    vst1q_f32(g_xmm[k].f32, v);
}
static inline float32x4_t n_scale(float f, float32x4_t r)     /* shufps of a scalar, mulps by a row */
{
    return vmulq_f32(vdupq_n_f32(f), r);
}
static inline void n_copy64(uint32_t dst, uint32_t src, int to_xmm)   /* four movups / movaps */
{
    const uint32_t *s = (const uint32_t *)ADDR(src);
    uint32_t *d = (uint32_t *)ADDR(dst);
    const uint32x4_t a = vld1q_u32(s), b = vld1q_u32(s + 4), c = vld1q_u32(s + 8), e = vld1q_u32(s + 12);
    if (to_xmm)
        vst1q_u32(g_xmm[0].u32, a), vst1q_u32(g_xmm[1].u32, b), vst1q_u32(g_xmm[2].u32, c), vst1q_u32(g_xmm[3].u32, e);
    vst1q_u32(d, a), vst1q_u32(d + 4, b), vst1q_u32(d + 8, c), vst1q_u32(d + 12, e);
}

/* dev_fa80's scalar lanes (hle_neon_exact() false: IEEE on the Vita) */
static __attribute__((noinline, cold)) void dev_fa80_s(uint32_t sp)
{
    const uint32_t in = MEM32(sp + 0xC), out = MEM32(sp + 8), m = MEM32(BASE_MGameGL + 0x12C68u);
    g_eax = in, g_edx = out, g_ecx = m;
    g_flag_k = FK_TEST, g_flag_a = in, g_flag_b = in, g_flag_cf = 0;   /* test eax, eax */
    if (!in) {
        g_xmm[0] = ss(hle_f32(m + 0x30)), g_xmm[1] = ss(hle_f32(m + 0x34)), g_xmm[2] = ss(hle_f32(m + 0x38));
        hle_touch(out, 12);
        MEM32(out) = g_xmm[0].u32[0], MEM32(out + 4) = g_xmm[1].u32[0], MEM32(out + 8) = g_xmm[2].u32[0];
        g_esp = dev_ret(sp, 0xC);
        return;
    }
    /* the four lanes, each operation rounded to float as mulps/addps do, in their order; the xmm
     * registers and out written once (the lanes written one by one into a struct, then read back
     * whole, were most of this method's cost: perf, 2026-11-12). NEON's four lanes where they give
     * the same bits (hle_neon_exact: RunFast on the Vita, the emulated lanes on the PC), the
     * matrix read in place (2026-11-18, TODO NEXT 0 (a3)); else the scalar lanes. */
    const float X = hle_f32(in), Y = hle_f32(in + 4), Z = hle_f32(in + 8);
    const float *row = (const float *)ADDR(m);
    hle_touch(out, 16);
    if (0) {
        const float32x4_t zk = vmulq_f32(vdupq_n_f32(Z), vld1q_f32(row + 8));      /* mulps xmm2, row2 */
        const float32x4_t yz = vaddq_f32(vmulq_f32(vdupq_n_f32(Y), vld1q_f32(row + 4)), zk);
        const float32x4_t x3 = vaddq_f32(vmulq_f32(vdupq_n_f32(X), vld1q_f32(row)), vld1q_f32(row + 12));
        const float32x4_t xs = vaddq_f32(x3, yz);                                   /* addps xmm0, xmm1 */
        vst1q_f32(g_xmm[0].f32, xs), vst1q_f32(g_xmm[1].f32, yz), vst1q_f32(g_xmm[2].f32, zk);
        vst1q_f32((float *)ADDR(out), xs);
        g_esp = dev_ret(sp, 0xC);
        return;
    }
    float xs[4], ys[4], zs[4];
    for (int k = 0; k < 4; k++) {
        const float xk = (float)(X * row[k]);                   /* mulps xmm0, row0 */
        const float yk = (float)(Y * row[4 + k]);               /* mulps xmm1, row1 */
        const float zk = (float)(Z * row[8 + k]);               /* mulps xmm2, row2 */
        const float x3 = (float)(xk + row[12 + k]);             /* addps xmm0, row3 */
        const float yz = (float)(yk + zk);                      /* addps xmm1, xmm2 */
        xs[k] = (float)(x3 + yz), ys[k] = yz, zs[k] = zk;       /* addps xmm0, xmm1 */
    }
    memcpy(g_xmm[0].f32, xs, 16), memcpy(g_xmm[1].f32, ys, 16), memcpy(g_xmm[2].f32, zs, 16);
    memcpy((void *)ADDR(out), xs, 16);
    g_esp = dev_ret(sp, 0xC);
}
static void dev_fa80(uint32_t sp)
{
    if (!hle_neon_exact()) {                    /* the scalar lanes, out of line: the NEON path saves fewer registers */
        dev_fa80_s(sp);
        return;
    }
    const uint32_t in = MEM32(sp + 0xC), out = MEM32(sp + 8), m = MEM32(BASE_MGameGL + 0x12C68u);
    g_eax = in, g_edx = out, g_ecx = m;
    g_flag_k = FK_TEST, g_flag_a = in, g_flag_b = in, g_flag_cf = 0;   /* test eax, eax */
    if (!in) {
        g_xmm[0] = ss(hle_f32(m + 0x30)), g_xmm[1] = ss(hle_f32(m + 0x34)), g_xmm[2] = ss(hle_f32(m + 0x38));
        hle_touch(out, 12);
        MEM32(out) = g_xmm[0].u32[0], MEM32(out + 4) = g_xmm[1].u32[0], MEM32(out + 8) = g_xmm[2].u32[0];
        g_esp = dev_ret(sp, 0xC);
        return;
    }
    /* the four lanes, each operation rounded to float as mulps/addps do, in their order; the xmm
     * registers and out written once (the lanes written one by one into a struct, then read back
     * whole, were most of this method's cost: perf, 2026-11-12). NEON's four lanes where they give
     * the same bits (hle_neon_exact: RunFast on the Vita, the emulated lanes on the PC), the
     * matrix read in place (2026-11-18, TODO NEXT 0 (a3)); else the scalar lanes. */
    const float X = hle_f32(in), Y = hle_f32(in + 4), Z = hle_f32(in + 8);
    const float *row = (const float *)ADDR(m);
    hle_touch(out, 16);
    {
        const float32x4_t zk = vmulq_f32(vdupq_n_f32(Z), vld1q_f32(row + 8));      /* mulps xmm2, row2 */
        const float32x4_t yz = vaddq_f32(vmulq_f32(vdupq_n_f32(Y), vld1q_f32(row + 4)), zk);
        const float32x4_t x3 = vaddq_f32(vmulq_f32(vdupq_n_f32(X), vld1q_f32(row)), vld1q_f32(row + 12));
        const float32x4_t xs = vaddq_f32(x3, yz);                                   /* addps xmm0, xmm1 */
        vst1q_f32(g_xmm[0].f32, xs), vst1q_f32(g_xmm[1].f32, yz), vst1q_f32(g_xmm[2].f32, zk);
        vst1q_f32((float *)ADDR(out), xs);
        g_esp = dev_ret(sp, 0xC);
        return;
    }
    float xs[4], ys[4], zs[4];
    for (int k = 0; k < 4; k++) {
        const float xk = (float)(X * row[k]);                   /* mulps xmm0, row0 */
        const float yk = (float)(Y * row[4 + k]);               /* mulps xmm1, row1 */
        const float zk = (float)(Z * row[8 + k]);               /* mulps xmm2, row2 */
        const float x3 = (float)(xk + row[12 + k]);             /* addps xmm0, row3 */
        const float yz = (float)(yk + zk);                      /* addps xmm1, xmm2 */
        xs[k] = (float)(x3 + yz), ys[k] = yz, zs[k] = zk;       /* addps xmm0, xmm1 */
    }
    memcpy(g_xmm[0].f32, xs, 16), memcpy(g_xmm[1].f32, ys, 16), memcpy(g_xmm[2].f32, zs, 16);
    memcpy((void *)ADDR(out), xs, 16);
    g_esp = dev_ret(sp, 0xC);
}

static void dev_3da0(uint32_t sp)
{
    const uint32_t q = MEM32(sp + 8);
    g_ecx = q;
    const xmm_t x0 = ss((float)(hle_f32(q + 8) + sse_f32(MEM32(q + 0xC))));
    const xmm_t x1 = ss((float)(hle_f32(q + 8) - sse_f32(MEM32(q + 0xC))));
    g_xmm[0] = x0, g_xmm[1] = x1;
    comi(x0.f32[0], hle_f32(BASE_MGameGL + 0x128E0u));
    if (g_flag_a != 0)                          /* jbe: below, equal or unordered */
        goto zero;
    comi(x1.f32[0], hle_f32(BASE_MGameGL + 0x128E4u));
    if (!(g_flag_a & 1u))                       /* jae: not below */
        goto zero;
    MEM32(sp - 4) = RECOMP_RETADDR;             /* call 0x10003bf0 */
    bf0_at();
    g_esp = dev_ret(sp, 8);
    return;
zero:
    g_eax = 0;
    hle_flags_test(0);
    g_esp = dev_ret(sp, 8);
}

static void dev_3970(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL;
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(B + 0x14D5Cu));
    g_st[0] /= (double)hle_f32(B + 0x128E8u);
    g_st[0] *= (double)hle_f32(B + 0x128D8u);
    g_st[0] *= (double)hle_f32(sp + 8);
    g_st[0] = (double)hle_f32(B + 0x14D64u) / g_st[0];
    g_esp = dev_ret(sp, 8);
}

static void dev_3990(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL;
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(B + 0x128E4u));
    g_st[0] -= (double)hle_f32(B + 0x128E0u);
    g_st[0] = (double)hle_f32(B + 0x128E4u) / g_st[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(B + 0x128E0u));
    g_st[0] /= (double)hle_f32(sp + 8);
    g_st[0] = (double)hle_f32(B + 0x14D68u) - g_st[0];
    {
        const double v = fp_pop_impl(g_st, &g_fp_top);   /* fmulp st(1) */
        g_st[0] *= v;
    }
    g_esp = dev_ret(sp, 8);
}

static void dev_f1d0(uint32_t sp)
{
    const uint32_t top = MEM32(BASE_MGameGL + 0x12C68u), up = top + 0x40;
    g_eax = top, g_ecx = up;
    g_flag_k = FK_ADD, g_flag_a = top, g_flag_b = 0x40, g_flag_cf = (uint32_t)(up < top);
    hle_touch(up, 0x40);
    n_copy64(up, top, 1);                       /* the top's rows into xmm0-3, then 64 bytes up */
    hle_touch(BASE_MGameGL + 0x12C68u, 4);
    MEM32(BASE_MGameGL + 0x12C68u) = up;
    g_esp = dev_ret(sp, 4);
}

static void dev_f160(uint32_t sp)
{
    const uint32_t src = MEM32(sp + 8), top = MEM32(BASE_MGameGL + 0x12C68u);
    g_eax = src, g_ecx = top;
    hle_touch(top, 0x40);
    n_copy64(top, src, 1);                      /* movups: m's rows into xmm0-3, then the top */
    g_esp = dev_ret(sp, 8);
}

/* 0x1000f190 (this, out) ret 8, the device's +0x8c: the stack's top (64 bytes) copied to out
 * (four movaps from the top, four movups to out); xmm0-3 its rows, eax the top, ecx out */
static void dev_f190(uint32_t sp)
{
    const uint32_t out = MEM32(sp + 8), top = MEM32(BASE_MGameGL + 0x12C68u);
    g_eax = top, g_ecx = out;
    hle_touch(out, 0x40);
    n_copy64(out, top, 1);
    g_esp = dev_ret(sp, 8);
}

static void dev_f250(uint32_t sp)
{
    const uint32_t top = MEM32(BASE_MGameGL + 0x12C68u);
    g_eax = top - 0x40;
    g_flag_k = FK_CMP, g_flag_a = top, g_flag_b = 0x40, g_flag_cf = (uint32_t)(top < 0x40u);   /* sub eax, 0x40 */
    hle_touch(BASE_MGameGL + 0x12C68u, 4);
    MEM32(BASE_MGameGL + 0x12C68u) = g_eax;
    g_esp = dev_ret(sp, 4);
}

/* the method at guest address va run natively, its return slot at sp (holding
 * RECOMP_RETADDR); 1 done (esp after its ret), 0 not one of these (nothing touched) */
HLE_MOD_AT(gl_any_at, sr2_hle_MGameGL)
static int gl_method_at(uint32_t va, uint32_t sp)
{
    const uint32_t B = BASE_MGameGL;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
#ifdef SR2_HLE_STAT
    if (va == B + 0xFA80u || va == B + 0x3DA0u || va == B + 0xF1D0u || va == B + 0xF160u || va == B + 0xF190u ||
        va == B + 0xF250u)
        sr2_hle_from_native = 1, sr2_hle_stat("MGameGL", va - B + mod_pref);
#endif
    HLE_HP_BEGIN("MGameGL", va - B + mod_pref); /* probe builds: the dev_* helpers on the shadow stack */
    int done = 1;
    if (va == B + 0xFA80u)
        dev_fa80(sp);
    else if (va == B + 0x3DA0u)
        dev_3da0(sp);
    else if (va == B + 0x3970u)
        dev_3970(sp);
    else if (va == B + 0x3990u)
        dev_3990(sp);
    else if (va == B + 0xF1D0u)
        dev_f1d0(sp);
    else if (va == B + 0xF160u)
        dev_f160(sp);
    else if (va == B + 0xF190u)
        dev_f190(sp);
    else if (va == B + 0xF250u)
        dev_f250(sp);
    else if (va == B + 0x3A80u) {
        g_esp = sp;
        done = hle_3a80();                      /* sr2-patcher's projection (widescreen.c); declines as it does */
    } else
        done = gl_any_at(va, sp);               /* any other routine of the module (2026-11-18) */
    HLE_HP_END();
    return done;
}

/* The device's small methods as entries of their own (owner, 2026-11-16: the small lifted methods
 * each object calls): the same helpers as gl_method_at's, reached from any caller */
/* the matrix stack's top, row k (16 bytes) */
static inline xmm_t top_row(uint32_t top, int k)
{
    return ld4(top + 0x10u * (uint32_t)k);
}
static inline xmm_t scale4(float f, xmm_t r)     /* shufps of a scalar, mulps by a row */
{
    xmm_t x;
    for (int k = 0; k < 4; k++)
        x.f32[k] = (float)(f * r.f32[k]);
    return x;
}
static inline xmm_t sub4(xmm_t a, xmm_t b)
{
    for (int k = 0; k < 4; k++)
        a.f32[k] = (float)(a.f32[k] - b.f32[k]);
    return a;
}

/* MGameGL:0x1000f280 (this, m) ret 8, the device's +0xa0: the top multiplied by m (row i of the new
 * top: (m[i].x row0 + m[i].y row1) + m[i].z row2 for rows 0-2, (m[3].x row0 + m[3].y row1) +
 * (m[3].z row2 + m[3].w row3) for row 3, each operation rounded to float as mulps/addps), the four
 * rows stored after all are made. eax m, ecx the top, xmm0-6 as the lifted code leaves them. */
/* dev_f280's scalar lanes (hle_neon_exact() false: IEEE on the Vita) */
static __attribute__((noinline, cold)) void dev_f280_s(uint32_t sp)
{
    const uint32_t m = MEM32(sp + 8), top = MEM32(BASE_MGameGL + 0x12C68u);
    if (0) {
        const float32x4_t r0 = n_row(top), r1 = n_row(top + 0x10), r2 = n_row(top + 0x20), r3 = n_row(top + 0x30);
        const float *q = (const float *)ADDR(m);
        float32x4_t o[3];
        for (int i = 0; i < 3; i++)
            o[i] = vaddq_f32(vaddq_f32(n_scale(q[4 * i], r0), n_scale(q[4 * i + 1], r1)), n_scale(q[4 * i + 2], r2));
        const float32x4_t x3 = n_scale(q[12], r0), x4 = n_scale(q[13], r1);
        const float32x4_t x5 = n_scale(q[14], r2), x6 = n_scale(q[15], r3);
        const float32x4_t o3 = vaddq_f32(vaddq_f32(x3, x4), vaddq_f32(x5, x6));
        g_eax = m, g_ecx = top;
        n_xmm(0, o[0]), n_xmm(1, o[1]), n_xmm(2, o[2]), n_xmm(3, o3);
        n_xmm(4, x4), n_xmm(5, vaddq_f32(x5, x6)), n_xmm(6, x6);
        hle_touch(top, 0x40);
        n_put(top, o[0]), n_put(top + 0x10, o[1]), n_put(top + 0x20, o[2]), n_put(top + 0x30, o3);
        g_esp = dev_ret(sp, 8);
        return;
    }
    const xmm_t r0 = top_row(top, 0), r1 = top_row(top, 1), r2 = top_row(top, 2), r3 = top_row(top, 3);
    xmm_t out[4], a, b, c;
    for (int i = 0; i < 3; i++) {
        const uint32_t q = m + 0x10u * (uint32_t)i;
        a = scale4(hle_f32(q), r0), b = scale4(hle_f32(q + 4), r1), c = scale4(hle_f32(q + 8), r2);
        add4(&a, &b);
        add4(&a, &c);
        out[i] = a;
    }
    xmm_t x3 = scale4(hle_f32(m + 0x30), r0), x4 = scale4(hle_f32(m + 0x34), r1);
    xmm_t x5 = scale4(hle_f32(m + 0x38), r2), x6 = scale4(hle_f32(m + 0x3C), r3);
    add4(&x3, &x4);
    add4(&x5, &x6);
    add4(&x3, &x5);
    out[3] = x3;
    g_eax = m, g_ecx = top;
    g_xmm[0] = out[0], g_xmm[1] = out[1], g_xmm[2] = out[2], g_xmm[3] = x3;
    g_xmm[4] = x4, g_xmm[5] = x5, g_xmm[6] = x6;
    hle_touch(top, 0x40);
    memcpy((void *)ADDR(top), out, sizeof out);
    g_esp = dev_ret(sp, 8);
}
static void dev_f280(uint32_t sp)
{
    if (!hle_neon_exact()) {                    /* the scalar lanes, out of line: the NEON path saves fewer registers */
        dev_f280_s(sp);
        return;
    }
    const uint32_t m = MEM32(sp + 8), top = MEM32(BASE_MGameGL + 0x12C68u);
    {
        const float32x4_t r0 = n_row(top), r1 = n_row(top + 0x10), r2 = n_row(top + 0x20), r3 = n_row(top + 0x30);
        const float *q = (const float *)ADDR(m);
        float32x4_t o[3];
        for (int i = 0; i < 3; i++)
            o[i] = vaddq_f32(vaddq_f32(n_scale(q[4 * i], r0), n_scale(q[4 * i + 1], r1)), n_scale(q[4 * i + 2], r2));
        const float32x4_t x3 = n_scale(q[12], r0), x4 = n_scale(q[13], r1);
        const float32x4_t x5 = n_scale(q[14], r2), x6 = n_scale(q[15], r3);
        const float32x4_t o3 = vaddq_f32(vaddq_f32(x3, x4), vaddq_f32(x5, x6));
        g_eax = m, g_ecx = top;
        n_xmm(0, o[0]), n_xmm(1, o[1]), n_xmm(2, o[2]), n_xmm(3, o3);
        n_xmm(4, x4), n_xmm(5, vaddq_f32(x5, x6)), n_xmm(6, x6);
        hle_touch(top, 0x40);
        n_put(top, o[0]), n_put(top + 0x10, o[1]), n_put(top + 0x20, o[2]), n_put(top + 0x30, o3);
        g_esp = dev_ret(sp, 8);
        return;
    }
    const xmm_t r0 = top_row(top, 0), r1 = top_row(top, 1), r2 = top_row(top, 2), r3 = top_row(top, 3);
    xmm_t out[4], a, b, c;
    for (int i = 0; i < 3; i++) {
        const uint32_t q = m + 0x10u * (uint32_t)i;
        a = scale4(hle_f32(q), r0), b = scale4(hle_f32(q + 4), r1), c = scale4(hle_f32(q + 8), r2);
        add4(&a, &b);
        add4(&a, &c);
        out[i] = a;
    }
    xmm_t x3 = scale4(hle_f32(m + 0x30), r0), x4 = scale4(hle_f32(m + 0x34), r1);
    xmm_t x5 = scale4(hle_f32(m + 0x38), r2), x6 = scale4(hle_f32(m + 0x3C), r3);
    add4(&x3, &x4);
    add4(&x5, &x6);
    add4(&x3, &x5);
    out[3] = x3;
    g_eax = m, g_ecx = top;
    g_xmm[0] = out[0], g_xmm[1] = out[1], g_xmm[2] = out[2], g_xmm[3] = x3;
    g_xmm[4] = x4, g_xmm[5] = x5, g_xmm[6] = x6;
    hle_touch(top, 0x40);
    memcpy((void *)ADDR(top), out, sizeof out);
    g_esp = dev_ret(sp, 8);
}

/* MGameGL:0x1000f370 (this, x, y, z) ret 0x10: the top translated, row 3 = (x row0 + row3) +
 * (y row1 + z row2). eax the top, xmm0 the new row 3, xmm1 y row1 + z row2, xmm2 z row2. */
/* dev_f370's scalar lanes (hle_neon_exact() false: IEEE on the Vita) */
static __attribute__((noinline, cold)) void dev_f370_s(uint32_t sp)
{
    const uint32_t top = MEM32(BASE_MGameGL + 0x12C68u);
    if (0) {
        const float32x4_t c = n_scale(hle_f32(sp + 0x10), n_row(top + 0x20));
        const float32x4_t b = vaddq_f32(n_scale(hle_f32(sp + 0xC), n_row(top + 0x10)), c);
        const float32x4_t a = vaddq_f32(vaddq_f32(n_scale(hle_f32(sp + 8), n_row(top)), n_row(top + 0x30)), b);
        g_eax = top;
        n_xmm(0, a), n_xmm(1, b), n_xmm(2, c);
        hle_touch(top + 0x30, 16);
        n_put(top + 0x30, a);
        g_esp = dev_ret(sp, 0x10);
        return;
    }
    xmm_t a = scale4(hle_f32(sp + 8), top_row(top, 0)), b = scale4(hle_f32(sp + 0xC), top_row(top, 1));
    const xmm_t c = scale4(hle_f32(sp + 0x10), top_row(top, 2)), r3 = top_row(top, 3);
    add4(&a, &r3);
    add4(&b, &c);
    add4(&a, &b);
    g_eax = top;
    g_xmm[0] = a, g_xmm[1] = b, g_xmm[2] = c;
    hle_touch(top + 0x30, 16);
    memcpy((void *)ADDR(top + 0x30), &a, 16);
    g_esp = dev_ret(sp, 0x10);
}
static void dev_f370(uint32_t sp)
{
    if (!hle_neon_exact()) {                    /* the scalar lanes, out of line: the NEON path saves fewer registers */
        dev_f370_s(sp);
        return;
    }
    const uint32_t top = MEM32(BASE_MGameGL + 0x12C68u);
    {
        const float32x4_t c = n_scale(hle_f32(sp + 0x10), n_row(top + 0x20));
        const float32x4_t b = vaddq_f32(n_scale(hle_f32(sp + 0xC), n_row(top + 0x10)), c);
        const float32x4_t a = vaddq_f32(vaddq_f32(n_scale(hle_f32(sp + 8), n_row(top)), n_row(top + 0x30)), b);
        g_eax = top;
        n_xmm(0, a), n_xmm(1, b), n_xmm(2, c);
        hle_touch(top + 0x30, 16);
        n_put(top + 0x30, a);
        g_esp = dev_ret(sp, 0x10);
        return;
    }
    xmm_t a = scale4(hle_f32(sp + 8), top_row(top, 0)), b = scale4(hle_f32(sp + 0xC), top_row(top, 1));
    const xmm_t c = scale4(hle_f32(sp + 0x10), top_row(top, 2)), r3 = top_row(top, 3);
    add4(&a, &r3);
    add4(&b, &c);
    add4(&a, &b);
    g_eax = top;
    g_xmm[0] = a, g_xmm[1] = b, g_xmm[2] = c;
    hle_touch(top + 0x30, 16);
    memcpy((void *)ADDR(top + 0x30), &a, 16);
    g_esp = dev_ret(sp, 0x10);
}

/* MGameGL:0x1000f4f0 / 0x1000f580 (this, angle) ret 8: the top turned by the angle's sine and
 * cosine from the module's table (16-bit angle; [BASE+0x15004 + 8a], [BASE+0x15000 + 8a]): rows p
 * and q (1 and 2 for 0x1000f4f0; 0 and 2 for 0x1000f580): 0x1000f4f0 row1 = s row1 + c row2,
 * row2 = s row2 - c row1; 0x1000f580 row0 = s row0 - c row2, row2 = s row2 + c row0 (s the
 * +4 word, c the +0). ecx the angle's 16 bits, eax the top, xmm0-3 as left. */
/* dev_turn's scalar lanes (hle_neon_exact() false: IEEE on the Vita) */
static __attribute__((noinline, cold)) void dev_turn_s(uint32_t sp, int p, int q, int minus_p)
{
    const uint32_t a = MEM32(sp + 8) & 0xFFFFu, top = MEM32(BASE_MGameGL + 0x12C68u);
    const float s = hle_f32(BASE_MGameGL + 0x15004u + a * 8u), c = hle_f32(BASE_MGameGL + 0x15000u + a * 8u);
    if (0) {
        const uint32_t ap = top + 0x10u * (uint32_t)p, aq = top + 0x10u * (uint32_t)q;
        const float32x4_t rp = n_row(ap), rq = n_row(aq);
        const float32x4_t x0 = n_scale(s, rp), x1 = n_scale(c, rq), x2 = n_scale(s, rq), x3 = n_scale(c, rp);
        const float32x4_t np = minus_p ? vsubq_f32(x0, x1) : vaddq_f32(x0, x1);
        const float32x4_t nq = minus_p ? vaddq_f32(x2, x3) : vsubq_f32(x2, x3);
        g_ecx = a, g_eax = top;
        g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 8), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
        n_xmm(0, np), n_xmm(1, x1), n_xmm(2, nq), n_xmm(3, x3);
        hle_touch(top, 0x40);
        n_put(ap, np), n_put(aq, nq);
        g_esp = dev_ret(sp, 8);
        return;
    }
    const xmm_t rp = top_row(top, p), rq = top_row(top, q);
    xmm_t x0 = scale4(s, rp), x1 = scale4(c, rq), x2 = scale4(s, rq), x3 = scale4(c, rp);
    if (minus_p) {
        x0 = sub4(x0, x1);
        add4(&x2, &x3);
    } else {
        add4(&x0, &x1);
        x2 = sub4(x2, x3);
    }
    g_ecx = a, g_eax = top;
    g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 8), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2, g_xmm[3] = x3;
    hle_touch(top, 0x40);
    memcpy((void *)ADDR(top + 0x10u * (uint32_t)p), &x0, 16);
    memcpy((void *)ADDR(top + 0x10u * (uint32_t)q), &x2, 16);
    g_esp = dev_ret(sp, 8);
}
static void dev_turn(uint32_t sp, int p, int q, int minus_p)
{
    if (!hle_neon_exact()) {                    /* the scalar lanes, out of line: the NEON path saves fewer registers */
        dev_turn_s(sp, p, q, minus_p);
        return;
    }
    const uint32_t a = MEM32(sp + 8) & 0xFFFFu, top = MEM32(BASE_MGameGL + 0x12C68u);
    const float s = hle_f32(BASE_MGameGL + 0x15004u + a * 8u), c = hle_f32(BASE_MGameGL + 0x15000u + a * 8u);
    {
        const uint32_t ap = top + 0x10u * (uint32_t)p, aq = top + 0x10u * (uint32_t)q;
        const float32x4_t rp = n_row(ap), rq = n_row(aq);
        const float32x4_t x0 = n_scale(s, rp), x1 = n_scale(c, rq), x2 = n_scale(s, rq), x3 = n_scale(c, rp);
        const float32x4_t np = minus_p ? vsubq_f32(x0, x1) : vaddq_f32(x0, x1);
        const float32x4_t nq = minus_p ? vaddq_f32(x2, x3) : vsubq_f32(x2, x3);
        g_ecx = a, g_eax = top;
        g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 8), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
        n_xmm(0, np), n_xmm(1, x1), n_xmm(2, nq), n_xmm(3, x3);
        hle_touch(top, 0x40);
        n_put(ap, np), n_put(aq, nq);
        g_esp = dev_ret(sp, 8);
        return;
    }
    const xmm_t rp = top_row(top, p), rq = top_row(top, q);
    xmm_t x0 = scale4(s, rp), x1 = scale4(c, rq), x2 = scale4(s, rq), x3 = scale4(c, rp);
    if (minus_p) {
        x0 = sub4(x0, x1);
        add4(&x2, &x3);
    } else {
        add4(&x0, &x1);
        x2 = sub4(x2, x3);
    }
    g_ecx = a, g_eax = top;
    g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 8), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2, g_xmm[3] = x3;
    hle_touch(top, 0x40);
    memcpy((void *)ADDR(top + 0x10u * (uint32_t)p), &x0, 16);
    memcpy((void *)ADDR(top + 0x10u * (uint32_t)q), &x2, 16);
    g_esp = dev_ret(sp, 8);
}
static void dev_f4f0(uint32_t sp) { dev_turn(sp, 1, 2, 0); }
static void dev_f580(uint32_t sp) { dev_turn(sp, 0, 2, 1); }
/* MGameGL:0x1000f610 (this, angle) ret 8, the device's +0xdc (2026-11-19): the same turn on rows 0
 * and 1: row0 = s row0 + c row1, row1 = s row1 - c row0; xmm0-3 as 0x1000f4f0's (MGameGL/methods.md) */
static void dev_f610(uint32_t sp) { dev_turn(sp, 0, 1, 0); }

/* MGameGL:0x1000f410 (this, x, y, z) ret 0x10, the device's +0xb8 (2026-11-19): the top's rows 0, 1, 2
 * each times x, y, z (a scalar broadcast times the row, four lanes); xmm0-2 the three rows, eax the
 * top; no flag written */
static void dev_f410(uint32_t sp)
{
    const uint32_t top = MEM32(BASE_MGameGL + 0x12C68u);
    const float x = hle_f32(sp + 8), y = hle_f32(sp + 0xC), z = hle_f32(sp + 0x10);
    g_eax = top;
    hle_touch(top, 0x30);
    if (hle_neon_exact()) {
        const float32x4_t a = n_scale(x, n_row(top)), b = n_scale(y, n_row(top + 0x10)), c = n_scale(z, n_row(top + 0x20));
        n_xmm(0, a), n_xmm(1, b), n_xmm(2, c);
        n_put(top, a), n_put(top + 0x10, b), n_put(top + 0x20, c);
    } else {
        const xmm_t a = scale4(x, top_row(top, 0)), b = scale4(y, top_row(top, 1)), c = scale4(z, top_row(top, 2));
        g_xmm[0] = a, g_xmm[1] = b, g_xmm[2] = c;
        memcpy((void *)ADDR(top), &a, 16), memcpy((void *)ADDR(top + 0x10), &b, 16), memcpy((void *)ADDR(top + 0x20), &c, 16);
    }
    g_esp = dev_ret(sp, 0x10);
}

static inline __attribute__((always_inline)) int dev_entry(void (*fn)(uint32_t))
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    fn(sp);
    return 1;
}
static int hle_f1d0(void) { return dev_entry(dev_f1d0); }
static int hle_f250(void) { return dev_entry(dev_f250); }
static int hle_f160(void) { return dev_entry(dev_f160); }
static int hle_f190(void) { return dev_entry(dev_f190); }
static int hle_fa80(void) { return dev_entry(dev_fa80); }
static int hle_3da0(void) { return dev_entry(dev_3da0); }
static int hle_f280(void) { return dev_entry(dev_f280); }
static int hle_f370(void) { return dev_entry(dev_f370); }
static int hle_f4f0(void) { return dev_entry(dev_f4f0); }
static int hle_f580(void) { return dev_entry(dev_f580); }
static int hle_f610(void) { return dev_entry(dev_f610); }
static int hle_f410(void) { return dev_entry(dev_f410); }

/* MGameGL:0x10002980 (ecx this), plain ret: the projection made and set. x87 in 53 bits, each
 * store rounded to float: A = far / (far - near) (far [B+0x128e4], near [B+0x128e0]), K = c / d ×
 * k (c [B+0x14ab0], d [B+0x128e8], k [B+0x128d8]); the 4x4 at ebp-0x44: 1 at [0] and [5], A K at
 * [10], K at [11], x - near × A K at [14] (x [B+0x128b0]), 0 elsewhere; then the MGameD3D device
 * [B+0x1274c]'s +0x140 (it, the matrix): SetTransform of the projection. R is its return slot. */
static void proj_at(uint32_t R)
{
    const uint32_t B = BASE_MGameGL, ebp = R - 4;
    MEM32(ebp) = g_ebp;                         /* push ebp; mov ebp, esp; sub esp, 0x50 */
    const double f = hle_f(B + 0x128E4u), n = hle_f(B + 0x128E0u);
    const double A = f / (f - n);
    double K = hle_f(B + 0x14AB0u) / hle_f(B + 0x128E8u);
    K *= hle_f(B + 0x128D8u);
    const double AK = A * K;
    const double x = hle_f(B + 0x128B0u);
    const double m14 = x + (-n) * AK;
    static const int zero[] = {0x40, 0x3C, 0x38, 0x34, 0x2C, 0x28, 0x24, 0x20, 0x14, 0x10, 0x08};
    for (unsigned i = 0; i < sizeof zero / sizeof zero[0]; i++)
        MEM32(ebp - (uint32_t)zero[i]) = 0;
    MEM32(ebp - 0x44) = 0x3F800000u, MEM32(ebp - 0x30) = 0x3F800000u;
    hle_put_f32(ebp - 0x18, (float)K);
    hle_put_f32(ebp - 0x1C, (float)AK);
    hle_put_f32(ebp - 0xC, (float)m14);
    hle_x87_clear_from(4);                      /* four deep, all popped */
    const uint32_t dev = MEM32(B + 0x1274Cu), vt = MEM32(dev), s = R - 0x5C;
    MEM32(s) = dev, MEM32(s + 4) = ebp - 0x44;  /* add esp, -8; the two arguments */
    g_flag_k = FK_ADD, g_flag_a = R - 0x54, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(R - 0x54u >= 8u);
    MEM32(s - 4) = RECOMP_RETADDR;
    g_eax = vt, g_edx = dev, g_ebp = ebp, g_esp = s - 4;
    recomp_func_t fn = 0;
    RECOMP_RESOLVE(MEM32(vt + 0x140u), fn);
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
    g_ebp = MEM32(ebp);                         /* mov esp, ebp; pop ebp; ret */
    g_esp = R + 4;
}

static int hle_2980(void)
{
    const uint32_t R = g_esp;
    if (MEM32(R) != RECOMP_RETADDR || !MEM32(MEM32(BASE_MGameGL + 0x1274Cu)))
        return 0;
    proj_at(R);
    return 1;
}

/* MGameGL:0x100039c0 (this, x) ret 8, the device's +0x3c: [B+0x128b0] = x, then 0x10002980 (ecx
 * this): the projection with that x */
static int hle_39c0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR || !MEM32(MEM32(BASE_MGameGL + 0x1274Cu)))
        return 0;
    const uint32_t x = MEM32(sp + 8);
    MEM32(sp - 4) = g_ebp;                      /* push ebp; mov ebp, esp */
    g_ebp = sp - 4;
    g_eax = x, g_ecx = MEM32(sp + 4);
    hle_touch(BASE_MGameGL + 0x128B0u, 4);
    MEM32(BASE_MGameGL + 0x128B0u) = x;
    MEM32(sp - 8) = RECOMP_RETADDR;             /* call 0x10002980 */
    proj_at(sp - 8);
    g_ebp = MEM32(sp - 4);                      /* mov esp, ebp; pop ebp; ret 8 */
    g_esp = sp + 0xC;
    return 1;
}

/* shufps x, x, imm (all four lanes from x) */
static inline xmm_t shuf4(xmm_t x, int imm)
{
    xmm_t d;
    for (int k = 0; k < 4; k++)
        d.u32[k] = x.u32[(imm >> (2 * k)) & 3];
    return d;
}

/* MGameGL:0x100042d0 (v) cdecl: the four floats at v (movups) times rsqrtps of (x² lane-wise +
 * the lanes shuffled 9 + shuffled 0x12): each lane's own (xi² + xj² + xk²) for a 3-vector in
 * lanes 0-2; stored back (movups). eax v, xmm0-3 as left; plain ret. The estimate is
 * sse_rsqrtf, as the lift computes it. */
static void norm_at(uint32_t sp)
{
    const uint32_t v = MEM32(sp + 4);
    xmm_t x0, x1;
    memcpy(&x0, (const void *)ADDR(v), 16);
    x1 = x0;
    mul4(&x1, &x0);
    const xmm_t x2 = shuf4(x1, 9), x3 = shuf4(x1, 0x12);
    add4(&x1, &x2);
    add4(&x1, &x3);
    for (int k = 0; k < 4; k++)
        x1.f32[k] = (float)sse_rsqrtf(x1.f32[k]);
    mul4(&x0, &x1);
    hle_touch(v, 16);
    memcpy((void *)ADDR(v), &x0, 16);
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2, g_xmm[3] = x3;
    g_eax = v;
}

static int hle_42d0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    norm_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* the lane-0 sum of a product, as movaps x3/x4 = x; shufps x 0 / 0x55 / 0xaa; addss twice: lane
 * 0 = (p0 + p1) + p2, lanes 1-3 = p0; *a, *b the broadcasts of p1 and p2 */
static inline xmm_t hsum_ss(xmm_t p, xmm_t *a, xmm_t *b)
{
    xmm_t x = shuf4(p, 0);
    *a = shuf4(p, 0x55), *b = shuf4(p, 0xAA);
    x.f32[0] = (float)(x.f32[0] + a->f32[0]);
    x.f32[0] = (float)(x.f32[0] + b->f32[0]);
    return x;
}

/* MGameGL:0x1000d6f0 (this, n) ret 8, the device's +0x50: the light set up for the current
 * matrix (top T): P = [B+0x1288c] gets the light L = [B+0x12890] (16 bytes) dotted with T's rows
 * 0-2 (three lane-0 sums); [B+0x1287c] = T's column 0 (rows 0-2), [B+0x12878] = column 1 negated
 * (sign bits), [B+0x12884] = column 2; with n, the four vectors normalized (0x100042d0, in that
 * order); then with V = [B+0x12884]: Q = [B+0x12880] = -rsqrtps(2 ((V·P lane 0 + 1.0) + (V·P lane 1
 * + V·P lane 2))) × (V + P) lane-wise, and P = P × -0.5 (the constants at B+0x11440, 0x11420,
 * 0x11400). ebx, esi, edi saved and restored; eax P, edx Q, ecx T's +0x28. */
static void d6f0_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, n = MEM32(sp + 8);
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi, MEM32(sp - 0xC) = g_edi;
    const uint32_t P = MEM32(B + 0x1288Cu), L = MEM32(B + 0x12890u), T = MEM32(B + 0x12C68u);
    xmm_t a, b, s[3];
    const xmm_t l = ld4(L);
    for (int r = 0; r < 3; r++) {
        xmm_t p = l;
        mul4m(&p, T + 0x10u * (uint32_t)r);
        s[r] = hsum_ss(p, &a, &b);
    }
    hle_touch(P, 16);
    MEM32(P) = s[0].u32[0], MEM32(P + 4) = s[1].u32[0], MEM32(P + 8) = s[2].u32[0];
    const uint32_t c0 = MEM32(B + 0x1287Cu), c1 = MEM32(B + 0x12878u), c2 = MEM32(B + 0x12884u);
    hle_touch(c0, 12), hle_touch(c1, 12), hle_touch(c2, 12);
    MEM32(c0) = MEM32(T), MEM32(c0 + 4) = MEM32(T + 0x10), MEM32(c0 + 8) = MEM32(T + 0x20);
    MEM32(c1) = MEM32(T + 4) ^ 0x80000000u, MEM32(c1 + 4) = MEM32(T + 0x14) ^ 0x80000000u, MEM32(c1 + 8) = MEM32(T + 0x24) ^ 0x80000000u;
    MEM32(c2) = MEM32(T + 8), MEM32(c2 + 4) = MEM32(T + 0x18), MEM32(c2 + 8) = MEM32(T + 0x28);
    g_xmm[0] = s[0], g_xmm[1] = s[1], g_xmm[2] = s[2], g_xmm[3] = a, g_xmm[4] = b;
    g_ebx = MEM32(T + 0x18), g_ecx = MEM32(T + 0x28), g_eax = MEM32(T + 8), g_edi = c2;
    if (n) {                                    /* the four normalized, each a cdecl call */
        const uint32_t vs[4] = {P, c0, c1, c2};
        uint32_t e = sp - 0xC;
        for (int k = 0; k < 4; k++) {
            e -= 4;
            MEM32(e) = vs[k], MEM32(e - 4) = RECOMP_RETADDR;
            norm_at(e - 4);
        }
        g_flag_k = FK_ADD, g_flag_a = sp - 0x1C, g_flag_b = 0x10, g_flag_cf = (uint32_t)(sp - 0x1Cu + 0x10u < sp - 0x1Cu);
    } else
        hle_flags_test(0);                      /* test eax, eax */
    const uint32_t Q = MEM32(B + 0x12880u), V = MEM32(B + 0x12884u);
    xmm_t x0 = ld4(V), x4 = x0;
    const xmm_t p = ld4(P);
    mul4(&x0, &p);
    add4(&x4, &p);
    xmm_t x1 = shuf4(x0, 0x55), x2 = shuf4(x0, 0xAA);
    x0 = shuf4(x0, 0);
    const xmm_t one = ld4(B + 0x11440u);
    add4(&x0, &one);
    add4(&x1, &x2);
    add4(&x0, &x1);
    add4(&x0, &x0);
    for (int k = 0; k < 4; k++) {
        x0.f32[k] = (float)sse_rsqrtf(x0.f32[k]);
        x0.u32[k] ^= MEM32(B + 0x11420u + 4u * (uint32_t)k);
    }
    xmm_t y1 = p;
    mul4(&x0, &x4);
    mul4m(&y1, B + 0x11400u);
    hle_touch(Q, 16);
    memcpy((void *)ADDR(Q), &x0, 16);
    memcpy((void *)ADDR(P), &y1, 16);
    g_xmm[0] = x0, g_xmm[1] = y1, g_xmm[2] = x2, g_xmm[4] = x4;
    g_eax = P, g_edx = Q, g_edi = V;
    g_ebx = MEM32(sp - 4), g_esi = MEM32(sp - 8), g_edi = MEM32(sp - 0xC);
    g_esp = sp + 0xC;
}
static int hle_d6f0(void) { return dev_entry(d6f0_at); }

/* a method of MGameD3D's device [B+0x1274c] called from here: its return slot at s - 4, the
 * arguments from s up (written by the caller) */
static void d3d_method_at(uint32_t s, uint32_t slot)
{
    const uint32_t dev = MEM32(BASE_MGameGL + 0x1274Cu), vt = MEM32(dev);
    MEM32(s - 4) = RECOMP_RETADDR;
    g_eax = dev, g_edx = vt, g_esp = s - 4;
#ifdef SR2_HLE_DIRECT
    if (sr2_hle_d3d_method_at && sr2_hle_d3d_method_at(MEM32(vt + slot), s - 4))
        return;                                 /* MGameD3D's routine, without its lifted entry */
#endif
    recomp_func_t fn = 0;
    RECOMP_RESOLVE(MEM32(vt + slot), fn);
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
}

/* MGameGL:0x1000d870 (this, mat) ret 8, the device's +0x54: a material made current. [B+0x12c0c] =
 * mat, F = [B+0x12910] = its flags word. The draw and lighting routines by F: bit 9: [B+0x12a00]
 * 0x1000d090, [B+0x129ec] 0, [B+0x12a04] 0x1000cce0; none of bits 2-5: 0x1000cf30, 0x1000cce0,
 * [B+0x129f8] and [B+0x129ec] 0; else mat's 16 bytes at +8 copied to [B+0x1290c] and, by bits 2-3
 * / 4 / 5, 0x1000d090 with (0x1000cb60, 0x1000cd90) / (0x1000cbe0, 0x1000ce10) / (0x1000cc60,
 * 0x1000cea0) into [B+0x129ec], [B+0x129f8], then [B+0x12a04] 0x1000cd30. The vertex format
 * (F bit 13: 0x112, else 0x1e2) and 0xc or 8 (bit 10) through MGameD3D's +0x94; the cull through
 * its +0x124 (0 with bit 11, else 1) and [B+0x113f4] the same; the lighting kind [B+0x129e8] and
 * its faces' routine [B+0x129f0] by bits 0, 8, 12, 7 and whether lights exist ([B+0x1295c]). */
static void d870_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, mat = MEM32(sp + 8), ebp = sp - 4;
    MEM32(ebp) = g_ebp;                         /* push ebp; mov ebp, esp; sub esp, 0x18 */
    hle_touch(B + 0x12C0Cu, 4), hle_touch(B + 0x12910u, 4);
    hle_touch(B + 0x129E8u, 0x20), hle_touch(B + 0x12A00u, 8), hle_touch(B + 0x113F4u, 4);
    MEM32(B + 0x12C0Cu) = mat;
    const uint32_t F = MEM32(mat);
    MEM32(B + 0x12910u) = F;
    g_edx = mat, g_eax = F;
    if (F & 0x200) {
        MEM32(B + 0x12A00u) = B + 0xD090u, MEM32(B + 0x129ECu) = 0, MEM32(B + 0x12A04u) = B + 0xCCE0u;
    } else if (!(F & 0x3C)) {
        g_eax = 0;
        MEM32(B + 0x12A00u) = B + 0xCF30u, MEM32(B + 0x12A04u) = B + 0xCCE0u;
        MEM32(B + 0x129F8u) = 0, MEM32(B + 0x129ECu) = 0;
    } else {
        const uint32_t dst = MEM32(B + 0x1290Cu);
        MEM32(ebp - 8) = dst, MEM32(ebp - 4) = mat + 8;
        memcpy(&g_xmm[0], (const void *)ADDR(mat + 8), 16);
        hle_touch(dst, 16);
        memcpy((void *)ADDR(dst), &g_xmm[0], 16);
        g_ecx = dst, g_edx = mat + 8, g_eax = F;
        if (F & 0xC)
            MEM32(B + 0x12A00u) = B + 0xD090u, MEM32(B + 0x129ECu) = B + 0xCB60u, MEM32(B + 0x129F8u) = B + 0xCD90u;
        else if (F & 0x10)
            MEM32(B + 0x12A00u) = B + 0xD090u, MEM32(B + 0x129ECu) = B + 0xCBE0u, MEM32(B + 0x129F8u) = B + 0xCE10u;
        else if (F & 0x20)
            MEM32(B + 0x12A00u) = B + 0xD090u, MEM32(B + 0x129ECu) = B + 0xCC60u, MEM32(B + 0x129F8u) = B + 0xCEA0u;
        MEM32(B + 0x12A04u) = B + 0xCD30u;
    }
    /* the vertex format through MGameD3D's +0x94 (dev, fvf, 0xc or 8) */
    const uint32_t fvf = (F & 0x2000) ? 0x112u : 0x1E2u;
    uint32_t s = sp - 0x28;
    MEM32(s) = MEM32(B + 0x1274Cu), MEM32(s + 4) = fvf, MEM32(s + 8) = (F & 0x400) ? 0xCu : 8u;
    g_flag_k = FK_ADD, g_flag_a = sp - 0x1C, g_flag_b = 0xFFFFFFF4u, g_flag_cf = (uint32_t)(sp - 0x1Cu >= 0xCu);
    d3d_method_at(s, 0x94);
    /* the cull through its +0x124 (dev, 0 or 1) */
    const uint32_t cull = (F & 0x800) ? 0u : 1u;
    s = sp - 0x24;
    MEM32(s) = MEM32(B + 0x1274Cu), MEM32(s + 4) = cull;
    g_flag_k = FK_ADD, g_flag_a = sp - 0x1C, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(sp - 0x1Cu >= 8u);
    d3d_method_at(s, 0x124);
    MEM32(B + 0x113F4u) = cull;
    /* the lighting kind */
    const uint32_t n = MEM32(B + 0x1295Cu);
    uint32_t kind, faces = 0;
    int set_faces = 1;
    if (F & 1) {
        if (F & 0x100)
            faces = n ? 0xCAA0u : 0xDE00u, kind = n ? 0xC870u : 0xC850u;
        else if (F & 0x1000)
            faces = n ? 0xCAF0u : 0xDDD0u, kind = n ? 0xC8B0u : 0xC890u;
        else
            faces = n ? 0xCA40u : 0xDE30u, kind = n ? 0xC840u : 0xC830u;
    } else if (F & 0x80) {
        set_faces = 0, kind = n ? 0xC950u : 0xC940u;
    } else
        faces = n ? 0xDE60u : 0xDEB0u, kind = n ? 0xC810u : 0xC800u;
    if (set_faces)
        MEM32(B + 0x129F0u) = B + faces;
    MEM32(B + 0x129E8u) = B + kind;
    g_eax = n;
    hle_flags_test(n);                          /* test eax, eax on the light count */
    g_ebp = MEM32(ebp);                         /* mov esp, ebp; pop ebp; ret 8 */
    g_esp = sp + 0xC;
}
static int hle_d870(void)
{
    if (!MEM32(BASE_MGameGL + 0x1274Cu))
        return 0;
    return dev_entry(d870_at);
}

/* MGameGL:0x1000e000 (p, out) cdecl: p (three floats) through the top, four lanes ((x r0 + r3) +
 * (y r1 + z r2)), at out (16 bytes); eax the top, ecx p, edx out, xmm0-2 as left; plain ret */
static int hle_e000(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t p = MEM32(sp + 4), out = MEM32(sp + 8), top = MEM32(BASE_MGameGL + 0x12C68u);
    xmm_t a = scale4(hle_f32(p), top_row(top, 0)), b = scale4(hle_f32(p + 4), top_row(top, 1));
    const xmm_t c = scale4(hle_f32(p + 8), top_row(top, 2)), r3 = top_row(top, 3);
    add4(&a, &r3);
    add4(&b, &c);
    add4(&a, &b);
    hle_touch(out, 16);
    memcpy((void *)ADDR(out), &a, 16);
    g_xmm[0] = a, g_xmm[1] = b, g_xmm[2] = c;
    g_eax = top, g_ecx = p, g_edx = out;
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000cbe0 (esi the source vertex, edi the copy), plain ret, a texture-coordinate kind
 * (the material's bit 4, MGameGL/methods.md « +0x54 »): the vertex's position through the top's
 * columns 0 and 1 (single precision: (x r0.x + r3.x) + (y r1.x + z r2.x), the same with .y), u =
 * that × P[0] + P[1], v = P[3] - that × P[2] (P = [B+0x1290c]); u, v at edi+0x18, +0x1c. ecx P.
 * xmm4-6 keep their lanes 1-3 (movss between registers), xmm3 untouched. */
static int hle_cbe0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t v = g_esi, out = g_edi, T = MEM32(BASE_MGameGL + 0x12C68u), P = MEM32(BASE_MGameGL + 0x1290Cu);
    const float x = hle_f32(v), y = hle_f32(v + 4), z = hle_f32(v + 8);
    float a0 = (float)(x * hle_f32(T)), a1 = (float)(y * hle_f32(T + 0x10)), a2 = (float)(z * hle_f32(T + 0x20));
    float b0 = (float)(x * hle_f32(T + 4)), b1 = (float)(y * hle_f32(T + 0x14)), b2 = (float)(z * hle_f32(T + 0x24));
    a0 = (float)(a0 + hle_f32(T + 0x30)), a1 = (float)(a1 + a2);
    b0 = (float)(b0 + hle_f32(T + 0x34)), b1 = (float)(b1 + b2);
    a0 = (float)(a0 + a1), b0 = (float)(b0 + b1);
    a0 = (float)(a0 * hle_f32(P)), b0 = (float)(b0 * hle_f32(P + 8));
    const float u = (float)(a0 + hle_f32(P + 4)), w = (float)(hle_f32(P + 0xC) - b0);
    hle_touch(out + 0x18, 8);
    hle_put_f32(out + 0x18, u), hle_put_f32(out + 0x1C, w);
    g_xmm[0] = ss(u), g_xmm[1] = ss(w), g_xmm[2] = ss(a2);
    g_xmm[4].f32[0] = b0, g_xmm[5].f32[0] = b1, g_xmm[6].f32[0] = b2;
    g_ecx = P;
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c180 (m) cdecl: a material's colours for the lighting: M = [m+8], O = [B+0x128f0].
 * O+0x10..0x18 = [B+0x12858], [B+0x12854], [B+0x12850]; O+0x30 = M's word & 0xff000000; O+0x1c,
 * +0x2c = M+8, M+0xc × 254.5; O+0xc = 1 - M+0x10 × 0.5, O+0x34 = that - 0.5; O+0..8 = M's word's
 * red, green, blue bytes × [B+0x12870], [B+0x1286c], [B+0x12868]; O+0x20..0x28 the same with M+4's
 * (single precision; the constants 0.5, 1.0, 254.5 at B+0x11370, 0x11374, 0x1136c). ebx, esi, edi
 * saved and restored; eax M+4's red byte, ecx its blue byte, edx [B+0x12850]; the flags of the
 * last and; plain ret. */
static int hle_c180(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    MEM32(sp - 4) = g_ebp;                      /* push ebp; mov ebp, esp; sub esp, 0xc; saves */
    MEM32(sp - 8) = g_edi, MEM32(sp - 0xC) = g_esi, MEM32(sp - 0x10) = g_ebx;
    const uint32_t M = MEM32(MEM32(sp + 4) + 8), O = MEM32(B + 0x128F0u);
    hle_touch(O, 0x38);
    MEM32(O + 0x10) = MEM32(B + 0x12858u), MEM32(O + 0x14) = MEM32(B + 0x12854u), MEM32(O + 0x18) = MEM32(B + 0x12850u);
    MEM32(O + 0x30) = MEM32(M) & 0xFF000000u;
    const float h = hle_f32(B + 0x11370u), one = hle_f32(B + 0x11374u), k = hle_f32(B + 0x1136Cu);
    const float x0 = (float)(hle_f32(M + 0x10) * h), x1 = (float)(hle_f32(M + 8) * k), x2 = (float)(hle_f32(M + 0xC) * k);
    float x3 = (float)(one - x0);
    hle_put_f32(O + 0x1C, x1), hle_put_f32(O + 0x2C, x2), hle_put_f32(O + 0xC, x3);
    x3 = (float)(x3 - h);
    hle_put_f32(O + 0x34, x3);
    float c[3];
    for (int w = 0; w < 2; w++) {
        const uint32_t word = MEM32(M + 4u * (uint32_t)w);
        const int32_t r = ((int32_t)word >> 16) & 0xFF, g = ((int32_t)word >> 8) & 0xFF, b = (int32_t)(word & 0xFF);
        c[0] = (float)((float)r * hle_f32(B + 0x12870u));
        c[1] = (float)((float)g * hle_f32(B + 0x1286Cu));
        c[2] = (float)((float)b * hle_f32(B + 0x12868u));
        const uint32_t o = O + (w ? 0x20u : 0u);
        hle_put_f32(o, c[0]), hle_put_f32(o + 4, c[1]), hle_put_f32(o + 8, c[2]);
        g_eax = (uint32_t)r, g_ecx = (uint32_t)b;
        g_flag_k = FK_TEST, g_flag_a = word, g_flag_b = 0xFF, g_flag_cf = 0;   /* and ecx, 0xff */
    }
    g_xmm[0] = ss(c[0]), g_xmm[1] = ss(c[1]), g_xmm[2] = ss(c[2]), g_xmm[3] = ss(x3);
    g_edx = MEM32(B + 0x12850u);
    g_esp = sp + 4;
    return 1;
}

/* fcomp m; fnstsw ax; sahf as the lift models them: the status word's C0/C2/C3 by the compare of
 * st0 with m (0x0100 below, 0x4000 equal, 0x4500 unordered, 0 above), ax its low 16 bits, the
 * flags (ah & 0xd5) as EFLAGS; returns the status */
static uint32_t fcomp_sahf(double st0, double m)
{
    const uint32_t sw = st0 != st0 || m != m ? 0x4500u : st0 < m ? 0x0100u : st0 == m ? 0x4000u : 0u;
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    g_flag_a = (g_eax >> 8) & 0xD5u, g_flag_b = 0, g_flag_cf = g_flag_a & 1u, g_flag_k = FK_EFLAGS;
    return sw;
}

/* a call of a builder (cdecl, two argument words) from the frame of 0x1000e500: add esp, -8; the
 * arguments; call; add esp, 8 */
static void e500_call(uint32_t ebp, recomp_func_t fn, uint32_t a0, uint32_t a1, int two)
{
    const uint32_t s = ebp - 0x10 - 8;
    MEM32(s) = a0;
    if (two)
        MEM32(s + 4) = a1;
    MEM32(s - 4) = RECOMP_RETADDR;
    g_eax = two ? a1 : a0, g_esp = s - 4;
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
    g_flag_k = FK_ADD, g_flag_a = s, g_flag_b = 8, g_flag_cf = (uint32_t)(s + 8u < s);
}

/* MGameGL:0x1000e500 (m, s) cdecl: an item of the 2D batch placed and kept or refused. With s:
 * its centre, as it is (m's +0xc bit 8) or through the top (0x1000e000), into [B+0x12c20]
 * (12 bytes, or 16 through the matrix), its size k = s+0xc; without: the top's translation, k 0.
 * Refused (eax 1) when the depth [B+0x12c28] is above the far [B+0x128f4] or below the near
 * [B+0x128f8] (x87 fcomp, sahf: unordered kept by the first, refused by the second). Else the
 * builder by k and m's +0xc bit 0: 0x1000e040 / 0x1000e1e0 (m, k), or 0x1000e370 / 0x1000e430
 * (m); eax 0. */
static int hle_e500(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t m = MEM32(sp + 4), s = MEM32(sp + 8), ebp = sp - 4;
    MEM32(ebp) = g_ebp;
    g_ebp = ebp;
    uint32_t k;
    g_eax = s;
    hle_flags_test(s);
    hle_touch(B + 0x12C20u, 16);
    if (s) {
        g_eax = MEM32(m + 0xC);
        hle_flags_test(g_eax & 0x100);
        if (g_eax & 0x100) {
            MEM32(B + 0x12C20u) = MEM32(s), MEM32(B + 0x12C24u) = MEM32(s + 4), MEM32(B + 0x12C28u) = MEM32(s + 8);
            g_eax = MEM32(s + 8);
        } else {                                /* add esp, -8; (s, B+0x12c20); call 0x1000e000; add esp, 8 */
            const uint32_t c = ebp - 0x18;
            MEM32(c) = s, MEM32(c + 4) = B + 0x12C20u, MEM32(c - 4) = RECOMP_RETADDR;
            g_eax = s, g_esp = c - 4;
            hle_e000();
            g_flag_k = FK_ADD, g_flag_a = c, g_flag_b = 8, g_flag_cf = (uint32_t)(c + 8u < c);
        }
        k = MEM32(s + 0xC);
        MEM32(ebp - 4) = k;
        g_eax = k;                              /* mov eax, [s+0xc]; mov [ebp-4], eax */
    } else {
        const uint32_t top = MEM32(B + 0x12C68u);
        MEM32(ebp - 8) = top;
        MEM32(B + 0x12C20u) = MEM32(top + 0x30), MEM32(B + 0x12C24u) = MEM32(top + 0x34), MEM32(B + 0x12C28u) = MEM32(top + 0x38);
        MEM32(ebp - 4) = 0;
        k = 0;
        g_eax = MEM32(top + 0x38);
    }
    const double z = hle_f(B + 0x12C28u);
    hle_x87_clear_from(7);
    uint32_t sw = fcomp_sahf(z, hle_f(B + 0x128F4u));
    int refused = !(sw & 0x4100u);              /* jbe not taken: above the far */
    if (!refused) {
        sw = fcomp_sahf(z, hle_f(B + 0x128F8u));
        refused = (sw & 0x0100u) != 0;          /* jae not taken: below the near, or unordered */
    }
    if (refused) {
        g_eax = 1;
        g_ebp = MEM32(ebp);
        g_esp = sp + 4;
        return 1;
    }
    const uint32_t f = MEM32(m + 0xC);
    g_eax = k;
    if (k)
        e500_call(ebp, (f & 1) ? sub_1000E040 : sub_1000E1E0, m, k, 1);
    else
        e500_call(ebp, (f & 1) ? sub_1000E370 : sub_1000E430, m, 0, 0);
    g_eax = 0;
    hle_flags_test(0);                          /* xor eax, eax */
    g_ebp = MEM32(ebp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000e710 (this, m, s) ret 0xc, the device's +0x70: 0x1000e500 (m, s); kept (0): the
 * batch's cursors on: [B+0x12c10] + 0x80 (a quad's four vertices), [B+0x12904] + 4, [B+0x12900] + 6 */
static int hle_e710(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t m = MEM32(sp + 8), s = MEM32(sp + 0xC), e = sp - 0xC;
    MEM32(e) = m, MEM32(e + 4) = s, MEM32(e - 4) = RECOMP_RETADDR;
    g_eax = m, g_edx = s, g_esp = e - 4;
    hle_e500();
    if (g_eax) {
        g_flag_k = FK_TEST, g_flag_a = g_eax, g_flag_b = g_eax, g_flag_cf = 0;   /* test eax, eax */
        const uint32_t a = sp - 0xC;
        g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 0xC, g_flag_cf = (uint32_t)(a + 0xCu < a);   /* add esp, 0xc */
        g_esp = sp + 0x10;
        return 1;
    }
    hle_touch(B + 0x12C10u, 4), hle_touch(B + 0x12904u, 4), hle_touch(B + 0x12900u, 4);
    g_eax = MEM32(B + 0x12C10u) + 0x80, g_edx = MEM32(B + 0x12904u) + 4;
    MEM32(B + 0x12C10u) = g_eax, MEM32(B + 0x12904u) = g_edx;
    MEM32(B + 0x12900u) += 6;
    const uint32_t a = sp - 0xC;
    g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 0xC, g_flag_cf = (uint32_t)(a + 0xCu < a);
    g_esp = sp + 0x10;
    return 1;
}
