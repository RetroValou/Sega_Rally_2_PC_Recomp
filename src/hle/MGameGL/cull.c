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
/* `e30_force` (hal_option, 0 by default; a diagnostic, fast builds only, never in check builds):
 * every sphere test answers 1, « visible », whatever the sphere (analysis/exe/visibility_logic.md:
 * does the game's state depend on the verdicts? its traces say). The batches decline so that
 * each test goes through hle_e30. */
static int e30_forced(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static int v = -1;
    if (v < 0)
        v = hal_option("e30_force", 0) != 0;
    return v;
#else
    return 0;
#endif
}

static int e30_verdict(uint32_t p, float far, int *reached)
{
    if (e30_forced())
        return -1;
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
#else
#include "neon_emu.h"                           /* the same lanes in plain C: the PC's traces test this path */
#endif

/* what a batch reads once: the matrix, the near distance, the side planes'
 * origin and their slopes (a for the radius, b for z), the far distance */
typedef struct {
    float M[16];
    float nearz, k0, far;
    float ax1, bx1, ax0, bx0, ay1, by1, ay0, by0;
} e30_consts;

/* one entry's verdict (0, 1, 2) from its centre and radius; *reached: it got
 * to the side planes. The same float operations in the same order as
 * e30_verdict. */
static inline int e30_one(const e30_consts *K, float px, float py, float pz, float r, int *reached)
{
    float v[3];
    for (int k = 0; k < 3; k++) {               /* lane 3 (w) is not read by the verdict */
        float a = (float)(px * K->M[k]);
        float b = (float)(py * K->M[4 + k]);
        float d = (float)(pz * K->M[8 + k]);
        a = (float)(a + K->M[12 + k]);
        b = (float)(b + d);
        v[k] = (float)(a + b);
    }
    *reached = 0;
    if (v[2] - r >= K->far || !(v[2] + r > K->nearz))
        return 0;
    *reached = 1;
    const float x = v[0], y = v[1], z = v[2];
    int in = x > K->k0 ? !(x - r * K->ax1 >= z * K->bx1) : (x + r * K->ax0 > z * K->bx0);
    if (in)
        in = y >= K->k0 ? !(y - r * K->ay1 >= z * K->by1) : (y + r * K->ay0 > z * K->by0);
    if (!in)
        return 0;
    const float zn = z - r;
    return (zn < K->nearz || zn != zn) ? 2 : 1;
}

/* Four entries' verdicts at a time (NEON on the Vita). NEON flushes denormal
 * inputs and results to zero, in its compares too, where the scalar VFP keeps
 * them; so a lane is taken only where no denormal can arise: the matrix's
 * factors zero or at least 2^-51 in magnitude (its translation 2^-103), the
 * centre's coordinates likewise (then every product is at least 2^-102 and
 * every sum zero or at least 2^-126), the transformed centre and the radius
 * zero or at least 2^-51, the planes' slopes and the three distances too
 * (then each product with them is at least 2^-102, each difference of such
 * values a multiple of 2^-125: zero or normal). Infinities and NaNs give the
 * same compares either way (IEEE in both; a NaN compares false whatever its
 * bits). Any other lane, and the list's tail, through e30_one. Each lane: the
 * same multiplies, adds and compares, in the same order, each rounded to
 * float. */
static int e30_neon_consts_ok(const e30_consts *K)
{
    for (int k = 0; k < 15; k++) {
        if (k == 3 || k == 7 || k == 11)
            continue;                           /* column 3: not used */
        const float a = K->M[k] < 0 ? -K->M[k] : K->M[k];
        if (!(K->M[k] == 0.0f || (a >= (k >= 12 ? 0x1p-103f : 0x1p-51f) && a <= 0x1p100f)))
            return 0;
    }
    const float c[11] = { K->nearz, K->k0, K->far, K->ax1, K->bx1, K->ax0, K->bx0, K->ay1, K->by1, K->ay0, K->by0 };
    for (int k = 0; k < 11; k++) {
        const float a = c[k] < 0 ? -c[k] : c[k];
        if (!(c[k] == 0.0f || a >= 0x1p-51f))   /* NaN: no */
            return 0;
    }
    return 1;
}

/* zero, or at least lo in magnitude (an infinity too); NaN: no */
static inline uint32x4_t e30_not_tiny(float32x4_t v, float32x4_t lo)
{
    return vorrq_u32(vceqq_f32(v, vdupq_n_f32(0.0f)), vcgeq_f32(vabsq_f32(v), lo));
}

/* the entries at p0 + 0x18 j, j < 4: verdict[j] and bit j of *reach for the
 * lanes whose bit is set in the result */
static uint32_t e30_neon4(uint32_t p0, const e30_consts *K, uint32_t verdict[4], uint32_t *reach)
{
    /* each entry's first 16 bytes (x, y, z, radius), as four rows turned into four columns */
    const float32x4_t e0 = vld1q_f32((const float *)(const void *)ADDR(p0));
    const float32x4_t e1 = vld1q_f32((const float *)(const void *)ADDR(p0 + 0x18u));
    const float32x4_t e2 = vld1q_f32((const float *)(const void *)ADDR(p0 + 0x30u));
    const float32x4_t e3 = vld1q_f32((const float *)(const void *)ADDR(p0 + 0x48u));
    const float32x4x2_t t01 = vtrnq_f32(e0, e1), t23 = vtrnq_f32(e2, e3);
    const float32x4_t X = vcombine_f32(vget_low_f32(t01.val[0]), vget_low_f32(t23.val[0]));
    const float32x4_t Y = vcombine_f32(vget_low_f32(t01.val[1]), vget_low_f32(t23.val[1]));
    const float32x4_t Z = vcombine_f32(vget_high_f32(t01.val[0]), vget_high_f32(t23.val[0]));
    const float32x4_t R = vcombine_f32(vget_high_f32(t01.val[1]), vget_high_f32(t23.val[1]));
    const float32x4_t lo = vdupq_n_f32(0x1p-51f), hi = vdupq_n_f32(0x1p100f), zero = vdupq_n_f32(0.0f);
    uint32x4_t ok = vdupq_n_u32(0xFFFFFFFFu);
    const float32x4_t in[3] = { X, Y, Z };
    for (int k = 0; k < 3; k++) {
        const float32x4_t a = vabsq_f32(in[k]);
        ok = vandq_u32(ok, vorrq_u32(vceqq_f32(in[k], zero), vandq_u32(vcgeq_f32(a, lo), vcleq_f32(a, hi))));
    }
    float32x4_t V[3];
    for (int c = 0; c < 3; c++) {
        float32x4_t a = vmulq_n_f32(X, K->M[c]);
        float32x4_t b = vmulq_n_f32(Y, K->M[4 + c]);
        const float32x4_t d = vmulq_n_f32(Z, K->M[8 + c]);
        a = vaddq_f32(a, vdupq_n_f32(K->M[12 + c]));
        b = vaddq_f32(b, d);
        V[c] = vaddq_f32(a, b);
        ok = vandq_u32(ok, e30_not_tiny(V[c], lo));
    }
    ok = vandq_u32(ok, e30_not_tiny(R, lo));
    /* the near and far distances: nearest z before far, farthest z past near */
    const float32x4_t nearz = vdupq_n_f32(K->nearz), k0 = vdupq_n_f32(K->k0);
    const uint32x4_t past_far = vcgeq_f32(vsubq_f32(V[2], R), vdupq_n_f32(K->far));
    const uint32x4_t past_near = vcgtq_f32(vaddq_f32(V[2], R), nearz);
    const uint32x4_t reached = vbicq_u32(past_near, past_far);
    /* x against the plane on its side (x > k0: the first), then y (y >= k0: the first) */
    const uint32x4_t in_x1 = vmvnq_u32(vcgeq_f32(vsubq_f32(V[0], vmulq_n_f32(R, K->ax1)), vmulq_n_f32(V[2], K->bx1)));
    const uint32x4_t in_x0 = vcgtq_f32(vaddq_f32(V[0], vmulq_n_f32(R, K->ax0)), vmulq_n_f32(V[2], K->bx0));
    const uint32x4_t in_x = vbslq_u32(vcgtq_f32(V[0], k0), in_x1, in_x0);
    const uint32x4_t in_y1 = vmvnq_u32(vcgeq_f32(vsubq_f32(V[1], vmulq_n_f32(R, K->ay1)), vmulq_n_f32(V[2], K->by1)));
    const uint32x4_t in_y0 = vcgtq_f32(vaddq_f32(V[1], vmulq_n_f32(R, K->ay0)), vmulq_n_f32(V[2], K->by0));
    const uint32x4_t in_y = vbslq_u32(vcgeq_f32(V[1], k0), in_y1, in_y0);
    const uint32x4_t inside = vandq_u32(reached, vandq_u32(in_x, in_y));
    /* 2 when the nearest z is before near (or unordered), else 1 */
    const float32x4_t zn = vsubq_f32(V[2], R);
    const uint32x4_t two = vorrq_u32(vcltq_f32(zn, nearz), vmvnq_u32(vceqq_f32(zn, zn)));
    uint32_t m_ok[4], m_in[4], m_two[4], m_r[4];
    vst1q_u32(m_ok, ok), vst1q_u32(m_in, inside), vst1q_u32(m_two, two), vst1q_u32(m_r, reached);
    uint32_t lanes = 0, rch = 0;
    for (int j = 0; j < 4; j++) {
        verdict[j] = m_in[j] ? (m_two[j] ? 2u : 1u) : 0u;
        lanes |= (m_ok[j] ? 1u : 0u) << j;
        rch |= (m_r[j] ? 1u : 0u) << j;
    }
    *reach = rch;
    return lanes;
}

/* exe 0x452570's loop in one call (gfx_native.h): for the entries [0, last)
 * of the list at ents (24 bytes each) with a model (+0x14), the verdict of
 * e30_verdict and the table slot tab + 8 + 4i (the entry's +0x10, or 0); an
 * entry without a model is skipped, its slot left as it is. The matrix, the
 * four planes and the floats are read once: every other read of e30_verdict
 * is of the entry, and the table is the only memory written, so this holds
 * only when the table cannot overlap any of them (else -1, nothing written),
 * and then the entries may be taken four at a time. *count: the entries
 * tested; *reached: one of them got to the side planes. */
static int e30_batch(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count)
{
    if (e30_forced())
        return -1;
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
    e30_consts K;
    for (int k = 0; k < 16; k++)
        K.M[k] = hle_f32(m + 4u * (uint32_t)k);
    K.nearz = hle_f32(B + 0x128E0u), K.k0 = hle_f32(B + 0x12940u), K.far = far;
    K.ax1 = hle_f32(px1), K.bx1 = hle_f32(px1 + 4), K.ax0 = hle_f32(px0), K.bx0 = hle_f32(px0 + 4);
    K.ay1 = hle_f32(py1), K.by1 = hle_f32(py1 + 4), K.ay0 = hle_f32(py0), K.by0 = hle_f32(py0 + 4);
    uint32_t n = 0, i = 0;
    int got = 0;
    if (e30_neon_consts_ok(&K)) {
        for (; i + 4 <= last; i += 4) {
            const uint32_t p0 = ents + 0x18u * i;
            __builtin_prefetch((const void *)ADDR(p0 + 0x18u * 16));   /* the list is read once, in order: fetched ahead */
            __builtin_prefetch((const void *)ADDR(p0 + 0x18u * 16 + 32));
            __builtin_prefetch((const void *)ADDR(p0 + 0x18u * 16 + 64));
            uint32_t model[4];
            for (int j = 0; j < 4; j++)
                model[j] = MEM32(p0 + 0x18u * (uint32_t)j + 0x14);
            if (!(model[0] | model[1] | model[2] | model[3]))
                continue;
            uint32_t vd[4], rch;
            const uint32_t lanes = e30_neon4(p0, &K, vd, &rch);
            for (uint32_t j = 0; j < 4; j++) {
                if (!model[j])
                    continue;
                const uint32_t p = p0 + 0x18u * j;
                n++;
                int v, r;
                if (lanes >> j & 1) {
                    v = (int)vd[j], r = (int)(rch >> j & 1);
#if defined(__ARM_NEON) && defined(SR2_DIAG)
                    {                           /* the diagnostics builds: the scalar code's answer compared */
                        static uint64_t seen, differ;
                        int r2;
                        const int v2 = e30_one(&K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r2);
                        seen++;
                        if (v2 != v || r2 != r)
                            differ++;
                        if (!(seen & (seen - 1)) || ((v2 != v || r2 != r) && differ <= 8))
                            fprintf(stderr, "[hle] MGameGL verdicts on NEON: %llu, %llu differ from the scalar code\n",
                                    (unsigned long long)seen, (unsigned long long)differ);
                    }
#endif
                } else
                    v = e30_one(&K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r);
                got |= r;
                MEM32(t0 + 4u * (i + j)) = v ? MEM32(p + 0x10) : 0;
            }
        }
    }
    for (; i < last; i++) {
        const uint32_t p = ents + 0x18u * i;
        if (!MEM32(p + 0x14))
            continue;
        n++;
        int r;
        const int v = e30_one(&K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r);
        got |= r;
        MEM32(t0 + 4u * i) = v ? MEM32(p + 0x10) : 0;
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
    if (e30_forced())
        g_eax = 1, hle_flags_test(1);
    return 1;
out0:
    g_eax = 0;
    hle_flags_test(0);
    g_esp = sp + 0x10;
    if (e30_forced())
        g_eax = 1, hle_flags_test(1);
    return 1;
}
