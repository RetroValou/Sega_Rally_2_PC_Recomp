/* MGameGL/cull.c — a sphere's visibility: through the matrix (0x10003e30),
 * against the side planes (0x10003bf0), the visibility loop's batch (e30_batch,
 * NEON on the Vita).
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */


/* MGameGL:0x10003bf0 (ecx = a view-space sphere: x, y, z, radius) -> 0 outside
 * the frustum's four side planes, 1 inside, 2 inside but crossing the near
 * distance at [BASE + 0x128e0]: x against the planes at [BASE + 0x1289c] (x > 0)
 * or [+ 0x128a0], y against [+ 0x12898] (y >= 0) or [+ 0x12894], each plane two
 * floats (a slope for the radius, one for z), the origin's coordinate the float
 * at BASE + 0x12940. Plain ret; eax, ecx (2 when it gets to the near test),
 * flags and xmm0-2 as the lifted code leaves them. */
static void bf0_at(void)
{
    const uint32_t q = g_ecx;
    const float x = hle_f32(q), y = hle_f32(q + 4), z = hle_f32(q + 8), r = hle_f32(q + 0xc);
    const float k0 = hle_f32(BASE_MGameGL + 0x12940u);
    xmm_t x0 = ss(x), x1, x2;
    uint32_t pl;
    comi(x, k0);
    if (g_flag_a == 0) {                         /* ja: x > k0 */
        pl = MEM32(BASE_MGameGL + 0x1289Cu);
        x1 = ss(r * hle_f32(pl)), x2 = ss(z * hle_f32(pl + 4));
        x0.f32[0] = x - x1.f32[0];
        comi(x0.f32[0], x2.f32[0]);
        if (!(g_flag_a & 1u))                    /* jb not taken */
            goto out0;
    } else {
        pl = MEM32(BASE_MGameGL + 0x128A0u);
        x1 = ss(r * hle_f32(pl)), x2 = ss(z * hle_f32(pl + 4));
        x0.f32[0] = x + x1.f32[0];
        comi(x0.f32[0], x2.f32[0]);
        if (g_flag_a != 0)                       /* ja not taken */
            goto out0;
    }
    x0 = ss(y);
    comi(y, k0);
    if (!(g_flag_a & 1u)) {                      /* jb not taken: y >= k0 */
        pl = MEM32(BASE_MGameGL + 0x12898u);
        x1 = ss(r * hle_f32(pl)), x2 = ss(z * hle_f32(pl + 4));
        x0.f32[0] = y - x1.f32[0];
        comi(x0.f32[0], x2.f32[0]);
        if (!(g_flag_a & 1u))
            goto out0;
    } else {
        pl = MEM32(BASE_MGameGL + 0x12894u);
        x1 = ss(r * hle_f32(pl)), x2 = ss(z * hle_f32(pl + 4));
        x0.f32[0] = y + x1.f32[0];
        comi(x0.f32[0], x2.f32[0]);
        if (g_flag_a != 0)
            goto out0;
    }
    x0 = ss(z - r);
    g_ecx = 2;
    comi(x0.f32[0], hle_f32(BASE_MGameGL + 0x128E0u));
    g_eax = (g_flag_a & 1u) ? 2 : 1;             /* cmovb */
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2;
    (void)pl;
    return;
out0:
    g_eax = 0;
    hle_flags_test(0);                           /* xor eax, eax */
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2;
}

static int hle_bf0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    bf0_at();
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x10003e30 (_, sphere, far) -> 0, 1 or 2: the sphere's centre
 * (x, y, z, radius) through the matrix at [BASE + 0x10012c68] (four rows of
 * four floats, the last the translation), stored with its radius at
 * [BASE + 0x1292c]; 0 when its nearest z is at or past `far` or its farthest
 * z at or before the near distance [BASE + 0x128e0], else 0x10003bf0 on it.
 * ret 0xc. */
#ifdef SR2_HLE_DIRECT
/* 0x10003e30's verdict without its state (gfx_native.h): the same float
 * operations in the same order as hle_e30 and bf0_at; comiss as C compares
 * (`jae` taken: a >= b; `jbe`/`ja` not taken: !(a > b); `jb`: a < b or
 * unordered), NaN included */
static int e30_verdict(uint32_t p, float far, int *reached)
{
    const uint32_t o = MEM32(BASE_MGameGL + 0x1292Cu), m = MEM32(BASE_MGameGL + 0x12C68u);
    *reached = 0;
    if (!(o + 16 <= p || p + 16 <= o) || !(o + 16 <= m || m + 64 <= o))
        return -1;
    const float px = hle_f32(p), py = hle_f32(p + 4), pz = hle_f32(p + 8);
    float v[4];
    for (int k = 0; k < 4; k++) {
        const uint32_t c = 4u * (uint32_t)k;
        float a = (float)(px * hle_f32(m + c));
        float b = (float)(py * hle_f32(m + 0x10 + c));
        float d = (float)(pz * hle_f32(m + 0x20 + c));
        a = (float)(a + hle_f32(m + 0x30 + c));
        b = (float)(b + d);
        v[k] = (float)(a + b);
    }
    const float r = hle_f32(p + 0xc), nearz = hle_f32(BASE_MGameGL + 0x128E0u);
    const float x1 = v[2] - r, x0 = v[2] + r;
    if (x1 >= far || !(x0 > nearz))
        return 0;
    *reached = 1;
    const float x = v[0], y = v[1], z = v[2], k0 = hle_f32(BASE_MGameGL + 0x12940u);
    uint32_t pl;
    if (x > k0) {
        pl = MEM32(BASE_MGameGL + 0x1289Cu);
        if (x - r * hle_f32(pl) >= z * hle_f32(pl + 4))
            return 0;
    } else {
        pl = MEM32(BASE_MGameGL + 0x128A0u);
        if (!(x + r * hle_f32(pl) > z * hle_f32(pl + 4)))
            return 0;
    }
    if (y >= k0) {
        pl = MEM32(BASE_MGameGL + 0x12898u);
        if (y - r * hle_f32(pl) >= z * hle_f32(pl + 4))
            return 0;
    } else {
        pl = MEM32(BASE_MGameGL + 0x12894u);
        if (!(y + r * hle_f32(pl) > z * hle_f32(pl + 4)))
            return 0;
    }
    const float zn = z - r;
    return (zn < nearz || zn != zn) ? 2 : 1;
}

#if defined(__ARM_NEON)
#include <arm_neon.h>
/* The sphere centres through the matrix four at a time on NEON (the PS
 * Vita). NEON flushes denormal inputs and results to zero where the scalar
 * VFP keeps them, so it is used only where no denormal can arise: every
 * factor zero or at least 2^-51 in magnitude (a product then at least 2^-102,
 * whose float is a multiple of 2^-126), every translation zero or at least
 * 2^-103; every sum of such values is then zero or at least 2^-126, normal.
 * Otherwise the lane is computed by the scalar code. Infinities and NaNs go
 * to the scalar code too; the verdicts only compare the results. Each lane
 * gives the same bits as the scalar code: the same multiplies and adds, in
 * the same order, each rounded to float. */
static int e30_neon_matrix_ok(const float *M)
{
    for (int k = 0; k < 15; k++) {
        if (k == 3 || k == 7 || k == 11)
            continue;                           /* column 3: not used */
        const float a = M[k] < 0 ? -M[k] : M[k];
        if (!(M[k] == 0.0f || (a >= (k >= 12 ? 0x1p-103f : 0x1p-51f) && a <= 0x1p100f)))
            return 0;
    }
    return 1;
}

/* entries p0, p0+0x18, p0+0x30, p0+0x48: their centres through M into out;
 * bit j set when lane j may be used */
static uint32_t e30_neon4(uint32_t p0, const float *M, float out[4][3])
{
    float x[4], y[4], z[4];
    for (int j = 0; j < 4; j++) {
        const uint32_t p = p0 + 0x18u * (uint32_t)j;
        x[j] = hle_f32(p), y[j] = hle_f32(p + 4), z[j] = hle_f32(p + 8);
    }
    const float32x4_t X = vld1q_f32(x), Y = vld1q_f32(y), Z = vld1q_f32(z), zero = vdupq_n_f32(0.0f);
    const float32x4_t lo = vdupq_n_f32(0x1p-51f), hi = vdupq_n_f32(0x1p100f);
    uint32x4_t ok = vdupq_n_u32(0xFFFFFFFFu);
    const float32x4_t in[3] = { X, Y, Z };
    for (int k = 0; k < 3; k++) {
        const float32x4_t a = vabsq_f32(in[k]);
        ok = vandq_u32(ok, vorrq_u32(vceqq_f32(in[k], zero), vandq_u32(vcgeq_f32(a, lo), vcleq_f32(a, hi))));
    }
    for (int c = 0; c < 3; c++) {
        float32x4_t a = vmulq_n_f32(X, M[c]);
        float32x4_t b = vmulq_n_f32(Y, M[4 + c]);
        const float32x4_t d = vmulq_n_f32(Z, M[8 + c]);
        a = vaddq_f32(a, vdupq_n_f32(M[12 + c]));
        b = vaddq_f32(b, d);
        float r[4];
        vst1q_f32(r, vaddq_f32(a, b));
        for (int j = 0; j < 4; j++)
            out[j][c] = r[j];
    }
    uint32_t m[4];
    vst1q_u32(m, ok);
    return (m[0] ? 1u : 0) | (m[1] ? 2u : 0) | (m[2] ? 4u : 0) | (m[3] ? 8u : 0);
}
#endif

/* exe 0x452570's loop in one call (gfx_native.h): for the entries [0, last)
 * of the list at ents (24 bytes each) with a model (+0x14), the verdict of
 * e30_verdict and the table slot tab + 8 + 4i (the entry's +0x10, or 0). The
 * matrix, the four planes and the two floats are read once: every other
 * read of e30_verdict is of the entry, and the table is the only memory
 * written, so this holds only when the table cannot overlap any of them (else
 * -1, nothing written). *count: the entries tested; *reached: one of them got
 * to the side planes. The same float operations in the same order. */
static int e30_batch(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count)
{
    const uint32_t B = BASE_MGameGL, o = MEM32(B + 0x1292Cu), m = MEM32(B + 0x12C68u);
    const uint32_t t0 = tab + 8, t1 = t0 + 4u * last, e1 = ents + 0x18u * last;
    const uint32_t px1 = MEM32(B + 0x1289Cu), px0 = MEM32(B + 0x128A0u), py1 = MEM32(B + 0x12898u), py0 = MEM32(B + 0x12894u);
#define E30_APART(a, n_, b, m_) ((a) + (n_) <= (b) || (b) + (m_) <= (a))
    *reached = 0, *count = 0;
    if (!last)
        return 0;
    if (!E30_APART(t0, 4u * last, m, 64) || !E30_APART(t0, 4u * last, B + 0x12890u, 0x120u) ||   /* the globals read */
        !E30_APART(t0, 4u * last, B + 0x12C68u, 4) || !E30_APART(t0, 4u * last, px1, 8) ||
        !E30_APART(t0, 4u * last, px0, 8) || !E30_APART(t0, 4u * last, py1, 8) || !E30_APART(t0, 4u * last, py0, 8) ||
        !E30_APART(t0, 4u * last, ents, 0x18u * last) || !E30_APART(o, 16, ents, 0x18u * last) || !E30_APART(o, 16, m, 64) ||
        t1 < t0 || e1 < ents)
        return -1;
#undef E30_APART
    float M[16];
    for (int k = 0; k < 16; k++)
        M[k] = hle_f32(m + 4u * (uint32_t)k);
    const float nearz = hle_f32(B + 0x128E0u), k0 = hle_f32(B + 0x12940u);
    const float ax1 = hle_f32(px1), bx1 = hle_f32(px1 + 4), ax0 = hle_f32(px0), bx0 = hle_f32(px0 + 4);
    const float ay1 = hle_f32(py1), by1 = hle_f32(py1 + 4), ay0 = hle_f32(py0), by0 = hle_f32(py0 + 4);
    uint32_t n = 0;
    int got = 0;
#if defined(__ARM_NEON)
    const int mat_ok = e30_neon_matrix_ok(M);
    float nv[4][3];
    uint32_t nok = 0, blk = 0xFFFFFFFFu;
#endif
    for (uint32_t i = 0; i < last; i++) {
        const uint32_t p = ents + 0x18u * i;
        if (!MEM32(p + 0x14))
            continue;
        n++;
        float v[3];
#if defined(__ARM_NEON)
        int from_neon = 0;
        if (mat_ok && (i & ~3u) + 3 < last) {
            if (blk != (i & ~3u)) {
                blk = i & ~3u;
                nok = e30_neon4(ents + 0x18u * blk, M, nv);
            }
            if (nok >> (i & 3) & 1) {
                v[0] = nv[i & 3][0], v[1] = nv[i & 3][1], v[2] = nv[i & 3][2];
                from_neon = 1;
            }
        }
        if (!from_neon)
#endif
        {
            const float px = hle_f32(p), py = hle_f32(p + 4), pz = hle_f32(p + 8);
            for (int k = 0; k < 3; k++) {               /* lane 3 (w) is not read by the verdict */
                float a = (float)(px * M[k]);
                float b = (float)(py * M[4 + k]);
                float d = (float)(pz * M[8 + k]);
                a = (float)(a + M[12 + k]);
                b = (float)(b + d);
                v[k] = (float)(a + b);
            }
        }
#if defined(__ARM_NEON) && defined(SR2_DIAG)
        if (from_neon) {                                /* the diagnostics builds: the scalar code's bits compared */
            static uint64_t seen, differ;
            const float px = hle_f32(p), py = hle_f32(p + 4), pz = hle_f32(p + 8);
            int same = 1;
            for (int k = 0; k < 3; k++) {
                float a = (float)(px * M[k]);
                float b = (float)(py * M[4 + k]);
                float d = (float)(pz * M[8 + k]);
                a = (float)(a + M[12 + k]);
                b = (float)(b + d);
                const float w = (float)(a + b);
                same &= !memcmp(&w, &v[k], 4);
            }
            seen++;
            if (!same)
                differ++;
            if (!(seen & (seen - 1)) || (!same && differ <= 8))
                fprintf(stderr, "[hle] MGameGL verdicts on NEON: %llu centres, %llu differ from the scalar code\n",
                        (unsigned long long)seen, (unsigned long long)differ);
        }
#endif
        const float r = hle_f32(p + 0xc);
        int verdict = 0;
        if (!(v[2] - r >= far) && v[2] + r > nearz) {
            got = 1;
            const float x = v[0], y = v[1], z = v[2];
            int in = x > k0 ? !(x - r * ax1 >= z * bx1) : (x + r * ax0 > z * bx0);
            if (in)
                in = y >= k0 ? !(y - r * ay1 >= z * by1) : (y + r * ay0 > z * by0);
            if (in) {
                const float zn = z - r;
                verdict = (zn < nearz || zn != zn) ? 2 : 1;
            }
        }
        MEM32(t0 + 4u * i) = verdict ? MEM32(p + 0x10) : 0;
    }
    *reached = got, *count = n;
    return 0;
}
#endif

static int gl_method_at(uint32_t va, uint32_t sp);   /* device.c */
static int hle_e30(void)
{
    const uint32_t sp = g_esp;
#ifdef SR2_HLE_DIRECT
    sr2_hle_e30_lifted = sub_10003E30, sr2_hle_e30_native = hle_e30;   /* for exe 0x452af0, 0x452570 (gfx_native.h) */
    sr2_hle_e30_verdict = e30_verdict, sr2_hle_e30_batch = e30_batch;
    sr2_hle_gl_method_at = gl_method_at;        /* the device's small methods, for exe 0x454cf0 (device.c) */
#endif
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t o = MEM32(BASE_MGameGL + 0x1292Cu), p = MEM32(sp + 8), m = MEM32(BASE_MGameGL + 0x12C68u);
    const float px = hle_f32(p), py = hle_f32(p + 4), pz = hle_f32(p + 8);
    xmm_t v, x1, x2;
    for (int k = 0; k < 4; k++) {
        const uint32_t c = 4u * (uint32_t)k;
        float a = (float)(px * hle_f32(m + c));
        float b = (float)(py * hle_f32(m + 0x10 + c));
        float d = (float)(pz * hle_f32(m + 0x20 + c));
        a = (float)(a + hle_f32(m + 0x30 + c));
        b = (float)(b + d);
        v.f32[k] = (float)(a + b);
        x2.f32[k] = d;
    }
    hle_touch(o, 16);
    memcpy((void *)ADDR(o), &v, 16);             /* movaps [ecx], xmm0 */
    const uint32_t rb = MEM32(p + 0xc);
    const float r = hle_f32(p + 0xc);
    x1 = ss(v.f32[2] - r);
    const xmm_t x0 = ss(v.f32[2] + r);
    g_ecx = o, g_edx = p;
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2;
    comi(x1.f32[0], hle_f32(sp + 0xc));
    if (!(g_flag_a & 1u))                        /* jae: at or past far */
        goto out0;
    comi(x0.f32[0], hle_f32(BASE_MGameGL + 0x128E0u));
    if (g_flag_a != 0)                           /* jbe */
        goto out0;
    MEM32(o + 0xc) = rb;
    MEM32(sp - 4) = RECOMP_RETADDR;              /* call 0x10003bf0 */
    bf0_at();
    g_esp = sp + 0x10;
    return 1;
out0:
    g_eax = 0;
    hle_flags_test(0);
    g_esp = sp + 0x10;
    return 1;
}
