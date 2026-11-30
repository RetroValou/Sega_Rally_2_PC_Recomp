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

/* `draw_far` (an enhancement, rules.md « Enhancements are off by default »; fast builds only,
 * never in check builds): every caller's far distance of the sphere test 0x10003e30 times
 * draw_far / 100 (100 by default: the game's own distances, bit for bit, the factor not
 * applied). The one place every 0x10003e30 call goes through in fast builds: the scene list
 * (75), the objects (0x45e2f0: 10 000), the others (docs/game/hle/MGameGL/cull.md « Far
 * distances »). The strip's test +0xf8 (0x10003da0), which the logic sees, is not changed.
 * Objects past the fog's end stay fog-coloured: drawing farther also asks for the fog. */
static float e30_far(float far)
{
#ifndef SR2_GAME_HLE_CHECK
    static int pct = -1;
    if (pct < 0) {
        pct = hal_option("draw_far", SR2_ENH(100, SR2_ENH_DIST));
        if (pct <= 0)
            pct = 100;
        if (pct != 100)
            fprintf(stderr, "[hle] MGameGL: the sphere tests' far distances at %d %% at most (draw_far)\n", pct);
    }
    if (pct != 100)
        return (float)(far * d3d_far_factor());  /* draw_far's (src/dx6/d3d.c) */
#endif
    return far;
}

static int e30_verdict(uint32_t p, float far, int *reached)
{
    if (e30_forced())
        return -1;
    far = e30_far(far);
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

/* what e30_batch and e30_defer read once (K) when the table cannot overlap
 * any of it; -1 otherwise */
static int e30_setup(uint32_t ents, uint32_t last, uint32_t tab, float far, e30_consts *Kp)
{
    far = e30_far(far);
    const uint32_t B = BASE_MGameGL, o = MEM32(B + 0x1292Cu), m = MEM32(B + 0x12C68u);
    const uint32_t t0 = tab + 8, t1 = t0 + 4u * last, e1 = ents + 0x18u * last;
    const uint32_t px1 = MEM32(B + 0x1289Cu), px0 = MEM32(B + 0x128A0u), py1 = MEM32(B + 0x12898u), py0 = MEM32(B + 0x12894u);
#define E30_APART(a, n_, b, m_) ((a) + (n_) <= (b) || (b) + (m_) <= (a))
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
    *Kp = K;
    return 0;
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
    *reached = 0, *count = 0;
    if (!last)
        return 0;
    e30_consts K;
    if (e30_setup(ents, last, tab, far, &K) < 0)
        return -1;
    const uint32_t t0 = tab + 8;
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

/* ---- The deferred verdicts (D14: fast builds only, never in check builds;
 * option vis_defer, on by default there). The scene list's verdicts serve the
 * drawing only (analysis/exe/visibility_logic.md), so they may come from core 2
 * a frame early. At frame N core 0 snapshots the list's spheres and K (the
 * matrix, planes, distances) and posts the job; core 2 tests each sphere with
 * its radius grown by g = a + b |v| + e (v its centre in frame N's view space,
 * e the rounding's bound). At frame N+1 core 0 takes those verdicts when
 * every sphere the exact test keeps is in its grown sphere: frame N+1's view
 * of a point is v' = v A + c (A = R^-1 R', c = t' - t A, R and t frame N's
 * rotation and translation, R' and t' frame N+1's), so |v' - v| <= |A - I|_F |v|
 * + |c|, within g when |A - I|_F <= b and |c| <= a; the planes and distances
 * must be the same and the planes' radius slopes positive (the test grows with
 * the radius). An entry whose sphere or model changed since the snapshot is
 * tested exactly. Else (no job finished, the camera moved more, the list
 * replaced) e30_batch does it. The growth a, b: twice the last frame's
 * motion, at least a floor. vis_defer_verify computes the exact verdicts too:
 * « miss » counts what the exact test keeps and the deferred drops (must stay
 * 0), « extra » the opposite (quads handed to 0x46d240 for nothing). */
#if !defined(SR2_GAME_HLE_CHECK)
typedef struct {
    uint32_t w[4];                              /* x, y, z, radius as the guest holds them */
    uint32_t has;                               /* a model (+0x14 nonzero) */
} vd_ent;

static struct {
    e30_consts K;                               /* frame N's */
    float a, b;                                 /* the growth */
    uint32_t n, ents;                           /* the snapshot: entries [0, n) of the list at ents */
    vd_ent *e;
    uint8_t *vis;                               /* out: verdict nonzero */
    uint32_t *vis_model;                        /* each entry's model and its x's bits at the snapshot (vis_trust: the same
                                                   object, not moved; two words an entry) */
    int reached;                                /* out */
    int done;                                   /* 1: vis is the snapshot's (release by core 2) */
} vd;
static uint32_t vd_cap;
static int vd_have;                             /* a job posted for the current snapshot */
static float vd_prevM[16];
static int vd_prev;
static uint64_t vd_frames, vd_used, vd_late, vd_moved, vd_other, vd_list, vd_view, vd_none, vd_changed, vd_miss, vd_extra, vd_vis;
static uint64_t vdx_frames, vdx_cut, vdx_new, vdx_marked;   /* vis_direct's, below */
static int vdx_on(void);

static int vd_on(void)
{
    static int v = -1;
    if (v < 0) {
        v = hal_option("vis_defer", 1) != 0;
        if (v)
            fprintf(stderr, "[hle] MGameGL: the scene list's verdicts made a frame early on the auxiliary worker (vis_defer)\n");
    }
    return v;
}

/* vis_trust (2026-11-28, owner: « pourquoi pas faire confiance ? c'est juste un test de visible »; fast
 * builds, 1 by default): the deferred verdict taken as it is for an entry still holding the same model,
 * and the same x (two words an entry kept apart: the entries that move with a car, its ground marks,
 * are tested again; trusting them changed ~1 % of a shot's pixels, 4 shots of 32, 2026-11-28), its
 * sphere not compared whole with the snapshot. One pass: the entry read, the verdict written, the
 * snapshot copied for the next job. */
static int vd_trust(void)
{
    static int v = -1;
    if (v < 0) {
        v = hal_option("vis_trust", 1) != 0;
        if (v)
            fprintf(stderr, "[hle] MGameGL: the scene list's deferred verdicts trusted for the same model (vis_trust)\n");
    }
    return v;
}

static int vd_verify(void)
{
    static int v = -1;
    if (v < 0)
        v = hal_option("vis_defer_verify", 0) != 0;
    return v;
}

static inline float vd_abs(float x)
{
    return x < 0 ? -x : x;
}

/* core 2: every entry of the snapshot tested with its grown radius */
static void vd_run(void *unused)
{
    (void)unused;
    const e30_consts *K = &vd.K;
    float mabs = 0, tabs = 0, slope = 0;
    for (int k = 0; k < 12; k++)
        if ((k & 3) != 3 && vd_abs(K->M[k]) > mabs)
            mabs = vd_abs(K->M[k]);
    for (int k = 12; k < 15; k++)
        if (vd_abs(K->M[k]) > tabs)
            tabs = vd_abs(K->M[k]);
    const float sl[8] = { K->ax1, K->bx1, K->ax0, K->bx0, K->ay1, K->by1, K->ay0, K->by0 };
    for (int k = 0; k < 8; k++)
        if (vd_abs(sl[k]) > slope)
            slope = vd_abs(sl[k]);
    int got = 0;
    for (uint32_t i = 0; i < vd.n; i++) {
        const vd_ent *e = &vd.e[i];
        if (!e->has) {
            vd.vis[i] = 0;
            continue;
        }
        float c[4];
        memcpy(c, e->w, 16);
        float v[3];
        for (int k = 0; k < 3; k++)
            v[k] = c[0] * K->M[k] + c[1] * K->M[4 + k] + c[2] * K->M[8 + k] + K->M[12 + k];
        const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        /* the rounding of both frames' transforms and tests: a few float ulps of each term */
        const float eps = 1e-5f * ((vd_abs(c[0]) + vd_abs(c[1]) + vd_abs(c[2])) * mabs + tabs + (len + vd_abs(c[3])) * (1.0f + slope));
        const float g = vd.a + vd.b * len + eps;
        int r;
        const int verdict = e30_one(K, c[0], c[1], c[2], c[3] + g, &r);
        vd.vis[i] = verdict != 0 || c[3] != c[3];  /* a NaN radius: kept, the exact test decides nothing here */
        got |= r;
    }
    vd.reached = got;
    __atomic_store_n(&vd.done, 1, __ATOMIC_RELEASE);
}

/* 3x3 inverse of the rows R (M[0..2], M[4..6], M[8..10]); 0 when singular */
static int vd_inv3(const float *M, double inv[9])
{
    const double a = M[0], b = M[1], c = M[2], d = M[4], e = M[5], f = M[6], g = M[8], h = M[9], i = M[10];
    const double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    const double det = a * A + b * B + c * C;
    if (!(det > 1e-12 || det < -1e-12))
        return 0;
    inv[0] = A / det, inv[1] = -(b * i - c * h) / det, inv[2] = (b * f - c * e) / det;
    inv[3] = B / det, inv[4] = (a * i - c * g) / det, inv[5] = -(a * f - c * d) / det;
    inv[6] = C / det, inv[7] = -(a * h - b * g) / det, inv[8] = (a * e - b * d) / det;
    return 1;
}

/* the motion from M0 to M1 (row vectors: v = p R + t): |A - I|_F and |c| */
static int vd_motion(const float *M0, const float *M1, float *bn, float *cn)
{
    double inv[9];
    if (!vd_inv3(M0, inv))
        return 0;
    double A[9], s = 0;
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) {
            double x = 0;
            for (int j = 0; j < 3; j++)
                x += inv[3 * r + j] * M1[4 * j + k];
            A[3 * r + k] = x;
            const double d = x - (r == k);
            s += d * d;
        }
    double cs = 0;
    for (int k = 0; k < 3; k++) {
        double x = M1[12 + k];
        for (int j = 0; j < 3; j++)
            x -= M0[12 + j] * A[3 * j + k];
        cs += x * x;
    }
    *bn = (float)sqrt(s), *cn = (float)sqrt(cs);
    return *bn == *bn && *cn == *cn;
}

static int vd_same_view(const e30_consts *a, const e30_consts *b)
{
    return a->nearz == b->nearz && a->k0 == b->k0 && a->far == b->far && a->ax1 == b->ax1 && a->bx1 == b->bx1 &&
           a->ax0 == b->ax0 && a->bx0 == b->bx0 && a->ay1 == b->ay1 && a->by1 == b->by1 && a->ay0 == b->ay0 &&
           a->by0 == b->by0;
}

static void vd_report(void)
{
    if (vd_frames & (vd_frames - 1))
        return;
    fprintf(stderr, "[hle] vis_defer: %llu frames, %llu deferred; not: %llu late, %llu moved too much, %llu no job, "
            "%llu other planes, %llu other; %llu frames with another list, %llu entries changed",
            (unsigned long long)vd_frames, (unsigned long long)vd_used, (unsigned long long)vd_late,
            (unsigned long long)vd_moved, (unsigned long long)vd_none, (unsigned long long)vd_view,
            (unsigned long long)vd_other, (unsigned long long)vd_list, (unsigned long long)vd_changed);
    if (vdx_on())
        fprintf(stderr, "; vis_direct: %llu frames, %llu cuts, %llu entries tested as new, %llu as rewritten",
                (unsigned long long)vdx_frames, (unsigned long long)vdx_cut, (unsigned long long)vdx_new,
                (unsigned long long)vdx_marked);
    if (vd_verify())
        fprintf(stderr, "; verify: %llu kept by the exact test, %llu missed, %llu extra",
                (unsigned long long)vd_vis, (unsigned long long)vd_miss, (unsigned long long)vd_extra);
    fprintf(stderr, "\n");
}

/* vis_direct (2026-12-01, TODO item 0; fast builds, 1 by default; owner 2026-11-30: « faire confiance au
 * verdict du core 2 sans faire de vérif hormis en changement brutal de caméra »). The list is the cars' wheel
 * marks (2 000 entries on champ10_1, each a quad with its own vertices); measured on the PC over champ10_1
 * (traces/vd_champ, 16 384 frames): replaced 3 times (its address, or shorter), grown at its end in 2 028
 * frames, never another model at an index, and its entries rewritten in place by exe 0x4527c0 alone (gdb
 * watch, traces/vd_gdb) when a car lays a new mark over an old one. So: core 2 reads the list where the game
 * keeps it (no snapshot copied by core 0) and hands back the table's words (the model when visible, else 0);
 * core 0 copies them in one block, tests exactly the entries appended since the job and those 0x4527c0
 * rewrote (its notice, exe/visibility.c: the marks), and checks the list once a frame: the same address, not
 * shorter, every entry with a model when core 2 read it, four of its models sampled. An entry rewritten
 * while core 2 reads it is among the marks. Picture only (analysis/exe/visibility_logic.md). */
static struct {
    uint32_t cap;
    uint32_t *out;                              /* out: the table's words, [0, n) */
    uint32_t cnt;                               /* out: entries with a model in [0, n) */
    uint32_t smp[4];                            /* out: the models at the sampled indices */
    int all_has;                                /* out: every entry of [0, n) had a model */
} vdx;

static int vdx_on(void)
{
    static int v = -1;
    if (v < 0) {
        v = hal_option("vis_direct", 1) != 0;
        if (v)
            fprintf(stderr, "[hle] MGameGL: core 2 reads the scene list and its verdicts are copied as they are (vis_direct)\n");
    }
    return v;
}

static inline uint32_t vdx_si(uint32_t n, int k)
{
    return k == 0 ? 0 : k == 3 ? n - 1 : (uint32_t)((uint64_t)n * (uint32_t)k / 3u);
}

/* core 2: the list read where the game keeps it, each entry tested with its grown radius */
static void vdx_run(void *unused)
{
    (void)unused;
    const e30_consts *K = &vd.K;
    float mabs = 0, tabs = 0, slope = 0;
    for (int k = 0; k < 12; k++)
        if ((k & 3) != 3 && vd_abs(K->M[k]) > mabs)
            mabs = vd_abs(K->M[k]);
    for (int k = 12; k < 15; k++)
        if (vd_abs(K->M[k]) > tabs)
            tabs = vd_abs(K->M[k]);
    const float sl[8] = { K->ax1, K->bx1, K->ax0, K->bx0, K->ay1, K->by1, K->ay0, K->by0 };
    for (int k = 0; k < 8; k++)
        if (vd_abs(sl[k]) > slope)
            slope = vd_abs(sl[k]);
    const uint32_t n = vd.n, ents = vd.ents;
    int got = 0, all = 1;
    uint32_t cnt = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t p = ents + 0x18u * i;
        if (i + 16 < n) {
            __builtin_prefetch((const void *)ADDR(p + 0x18u * 16));
            __builtin_prefetch((const void *)ADDR(p + 0x18u * 16 + 20));
        }
        uint32_t w[6];
        memcpy(w, (const void *)ADDR(p), sizeof w);  /* torn by 0x4527c0 at worst: that entry is among the marks */
        if (!w[5]) {
            all = 0;
            vdx.out[i] = 0;
            continue;
        }
        cnt++;
        float c[4];
        memcpy(c, w, 16);
        float v[3];
        for (int k = 0; k < 3; k++)
            v[k] = c[0] * K->M[k] + c[1] * K->M[4 + k] + c[2] * K->M[8 + k] + K->M[12 + k];
        const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        const float eps = 1e-5f * ((vd_abs(c[0]) + vd_abs(c[1]) + vd_abs(c[2])) * mabs + tabs + (len + vd_abs(c[3])) * (1.0f + slope));
        const float g = vd.a + vd.b * len + eps;
        int r;
        const int vis = e30_one(K, c[0], c[1], c[2], c[3] + g, &r) != 0 || c[3] != c[3];
        got |= r;
        vdx.out[i] = vis ? w[4] : 0;
    }
    for (int k = 0; k < 4; k++)
        vdx.smp[k] = n ? MEM32(ents + 0x18u * vdx_si(n, k) + 0x10) : 0;
    vdx.cnt = cnt, vdx.all_has = all;
    vd.reached = got;
    __atomic_store_n(&vd.done, 1, __ATOMIC_RELEASE);
}

static int vdx_grow(uint32_t last)
{
    if (last <= vdx.cap)
        return 0;
    const uint32_t cap = last + last / 2 + 64;
    uint32_t *o = realloc(vdx.out, cap * sizeof *o);
    if (!o)
        return -1;
    vdx.out = o, vdx.cap = cap;
    return 0;
}

/* core 0, the job of the frame before done (vd.done) and the camera's motion within its growth (use) */
static int vdx_take(const e30_consts *K, uint32_t ents, uint32_t last, uint32_t t0, int use, const sr2_vis_marks *mk,
                    uint32_t *np, int *gotp)
{
    vdx_frames++;
    if (!use)
        return -1;
    const uint32_t m = vd.n;
    int cut = vd.ents != ents || last < m || !vdx.all_has || mk->n > SR2_VIS_MARKS;
    for (int k = 0; k < 4 && !cut && m; k++)
        cut = MEM32(ents + 0x18u * vdx_si(m, k) + 0x10) != vdx.smp[k];
    if (cut) {
        vdx_cut++;
        return -1;
    }
    memcpy((void *)ADDR(t0), vdx.out, 4u * m);
    uint32_t n = vdx.cnt;
    int got = vd.reached;
    for (uint32_t j = 0; j < mk->n; j++) {     /* rewritten by 0x4527c0 since the job: tested now */
        const uint32_t d = mk->a[j] - ents, i = d / 0x18u;
        if (d % 0x18u || i >= m)
            continue;                           /* not an entry of [0, m): an appended one is tested below */
        int dup = 0;
        for (uint32_t k = 0; k < j && !dup; k++)
            dup = mk->a[k] == mk->a[j];
        if (dup)
            continue;
        const uint32_t p = mk->a[j];
        n--;                                    /* core 2 counted it (all_has) */
        vdx_marked++;
        if (!MEM32(p + 0x14)) {
            MEM32(t0 + 4u * i) = vdx.out[i];    /* the lifted loop leaves an entry without a model as it was */
            continue;
        }
        n++;
        int r;
        const int v = e30_one(K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r) != 0;
        got |= r;
        MEM32(t0 + 4u * i) = v ? MEM32(p + 0x10) : 0;
    }
    if (vd_verify())                            /* the PC's proof: the exact verdict of every entry */
        for (uint32_t i = 0; i < m; i++) {
            const uint32_t p = ents + 0x18u * i;
            if (!MEM32(p + 0x14))
                continue;
            int r;
            const int x = e30_one(K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r) != 0;
            const uint32_t t = MEM32(t0 + 4u * i);
            const int v = t != 0;
            vd_vis += x, vd_miss += x && !v, vd_extra += v && !x;
            static int told;
            if ((t && t != MEM32(p + 0x10)) || (x && !v))
                if (told++ < 16)
                    fprintf(stderr, "[hle] vis_direct: entry %u of %u %s\n", i, m, x && !v ? "missed" : "holds another model");
        }
    for (uint32_t i = m; i < last; i++) {      /* appended since the job: tested now */
        const uint32_t p = ents + 0x18u * i;
        if (!MEM32(p + 0x14))
            continue;
        n++, vdx_new++;
        int r;
        const int v = e30_one(K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r) != 0;
        got |= r;
        MEM32(t0 + 4u * i) = v ? MEM32(p + 0x10) : 0;
    }
    *np = n, *gotp = got;
    return 0;
}

static int e30_defer(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count,
                     sr2_vis_marks *marks)
{
    if (!vd_on() || e30_forced() || !last)
        return -1;
    vd_frames++;
    vd_report();
    e30_consts K;
    if (e30_setup(ents, last, tab, far, &K) < 0) {
        vd_other++;
        return -1;
    }
    /* the last frame's motion, for the growth of the next job */
    float bn = 0, cn = 0;
    const int moved_ok = vd_prev && vd_motion(vd_prevM, K.M, &bn, &cn);
    memcpy(vd_prevM, K.M, sizeof vd_prevM);
    vd_prev = 1;
    if (vd_have && !__atomic_load_n(&vd.done, __ATOMIC_ACQUIRE)) {
        vd_late++;                              /* core 2 still on it: its snapshot cannot be touched */
        return -1;
    }
    const uint32_t t0 = tab + 8;
    int use = 0;
    if (vd_have && vd_same_view(&vd.K, &K)) {
        float b = 0, c = 0;
        if (vd_motion(vd.K.M, K.M, &b, &c) && b <= vd.b && c <= vd.a)
            use = 1;
        else
            vd_moved++;
    } else if (!vd_have)
        vd_none++;
    else
        vd_view++;
    if (vd_have && (vd.n != last || vd.ents != ents))
        vd_list++;                              /* vis_direct=0: used all the same, each entry compared with the snapshot */
    if (vdx_on()) {
        uint32_t n = 0;
        int got = 0;
        const int took = vdx_take(&K, ents, last, t0, use, marks, &n, &got) == 0;
        if (vdx_grow(last) < 0) {
            vd_have = 0;
            return took ? (vd_used++, *reached = got, *count = n, 0) : -1;
        }
        const float bmin = 1e-4f, amin = 1e-3f * (far > 0 ? far : 1.0f);
        vd.K = K, vd.n = last, vd.ents = ents;
        vd.b = moved_ok ? (2.0f * bn > bmin ? 2.0f * bn : bmin) : bmin;
        vd.a = moved_ok ? (2.0f * cn > amin ? 2.0f * cn : amin) : amin;
        __atomic_store_n(&vd.done, 0, __ATOMIC_RELAXED);
        marks->n = 0;                           /* what 0x4527c0 writes from now on is after core 2's read may begin */
        vd_have = hal_aux_post(vdx_run, NULL) == 0;
        if (!took)
            return -1;
        vd_used++;
        *reached = got, *count = n;
        return 0;
    }
    if (last > vd_cap) {
        const uint32_t cap = last + last / 2 + 64;
        vd_ent *e = realloc(vd.e, cap * sizeof *e);
        uint8_t *v = realloc(vd.vis, cap);
        uint32_t *vm = realloc(vd.vis_model, 2 * cap * sizeof *vm);
        if (e)
            vd.e = e;
        if (v)
            vd.vis = v;
        if (vm)
            vd.vis_model = vm;
        if (!e || !v || !vm) {
            vd_have = 0;
            return -1;
        }
        vd_cap = cap;                           /* realloc kept the snapshot's [0, vd.n) */
    }
    const uint32_t snap_n = vd_have ? vd.n : 0;
    const int verify = vd_verify();
    uint32_t n = 0;
    int got = use ? vd.reached : 0;
    if (use && !verify && vd_trust()) {
        for (uint32_t i = 0; i < last; i++) {
            const uint32_t p = ents + 0x18u * i;
            if (i + 16 < last) {
                __builtin_prefetch((const void *)ADDR(p + 0x18u * 16));
                __builtin_prefetch((const void *)ADDR(p + 0x18u * 16 + 20));
                __builtin_prefetch((const void *)ADDR(t0 + 4u * (i + 16)), 1);
            }
            const uint32_t model = MEM32(p + 0x10);
            const uint32_t has = MEM32(p + 0x14) != 0;
            vd_ent *e = &vd.e[i];
            const uint32_t x = MEM32(p);
            const int same = i < snap_n && e->has == has && vd.vis_model[2 * i] == model && vd.vis_model[2 * i + 1] == x;
            memcpy(e->w, (const void *)ADDR(p), 16), e->has = has;
            vd.vis_model[2 * i] = model, vd.vis_model[2 * i + 1] = x;
            if (!has)
                continue;
            n++;
            int v;
            if (same)
                v = vd.vis[i];
            else {
                int r;
                v = e30_one(&K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r) != 0;
                vd_changed++, got |= r;
            }
            MEM32(t0 + 4u * i) = v ? model : 0;
        }
        goto posted;
    }
    for (uint32_t i = 0; i < last; i++) {
        const uint32_t p = ents + 0x18u * i;
        if (i + 16 < last) {                    /* the three walks fetched ahead (2026-11-20, run78: they wait on memory) */
            __builtin_prefetch((const void *)ADDR(p + 0x18u * 16));
            __builtin_prefetch((const void *)ADDR(p + 0x18u * 16 + 20));
            __builtin_prefetch(&vd.e[i + 16]);
            __builtin_prefetch((const void *)ADDR(t0 + 4u * (i + 16)), 1);
        }
        const uint32_t *w = (const uint32_t *)(const void *)ADDR(p);
        const uint32_t has = MEM32(p + 0x14) != 0;
        vd_ent *e = &vd.e[i];
        const int same = i < snap_n && e->has == has && e->w[0] == w[0] && e->w[1] == w[1] && e->w[2] == w[2] && e->w[3] == w[3];
        if (!same)
            memcpy(e->w, w, 16), e->has = has;
        vd.vis_model[2 * i] = MEM32(p + 0x10), vd.vis_model[2 * i + 1] = MEM32(p);
        if (!use || !has)
            continue;
        n++;
        int v;
        if (same && !verify)
            v = vd.vis[i];
        else {
            int r;
            const int x = e30_one(&K, hle_f32(p), hle_f32(p + 4), hle_f32(p + 8), hle_f32(p + 0xc), &r) != 0;
            if (!same)
                vd_changed++, v = x, got |= r;
            else {
                v = vd.vis[i];
                vd_vis += x, vd_miss += x && !v, vd_extra += v && !x;
                if (x && !v && vd_miss <= 8)
                    fprintf(stderr, "[hle] vis_defer: entry %u missed (motion %g, %g against %g, %g)\n", i,
                            (double)bn, (double)cn, (double)vd.b, (double)vd.a);
            }
        }
        MEM32(t0 + 4u * i) = v ? MEM32(p + 0x10) : 0;
    }
posted:
    /* the next job: this frame's view, grown by twice this frame's motion */
    const float bmin = 1e-4f, amin = 1e-3f * (far > 0 ? far : 1.0f);
    vd.K = K, vd.n = last, vd.ents = ents;
    vd.b = moved_ok ? (2.0f * bn > bmin ? 2.0f * bn : bmin) : bmin;
    vd.a = moved_ok ? (2.0f * cn > amin ? 2.0f * cn : amin) : amin;
    __atomic_store_n(&vd.done, 0, __ATOMIC_RELAXED);
    vd_have = hal_aux_post(vd_run, NULL) == 0;
    if (!use)
        return -1;
    vd_used++;
    *reached = got, *count = n;
    return 0;
}
#endif
#endif

static int gl_method_at(uint32_t va, uint32_t sp);   /* device.c */
static int hle_e30(void)
{
    const uint32_t sp = g_esp;
#ifdef SR2_HLE_DIRECT
    sr2_hle_e30_lifted = sub_10003E30, sr2_hle_e30_native = hle_e30;   /* for exe 0x452af0, 0x452570 (gfx_native.h) */
    sr2_hle_e30_verdict = e30_verdict, sr2_hle_e30_batch = e30_batch;
#if !defined(SR2_GAME_HLE_CHECK)
    sr2_hle_e30_defer = e30_defer;
#endif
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
    comi(x1.f32[0], e30_far(hle_f32(sp + 0xc)));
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
