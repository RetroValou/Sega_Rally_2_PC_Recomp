/* src/game/sprites.c — the sprite pass's items (exe 0x454cf0): which items are drawn, and each
 * drawn item's three screen-space vertices, as the target computes them; then sr2-patcher's 2D
 * placement of the batch (MGameD3D 0x100170a7) when the screen is not 640x480. A kernel of the
 * readable layer (docs/readable-layer.md), included by its shim (src/hle/exe/sprites.c), which
 * uses it on the fast builds' native draw (docs/design.md D14): the culling on the game's thread,
 * the vertices on the render thread. Spec: docs/game/hle/exe/sprites.md « The native draw ».
 *
 * Nothing here reads guest memory: everything comes from a snapshot (sprite_snap) the shim fills
 * at the call, so the vertices can be made later on another core. Floating point as the target:
 * the 3D device's methods in SSE single precision (MGameGL), the exe's and the patcher's own
 * arithmetic on the x87 (double, rounded to float where they store). Compares as the target's
 * branches take them on NaN (noted where it matters). */
#ifndef SR2_GAME_SPRITES_C
#define SR2_GAME_SPRITES_C
#include <math.h>
#include <string.h>
#include "game.h"

/* what the pass reads, copied at the call */
typedef struct {
    float top[16];                  /* the 3D device's current matrix ([MGameGL + 0x12c68]): four rows */
    float near_m[16];               /* the pass's matrix for near items (object + 0x1ac + 64 index) */
    float z_near, z_far;            /* MGameGL + 0x128e0, + 0x128e4 */
    float side_k;                   /* + 0x12940: which side plane */
    float plane[4][2];              /* the planes at [+0x1289c], [+0x128a0], [+0x12898], [+0x12894] */
    float proj_k;                   /* + 0x128e8 */
    float proj_y1, proj_x1, proj_y2;/* + 0x128c4, + 0x128c8, + 0x128b8 */
    float cx, cy;                   /* + 0x128d0, + 0x128cc: the screen's centre */
    float size_a, size_b, size_c;   /* + 0x14d5c, + 0x128d8, + 0x14d64 */
    float depth_k;                  /* + 0x14d68 */
    int wide;                       /* sr2-patcher's projection moves the points (screen wider than wide_k) */
    float wide_w, wide_h;           /* its screen's size as floats */
    float wide_k, wide_hk, wide_b4, wide_b8;   /* its section's + 0x7a8, + 0x7ac, + 0x7b4, + 0x7b8 */
    float len2_max;                 /* exe 0x49b6bc */
    float z_min;                    /* 0x4953b0 */
    float near_len;                 /* 0x49d2b8 */
    float table_len;                /* 0x495368 */
    float z_bias, z_low;            /* 0x495314, 0x49533c */
    uint32_t colour[16];            /* the colours by distance ([[object + 0x1c]], 16 words) */
    int planes;                     /* the visibility test asked ([[0x50b108] + 0x44] & 6) */
    int round_mode;                 /* MXCSR's rounding (cvtss2si) */
    /* sr2-patcher's 2D placement (MGameD3D), on when the screen is not 640x480 */
    int place;
    int32_t scr_w, scr_h;           /* MGameD3D + 0x123fc, + 0x12400 */
    float pk08, pk0c, pk10, pk14;   /* its section's + 0x1f08, + 0x1f0c, + 0x1f10, + 0x1f14 */
} sprite_snap;

/* MGameGL 0x1000fa80: a point through four rows (SSE: (x row0 + row3) + (y row1 + z row2)) */
static inline void sp_transform(const float m[16], const float p[3], float out[4])
{
    for (int k = 0; k < 4; k++) {
        float a = p[0] * m[k];
        a = a + m[12 + k];
        float b = p[1] * m[4 + k];
        const float c = p[2] * m[8 + k];
        b = b + c;
        out[k] = a + b;
    }
}

/* MGameGL 0x10003da0 then 0x10003bf0: a view-space sphere against the near and far distances,
 * then the four side planes (comiss: an unordered compare sets CF, taken by jb, not by ja) */
static inline int sp_visible(const sprite_snap *s, float x, float y, float z, float r)
{
    const float z0 = z + r, z1 = z - r;
    if (!(z0 > s->z_near))
        return 0;
    if (z1 >= s->z_far)
        return 0;
    if (x > s->side_k) {
        const float a = x - r * s->plane[0][0], b = z * s->plane[0][1];
        if (a >= b)                         /* jb not taken */
            return 0;
    } else {
        const float a = x + r * s->plane[1][0], b = z * s->plane[1][1];
        if (!(a > b))                       /* ja not taken */
            return 0;
    }
    if (y >= s->side_k) {
        const float a = y - r * s->plane[2][0], b = z * s->plane[2][1];
        if (a >= b)
            return 0;
    } else {
        const float a = y + r * s->plane[3][0], b = z * s->plane[3][1];
        if (!(a > b))
            return 0;
    }
    return 1;
}

/* MGameGL 0x10003a80: the original projection 0x10003a88 (SSE, rcpss of z), then sr2-patcher's
 * move to the wider screen (x87; s0, s1, s2 stored as floats, s2 from s0 unrounded) */
static inline void sp_project(const sprite_snap *s, const float v[3], float out[2], float (*rcp)(float))
{
    const float r = rcp(v[2]) * s->proj_k;
    float y = v[1] * r, x = v[0] * r;
    y = y * s->proj_y1;
    x = x * s->proj_x1;
    y = y * s->proj_y2;
    x = x + s->cx;
    y = y + s->cy;
    out[0] = x, out[1] = y;
    if (!s->wide)
        return;
    const double s0d = (double)s->wide_h / (double)s->wide_hk;
    const float s0 = (float)s0d;
    const float s1 = (float)(((double)s->wide_w - (double)s->wide_h * (double)s->wide_b4) * (double)s->wide_b8);
    const float s2 = (float)(((double)s->wide_w / (double)s->wide_k) / s0d);
    out[0] = (float)(((double)x - (double)s->cx) * (double)s2 + ((double)s->cx - (double)s1) / (double)s0);
    out[1] = (float)(((double)y - (double)s->cy) * (double)s2 + (double)s->cy / (double)s0);
}

/* the culling of one item, A at `a` and B at `b` (exe 0x454cf0's tests): 1 drawn, its A through
 * the current matrix at va */
static inline int sprite_cull(const sprite_snap *s, const float a[3], const float b[3], float va[4])
{
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};     /* 0x46b730, SSE */
    const double len2 = (double)d[2] * d[2] + ((double)d[1] * d[1] + (double)d[0] * d[0]);   /* 0x46b7c0 */
    if (len2 > (double)s->len2_max)       /* je on « above » only: unordered is drawn */
        return 0;
    sp_transform(s->top, a, va);
    if (!((double)va[2] >= (double)s->z_min))
        return 0;
    if (s->planes && !sp_visible(s, va[0], va[1], va[2], 0.03f))
        return 0;
    return 1;
}

static inline int32_t sp_cvt(double v, int mode)      /* cvtss2si */
{
    double r;
    switch (mode) {
    case 1: r = floor(v); break;
    case 2: r = ceil(v); break;
    case 3: r = trunc(v); break;
    default: r = nearbyint(v); break;
    }
    if (!(r > -2147483649.0 && r < 2147483648.0))
        return (int32_t)0x80000000u;
    return (int32_t)r;
}

/* one drawn item's three vertices (XYZRHW, 32 bytes each: x, y, the depth, the size as rhw, the
 * colour; the rest left as it is in `out`), from its A through the matrix (va) and its B */
static inline void sprite_vertices(const sprite_snap *s, const float va[3], const float b[3], uint8_t *out,
                                   float (*rcp)(float))
{
    const float len = (float)sqrt((double)va[2] * va[2] + ((double)va[1] * va[1] + (double)va[0] * va[0]));
    float pa[2], pb[2], vb[4];
    sp_project(s, va, pa, rcp);
    const int near = !((double)len >= (double)s->near_len);
    sp_transform(near ? s->near_m : s->top, b, vb);
    sp_project(s, vb, pb, rcp);
    uint32_t colour;
    if (!((double)s->table_len >= (double)len))      /* past the table (or unordered): its last entry */
        colour = s->colour[15];
    else
        colour = s->colour[sp_cvt((double)len, s->round_mode) & 15];
    const double zz = (double)va[2] - (double)s->z_bias;
    const float zf = !(zz >= (double)s->z_low) ? 0.1f : (float)zz;
    const float size = (float)((double)s->size_c / ((((double)s->size_a / (double)s->proj_k) * (double)s->size_b) * (double)zf));
    const double fz = (double)s->z_far, nz = (double)s->z_near;
    const float depth = (float)((fz / (fz - nz)) * ((double)s->depth_k - nz / (double)zf));
    const float dx = (float)((double)pa[0] - (double)pb[0]);
    const double dyd = (double)pa[1] - (double)pb[1];
    const float dy = (float)dyd;
    const float q = (float)(dyd * (double)dy + (double)dx * (double)dx);
    double r = (double)rcp(sqrtf(q));                 /* 0x46b580 then 0x46b5a0 */
    if (near)
        r = r + r;
    const float x2 = (float)(r * (double)dy + (double)pa[0]), y2 = (float)((double)pa[1] - r * (double)dx);
    const float xs[3] = {pb[0], pa[0], x2}, ys[3] = {pb[1], pa[1], y2};
    for (int i = 0; i < 3; i++) {
        uint8_t *v = out + 0x20 * i;
        memcpy(v, &xs[i], 4), memcpy(v + 4, &ys[i], 4), memcpy(v + 8, &depth, 4), memcpy(v + 0xC, &size, 4);
        memcpy(v + 0x10, &colour, 4);
    }
}

/* sr2-patcher's 2D placement of a batch of n XYZRHW vertices (stride 32), for the sprite pass's
 * call (more than 4 vertices, its edge snapping off: the shim declines otherwise): the scale
 * h / k0c and the offset (w - scale k08) k10; a batch with vertices on both sides (x below k10
 * and x at or past k14) scaled by w / k08 across, else moved by the offset */
static inline void sprite_place(const sprite_snap *s, uint8_t *v, uint32_t n)
{
    if (!s->place)
        return;
    const double sc = (double)s->scr_h / (double)s->pk0c;
    const double off = ((double)s->scr_w - sc * (double)s->pk08) * (double)s->pk10;
    int left = 0, right = 0;
    for (uint32_t i = 0; i < n; i++) {
        float x;
        memcpy(&x, v + 32 * i, 4);
        if (!((double)x >= (double)s->pk10))
            left = 1;
        if ((double)x >= (double)s->pk14)
            right = 1;
    }
    const double across = (double)s->scr_w / (double)s->pk08;
    for (uint32_t i = 0; i < n; i++) {
        float x, y;
        memcpy(&x, v + 32 * i, 4), memcpy(&y, v + 32 * i + 4, 4);
        x = left && right ? (float)((double)x * across) : (float)((double)x * sc + off);
        y = (float)((double)y * sc);
        memcpy(v + 32 * i, &x, 4), memcpy(v + 32 * i + 4, &y, 4);
    }
}

/* the patcher's two values it keeps ([+0x1f4c], [+0x1f50]: the offset and the scale, as floats) */
static inline void sprite_place_kept(const sprite_snap *s, float *off, float *sc)
{
    const double scd = (double)s->scr_h / (double)s->pk0c;
    *off = (float)(((double)s->scr_w - scd * (double)s->pk08) * (double)s->pk10);
    *sc = (float)scd;
}

#endif
