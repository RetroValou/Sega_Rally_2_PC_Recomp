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
    float far = hle_f32(BASE_MGameGL + 0x128E4u);
#if !defined(SR2_GAME_HLE_CHECK)
    if (d3d_sections_test)                      /* a course section's test: draw_far's distance */
        far = (float)(far * d3d_far_factor());
#endif
    comi(x1.f32[0], far);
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
