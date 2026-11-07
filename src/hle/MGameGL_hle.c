/* MGameGL_hle.c — MGameGL's hot routines run natively (game_hle.h; rules.md
 * « Game HLE »; the list and the proofs: README.md). Linked into the
 * module's own object (its BASE_MGameGL, module_base.h). Written from what each
 * routine computes, observed in our analysis; no instruction of the game is
 * copied here, only addresses and offsets.
 *
 * The SSE arithmetic is the lifted code's: single-precision C operations in
 * the same order and pcrecomp's own helpers (sse_maxf; hle_cvt_i32, sse_cvt_i32's
 * rounding), so the results are the same bits; the xmm registers the routine
 * leaves are written back as the lifted code leaves them. */
#include "hle_common.h"
#include "gfx_native.h"
#include "work.h"

/* MGameGL:0x1000c5f0 (vertex) -> a packed colour, 0x00RRGGBB-like: a lit
 * intensity per channel. The vertex's normal (+0xc, +0x10, +0x14) dotted with
 * the light direction at [BASE + 0x1288c], plus the parameters' +0x34, its
 * absolute value (the mask at BASE + 0x113a0), minus +0xc, times +0x1c; that
 * value broadcast, plus the parameters' four bases (+0x0..), floored by their
 * four minima (+0x10..), and the first three converted to integers and packed
 * with the parameters' +0x30 (the parameters at [BASE + 0x129ac]). 1 460 calls
 * a frame in a race (2026-11-02's profile). `sp` is esp at its entry. */
static void c5f0_at(uint32_t sp)
{
    const uint32_t v = MEM32(sp + 4);
    MEM32(sp - 4) = g_ebx;                       /* push ebx */
    const uint32_t l = MEM32(BASE_MGameGL + 0x1288Cu), q = MEM32(BASE_MGameGL + 0x129ACu);
    float x0 = hle_f32(v + 0xc) * hle_f32(l);
    const float x1 = hle_f32(v + 0x10) * hle_f32(l + 4);
    const float x2 = hle_f32(v + 0x14) * hle_f32(l + 8);
    x0 = x0 + x1;
    x0 = x0 + x2;
    x0 = x0 + hle_f32(q + 0x34);
    xmm_t m;                                     /* andps: lanes 1-3 are 0 after movss */
    memcpy(&m, (const void *)ADDR(BASE_MGameGL + 0x113A0u), 16);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= m.u32[0];
    memcpy(&x0, &u, 4);
    x0 = x0 - hle_f32(q + 0xc);
    x0 = x0 * hle_f32(q + 0x1c);
    xmm_t r;
    for (int k = 0; k < 4; k++) {
        float t = (float)(x0 + hle_f32(q + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(t, hle_f32(q + 0x10 + 4u * (uint32_t)k));
    }
    const uint32_t edx = MEM32(q + 0x30);
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]);
    const uint32_t b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    g_xmm[0] = r;
    g_xmm[1].u32[0] = r.u32[1], g_xmm[1].u32[1] = r.u32[0], g_xmm[1].u32[2] = r.u32[0], g_xmm[1].u32[3] = r.u32[0];
    g_xmm[2].u32[0] = r.u32[2], g_xmm[2].u32[1] = r.u32[0], g_xmm[2].u32[2] = r.u32[0], g_xmm[2].u32[3] = r.u32[0];
    const uint32_t col = (a << 16) | (c | edx) | (b << 8);
    g_eax = col, g_ecx = c | edx, g_edx = edx;   /* ebx popped back */
    hle_flags_test(col);                         /* or eax, ebx */
}

static int hle_c5f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    c5f0_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c850: 0x1000c5f0 (esi) stored at edi + 0x10, 0 at edi + 0x14
 * (registers, not arguments: an internal routine). 1 410 calls a frame. */
static int hle_c850(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    MEM32(sp - 4) = g_esi;                       /* push esi; call */
    MEM32(sp - 8) = RECOMP_RETADDR;
    c5f0_at(sp - 8);
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = g_eax;
    MEM32(g_edi + 0x14) = 0;
    g_ecx = 0;
    hle_flags_test(0);                           /* xor ecx, ecx */
    g_esp = sp + 4;
    return 1;
}

/* ---- the sphere's visibility: 0x10003e30, 0x10003bf0 ---- */
static inline xmm_t ss(float f)                  /* movss from memory: lanes 1-3 zero */
{
    xmm_t x;
    memset(&x, 0, sizeof x);
    x.f32[0] = f;
    return x;
}

static inline void comi(float a, float b)        /* comiss a, b */
{
    g_flag_a = SSE_COMI(a, b), g_flag_b = 0, g_flag_cf = g_flag_a & 1u, g_flag_k = FK_EFLAGS;
}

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
 * ret 0xc. 1 010 calls a frame. */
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

static int hle_e30(void)
{
    const uint32_t sp = g_esp;
#ifdef SR2_HLE_DIRECT
    sr2_hle_e30_lifted = sub_10003E30, sr2_hle_e30_native = hle_e30;   /* for exe 0x452af0, 0x452570 (gfx_native.h) */
    sr2_hle_e30_verdict = e30_verdict, sr2_hle_e30_batch = e30_batch;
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

/* ---- the point lights: 0x1000c2d0, and the vertex loop 0x1000cce0 ---- */
static inline xmm_t bcast(float f)               /* movss from memory; shufps x, x, 0 */
{
    xmm_t x;
    x.f32[0] = x.f32[1] = x.f32[2] = x.f32[3] = f;
    return x;
}

static inline xmm_t ld4(uint32_t a)              /* movaps from memory */
{
    xmm_t x;
    memcpy(&x, (const void *)ADDR(a), 16);
    return x;
}

static inline void mul4m(xmm_t *d, uint32_t a)   /* mulps d, [a] */
{
    for (int k = 0; k < 4; k++)
        d->f32[k] = (float)(d->f32[k] * hle_f32(a + 4u * (uint32_t)k));
}

static inline void add4(xmm_t *d, const xmm_t *s)
{
    for (int k = 0; k < 4; k++)
        d->f32[k] = (float)(d->f32[k] + s->f32[k]);
}

static inline void mul4(xmm_t *d, const xmm_t *s)
{
    for (int k = 0; k < 4; k++)
        d->f32[k] = (float)(d->f32[k] * s->f32[k]);
}

static inline xmm_t shuf1(xmm_t s, int i)        /* shufps x, x, i (i 1 or 2): lane i, then lane 0 thrice */
{
    xmm_t x;
    x.u32[0] = s.u32[i], x.u32[1] = x.u32[2] = x.u32[3] = s.u32[0];
    return x;
}

/* lanes 0 + 1 + 2 of *v into its lane 0 (two addss), its shuffles into *a, *b */
static inline void hsum3(xmm_t *v, xmm_t *a, xmm_t *b)
{
    *a = shuf1(*v, 1), *b = shuf1(*v, 2);
    v->f32[0] = (float)(v->f32[0] + a->f32[0]);
    v->f32[0] = (float)(v->f32[0] + b->f32[0]);
}

/* the three bytes of a packed colour as floats (cvtsi2ss into lane 0 of
 * r, g, b; unpcklps r, g; shufps r, b, 0x44): r, g, b, then b's lane 1 */
static inline void unpack3(uint32_t c, xmm_t *r, xmm_t *g, xmm_t *b)
{
    r->f32[0] = (float)(int32_t)(((int32_t)c >> 16) & 0xff);
    g->f32[0] = (float)(int32_t)(((int32_t)c >> 8) & 0xff);
    b->f32[0] = (float)(int32_t)(c & 0xff);
    xmm_t t;
    t.u32[0] = r->u32[0], t.u32[1] = g->u32[0];
    t.u32[2] = b->u32[0], t.u32[3] = b->u32[1];
    *r = t;
}

/* maxps / minps against the two bounds, then the three lanes converted
 * (cvtss2si) through the shuffles the lifted code leaves in a, b */
static inline void clamp3(xmm_t *v, xmm_t *a, xmm_t *b, uint32_t *c0, uint32_t *c1, uint32_t *c2)
{
    for (int k = 0; k < 4; k++) {
        v->f32[k] = (float)sse_maxf(v->f32[k], hle_f32(BASE_MGameGL + 0x12990u + 4u * (uint32_t)k));
        v->f32[k] = (float)sse_minf(v->f32[k], hle_f32(BASE_MGameGL + 0x11380u + 4u * (uint32_t)k));
    }
    *a = shuf1(*v, 1), *b = shuf1(*v, 2);
    *c0 = (uint32_t)hle_cvt_i32((double)v->f32[0]);
    *c1 = (uint32_t)hle_cvt_i32((double)a->f32[0]);
    *c2 = (uint32_t)hle_cvt_i32((double)b->f32[0]);
}

/* 0x1000c2d0 can run: off ([BASE + 0x12958] zero), or with at least one light
 * (a count of zero would loop 2^32 times in the lifted code: left to it) */
static inline int c2d0_ok(void)
{
    return !MEM32(BASE_MGameGL + 0x12958u) || MEM32(BASE_MGameGL + 0x1295Cu);
}

/* MGameGL:0x1000c2d0 (esi the source vertex, edi the vertex out; sp its return
 * slot): the point lights added to the vertex's two colours. Off when
 * [BASE + 0x12958] is zero. With [BASE + 0x12954] the vertex's normal (+0xc)
 * through the matrix at [BASE + 0x12c68] (3x3) into [BASE + 0x12960]; the
 * position (+0) through the matrix with its translation; for each of the
 * [BASE + 0x1295c] lights (64 bytes from [BASE + 0x12964]; flags +0x1c: bit 31
 * off, 8 a cone, 4 facing) its weight at +0x38: 0 unless lit, else
 * 1 - k d² (the float at BASE + 0x11390, k at +0x34, d² under the range at
 * +0x30), inside the cone (direction +0x10, dot above zero), times
 * 1 - dot(normal, d) / |d| (rsqrtss) when facing (dot below zero). When one
 * is lit, the colour at out+0x10 (flags bit 0) and the second at out+0x14
 * (bit 1) get each light's colour (+0x20) times its weight (and +0x2c for the
 * second) added, clamped by the bounds at BASE + 0x12990 and BASE + 0x11380
 * and stored back. Registers, flags and xmm0-5, 7 as the lifted code leaves
 * them; the vertex pointers at BASE + 0x129a0/0x129a4. */
static void c2d0_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL;
    if (!MEM32(B + 0x12958u)) {
        g_eax = 0;
        hle_flags_test(0);
        return;
    }
    xmm_t x[8];
    memcpy(x, g_xmm, sizeof x);
    const uint32_t vin = g_esi, vout = g_edi, ebx0 = g_ebx;
    uint32_t eax, ebx, ecx = g_ecx, edx = g_edx, esi, edi;
    if (MEM32(B + 0x12954u)) {
        edx = MEM32(B + 0x12960u), ecx = MEM32(B + 0x12C68u);
        x[0] = bcast(hle_f32(vin + 0xc)), x[1] = bcast(hle_f32(vin + 0x10)), x[2] = bcast(hle_f32(vin + 0x14));
        mul4m(&x[0], ecx), mul4m(&x[1], ecx + 0x10), mul4m(&x[2], ecx + 0x20);
        add4(&x[0], &x[1]), add4(&x[0], &x[2]);
        hle_touch(edx, 16);
        memcpy((void *)ADDR(edx), &x[0], 16);
    }
    hle_touch(B + 0x129A0u, 8);
    MEM32(B + 0x129A0u) = vin, MEM32(B + 0x129A4u) = vout;
    MEM32(sp - 4) = ebx0, MEM32(sp - 8) = vin, MEM32(sp - 0xc) = vout;   /* push ebx, esi, edi */
    esi = MEM32(B + 0x12964u), edi = MEM32(B + 0x1295Cu);
    ebx = vin, ecx = MEM32(B + 0x12C68u), edx = MEM32(B + 0x12960u);
    x[0] = bcast(hle_f32(ebx)), x[1] = bcast(hle_f32(ebx + 4)), x[2] = bcast(hle_f32(ebx + 8));
    mul4m(&x[0], ecx), mul4m(&x[1], ecx + 0x10), mul4m(&x[2], ecx + 0x20);
    {
        const xmm_t t = ld4(ecx + 0x30);
        add4(&x[0], &t);
    }
    add4(&x[1], &x[2]), add4(&x[0], &x[1]);
    const float zero = hle_f32(B + 0x129A8u);
    ecx = 0;
    do {
        eax = MEM32(esi + 0x1c);
        x[7] = ss(zero);
        if (!(eax & 0x80000000u)) {
            x[1] = x[0];
            for (int k = 0; k < 4; k++)
                x[1].f32[k] = (float)(x[1].f32[k] - hle_f32(esi + 4u * (uint32_t)k));
            x[2] = x[1], mul4(&x[2], &x[2]);
            hsum3(&x[2], &x[3], &x[4]);
            if (!(x[2].f32[0] >= hle_f32(esi + 0x30))) {           /* jae: on, unless below or unordered */
                int lit = 1;
                if (eax & 8) {
                    x[3] = x[1], mul4m(&x[3], esi + 0x10);
                    hsum3(&x[3], &x[4], &x[5]);
                    lit = x[3].f32[0] > zero;                       /* jbe: off on below, equal, unordered */
                }
                if (lit) {
                    x[3] = ss(hle_f32(B + 0x11390u)), x[4] = ss(hle_f32(esi + 0x34));
                    x[4].f32[0] = (float)(x[4].f32[0] * x[2].f32[0]);
                    x[3].f32[0] = (float)(x[3].f32[0] - x[4].f32[0]);
                    if (eax & 4) {
                        mul4m(&x[1], edx);
                        hsum3(&x[1], &x[4], &x[5]);
                        if (x[1].f32[0] >= zero)                    /* jae */
                            lit = 0;
                        else {
                            x[2].f32[0] = (float)sse_rsqrtf(x[2].f32[0]);
                            x[4] = ss(zero);
                            x[1].f32[0] = (float)(x[1].f32[0] * x[2].f32[0]);
                            x[4].f32[0] = (float)(x[4].f32[0] - x[1].f32[0]);
                            x[3].f32[0] = (float)(x[3].f32[0] * x[4].f32[0]);
                        }
                    }
                    if (lit)
                        x[7].u32[0] = x[3].u32[0], ecx++;
                }
            }
        }
        hle_touch(esi + 0x38, 4);
        MEM32(esi + 0x38) = x[7].u32[0];
        esi += 0x40;
    } while (--edi);
    if (ecx) {
        edi = MEM32(B + 0x129A4u);
        unpack3(MEM32(edi + 0x10), &x[0], &x[1], &x[2]);
        unpack3(MEM32(edi + 0x14), &x[1], &x[2], &x[3]);
        esi = MEM32(B + 0x12964u), edi = MEM32(B + 0x1295Cu);
        ecx = 0, edx = 0;
        do {
            ebx = MEM32(esi + 0x38), eax = MEM32(esi + 0x1c);
            if (ebx) {
                x[2] = bcast(hle_f32(esi + 0x38)), mul4m(&x[2], esi + 0x20);
                if (eax & 1)
                    add4(&x[0], &x[2]), ecx++;
                if (eax & 2) {
                    x[3] = bcast(hle_f32(esi + 0x2c)), mul4(&x[3], &x[2]);
                    add4(&x[1], &x[3]), edx++;
                }
            }
            esi += 0x40;
        } while (--edi);
        edi = MEM32(B + 0x129A4u);
        if (ecx) {
            uint32_t a, b, c;
            clamp3(&x[0], &x[2], &x[3], &a, &b, &c);
            hle_touch(edi + 0x10, 3);
            MEM8(edi + 0x12) = (uint8_t)a, MEM8(edi + 0x11) = (uint8_t)b, MEM8(edi + 0x10) = (uint8_t)c;
            eax = a, ebx = b, ecx = c;
        }
        if (edx) {
            uint32_t a, b, c;
            clamp3(&x[1], &x[2], &x[3], &a, &b, &c);
            eax = (a << 16 | c) | b << 8, ebx = b << 8, ecx = c;
            hle_touch(edi + 0x14, 4);
            MEM32(edi + 0x14) = eax;
            hle_flags_test(eax);                                    /* or eax, ebx */
        } else
            hle_flags_test(0);                                      /* test edx, edx */
    } else
        hle_flags_test(0);                                          /* test ecx, ecx */
    memcpy(g_xmm, x, sizeof x);
    g_eax = eax, g_ecx = ecx, g_edx = edx;                          /* ebx, esi, edi popped back */
}

static int hle_c2d0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR || !c2d0_ok())
        return 0;
    c2d0_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c870 (esi, edi as 0x1000c850): 0x1000c5f0's colour at
 * edi+0x10, 0 at edi+0x14, then 0x1000c2d0; flags of `add esp, 8` */
static void c870_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;  /* push edi, esi; call */
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c5f0_at(sp - 0xc);
    g_ecx = 0;
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = g_eax, MEM32(g_edi + 0x14) = 0;
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

static int hle_c870(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR || !c2d0_ok())
        return 0;
    c870_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c810 (esi, edi): the source's two colours copied, then
 * 0x1000c2d0 (reached only from 0x1000cce0's call; not in the table) */
static void c810_at(uint32_t sp)
{
    const uint32_t c0 = MEM32(g_esi + 0x10), c1 = MEM32(g_esi + 0x14);
    g_ecx = c0, g_eax = c1;
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = c0, MEM32(g_edi + 0x14) = c1;
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

/* MGameGL:0x1000c700 (vertex, out), cdecl: two packed colours of the vertex.
 * The first as 0x1000c5f0's (the normal (+0xc..+0x14) dotted with [BASE +
 * 0x1288c], plus the parameters' +0x34, masked by BASE + 0x113c0's first word,
 * minus +0xc, times +0x1c, broadcast, plus the four bases +0x0, floored by
 * +0x10, three converted and packed with +0x30) at out+0x10; the second (the
 * normal dotted with [BASE + 0x12880], plus BASE + 0x113d0's float, times the
 * parameters' +0x2c, broadcast, plus +0x20's four, floored by BASE + 0x129d0's
 * four, three converted and packed) at out+0x14. The parameters at [BASE +
 * 0x129ac]. Leaves xmm0 the first's four lanes, xmm1/xmm2 its lanes 1/2 then
 * lane 0, xmm4 the second's four, xmm5/xmm6 its lanes 1/2 in all four; eax the
 * second colour (the flags of its last or), ecx its third channel, edx +0x30;
 * ebx and esi pushed and popped. Through 0x1000c830 (alone) and 0x1000c840
 * (then 0x1000c2d0), the vertex loop's lighting in the 10-year championship's
 * lit courses (2026-11-05: 887 calls a frame, up to 6.3 ms on the console). */
static void c700_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), out = MEM32(sp + 8);
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi;  /* push ebx; push esi */
    const uint32_t l = MEM32(B + 0x1288Cu), l2 = MEM32(B + 0x12880u), q = MEM32(B + 0x129ACu);
    const float nx = hle_f32(v + 0xc), ny = hle_f32(v + 0x10), nz = hle_f32(v + 0x14);
    float x0 = nx * hle_f32(l);
    const float x1 = ny * hle_f32(l + 4), x2 = nz * hle_f32(l + 8);
    float y4 = nx * hle_f32(l2);
    const float y5 = ny * hle_f32(l2 + 4), y6 = nz * hle_f32(l2 + 8);
    x0 = x0 + x1;
    y4 = y4 + y5;
    x0 = x0 + x2;
    y4 = y4 + y6;
    x0 = x0 + hle_f32(q + 0x34);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= MEM32(B + 0x113C0u);                    /* andps: lanes 1-3 are 0 after movss */
    memcpy(&x0, &u, 4);
    x0 = x0 - hle_f32(q + 0xc);
    x0 = x0 * hle_f32(q + 0x1c);
    xmm_t r, t;
    for (int k = 0; k < 4; k++) {
        const float a = (float)(x0 + hle_f32(q + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(a, hle_f32(q + 0x10 + 4u * (uint32_t)k));
    }
    y4 = y4 + hle_f32(B + 0x113D0u);
    y4 = y4 * hle_f32(q + 0x2c);
    for (int k = 0; k < 4; k++) {
        const float a = (float)(y4 + hle_f32(q + 0x20 + 4u * (uint32_t)k));
        t.f32[k] = (float)sse_maxf(a, hle_f32(B + 0x129D0u + 4u * (uint32_t)k));
    }
    const uint32_t edx = MEM32(q + 0x30);
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]), b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    const uint32_t d = (uint32_t)hle_cvt_i32((double)t.f32[0]), e = (uint32_t)hle_cvt_i32((double)t.f32[1]);
    const uint32_t f = (uint32_t)hle_cvt_i32((double)t.f32[2]);
    const uint32_t col = (a << 16) | (c | edx) | (b << 8), spec = (d << 16) | f | (e << 8);
    hle_touch(out + 0x10, 8);
    MEM32(out + 0x10) = col, MEM32(out + 0x14) = spec;
    g_xmm[0] = r;
    g_xmm[1].u32[0] = r.u32[1], g_xmm[1].u32[1] = r.u32[0], g_xmm[1].u32[2] = r.u32[0], g_xmm[1].u32[3] = r.u32[0];
    g_xmm[2].u32[0] = r.u32[2], g_xmm[2].u32[1] = r.u32[0], g_xmm[2].u32[2] = r.u32[0], g_xmm[2].u32[3] = r.u32[0];
    g_xmm[4] = t;
    for (int k = 0; k < 4; k++)
        g_xmm[5].u32[k] = t.u32[1], g_xmm[6].u32[k] = t.u32[2];
    g_eax = spec, g_ecx = f, g_edx = edx;        /* esi, ebx popped back */
    hle_flags_test(spec);                        /* or eax, ebx */
}

static int hle_c700(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    c700_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c830 / 0x1000c840 (esi the source, edi the copy; reached
 * only from 0x1000cce0's call, not in the table): 0x1000c700 (esi, edi), and
 * for c840 then 0x1000c2d0 on the same pair; flags of `add esp, 8` */
static void c830_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;  /* push edi; push esi; call */
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c700_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

static void c840_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c700_at(sp - 0xc);
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

/* the vertex loop's lighting kinds (0x1000cce0's routine at [BASE + 0x129e8]):
 * 1 c850, 2 c870, 3 c810, 4 c830, 5 c840; the point lights (c2d0) in 2, 3, 5 */
static inline int kind_lights(int kind)
{
    return kind == 2 || kind == 3 || kind == 5;
}

#ifdef SR2_DEFER_LIGHT
/* ---- the vertex loop's lighting on the render thread (gfx_native.h,
 * rules.md « Graphics that give up authenticity »): 0x1000cce0 copies its
 * source vertices whole and unlit, and what 0x1000c5f0 and 0x1000c2d0 read
 * is taken here once (`lsnap`); the draw that shows those vertices lights
 * its own copy of them where it runs (src/dx6's draw job: core 1 on the
 * Vita), by the same single-precision operations in the same order as the
 * routines above, so the colours are the same bits. What the lifted
 * routines also leave in memory (the lights' weights at +0x38, the turned
 * normal at [BASE + 0x12960], the vertex pointers at BASE + 0x129a0) is not
 * written: no reader seen in the game's state (traces equal, README.md). */
typedef struct {
    uint32_t kind, mxcsr, f58, f54, nl;
    float l[3], zero, k1;
    uint32_t mask;
    uint8_t q[0x38], nbuf[16], mat[0x40], lo4[16], hi4[16];
    float l2[3], k2;                            /* 0x1000c700's second term: [BASE + 0x12880], BASE + 0x113d0 */
    uint32_t mask2;                             /* its mask, BASE + 0x113c0 */
    uint8_t smin[16];                           /* its floor, BASE + 0x129d0 */
    uint8_t lights[];                           /* nl x 64 */
} lsnap;

static inline float sf(const uint8_t *p, uint32_t off)
{
    float f;
    memcpy(&f, p + off, 4);
    return f;
}

static inline uint32_t su(const uint8_t *p, uint32_t off)
{
    uint32_t u;
    memcpy(&u, p + off, 4);
    return u;
}

static inline int32_t cvt_m(double v, uint32_t mx)     /* cvtss2si under the snapshot's MXCSR */
{
    switch ((mx >> 13) & 3) {
    case 0: v = nearbyint(v); break;
    case 1: v = floor(v); break;
    case 2: v = ceil(v); break;
    default: v = trunc(v); break;
    }
    if (!(v > -2147483649.0 && v < 2147483648.0))
        return (int32_t)0x80000000u;
    return (int32_t)v;
}

static uint32_t c5f0_pure(const lsnap *S, const uint8_t *v)
{
    float x0 = sf(v, 0xc) * S->l[0];
    const float x1 = sf(v, 0x10) * S->l[1];
    const float x2 = sf(v, 0x14) * S->l[2];
    x0 = x0 + x1;
    x0 = x0 + x2;
    x0 = x0 + sf(S->q, 0x34);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= S->mask;
    memcpy(&x0, &u, 4);
    x0 = x0 - sf(S->q, 0xc);
    x0 = x0 * sf(S->q, 0x1c);
    float r[3];
    for (int k = 0; k < 3; k++) {
        float t = (float)(x0 + sf(S->q, 4u * (uint32_t)k));
        r[k] = (float)sse_maxf(t, sf(S->q, 0x10 + 4u * (uint32_t)k));
    }
    const uint32_t a = (uint32_t)cvt_m((double)r[0], S->mxcsr), b = (uint32_t)cvt_m((double)r[1], S->mxcsr);
    const uint32_t c = (uint32_t)cvt_m((double)r[2], S->mxcsr);
    return (a << 16) | (c | su(S->q, 0x30)) | (b << 8);
}

/* 0x1000c700's two colours (above), from the snapshot */
static void c700_pure(const lsnap *S, const uint8_t *v, uint32_t *col, uint32_t *spec)
{
    const float nx = sf(v, 0xc), ny = sf(v, 0x10), nz = sf(v, 0x14);
    float x0 = nx * S->l[0];
    const float x1 = ny * S->l[1], x2 = nz * S->l[2];
    float y4 = nx * S->l2[0];
    const float y5 = ny * S->l2[1], y6 = nz * S->l2[2];
    x0 = x0 + x1;
    y4 = y4 + y5;
    x0 = x0 + x2;
    y4 = y4 + y6;
    x0 = x0 + sf(S->q, 0x34);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= S->mask2;
    memcpy(&x0, &u, 4);
    x0 = x0 - sf(S->q, 0xc);
    x0 = x0 * sf(S->q, 0x1c);
    y4 = y4 + S->k2;
    y4 = y4 * sf(S->q, 0x2c);
    float r[3], t[3];
    for (int k = 0; k < 3; k++) {
        const float a = (float)(x0 + sf(S->q, 4u * (uint32_t)k));
        r[k] = (float)sse_maxf(a, sf(S->q, 0x10 + 4u * (uint32_t)k));
        const float b = (float)(y4 + sf(S->q, 0x20 + 4u * (uint32_t)k));
        t[k] = (float)sse_maxf(b, sf(S->smin, 4u * (uint32_t)k));
    }
    const uint32_t a = (uint32_t)cvt_m((double)r[0], S->mxcsr), b = (uint32_t)cvt_m((double)r[1], S->mxcsr);
    const uint32_t c = (uint32_t)cvt_m((double)r[2], S->mxcsr);
    const uint32_t d = (uint32_t)cvt_m((double)t[0], S->mxcsr), e = (uint32_t)cvt_m((double)t[1], S->mxcsr);
    const uint32_t f = (uint32_t)cvt_m((double)t[2], S->mxcsr);
    *col = (a << 16) | (c | su(S->q, 0x30)) | (b << 8);
    *spec = (d << 16) | f | (e << 8);
}

static inline void hsum0(xmm_t *v)              /* hsum3's lane 0 alone */
{
    const float a = v->f32[1], b = v->f32[2];
    v->f32[0] = (float)(v->f32[0] + a);
    v->f32[0] = (float)(v->f32[0] + b);
}

static void clamp_pure(const lsnap *S, xmm_t *v, uint32_t *c0, uint32_t *c1, uint32_t *c2)
{
    for (int k = 0; k < 4; k++) {
        v->f32[k] = (float)sse_maxf(v->f32[k], sf(S->lo4, 4u * (uint32_t)k));
        v->f32[k] = (float)sse_minf(v->f32[k], sf(S->hi4, 4u * (uint32_t)k));
    }
    *c0 = (uint32_t)cvt_m((double)v->f32[0], S->mxcsr);
    *c1 = (uint32_t)cvt_m((double)v->f32[1], S->mxcsr);
    *c2 = (uint32_t)cvt_m((double)v->f32[2], S->mxcsr);
}

static inline xmm_t rowmul(float f, const uint8_t *m)  /* bcast(f) * the row m */
{
    xmm_t x;
    for (int k = 0; k < 4; k++)
        x.f32[k] = (float)(f * sf(m, 4u * (uint32_t)k));
    return x;
}

/* 0x1000c2d0's colours for the source vertex vin into out+0x10/+0x14 */
static void c2d0_pure(const lsnap *S, const uint8_t *vin, uint8_t *out)
{
    if (!S->f58)
        return;
    xmm_t nb, p, t;
    if (S->f54) {
        nb = rowmul(sf(vin, 0xc), S->mat);
        const xmm_t n1 = rowmul(sf(vin, 0x10), S->mat + 0x10), n2 = rowmul(sf(vin, 0x14), S->mat + 0x20);
        add4(&nb, &n1), add4(&nb, &n2);
    } else
        memcpy(&nb, S->nbuf, 16);
    p = rowmul(sf(vin, 0), S->mat);
    xmm_t p1 = rowmul(sf(vin, 4), S->mat + 0x10);
    const xmm_t p2 = rowmul(sf(vin, 8), S->mat + 0x20);
    memcpy(&t, S->mat + 0x30, 16);
    add4(&p, &t);
    add4(&p1, &p2), add4(&p, &p1);
    float w[64];
    uint32_t lit_n = 0;
    for (uint32_t i = 0; i < S->nl; i++) {
        const uint8_t *L = S->lights + 64u * i;
        const uint32_t fl = su(L, 0x1c);
        w[i] = S->zero;
        if (fl & 0x80000000u)
            continue;
        xmm_t d = p, d2;
        for (int k = 0; k < 4; k++)
            d.f32[k] = (float)(d.f32[k] - sf(L, 4u * (uint32_t)k));
        d2 = d, mul4(&d2, &d2);
        hsum0(&d2);
        if (d2.f32[0] >= sf(L, 0x30))
            continue;
        if (fl & 8) {
            xmm_t c = d;
            for (int k = 0; k < 4; k++)
                c.f32[k] = (float)(c.f32[k] * sf(L, 0x10 + 4u * (uint32_t)k));
            hsum0(&c);
            if (!(c.f32[0] > S->zero))
                continue;
        }
        float x4 = (float)(sf(L, 0x34) * d2.f32[0]);
        float x3 = (float)(S->k1 - x4);
        if (fl & 4) {
            xmm_t e = d;
            mul4(&e, &nb);
            hsum0(&e);
            if (e.f32[0] >= S->zero)
                continue;
            const float r = (float)sse_rsqrtf(d2.f32[0]);
            e.f32[0] = (float)(e.f32[0] * r);
            x4 = (float)(S->zero - e.f32[0]);
            x3 = (float)(x3 * x4);
        }
        w[i] = x3, lit_n++;
    }
    if (!lit_n)
        return;
    xmm_t a0, a1;
    const uint32_t c0 = su(out, 0x10), c1 = su(out, 0x14);
    a0.f32[0] = (float)(int32_t)((c0 >> 16) & 0xff), a0.f32[1] = (float)(int32_t)((c0 >> 8) & 0xff);
    a0.f32[2] = (float)(int32_t)(c0 & 0xff), a0.f32[3] = 0;
    a1.f32[0] = (float)(int32_t)((c1 >> 16) & 0xff), a1.f32[1] = (float)(int32_t)((c1 >> 8) & 0xff);
    a1.f32[2] = (float)(int32_t)(c1 & 0xff), a1.f32[3] = 0;
    uint32_t n0 = 0, n1 = 0;
    for (uint32_t i = 0; i < S->nl; i++) {
        const uint8_t *L = S->lights + 64u * i;
        uint32_t wb;
        memcpy(&wb, &w[i], 4);
        if (!wb)
            continue;
        const uint32_t fl = su(L, 0x1c);
        xmm_t x2 = rowmul(w[i], L + 0x20);
        if (fl & 1)
            add4(&a0, &x2), n0++;
        if (fl & 2) {
            xmm_t x3;
            const float k = sf(L, 0x2c);
            for (int j = 0; j < 4; j++)
                x3.f32[j] = (float)(k * x2.f32[j]);
            add4(&a1, &x3), n1++;
        }
    }
    if (n0) {
        uint32_t a, b, c;
        clamp_pure(S, &a0, &a, &b, &c);
        out[0x12] = (uint8_t)a, out[0x11] = (uint8_t)b, out[0x10] = (uint8_t)c;
    }
    if (n1) {
        uint32_t a, b, c;
        clamp_pure(S, &a1, &a, &b, &c);
        const uint32_t col = (a << 16 | c) | b << 8;
        memcpy(out + 0x14, &col, 4);
    }
}

/* one vertex of a draw's copy, as the vertex loop would have left it */
static void light_vertex(const void *snap, uint8_t *v)
{
    const lsnap *S = (const lsnap *)snap;
    uint8_t src[32];
    memcpy(src, v, 32);
    if (S->kind == 4 || S->kind == 5) {         /* 0x1000c830 / c840: c700's two colours */
        uint32_t col, spec;
        c700_pure(S, src, &col, &spec);
        memcpy(v + 0x10, &col, 4);
        memcpy(v + 0x14, &spec, 4);
    } else if (S->kind != 3) {                  /* 0x1000c850 / c870: c5f0's colour, then 0 */
        const uint32_t col = c5f0_pure(S, src), zero = 0;
        memcpy(v + 0x10, &col, 4);
        memcpy(v + 0x14, &zero, 4);
    }                                           /* c810: the source's colours, already there */
    if (kind_lights((int)S->kind))
        c2d0_pure(S, src, v);
}

/* the snapshot as the GPU's lighting (hal.h hal_light), 0 when the GPU cannot
 * make it: 0x1000c810's colours from the source (kind 3), an alpha word with
 * other bits than the alpha, a mask other than the absolute value's, more
 * point lights on than HAL_LIGHTS_MAX */
static int light_to_gpu(const void *snap, hal_light *L)
{
    const lsnap *S = (const lsnap *)snap;
    const uint32_t q30 = su(S->q, 0x30);
    if ((S->kind != 1 && S->kind != 2) || (q30 & 0x00FFFFFFu) || S->mask != 0x7FFFFFFFu)
        return 0;
    L->dir[0] = S->l[0], L->dir[1] = S->l[1], L->dir[2] = S->l[2], L->dir[3] = 0;
    L->q[0] = sf(S->q, 0x34), L->q[1] = sf(S->q, 0xc), L->q[2] = sf(S->q, 0x1c), L->q[3] = (float)(q30 >> 24) / 255.0f;
    for (int k = 0; k < 4; k++) {
        L->base[k] = sf(S->q, 4u * (uint32_t)k), L->minv[k] = sf(S->q, 0x10 + 4u * (uint32_t)k);
        L->lo[k] = sf(S->lo4, 4u * (uint32_t)k), L->hi[k] = sf(S->hi4, 4u * (uint32_t)k);
        L->nfix[k] = sf(S->nbuf, 4u * (uint32_t)k);
        for (int c = 0; c < 4; c++)
            L->m[k][c] = sf(S->mat, 16u * (uint32_t)k + 4u * (uint32_t)c);
    }
    L->zero = S->zero, L->k1 = S->k1, L->rot_normal = S->f54 != 0;
    uint32_t n = 0;
    if (S->kind == 2 && S->f58)
        for (uint32_t i = 0; i < S->nl; i++) {
            const uint8_t *P = S->lights + 64u * i;
            const uint32_t fl = su(P, 0x1c);
            if (fl & 0x80000000u)
                continue;                       /* off: weight zero */
            if (n == HAL_LIGHTS_MAX)
                return 0;
            for (int k = 0; k < 4; k++) {
                L->lp[n][k] = sf(P, 4u * (uint32_t)k), L->ld[n][k] = sf(P, 0x10 + 4u * (uint32_t)k);
                L->lc[n][k] = sf(P, 0x20 + 4u * (uint32_t)k);
            }
            L->lr[n][0] = sf(P, 0x30), L->lr[n][1] = sf(P, 0x34), L->lr[n][2] = sf(P, 0x2c), L->lr[n][3] = 0;
            L->lf[n][0] = (fl & 8) ? 1.0f : 0.0f, L->lf[n][1] = (fl & 4) ? 1.0f : 0.0f;
            L->lf[n][2] = (fl & 1) ? 1.0f : 0.0f, L->lf[n][3] = (fl & 2) ? 1.0f : 0.0f;
            n++;
        }
    L->n = (uint8_t)n;
    return 1;
}

/* the snapshot of what the lighting reads now; NULL when it cannot be taken */
static const lsnap *light_snapshot(int kind, uint32_t *size)
{
    const uint32_t B = BASE_MGameGL;
    static uint8_t buf[sizeof(lsnap) + 64 * 64];
    lsnap *S = (lsnap *)buf;
    S->kind = (uint32_t)kind, S->mxcsr = g_mxcsr;
    S->f58 = MEM32(B + 0x12958u), S->f54 = MEM32(B + 0x12954u);
    S->nl = kind_lights(kind) && S->f58 ? MEM32(B + 0x1295Cu) : 0;
    if (S->nl > 64)
        return NULL;
    const uint32_t l = MEM32(B + 0x1288Cu), q = MEM32(B + 0x129ACu);
    S->l[0] = hle_f32(l), S->l[1] = hle_f32(l + 4), S->l[2] = hle_f32(l + 8);
    memcpy(S->q, (const void *)ADDR(q), sizeof S->q);
    S->mask = MEM32(B + 0x113A0u);
    S->zero = hle_f32(B + 0x129A8u), S->k1 = hle_f32(B + 0x11390u);
    memcpy(S->lo4, (const void *)ADDR(B + 0x12990u), 16);
    memcpy(S->hi4, (const void *)ADDR(B + 0x11380u), 16);
    if (kind == 4 || kind == 5) {
        const uint32_t l2 = MEM32(B + 0x12880u);
        S->l2[0] = hle_f32(l2), S->l2[1] = hle_f32(l2 + 4), S->l2[2] = hle_f32(l2 + 8);
        S->k2 = hle_f32(B + 0x113D0u), S->mask2 = MEM32(B + 0x113C0u);
        memcpy(S->smin, (const void *)ADDR(B + 0x129D0u), 16);
    }
    if (kind_lights(kind) && S->f58) {
        memcpy(S->mat, (const void *)ADDR(MEM32(B + 0x12C68u)), sizeof S->mat);
        memcpy(S->nbuf, (const void *)ADDR(MEM32(B + 0x12960u)), sizeof S->nbuf);
        memcpy(S->lights, (const void *)ADDR(MEM32(B + 0x12964u)), 64u * S->nl);
    }
    *size = (uint32_t)sizeof(lsnap) + 64u * S->nl;
    return S;
}
#endif

/* MGameGL:0x1000cce0 (list): for each of the list's vertices (+0xc of them,
 * 32 bytes each from [list]) its first 16 bytes and +0x18..+0x1f copied to
 * the output array at [BASE + 0x12920], then the lighting routine at
 * [BASE + 0x129e8] called on the pair (esi source, edi copy). Run here when
 * that routine is 0x1000c850, 0x1000c870, 0x1000c810, 0x1000c830 or 0x1000c840 (called natively:
 * the indirect call's dispatch was most of the loop's cost); any other, an
 * empty list, or lights the lifted code alone handles, declined. */
static int hle_cce0(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t list = MEM32(sp + 4), fn = MEM32(B + 0x129E8u);
    const int kind = fn == B + 0xC850u ? 1 : fn == B + 0xC870u ? 2 : fn == B + 0xC810u ? 3 : fn == B + 0xC830u ? 4 :
                     fn == B + 0xC840u ? 5 : 0;
    uint32_t n = MEM32(list + 0xc);
    WORK_ADD(WK_LIT_VERTS, n);
    if (!kind || !n || (kind_lights(kind) && !c2d0_ok()))
        return 0;
    const uint32_t ebp0 = g_ebp, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
#ifdef SR2_DEFER_LIGHT
    if (GFX_NATIVE_ON("defer_light")) {         /* the vertices whole and unlit; lit where the draw runs */
        uint32_t sz;
        const lsnap *S = light_snapshot(kind, &sz);
        const uint32_t src = MEM32(list), out = MEM32(B + 0x12920u);
        if (S && n <= 0x10000u) {
            memmove((void *)ADDR(out), (const void *)ADDR(src), (size_t)n * 32);
            if (d3d_defer_light(out, out + n * 32, src, light_vertex, light_to_gpu, S, sz)) {
                MEM32(sp - 4) = ebp0;           /* the frame's pushes, as the routine leaves them */
                MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
                g_esp = sp + 4;
                return 1;
            }
            memmove((void *)ADDR(out), (const void *)ADDR(src), (size_t)n * 32);   /* lit below, as before */
        }
    }
#endif
    MEM32(sp - 4) = ebp0;                       /* push ebp; mov ebp, esp; sub esp, 0xc */
    MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
    const uint32_t call_sp = sp - 0x14;
    uint32_t esi = MEM32(list), edi = MEM32(B + 0x12920u);
    for (;;) {
        memcpy(&g_xmm[0], (const void *)ADDR(esi), 16);
        memcpy(&g_xmm[1], (const void *)ADDR(esi + 0x18), 8);
        hle_touch(edi, 32);
        memcpy((void *)ADDR(edi), &g_xmm[0], 16);
        memcpy((void *)ADDR(edi + 0x18), &g_xmm[1], 8);
        g_esi = esi, g_edi = edi, g_ebx = n, g_ebp = sp - 4;
        MEM32(call_sp) = RECOMP_RETADDR;
        if (kind == 1) {                        /* 0x1000c850 */
            MEM32(call_sp - 4) = esi, MEM32(call_sp - 8) = RECOMP_RETADDR;
            c5f0_at(call_sp - 8);
            MEM32(edi + 0x10) = g_eax, MEM32(edi + 0x14) = 0;
            g_ecx = 0;
            hle_flags_test(0);
        } else if (kind == 2)
            c870_at(call_sp);
        else if (kind == 3)
            c810_at(call_sp);
        else if (kind == 4)
            c830_at(call_sp);
        else
            c840_at(call_sp);
        const uint32_t cf = (uint32_t)(esi + 0x20 < esi);
        edi += 0x20, esi += 0x20;
        if (!--n) {
            g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
            break;
        }
    }
    g_ebx = ebx0, g_esi = esi0, g_edi = edi0, g_ebp = ebp0;
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000d440 (mesh), cdecl: draws a mesh of type 0xa (from
 * 0x1000db40): [0x10012c14] = mesh; by the render flags [0x10012910]:
 *  - bit 0x2000, or neither bit 1 nor 0x80 with the lighting off
 *    ([0x10012958] zero, then [0x100129ac] = [0x100128f0]): the mesh's own
 *    vertices ([mesh]), the pre-lit branch;
 *  - the lit branches, the vertices lit into [0x10012920] by the routine at
 *    [0x10012a04] (0x1000cce0 or 0x1000cd30; cdecl, the mesh), called after
 *    `add esp, -8; mov [esp], mesh`, then `add esp, 8`:
 *    L1 neither bit 1 nor 0x80, the lighting on: [0x100129ac] = [0x100128f0],
 *       eax that value, edx [0x10012958];
 *    L2 bit 0x80 (not 1): [0x100129e0] = eax = [mesh + 8];
 *    L3 bit 1: 0x1000c180 (cdecl, the mesh: the light block at [0x100128f0])
 *       first, then [0x100129ac] = eax = [0x100128f0].
 * Then [0x10012918] = the vertex count (+0xc), [0x10012914] = the index count
 * (+0x10), and when the count is not zero the device [0x1001274c]'s +0xc4
 * (stdcall: device, vertices, count, indices (+4), index count). Its frame:
 * ebp at sp-4, ebx at sp-0x24, the calls' arguments below. Registers and
 * flags after a call as the callee leaves them, ebx from its slot, ebp
 * popped. The pre-lit branch names the draw's data to src/dx6
 * (d3d_static_hint), for the scenery's freezing; a lit draw's source is
 * named by defer_light. 0x1000cce0 is called through its routine (hle_cce0,
 * the lifted function when it declines), the others through their lifted
 * entries. (Lit branches 2026-11-07: ~150-200 lit meshes a slow frame of
 * champ10_1, study/vita-optimisation.md « champ10_1 run6 ».) */
static void db40_call(uint32_t s, recomp_func_t fn, int (*native)(void));
static int hle_d440(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t fl = MEM32(B + 0x12910u), mesh = MEM32(sp + 4);
    const int direct = (fl & 0x2000u) || (!(fl & 1u) && !(fl & 0x80u) && !MEM32(B + 0x12958u));
    const int br = direct ? 0 : (fl & 1u) ? 3 : (fl & 0x80u) ? 2 : 1;
    recomp_func_t lf = 0;
    int (*lnat)(void) = 0;
    if (br) {
        const uint32_t t = MEM32(B + 0x12A04u);
        if (br == 3) {                          /* 0x1000c180 writes [0x100128f0]'s block: not over the pointer */
            const uint32_t blk = MEM32(B + 0x128F0u);
            if (blk + 0x38u > B + 0x12A04u && blk < B + 0x12A08u)
                return 0;
        }
        if (t == B + 0xCCE0u)
            lf = sub_1000CCE0, lnat = hle_cce0;
        else
            RECOMP_RESOLVE(t, lf);
        if (!lf)
            return 0;                           /* before anything is written */
        WORK_ADD(WK_MESH_LIT, 1);
    } else
        WORK_ADD(WK_MESH_PRELIT, 1);
    const uint32_t n = MEM32(mesh + 0xc);
    recomp_func_t fn = 0;
    const uint32_t dev = MEM32(B + 0x1274Cu);
    if (n) {
        const uint32_t va = MEM32(MEM32(dev) + 0xC4u);
        RECOMP_RESOLVE(va, fn);
        if (!fn)
            return 0;                           /* before anything is written */
    }
    MEM32(sp - 4) = g_ebp;                      /* push ebp; mov ebp, esp; sub esp, 0x20; mov [esp], ebx */
    MEM32(sp - 0x24) = g_ebx;
    hle_touch(B + 0x12C14u, 4);
    MEM32(B + 0x12C14u) = mesh;
    uint32_t verts;
    if (br) {
        const uint32_t e = sp - 0x24, s = e - 8; /* add esp, -8; mov [esp], ebx; call */
        g_ebx = mesh, g_ebp = sp - 4;
        if (br == 1) {
            const uint32_t v = MEM32(B + 0x128F0u);
            g_edx = MEM32(B + 0x12958u);
            hle_touch(B + 0x129ACu, 4);
            MEM32(B + 0x129ACu) = v;
            g_eax = v;
        } else if (br == 2) {
            g_eax = MEM32(mesh + 8);
            hle_touch(B + 0x129E0u, 4);
            MEM32(B + 0x129E0u) = g_eax;
        } else
            g_eax = fl;
        MEM32(s) = mesh;
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(e + 0xFFFFFFF8u < e);
        if (br == 3) {
            db40_call(s, sub_1000C180, 0);      /* esp back at s (cdecl) */
            const uint32_t v = MEM32(B + 0x128F0u);
            MEM32(s) = mesh;
            hle_touch(B + 0x129ACu, 4);
            MEM32(B + 0x129ACu) = v;
            g_eax = v;
        }
        db40_call(s, lf, lnat);
        {                                       /* add esp, 8 */
            const uint32_t a = g_esp;
            g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 8, g_flag_cf = (uint32_t)(a + 8u < a);
        }
        verts = MEM32(B + 0x12920u);
    } else {
        if (!(fl & 0x2000u)) {
            hle_touch(B + 0x129ACu, 4);
            MEM32(B + 0x129ACu) = MEM32(B + 0x128F0u);
        }
        verts = MEM32(mesh);
    }
    const uint32_t idx = MEM32(mesh + 4), ni = MEM32(mesh + 0x10);
    hle_touch(B + 0x12914u, 8);
    MEM32(B + 0x12918u) = n;
    MEM32(B + 0x12914u) = ni;
    if (!n) {
        g_eax = idx, g_ecx = verts, g_edx = ni, g_ebx = MEM32(sp - 0x24);
        hle_flags_test(0);                      /* test ebx, ebx */
        g_ebp = MEM32(sp - 4);
        g_esp = sp + 4;                         /* mov esp, ebp; pop ebp; ret */
        return 1;
    }
    const uint32_t s = sp - 0x38;               /* the five arguments, then the call */
    MEM32(s) = dev, MEM32(s + 4) = verts, MEM32(s + 8) = n, MEM32(s + 0xc) = idx, MEM32(s + 0x10) = ni;
    MEM32(s - 4) = RECOMP_RETADDR;
    g_eax = ni, g_ecx = n, g_edx = MEM32(dev), g_ebx = n, g_ebp = sp - 4, g_esp = s - 4;
    {                                           /* add esp, -0x14: the flags the method starts from */
        const uint32_t e = sp - 0x24;
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFECu, g_flag_cf = (uint32_t)(e + 0xFFFFFFECu < e);
    }
#ifdef SR2_FREEZE_SCENERY
    if (!br)
        d3d_static_hint(verts, verts + 32u * n, idx, idx + 2u * ni);
#endif
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
#ifdef SR2_FREEZE_SCENERY
    if (!br)
        d3d_static_hint(0, 0, 0, 0);
#endif
    g_ebx = MEM32(g_esp);                       /* mov ebx, [esp] */
    g_ebp = MEM32(sp - 4);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000db40 (this, mesh), stdcall 8: the device [0x1001274c]'s
 * method +0x148 (stdcall: device, the matrix [0x10012c68]), then the mesh
 * drawn by its type (+0x18): 0xa 0x1000d440, 0xb 0x1000d320, 1 0x1000d1f0,
 * else 0x1000d290 (cdecl, the mesh). ~135 calls a race frame (~210 in the
 * dense scenery's slow frames). Its frame: ebp at sp-4, the method's two
 * arguments at sp-0x14 (esp at sp-0x14 after sub esp, 8 and add esp, -8),
 * then the mesh 8 bytes below where the method left esp. Registers as the
 * callees leave them, eax the mesh and edx its type when the draw is
 * called, the flags of the last add esp, 8. A 0xa mesh goes straight to
 * 0x1000d440's routine (hle_d440; the lifted function when it declines),
 * without the lifted entry and the module's dispatcher. Writes only the
 * stack. (2026-11-05: the slow frames draw more meshes; rules.md « Game HLE ».) */
static void db40_call(uint32_t s, recomp_func_t fn, int (*native)(void))
{
    MEM32(s - 4) = RECOMP_RETADDR;
    g_esp = s - 4;
    const uint32_t caller = g_cur_func;
#ifndef SR2_GAME_HLE_CHECK
    if (!(native && native()))
#else
    (void)native;                               /* checked builds: through the lifted entry (its own check) */
#endif
        fn();
    g_cur_func = caller;
}

static int hle_db40(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t dev = MEM32(B + 0x1274Cu), vt = MEM32(dev), mat = MEM32(B + 0x12C68u);
    recomp_func_t m148 = 0;
    RECOMP_RESOLVE(MEM32(vt + 0x148u), m148);
    if (!m148)
        return 0;                               /* before anything is written */
    MEM32(sp - 4) = g_ebp;                      /* push ebp; mov ebp, esp; sub esp, 8; add esp, -8 */
    MEM32(sp - 0x10) = mat, MEM32(sp - 0x14) = dev;
    g_ebp = sp - 4, g_eax = vt, g_edx = dev;
    {
        const uint32_t e = sp - 0xC;
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(e + 0xFFFFFFF8u < e);
    }
    db40_call(sp - 0x14, m148, 0);
    const uint32_t mesh = MEM32(sp + 8), type = MEM32(mesh + 0x18);
    recomp_func_t fn = type == 0xA ? sub_1000D440 : type == 0xB ? sub_1000D320 : type == 1 ? sub_1000D1F0 : sub_1000D290;
    const uint32_t e = g_esp, s = e - 8;        /* add esp, -8; mov [esp], eax; call */
    MEM32(s) = mesh;
    g_eax = mesh, g_edx = type;
    g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(e + 0xFFFFFFF8u < e);
    db40_call(s, fn, type == 0xA ? hle_d440 : 0);
    {                                           /* add esp, 8; mov esp, ebp; pop ebp; ret 8 */
        const uint32_t a = g_esp;
        g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 8, g_flag_cf = (uint32_t)(a + 8u < a);
    }
    g_ebp = MEM32(sp - 4);
    g_esp = sp + 0xC;
    return 1;
}

/* MGameGL:0x10003a80 (a1, out, in), stdcall 0xc: not the game's code but
 * sr2-patcher's widescreen projection (its .sr2 section at BASE + 0x98000 =
 * X, MIT; asm/wide.asm): its entry jumps to the patch, which locates itself
 * (0x1009801e: ebx X, ebp BASE), calls the original projection 0x10003a88
 * (eax in, ecx out: SSE with rcpss, left to its lifted code for the
 * estimate's bits) and keeps out's two words at X+0x718; then the screen's
 * size from the module cached at X+0x7c8 (+0x123fc, +0x12400, fild, as floats
 * at X+0x7cc, X+0x7d0), and when the width is above the float at X+0x7a8
 * (0x10098070: fcomp, sahf, jbe) out is moved to the wider screen with three
 * factors (0x1009808c: s0 = h / [X+0x7ac], s1 = (w - h * [X+0x7b4]) *
 * [X+0x7b8], s2 = (w / [X+0x7a8]) / s0, on the stack): x = (x - cx) * s2 + (cx -
 * s1) / s0, y = (y - cy) * s2 + cy / s0 (cx, cy at BASE + 0x128d0/0x128cc).
 * Then its log (0x100985d0), off: cmp [X+0x702], 0. Declined while the module
 * is not cached (the first call, an import call) or the log is on. Every
 * stack slot as the patch leaves it, the x87 through the runtime's own
 * primitives, eax RECOMP_RETADDR when moved (0x1009808c pops its return
 * address) or as fnstsw leaves it, ecx out, the flags of that cmp.
 * ~110 calls a frame in the 10-year championship's longest course (2026-11-05:
 * ~2 ms a frame on the console with 0x1009808c). */
static int hle_3a80(void)
{
    const uint32_t B = BASE_MGameGL, X = B + 0x98000u, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t h = MEM32(X + 0x7C8u);
    if (!h || MEM32(X + 0x702u))
        return 0;
    const uint32_t a1 = MEM32(sp + 4), out = MEM32(sp + 8), in = MEM32(sp + 0xc);
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp;
    MEM32(sp - 4) = ebx0, MEM32(sp - 8) = ebp0;  /* push ebx; push ebp */
    MEM32(sp - 0xc) = RECOMP_RETADDR;           /* call 0x1009801e; its call 0x10098023 */
    MEM32(sp - 0x10) = X + 0x23u;
    g_ebx = X, g_ebp = B;
    MEM32(sp - 0xc) = in, MEM32(sp - 0x10) = out, MEM32(sp - 0x14) = a1;   /* the three arguments again */
    g_eax = in, g_ecx = out, g_edx = B + 0x3A88u;
    MEM32(sp - 0x18) = RECOMP_RETADDR;          /* call edx: the original projection */
    g_esp = sp - 0x18;
    hle_touch(out, 8);                          /* written by it (out may be the input: the check puts it back) */
    {
        const uint32_t caller = g_cur_func;
        sub_10003A88();
        g_cur_func = caller;
    }
    g_ecx = out;
    hle_touch(X + 0x718u, 8);
    MEM32(X + 0x718u) = MEM32(out), MEM32(X + 0x71Cu) = MEM32(out + 4);
    MEM32(sp - 0xc) = RECOMP_RETADDR, MEM32(sp - 0x10) = RECOMP_RETADDR;   /* call 0x10098070; call 0x10098033 */
    hle_touch(X + 0x7CCu, 8);
    fp_push_impl(g_st, &g_fp_top, (double)(int32_t)MEM32(h + 0x123FCu));
    hle_put_f32(X + 0x7CCu, (float)fp_pop_impl(g_st, &g_fp_top));
    fp_push_impl(g_st, &g_fp_top, (double)(int32_t)MEM32(h + 0x12400u));
    hle_put_f32(X + 0x7D0u, (float)fp_pop_impl(g_st, &g_fp_top));
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7CCu));
    const int c = FPU_CMP(g_st[0], (double)hle_f32(X + 0x7A8u));
    fp_pop_impl(g_st, &g_fp_top);
    g_eax = (h & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
    if (c == 1) {                               /* wider than the original: moved */
        MEM32(sp - 0xc) = RECOMP_RETADDR;       /* call 0x1009808c: pop eax; sub esp, 0xc */
        g_eax = RECOMP_RETADDR;
        const uint32_t f = sp - 0x14;
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7D0u));
        g_st[0] /= (double)hle_f32(X + 0x7ACu);
        hle_put_f32(f, (float)g_st[0]);         /* fst [esp]: s0 */
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7D0u));
        g_st[0] *= (double)hle_f32(X + 0x7B4u);
        g_st[0] = (double)hle_f32(X + 0x7CCu) - g_st[0];
        g_st[0] *= (double)hle_f32(X + 0x7B8u);
        hle_put_f32(f + 4, (float)fp_pop_impl(g_st, &g_fp_top));   /* s1 */
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7CCu));
        g_st[0] /= (double)hle_f32(X + 0x7A8u);
        {
            const double v = fp_pop_impl(g_st, &g_fp_top);   /* fdivrp st(1) */
            g_st[0] = v / g_st[0];
        }
        hle_put_f32(f + 8, (float)fp_pop_impl(g_st, &g_fp_top));   /* s2 */
        for (int k = 0; k < 2; k++) {
            const uint32_t o = out + 4u * (uint32_t)k, cxy = B + (k ? 0x128CCu : 0x128D0u);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(o));
            g_st[0] -= (double)hle_f32(cxy);
            g_st[0] *= (double)hle_f32(f + 8);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(cxy));
            if (!k)
                g_st[0] -= (double)hle_f32(f + 4);
            g_st[0] /= (double)hle_f32(f);
            {
                const double v = fp_pop_impl(g_st, &g_fp_top);   /* faddp st(1) */
                g_st[0] += v;
            }
            hle_put_f32(o, (float)fp_pop_impl(g_st, &g_fp_top));
        }
    }
    MEM32(sp - 0xc) = RECOMP_RETADDR;           /* call 0x100985d0: its log off */
    g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = 0, g_flag_cf = 0;
    g_ebp = ebp0, g_ebx = ebx0;                 /* pop ebp; pop ebx; ret 0xc */
    g_esp = sp + 0x10;
    return 1;
}

static const hle_entry hle_table[] = {
    {0x10003A80u, hle_3a80, sub_10003A80},
    {0x10003BF0u, hle_bf0, sub_10003BF0},
    {0x10003E30u, hle_e30, sub_10003E30},
    {0x1000C2D0u, hle_c2d0, sub_1000C2D0},
    {0x1000C5F0u, hle_c5f0, sub_1000C5F0},
    {0x1000C700u, hle_c700, sub_1000C700},
    {0x1000C850u, hle_c850, sub_1000C850},
    {0x1000C870u, hle_c870, sub_1000C870},
    {0x1000CCE0u, hle_cce0, sub_1000CCE0},
    {0x1000D440u, hle_d440, sub_1000D440},
    {0x1000DB40u, hle_db40, sub_1000DB40},
};

HLE_DISPATCH(sr2_hle_MGameGL, "MGameGL")
