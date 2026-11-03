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
static int hle_e30(void)
{
    const uint32_t sp = g_esp;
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

static const hle_entry hle_table[] = {
    {0x10003BF0u, hle_bf0, sub_10003BF0},
    {0x10003E30u, hle_e30, sub_10003E30},
    {0x1000C5F0u, hle_c5f0, sub_1000C5F0},
    {0x1000C850u, hle_c850, sub_1000C850},
};

HLE_DISPATCH(sr2_hle_MGameGL, "MGameGL")
