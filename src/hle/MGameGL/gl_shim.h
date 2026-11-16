/* MGameGL/gl_shim.h — the SSE helpers MGameGL's shims share: movss, comiss,
 * the packed operations, horizontal sums, colour unpacking and clamping, each
 * as the lifted code does it. Included once, by MGameGL_hle.c, after
 * hle_common.h (static functions). */
#ifndef SR2_MGAMEGL_SHIM_H
#define SR2_MGAMEGL_SHIM_H

/* LIGHTPROOF study builds (platform/linux/lightproof.c): a draw that reads the light manager's
 * state reports it (1 mesh_draw, 2 the type-0xa draw, 3 the vertex loop, 4 the point lights,
 * 5 the faces); src/hle/MGameGL/lights.c's methods report their writes */
#ifdef SR2_LIGHTPROOF
void sr2_lp_read(int kind, uint32_t lit), sr2_lp_write(int kind);
#define LP_READ(k) sr2_lp_read(k, MEM32(BASE_MGameGL + 0x12958u))   /* with the lit count it sees */
#define LP_WRITE(k) sr2_lp_write(k)
#else
#define LP_READ(k) ((void)0)
#define LP_WRITE(k) ((void)0)
#endif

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
#endif
