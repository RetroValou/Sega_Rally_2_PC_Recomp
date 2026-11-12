/* MGameGL/device.c — the 3D device's small methods, run natively when exe 0x454cf0's sprite
 * pass calls them (sr2_hle_gl_method_at, gfx_native.h): not routines of their own (no entry
 * hook, not counted), helpers its routine calls instead of the lifted functions, each leaving
 * the machine as the lifted function does (registers, flags, xmm, x87, the memory it writes,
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

static void dev_fa80(uint32_t sp)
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
    /* the four lanes in locals, each operation rounded to float as mulps/addps do, in their
     * order; the xmm registers and out written once (the lanes written one by one into a
     * struct, then read back whole, were most of this method's cost: perf, 2026-11-12) */
    const float X = hle_f32(in), Y = hle_f32(in + 4), Z = hle_f32(in + 8);
    float row[4][4];
    memcpy(row, (const void *)ADDR(m), sizeof row);
    float xs[4], ys[4], zs[4];
    for (int k = 0; k < 4; k++) {
        const float xk = (float)(X * row[0][k]);                /* mulps xmm0, row0 */
        const float yk = (float)(Y * row[1][k]);                /* mulps xmm1, row1 */
        const float zk = (float)(Z * row[2][k]);                /* mulps xmm2, row2 */
        const float x3 = (float)(xk + row[3][k]);               /* addps xmm0, row3 */
        const float yz = (float)(yk + zk);                      /* addps xmm1, xmm2 */
        xs[k] = (float)(x3 + yz), ys[k] = yz, zs[k] = zk;       /* addps xmm0, xmm1 */
    }
    memcpy(g_xmm[0].f32, xs, 16), memcpy(g_xmm[1].f32, ys, 16), memcpy(g_xmm[2].f32, zs, 16);
    hle_touch(out, 16);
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
    for (int k = 0; k < 4; k++)
        g_xmm[k] = ld4(top + 0x10u * (uint32_t)k);
    hle_touch(up, 0x40);
    for (int k = 0; k < 4; k++)
        memcpy((void *)ADDR(up + 0x10u * (uint32_t)k), &g_xmm[k], 16);
    hle_touch(BASE_MGameGL + 0x12C68u, 4);
    MEM32(BASE_MGameGL + 0x12C68u) = up;
    g_esp = dev_ret(sp, 4);
}

static void dev_f160(uint32_t sp)
{
    const uint32_t src = MEM32(sp + 8), top = MEM32(BASE_MGameGL + 0x12C68u);
    g_eax = src, g_ecx = top;
    for (int k = 0; k < 4; k++)
        memcpy(&g_xmm[k], (const void *)ADDR(src + 0x10u * (uint32_t)k), 16);   /* movups */
    hle_touch(top, 0x40);
    for (int k = 0; k < 4; k++)
        memcpy((void *)ADDR(top + 0x10u * (uint32_t)k), &g_xmm[k], 16);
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
static int gl_method_at(uint32_t va, uint32_t sp)
{
    const uint32_t B = BASE_MGameGL;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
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
    else if (va == B + 0xF250u)
        dev_f250(sp);
    else if (va == B + 0x3A80u) {
        g_esp = sp;
        return hle_3a80();                      /* sr2-patcher's projection (widescreen.c); declines as it does */
    } else
        return 0;
    return 1;
}
