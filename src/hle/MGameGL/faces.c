/* MGameGL/faces.c — a model of four-vertex faces lit vertex by vertex (0x1000cf30), with its
 * per-vertex routine 0x1000de00 and the directional lighting 0x1000c960 run natively.
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). Spec: docs/game/hle/MGameGL/faces.md. */

/* MGameGL:0x1000c960 (vertex) -> a packed colour: the vertex normal (+0xc..+0x14) and the face's
 * normal ([BASE + 0x129e4] + 0x10..+0x18) dotted with the light [BASE + 0x1288c], blended by the
 * parameters' +0x38 (the vertex's by [BASE + 0x113f0] - it), plus +0x34, masked by BASE + 0x113e0's
 * first word, minus +0xc, times +0x1c, broadcast, plus the four bases +0x0, floored by +0x10's
 * four (maxps), three converted (cvtss2si) and packed with +0x30. The parameters at [BASE +
 * 0x129ac]. Its frame: ebp at sp-4, esi at sp-8, ebx at sp-0xc. Leaves xmm0 the four lanes,
 * xmm1 lane 1 and xmm2 lane 2 in all four, xmm3 the vertex's weight, xmm4 the face's term, xmm5
 * and xmm6 the face's products (upper lanes 0); eax the colour (the flags of its last or), ecx
 * the third channel with +0x30, edx +0x30. sp: its return slot. */
static void c960_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4);
    MEM32(sp - 4) = g_ebp, MEM32(sp - 8) = g_esi, MEM32(sp - 0xc) = g_ebx;
    const uint32_t l = MEM32(B + 0x1288Cu), f = MEM32(B + 0x129E4u), q = MEM32(B + 0x129ACu);
    float x0 = hle_f32(v + 0xc) * hle_f32(l);
    const float x1 = hle_f32(v + 0x10) * hle_f32(l + 4), x2 = hle_f32(v + 0x14) * hle_f32(l + 8);
    float x4 = hle_f32(f + 0x10) * hle_f32(l);
    const float x5 = hle_f32(f + 0x14) * hle_f32(l + 4), x6 = hle_f32(f + 0x18) * hle_f32(l + 8);
    x0 = x0 + x1;
    x0 = x0 + x2;
    const float x3 = hle_f32(B + 0x113F0u) - hle_f32(q + 0x38);
    x0 = x0 * x3;
    x4 = x4 + x5;
    x4 = x4 + x6;
    x4 = x4 * hle_f32(q + 0x38);
    x0 = x0 + x4;
    x0 = x0 + hle_f32(q + 0x34);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= MEM32(B + 0x113E0u);                   /* andps: lanes 1-3 are 0 */
    memcpy(&x0, &u, 4);
    x0 = x0 - hle_f32(q + 0xc);
    x0 = x0 * hle_f32(q + 0x1c);
    xmm_t r;
    for (int k = 0; k < 4; k++) {
        const float a = (float)(x0 + hle_f32(q + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(a, hle_f32(q + 0x10 + 4u * (uint32_t)k));
    }
    const uint32_t edx = MEM32(q + 0x30);
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]), b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    const uint32_t col = (a << 16) | (c | edx) | (b << 8);
    g_xmm[0] = r;
    for (int k = 0; k < 4; k++)
        g_xmm[1].u32[k] = r.u32[1], g_xmm[2].u32[k] = r.u32[2];
    g_xmm[3] = ss(x3), g_xmm[4] = ss(x4), g_xmm[5] = ss(x5), g_xmm[6] = ss(x6);
    g_eax = col, g_ecx = c | edx, g_edx = edx;  /* ebx, esi, ebp popped back */
    hle_flags_test(col);
}

/* MGameGL:0x1000c680 (vertex) -> a packed colour (the specular): the vertex normal dotted with the
 * second light [BASE + 0x12880], plus [BASE + 0x113b0], times the parameters' +0x2c, broadcast,
 * plus their four +0x20.., floored by BASE + 0x129b0's four (maxps), three converted and packed
 * (no +0x30). No frame of its own. Leaves xmm0 the four lanes, xmm1 lane 1 and xmm2 lane 2 in all
 * four; eax the colour (the flags of its last or), edx the second channel shifted, ecx the third.
 * sp: its return slot. */
static void c680_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), l = MEM32(B + 0x12880u), q = MEM32(B + 0x129ACu);
    float x0 = hle_f32(v + 0xc) * hle_f32(l);
    const float x1 = hle_f32(v + 0x10) * hle_f32(l + 4), x2 = hle_f32(v + 0x14) * hle_f32(l + 8);
    x0 = x0 + x1;
    x0 = x0 + x2;
    x0 = x0 + hle_f32(B + 0x113B0u);
    x0 = x0 * hle_f32(q + 0x2c);
    xmm_t r;
    for (int k = 0; k < 4; k++) {
        const float a = (float)(x0 + hle_f32(q + 0x20 + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(a, hle_f32(B + 0x129B0u + 4u * (uint32_t)k));
    }
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]), b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    const uint32_t col = (a << 16) | c | (b << 8);
    g_xmm[0] = r;
    for (int k = 0; k < 4; k++)
        g_xmm[1].u32[k] = r.u32[1], g_xmm[2].u32[k] = r.u32[2];
    g_eax = col, g_edx = b << 8, g_ecx = c;
    hle_flags_test(col);
}

/* the parameters' own routine m on the vertex at [slot + 4] (slot: its return slot), as the lifted
 * function leaves the machine: 0x1000c960, 0x1000c5f0, or 0x1000c830 (push edi; push esi;
 * 0x1000c700 on the caller's esi and edi) */
static void method_at(uint32_t m, uint32_t slot)
{
    const uint32_t B = BASE_MGameGL;
    if (m == B + 0xC960u)
        c960_at(slot);
    else if (m == B + 0xC5F0u)
        c5f0_at(slot);
    else
        c830_at(slot);
}

static int method_known(uint32_t m)
{
    const uint32_t B = BASE_MGameGL;
    return m == B + 0xC960u || m == B + 0xC5F0u || m == B + 0xC830u;
}

/* MGameGL:0x1000de30 (vertex, out): the parameters' own routine on the vertex, its eax at
 * out+0x10; 0x1000c680 on the vertex, its eax at out+0x14. Its frame: ebx pushed at sp-4, the
 * vertex at sp-0xc for both calls; the flags of `add esp, 8`, ebx popped. */
static void de30_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), out = MEM32(sp + 8);
    const uint32_t ebx0 = g_ebx, q = MEM32(B + 0x129ACu);
    MEM32(sp - 4) = ebx0;
    g_ebx = v, g_eax = q;
    MEM32(sp - 0xc) = v;
    MEM32(sp - 0x10) = RECOMP_RETADDR;
    method_at(MEM32(q + 0x3c), sp - 0x10);
    g_edx = v, g_ebx = out;
    hle_touch(out + 0x10, 8);
    MEM32(out + 0x10) = g_eax;
    MEM32(sp - 0xc) = v;
    MEM32(sp - 0x10) = RECOMP_RETADDR;
    c680_at(sp - 0x10);
    MEM32(out + 0x14) = g_eax;
    g_flag_k = FK_ADD, g_flag_a = sp - 0xc, g_flag_b = 8, g_flag_cf = (uint32_t)(sp - 4 < sp - 0xc);
    g_ebx = ebx0;
}

/* MGameGL:0x1000de00 (vertex, out): the parameters' own routine ([[BASE + 0x129ac] + 0x3c], here
 * 0x1000c960, 0x1000c5f0 or 0x1000c830, the caller checked) on the vertex; its eax at out+0x10, 0 at
 * out+0x14. Its frame: the vertex at sp-0xc, edi at sp-4; the flags of `add esp, 0xc`. */
static void de00_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), out = MEM32(sp + 8);
    const uint32_t q = MEM32(B + 0x129ACu), m = MEM32(q + 0x3c);
    (void)B;
    g_eax = q, g_edx = v;
    MEM32(sp - 0xc) = v;
    MEM32(sp - 0x10) = RECOMP_RETADDR;
    method_at(m, sp - 0x10);
    MEM32(sp - 4) = g_edi;
    g_edx = out;
    hle_touch(out + 0x10, 8);
    MEM32(out + 0x10) = g_eax, MEM32(out + 0x14) = 0;
    g_flag_k = FK_ADD, g_flag_a = sp - 0xc, g_flag_b = 0xc, g_flag_cf = (uint32_t)(sp < sp - 0xc);
}


/* A face's four vertices lit at once (2026-11-20, the course map before a race: ~5 000 vertices a
 * frame, 3.7 ms of core 0 one vertex at a time, performance-facts.md §4q). Lane j is vertex j (va,
 * vc of the first pair, then of the second), each lane the scalar routine's float operations in
 * its order (c960_at / c5f0_at, and c680_at for 0x1000de30): the same bits where NEON's lanes are
 * the scalar VFP's (hle_neon_exact; the PC's emulated lanes always). The conversions (cvtss2si,
 * round to nearest) by adding and taking 1.5 × 2^23 when every lane is below 2^22 in magnitude;
 * else, or another rounding in the MXCSR, 0 and the caller takes the scalar path. col: what goes
 * at out+0x10, spec at out+0x14 (0 under 0x1000de00). */
static inline uint32x4_t fl_cvt_ok(float32x4_t r, int *ok)
{
    const uint32x4_t in = vcltq_f32(vabsq_f32(r), vdupq_n_f32(4194304.0f));
    uint32_t a[4];
    vst1q_u32(a, in);
    *ok &= (a[0] & a[1] & a[2] & a[3]) != 0;
    const float32x4_t y = vaddq_f32(r, vdupq_n_f32(12582912.0f));   /* exact for |r| < 2^22, rounded to nearest even */
    return vsubq_u32(vreinterpretq_u32_f32(y), vdupq_n_u32(0x4B400000u));
}

static inline float32x4_t fl_max(float32x4_t a, float b)             /* maxps: a > b ? a : b */
{
    const float32x4_t vb = vdupq_n_f32(b);
    return vreinterpretq_f32_u32(vbslq_u32(vcgtq_f32(a, vb), vreinterpretq_u32_f32(a), vreinterpretq_u32_f32(vb)));
}

/* the three channels of x0 + bases (at base + 4k) floored (at fl + 4k), converted and packed */
static inline void fl_pack(float32x4_t x0, uint32_t base, uint32_t fl, uint32_t orv, uint32_t col[4], int *ok)
{
    uint32_t c[3][4];
    for (uint32_t k = 0; k < 3; k++) {
        const float32x4_t a = vaddq_f32(x0, vdupq_n_f32(hle_f32(base + 4u * k)));
        vst1q_u32(c[k], fl_cvt_ok(fl_max(a, hle_f32(fl + 4u * k)), ok));
    }
    for (int j = 0; j < 4; j++)
        col[j] = (c[0][j] << 16) | (c[2][j] | orv) | (c[1][j] << 8);
}

static int face_light4(const uint32_t v[4], uint32_t m, int de30, uint32_t face, uint32_t col[4], uint32_t spec[4])
{
    const uint32_t B = BASE_MGameGL;
    if (!hle_neon_exact() || ((g_mxcsr >> 13) & 3))
        return 0;
    const uint32_t l = MEM32(B + 0x1288Cu), q = MEM32(B + 0x129ACu);
    float nx[4], ny[4], nz[4];
    for (int j = 0; j < 4; j++)
        nx[j] = hle_f32(v[j] + 0xc), ny[j] = hle_f32(v[j] + 0x10), nz[j] = hle_f32(v[j] + 0x14);
    const float32x4_t X = vld1q_f32(nx), Y = vld1q_f32(ny), Z = vld1q_f32(nz);
    float32x4_t x0 = vmulq_f32(X, vdupq_n_f32(hle_f32(l)));
    x0 = vaddq_f32(x0, vmulq_f32(Y, vdupq_n_f32(hle_f32(l + 4))));
    x0 = vaddq_f32(x0, vmulq_f32(Z, vdupq_n_f32(hle_f32(l + 8))));
    uint32_t mask;
    if (m == B + 0xC960u) {
        const float x3 = hle_f32(B + 0x113F0u) - hle_f32(q + 0x38);
        float x4 = hle_f32(face + 0x10) * hle_f32(l);
        const float x5 = hle_f32(face + 0x14) * hle_f32(l + 4), x6 = hle_f32(face + 0x18) * hle_f32(l + 8);
        x4 = x4 + x5;
        x4 = x4 + x6;
        x4 = x4 * hle_f32(q + 0x38);
        x0 = vmulq_f32(x0, vdupq_n_f32(x3));
        x0 = vaddq_f32(x0, vdupq_n_f32(x4));
        mask = MEM32(B + 0x113E0u);
    } else
        mask = MEM32(B + 0x113A0u);             /* 0x1000c5f0 */
    x0 = vaddq_f32(x0, vdupq_n_f32(hle_f32(q + 0x34)));
    x0 = vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(x0), vdupq_n_u32(mask)));
    x0 = vsubq_f32(x0, vdupq_n_f32(hle_f32(q + 0xc)));
    x0 = vmulq_f32(x0, vdupq_n_f32(hle_f32(q + 0x1c)));
    int ok = 1;
    fl_pack(x0, q, q + 0x10, MEM32(q + 0x30), col, &ok);
    if (de30) {                                 /* 0x1000c680: the specular */
        const uint32_t l2 = MEM32(B + 0x12880u);
        float32x4_t y0 = vmulq_f32(X, vdupq_n_f32(hle_f32(l2)));
        y0 = vaddq_f32(y0, vmulq_f32(Y, vdupq_n_f32(hle_f32(l2 + 4))));
        y0 = vaddq_f32(y0, vmulq_f32(Z, vdupq_n_f32(hle_f32(l2 + 8))));
        y0 = vaddq_f32(y0, vdupq_n_f32(hle_f32(B + 0x113B0u)));
        y0 = vmulq_f32(y0, vdupq_n_f32(hle_f32(q + 0x2c)));
        fl_pack(y0, q + 0x20, B + 0x129B0u, 0, spec, &ok);
    } else
        spec[0] = spec[1] = spec[2] = spec[3] = 0;
    return ok;
}

/* MGameGL:0x1000cf30 (model), cdecl: for each of its faces (+0x10 of them, 32 bytes each from
 * +4: four vertex indices, a normal at +0x10, a parameter block's index at +0x1c), unless the
 * back-face test is on ([BASE + 0x113f4]) and the normal's view z ([BASE + 0x12c68]'s third
 * column) is above [BASE + 0x113f0 + 8]: [0x100129ac] its parameters ([BASE + 0x128f0] + 64
 * index), [0x100129e4] the face; its four vertices (16 bytes from the model's vertices [model],
 * 32 each, by index) with their texture coordinates (8 bytes each from +0x18's 32 a face) at
 * [BASE + 0x12920] onwards, 32 bytes each; the per-vertex routine [BASE + 0x129f0] on each
 * pair; the counts [0x10012918] += 4 and [0x10012914] += 6. Run here when that routine is
 * 0x1000de00 or 0x1000de30 and every face's parameters' routine is 0x1000c960, 0x1000c5f0 or 0x1000c830 (declined
 * otherwise: the lifted function). Its frame: ebp at sp-4, edi sp-8, esi sp-0xc, ebx sp-0x10,
 * the face count pushed at sp-0x14, the calls' arguments below. */
static int hle_cf30(void)
{
    LP_READ(5);
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t model = MEM32(sp + 4), n = MEM32(model + 0x10);
    static unsigned long seen, declined_fn, declined_m;
    static uint32_t last_fn, last_m;
    if (!(++seen & 4095))
        fprintf(stderr, "[hle] MGameGL 0x1000cf30: %lu calls, declined %lu (per-vertex routine, last 0x%08x), %lu (a face's routine, last 0x%08x)\n",
                seen, declined_fn, last_fn, declined_m, last_m);
    if (!n)
        return 0;
    const uint32_t fn = MEM32(B + 0x129F0u);
    if (fn != B + 0xDE00u && fn != B + 0xDE30u) {
        declined_fn++, last_fn = fn;
        return 0;
    }
    void (*vertex_at)(uint32_t) = fn == B + 0xDE00u ? de00_at : de30_at;
    const uint32_t faces = MEM32(model + 4), pblk = MEM32(B + 0x128F0u);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t m = MEM32(pblk + 64u * MEM32(faces + 32u * i + 0x1c) + 0x3c);
        if (!method_known(m)) {
            declined_m++, last_m = m;
            return 0;
        }
    }
    const uint32_t ebp0 = g_ebp, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = ebp0;                       /* push ebp; mov ebp, esp; sub esp, 0xc; the three saved */
    MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
    g_ebp = sp - 4;
    uint32_t edi = MEM32(B + 0x12920u), ebx = faces, esi = MEM32(model + 0x18), ecx = n;
    const uint32_t verts = MEM32(model);
    g_ecx = MEM32(model + 0x10);
    hle_touch(B + 0x129F4u, 4);
    MEM32(B + 0x129F4u) = verts;
    const uint32_t s = sp - 0x14;               /* the pushed count */
    uint32_t cf = 0;
    /* the last face lit: it runs the scalar way, which leaves the registers, xmm and frames as the
     * lifted code; the others go four vertices at once (face_light4) when they can. The back-face
     * test reads only the face and the matrix, which the loop does not write. */
    uint32_t last_lit = 0xFFFFFFFFu;
    {
        const int test = MEM32(B + 0x113F4u) != 0;
        const uint32_t mx = MEM32(B + 0x12C68u);
        const float thr = hle_f32(B + 0x113F8u);
        for (uint32_t i = n; i-- > 0;) {
            const uint32_t fc = faces + 0x20u * i;
            if (test) {
                float a = hle_f32(mx + 8) * hle_f32(fc + 0x10);
                const float b2 = hle_f32(mx + 0x18) * hle_f32(fc + 0x14), c2 = hle_f32(mx + 0x28) * hle_f32(fc + 0x18);
                a = a + b2;
                a = a + c2;
                if (a > thr)                    /* ja: culled */
                    continue;
            }
            last_lit = i;
            break;
        }
    }
    const int de30 = fn == B + 0xDE30u;
    for (;;) {
        MEM32(s) = ecx;
        g_eax = MEM32(B + 0x113F4u);
        int culled = 0;
        if (g_eax) {
            const uint32_t mx = MEM32(B + 0x12C68u);
            g_eax = mx;
            xmm_t a = ss(hle_f32(mx + 8) * hle_f32(ebx + 0x10));
            const xmm_t b = ss(hle_f32(mx + 0x18) * hle_f32(ebx + 0x14));
            const xmm_t c = ss(hle_f32(mx + 0x28) * hle_f32(ebx + 0x18));
            a.f32[0] = a.f32[0] + b.f32[0];
            a.f32[0] = a.f32[0] + c.f32[0];
            g_xmm[0] = a, g_xmm[1] = b, g_xmm[2] = c;
            comi(a.f32[0], hle_f32(B + 0x113F8u));
            culled = g_flag_a == 0;             /* ja */
        }
        int fast = 0;
        if (!culled && (ebx - faces) >> 5 != last_lit) {
            const uint32_t q = (MEM32(ebx + 0x1c) << 6) + pblk, m = MEM32(q + 0x3c);
            if (m == B + 0xC960u || m == B + 0xC5F0u) {
                hle_touch(B + 0x129ACu, 4), hle_touch(B + 0x129E4u, 4);
                MEM32(B + 0x129ACu) = q;
                MEM32(B + 0x129E4u) = ebx;
                const uint32_t vv[4] = {(MEM32(ebx) << 5) + verts, (MEM32(ebx + 4) << 5) + verts,
                                        (MEM32(ebx + 8) << 5) + verts, (MEM32(ebx + 0xc) << 5) + verts};
                uint32_t col[4], spec[4];
                if (face_light4(vv, m, de30, ebx, col, spec)) {
                    fast = 1;
                    hle_touch(edi, 0x80);
                    for (int j = 0; j < 4; j++) {
                        const uint32_t o = edi + 0x20u * (uint32_t)j;
                        memcpy((void *)ADDR(o), (const void *)ADDR(vv[j]), 16);
                        memcpy((void *)ADDR(o + 0x18), (const void *)ADDR(esi + 8u * (uint32_t)j), 8);
                        MEM32(o + 0x10) = col[j], MEM32(o + 0x14) = spec[j];
                    }
                    edi += 0x80;
                    const uint32_t nv = MEM32(B + 0x12918u) + 4, ni = MEM32(B + 0x12914u) + 6;
                    hle_touch(B + 0x12914u, 8);
                    MEM32(B + 0x12918u) = nv, MEM32(B + 0x12914u) = ni;
                    g_eax = nv, g_ecx = ni;
                }
            }
        }
        if (!culled && !fast) {
            hle_touch(B + 0x129ACu, 4), hle_touch(B + 0x129E4u, 4);
            MEM32(B + 0x129ACu) = (MEM32(ebx + 0x1c) << 6) + pblk;
            MEM32(B + 0x129E4u) = ebx;
            g_ebx = ebx, g_esi = esi;
            for (int h = 0; h < 2; h++) {       /* the two pairs */
                const uint32_t va = (MEM32(ebx + 8u * (uint32_t)h) << 5) + verts;
                const uint32_t vc = (MEM32(ebx + 8u * (uint32_t)h + 4) << 5) + verts;
                const uint32_t out1 = edi + 0x20;
                g_xmm[0] = ld4(va);
                memcpy(&g_xmm[1], (const void *)ADDR(esi + 0x10u * (uint32_t)h), 8);       /* movlps */
                g_xmm[2] = ld4(vc);
                memcpy(&g_xmm[3], (const void *)ADDR(esi + 0x10u * (uint32_t)h + 8), 8);
                hle_touch(edi, 64);
                memcpy((void *)ADDR(edi), &g_xmm[0], 16);
                memcpy((void *)ADDR(edi + 0x18), &g_xmm[1], 8);
                memcpy((void *)ADDR(out1), &g_xmm[2], 16);
                memcpy((void *)ADDR(out1 + 0x18), &g_xmm[3], 8);
                g_eax = va, g_ecx = vc, g_edx = out1, g_edi = edi;
                MEM32(s - 4) = out1, MEM32(s - 8) = vc, MEM32(s - 0xc) = edi, MEM32(s - 0x10) = va;
                MEM32(s - 0x14) = RECOMP_RETADDR;
                vertex_at(s - 0x14);            /* (va, edi) */
                MEM32(s - 0xc) = RECOMP_RETADDR;
                vertex_at(s - 0xc);             /* add esp, 8: (vc, out1) */
                edi += 0x40;
            }
            g_edi = edi;
            const uint32_t nv = MEM32(B + 0x12918u) + 4, ni = MEM32(B + 0x12914u) + 6;
            hle_touch(B + 0x12914u, 8);
            MEM32(B + 0x12918u) = nv, MEM32(B + 0x12914u) = ni;
            g_eax = nv, g_ecx = ni;
        }
        cf = (uint32_t)(esi + 0x20 < esi);
        ebx += 0x20, esi += 0x20;
        if (!--ecx)
            break;
    }
    g_ecx = 0;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
    g_ebx = ebx0, g_esi = esi0, g_edi = edi0, g_ebp = ebp0;
    g_esp = sp + 4;
    return 1;
}
