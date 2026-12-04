/* MGameGL/lighting_defer.c — the vertex loop's lighting on the render thread
 * (SR2_DEFER_LIGHT, D14): the snapshot, the pure lighting, the GPU uniforms.
 * Not Game HLE routines: called by 0x1000cce0's shim and by src/dx6.
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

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
    float l2[3], k2;                            /* 0x1000c700's second term: [BASE + 0x12880], BASE + 0x113d0;
                                                   kinds 6, 7 (0x1000c680): [BASE + 0x12880], BASE + 0x113b0 */
    uint32_t mask2;                             /* its mask, BASE + 0x113c0 */
    uint8_t smin[16];                           /* its floor, BASE + 0x129d0; kinds 6, 7: BASE + 0x129b0 */
    uint32_t tg;                                /* 0x1000cd30's loop (the cars' bodies): u, v made as 0x1000cbe0 makes them */
    float tgT[8], tgP[4];                       /* the current matrix's columns 0 and 1 (rows 0-3), [B+0x1290c]'s four */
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

/* 0x1000c680's colour (the specular: the normal · the second light, + k, × the parameters' +0x2c,
 * + their +0x20.., floored, packed without +0x30), from the snapshot (kinds 6, 7) */
static uint32_t c680_pure(const lsnap *S, const uint8_t *v)
{
    float x0 = sf(v, 0xc) * S->l2[0];
    const float x1 = sf(v, 0x10) * S->l2[1], x2 = sf(v, 0x14) * S->l2[2];
    x0 = x0 + x1;
    x0 = x0 + x2;
    x0 = x0 + S->k2;
    x0 = x0 * sf(S->q, 0x2c);
    float r[3];
    for (int k = 0; k < 3; k++) {
        const float a = (float)(x0 + sf(S->q, 0x20 + 4u * (uint32_t)k));
        r[k] = (float)sse_maxf(a, sf(S->smin, 4u * (uint32_t)k));
    }
    const uint32_t a = (uint32_t)cvt_m((double)r[0], S->mxcsr), b = (uint32_t)cvt_m((double)r[1], S->mxcsr);
    const uint32_t c = (uint32_t)cvt_m((double)r[2], S->mxcsr);
    return (a << 16) | c | (b << 8);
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

/* the most point lights a snapshot carries (a global, owner 2026-11-14: one place to set
 * it; read once, at the first snapshot, which sizes its buffer). The town course
 * (arcade_v2's race 4, champ10_1's race 4) has up to 72 on at once
 * (study/arcade-v2-town.md); a loop over more is lit on the game's core as before,
 * every vertex through every light: with 64 those loops were most of mesh_draw's extra
 * time there */
uint32_t sr2_light_snap_max = 256;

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
    float w[S->nl ? S->nl : 1];                 /* S->nl <= sr2_light_snap_max (light_snapshot_size) */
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
/* 0x1000cbe0's texture coordinates from the source's position (hle_cbe0's operations, in its order) */
static void cbe0_pure(const lsnap *S, const uint8_t *src, uint8_t *v)
{
    const float x = sf(src, 0), y = sf(src, 4), z = sf(src, 8);
    float a0 = (float)(x * S->tgT[0]), a1 = (float)(y * S->tgT[1]), a2 = (float)(z * S->tgT[2]);
    float b0 = (float)(x * S->tgT[4]), b1 = (float)(y * S->tgT[5]), b2 = (float)(z * S->tgT[6]);
    a0 = (float)(a0 + S->tgT[3]), a1 = (float)(a1 + a2);
    b0 = (float)(b0 + S->tgT[7]), b1 = (float)(b1 + b2);
    a0 = (float)(a0 + a1), b0 = (float)(b0 + b1);
    a0 = (float)(a0 * S->tgP[0]), b0 = (float)(b0 * S->tgP[2]);
    const float u = (float)(a0 + S->tgP[1]), w = (float)(S->tgP[3] - b0);
    memcpy(v + 0x18, &u, 4), memcpy(v + 0x1c, &w, 4);
}

static void light_vertex(const void *snap, uint8_t *v)
{
    const lsnap *S = (const lsnap *)snap;
    uint8_t src[32];
    memcpy(src, v, 32);
    if (S->tg)
        cbe0_pure(S, src, v);
    if (S->kind == 6 || S->kind == 7) {         /* 0x1000c890 / c8b0: c680's colour, then +0x30 | 0xffffff */
        const uint32_t col = c680_pure(S, src), w = su(S->q, 0x30) | 0x00FFFFFFu;
        memcpy(v + 0x10, &col, 4);
        memcpy(v + 0x14, &w, 4);
    } else if (S->kind == 4 || S->kind == 5) {  /* 0x1000c830 / c840: c700's two colours */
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
D3D_CAP_NAME(light_vertex)                     /* the draw capture: named (src/dx6/d3d/drawcap.c) */

/* the snapshot as the GPU's lighting (hal.h hal_light): 1, or 0 or less when the GPU
 * cannot make it, the negative value saying why (src/dx6/d3d.c counts them, 2026-12-04):
 * -1 texture coordinates made on the CPU (tg), -2 kinds 1-2 with an alpha word with other
 * bits than the alpha or a mask other than the absolute value's, -3 the same for kinds 4-5,
 * -4 another kind (or kinds 6-7, the specular, with light_spec=0), -5 more point lights on than HAL_LIGHTS_MAX.
 * sphere: NULL, or the draw's vertices' bounding sphere (x, y, z, radius, in the vertices'
 * own space): a point light whose reach that sphere does not touch is left out
 * (`light_cull`, 2026-12-04). It is exact: 0x1000c2d0 gives a light a weight only when
 * d² < its reach squared (+0x30), d the vertex's position through the matrix (S->mat) less
 * the light's; a light out of reach of every vertex adds nothing to any of them, and the
 * per-colour counts (n0, n1: the clamp) see no light either way. The test is in double with
 * margins (the game's d² is a float sum; p and d carry the coordinates' own rounding) */
static int light_reach_far(const double *c, double r, const uint8_t *P)
{
    const double dx = c[0] - (double)sf(P, 0), dy = c[1] - (double)sf(P, 4), dz = c[2] - (double)sf(P, 8);
    const double reach2 = (double)sf(P, 0x30);
    /* the game's p and d are floats: an absolute error up to a few ulps of the coordinates' size */
    const double mag = fabs(c[0]) + fabs(c[1]) + fabs(c[2]) + fabs((double)sf(P, 0)) + fabs((double)sf(P, 4)) +
                       fabs((double)sf(P, 8)) + r;
    const double d = sqrt(dx * dx + dy * dy + dz * dz) - r - 1e-5 * mag;
    if (!(reach2 >= 0) || !(d > 0))             /* NaN, or the sphere touching the light: kept */
        return 0;
    return d * d > reach2 * 1.001 + 1e-6;
}

static int light_spec_gpu(void)                /* `light_spec` (hal_option, 1; 0: kinds 6-7 lit on the CPU, as before) */
{
    static int on = -1;
    if (on < 0)
        on = hal_option("light_spec", 1) != 0;
    return on;
}

static int light_to_gpu(const void *snap, hal_light *L, const float *sphere)
{
    const lsnap *S = (const lsnap *)snap;
    /* the sphere through the matrix (p = x row0 + y row1 + z row2 + row3, as c2d0_pure): its
     * centre moved, its radius times the 3x3's Frobenius norm (at least its largest stretch) */
    double wc[3], wr = 0;
    int cull = 0;
    if (sphere && S->nl > HAL_LIGHTS_MAX) {
        double fro = 0;
        for (int k = 0; k < 3; k++) {
            wc[k] = (double)sf(S->mat, 0x30 + 4u * (uint32_t)k);
            for (int r = 0; r < 3; r++) {
                const double m = (double)sf(S->mat, 16u * (uint32_t)r + 4u * (uint32_t)k);
                wc[k] += (double)sphere[r] * m;
                fro += m * m;
            }
        }
        wr = (double)sphere[3] * sqrt(fro) * 1.0001;
        cull = isfinite(wc[0]) && isfinite(wc[1]) && isfinite(wc[2]) && isfinite(wr);
    }
    /* the texture coordinates of 0x1000cbe0 (cbe0_pure) as two planes: u = P0 (T0 x + T1 y + T2 z + T3) + P1,
     * v = P3 - P2 (T4 x + T5 y + T6 z + T7); the GPU rounds once, the game at each operation (picture only).
     * `light_tg` (hal_option, 1; 0: these draws lit on the CPU, as before 2026-12-04) */
    static int tg_gpu = -1;
    if (tg_gpu < 0)
        tg_gpu = hal_option("light_tg", 1) != 0;
    if (S->tg && !tg_gpu)
        return -1;                              /* the coordinates made on the render thread's CPU (light_vertex) */
    L->tg = (uint8_t)(S->tg != 0);
    if (S->tg) {
        const float *T = S->tgT, *P = S->tgP;
        L->tgu[0] = P[0] * T[0], L->tgu[1] = P[0] * T[1], L->tgu[2] = P[0] * T[2], L->tgu[3] = P[0] * T[3] + P[1];
        L->tgv[0] = -P[2] * T[4], L->tgv[1] = -P[2] * T[5], L->tgv[2] = -P[2] * T[6], L->tgv[3] = P[3] - P[2] * T[7];
    }
    const uint32_t q30 = su(S->q, 0x30);
    /* kinds 1, 2 (0x1000c850 / c870): c5f0's colour; 4, 5 (c830 / c840): c700's two colours;
     * 3 (c810): the source's colours; 6, 7 (c890 / c8b0): c680's; then the point lights for 2,
     * 3, 5 and 7 (kind_lights) */
    if (S->kind == 1 || S->kind == 2) {
        if ((q30 & 0x00FFFFFFu) || S->mask != 0x7FFFFFFFu)
            return -2;
        L->kind = 0;
    } else if (S->kind == 4 || S->kind == 5) {
        if ((q30 & 0x00FFFFFFu) || S->mask2 != 0x7FFFFFFFu)
            return -3;
        L->kind = 1;
        L->dir2[0] = S->l2[0], L->dir2[1] = S->l2[1], L->dir2[2] = S->l2[2], L->dir2[3] = S->k2;
        for (int k = 0; k < 3; k++)
            L->base2[k] = sf(S->q, 0x20 + 4u * (uint32_t)k), L->minv2[k] = sf(S->smin, 4u * (uint32_t)k);
        L->base2[3] = sf(S->q, 0x2c), L->minv2[3] = 0;
    } else if (S->kind == 3)
        L->kind = 2;
    else if ((S->kind == 6 || S->kind == 7) && light_spec_gpu()) {
        /* 0x1000c890 / c8b0 (`light_spec`, 2026-12-04): c680's colour (c700's second term, the
         * same inputs: l2, k2, the parameters' +0x20.. and +0x2c, the floor smin) as the diffuse
         * with alpha 0, the specular +0x30 | 0xffffff (white, the parameters' alpha), then the
         * point lights for 7 */
        L->kind = 3;
        L->dir2[0] = S->l2[0], L->dir2[1] = S->l2[1], L->dir2[2] = S->l2[2], L->dir2[3] = S->k2;
        for (int k = 0; k < 3; k++)
            L->base2[k] = sf(S->q, 0x20 + 4u * (uint32_t)k), L->minv2[k] = sf(S->smin, 4u * (uint32_t)k);
        L->base2[3] = sf(S->q, 0x2c), L->minv2[3] = 0;
    } else
        return -4;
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
    if (kind_lights((int)S->kind) && S->f58)
        for (uint32_t i = 0; i < S->nl; i++) {
            const uint8_t *P = S->lights + 64u * i;
            const uint32_t fl = su(P, 0x1c);
            if (fl & 0x80000000u)
                continue;                       /* off: weight zero */
            if (cull && light_reach_far(wc, wr, P))
                continue;                       /* out of reach of every vertex of the draw: weight zero */
            if (n == HAL_LIGHTS_MAX) {          /* lit on the render thread's CPU instead (light_vertex) */
                static unsigned long over;
                if (pow2_hit(&over))
                    fprintf(stderr, "[hle] MGameGL: limit reached: %lu lit loops with more than HAL_LIGHTS_MAX (%d) point lights on, lit on the CPU\n",
                            over, HAL_LIGHTS_MAX);
                return -5;
            }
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
D3D_CAP_NAME(light_to_gpu)                     /* the draw capture: named (src/dx6/d3d/drawcap.c) */

/* the bytes of the snapshot of what the lighting reads now (light_snapshot_into), 0 when it
 * cannot be taken (more point lights than sr2_light_snap_max) */
#define LS_TEXGEN 0x100                         /* the kind's flag: 0x1000cd30's loop, its coordinates too */
static uint32_t light_snapshot_size(int kind)
{
    const uint32_t B = BASE_MGameGL;
    kind &= 0xFF;
    const uint32_t nl = kind_lights(kind) && MEM32(B + 0x12958u) ? MEM32(B + 0x1295Cu) : 0;
    if (nl > sr2_light_snap_max)
        return 0;
    return (uint32_t)sizeof(lsnap) + 64u * nl;
}

/* the snapshot written at dst, light_snapshot_size(kind) bytes (2026-11-20: straight into the
 * command list, d3d_defer_light's fill; it was made in a buffer of its own, then copied there) */
static void light_snapshot_into(void *dst, int kind)
{
    const uint32_t B = BASE_MGameGL;
    lsnap *S = (lsnap *)dst;
    S->tg = (kind & LS_TEXGEN) != 0;
    kind &= 0xFF;
    if (S->tg) {                                /* 0x1000cbe0's inputs: T = [B+0x12c68], P = [B+0x1290c] */
        const uint32_t T = MEM32(B + 0x12C68u), P = MEM32(B + 0x1290Cu);
        static const uint16_t off[8] = {0, 0x10, 0x20, 0x30, 4, 0x14, 0x24, 0x34};
        for (int k = 0; k < 8; k++)
            S->tgT[k] = hle_f32(T + off[k]);
        for (int k = 0; k < 4; k++)
            S->tgP[k] = hle_f32(P + 4u * (uint32_t)k);
    }
    S->kind = (uint32_t)kind, S->mxcsr = g_mxcsr;
    S->f58 = MEM32(B + 0x12958u), S->f54 = MEM32(B + 0x12954u);
    S->nl = kind_lights(kind) && S->f58 ? MEM32(B + 0x1295Cu) : 0;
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
    } else if (kind == 6 || kind == 7) {        /* 0x1000c680's inputs */
        const uint32_t l2 = MEM32(B + 0x12880u);
        S->l2[0] = hle_f32(l2), S->l2[1] = hle_f32(l2 + 4), S->l2[2] = hle_f32(l2 + 8);
        S->k2 = hle_f32(B + 0x113B0u);
        memcpy(S->smin, (const void *)ADDR(B + 0x129B0u), 16);
    }
    if (kind_lights(kind) && S->f58) {
        memcpy(S->mat, (const void *)ADDR(MEM32(B + 0x12C68u)), sizeof S->mat);
        memcpy(S->nbuf, (const void *)ADDR(MEM32(B + 0x12960u)), sizeof S->nbuf);
        memcpy(S->lights, (const void *)ADDR(MEM32(B + 0x12964u)), 64u * S->nl);
    }
}
#endif
