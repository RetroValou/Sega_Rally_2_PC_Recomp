/* d3d/occ.c — the hidden draws (`vis_occ`, owner 2026-11-30; fast builds only, D14: picture only).
 * Part of d3d/cull.c, included there (one translation unit with d3d.c); never compiled alone.
 *
 * What it removes: frozen meshes inside the view but wholly behind other geometry. The owner's
 * measurement (performance-facts §4z17): at Enhanced 150 %, 27 % of a heavy race frame's draws,
 * 66 a frame, all through the whole chain for no pixel.
 *
 * How, a frame early on core 2 (« un peu large »):
 *   - frame N, core 0: each frozen draw that passed the box test is noted (cl_skip): its freeze id,
 *     its world, view x projection and clip volume (kept once while they stay; core 2 multiplies them),
 *     and, when it draws
 *     opaque (no blending, no colour key, the depth tested and written) and was drawn, its vertices
 *     and indices as an occluder; its matrix with the viewport's clip volume folded in (the game's
 *     is a small window: x over -0.03 to 0.03 on champ10_1);
 *   - at the present, the notes go to core 2 (the auxiliary worker), which draws the occluders'
 *     triangles into a coarse depth buffer (OC_W x OC_H, each texel the nearest 1/w at its centre,
 *     edge functions stepped: no division a texel), then makes each texel the farthest of its 3 x 3 neighbours (an occluder's edge gives
 *     nothing: a gap narrower than a texel is never taken as covered), then tests each noted mesh's
 *     box: its eight corners projected, the rectangle they cover grown by a margin, its nearest w
 *     brought nearer by a margin; hidden when every texel of the rectangle holds an occluder nearer
 *     than that. The margins come from the mesh's own motion on the screen between the frames before
 *     (its rectangle and w then, kept per id): 1.5 times that motion, plus vis_occ_px texels (1)
 *     and 6 % of its w; a mesh not seen the frame before gets no verdict. A mesh drawn twice in a
 *     frame (two places) gets none either; a corner behind the eye, a rectangle leaving the screen:
 *     not hidden;
 *   - frame N+1, core 0: a frozen draw whose id core 2 found hidden at frame N (and only N: the
 *     verdicts of the frame just before, published when the job ends) is not sent. It is still noted
 *     as tested (not as an occluder), so it is tested again at the next job.
 * The same job makes the other verdicts (2026-11-30): outside the view (vis_box: every corner past one
 * plane, the side planes moved out by the margin, the far plane by 1 % of the depth and the motion in
 * linear w: a margin on z / w is far too wide out there) and past the draw limit's cut (cull.c). Each
 * verdict is kept by slot: the mesh and its rank among the frame's draws of it (trees, posts: one mesh
 * drawn in many places), with the place it was judged at (its world's translation); core 0 takes it
 * only for a draw at that place (within 5 % of its distance and a unit), as the ranks may change order.
 * PC, champ10_1 with 211 shots: 100 %, vis_box alone, every shot equal; Enhanced 150 %, all on, 4 shots
 * of 211 differ by 7-141 pixels (a palm's leaf tip, a fence: barely visible through foliage).
 * Core 2's work is bounded (vis_occ_tris, 1 500 triangles a job, the largest occluders first; the rest are not drawn as
 * occluders: fewer hidden, never more); an occluder whose box covers fewer than vis_occ_area texels
 * (64; 16 until the console's run139: core 2's job took 9 ms) on the screen is left out (far meshes: many triangles, little hidden). Guest memory is only read there: frozen meshes' vertices,
 * which the game does not change (d3d/freeze.c), and the boxes (cl.b) of ids it has seen. */
#define OC_W 80                                 /* 8 x 8 pixels of 640 x 480 a texel */
#define OC_H 60
#define OC_RECS 4096u
#define OC_WORLDS 1024u
#define OC_VERTS 65536u
#define OC_K 8u                                 /* the draws of one mesh in a frame told apart (its instances) */
typedef struct {
    uint32_t verts, idx;                        /* guest: the positions (stride bytes apart), the u16 indices or 0 */
    uint16_t nv, ni;
    uint8_t stride, prim, zs, pad;              /* zs: cl_opaque of its state (1 depth-tested, 3 an occluder) */
} cl_mesh;
typedef struct {
    uint32_t verts, idx;
    uint16_t id, world, nv, ni;
    uint8_t stride, prim, occ, zs;              /* zs: cl_opaque (0: may show through, never hidden) */
    uint32_t slot;                              /* id x OC_K + its rank among the frame's draws of that mesh */
} oc_rec;
typedef struct {
    oc_rec r[OC_RECS];
    float w[OC_WORLDS][16];                     /* the worlds noted; core 2 makes each one world x vp, the clip folded */
    float clip[OC_WORLDS][4];
    uint8_t vpi[OC_WORLDS];                     /* the view x projection each was drawn with: vp[vpi] */
    float vp[16][16];
    uint32_t nvp;
    uint32_t n, nw, frame, epoch;
    uint32_t all, cand;                         /* the frame's draws as the limit counts them, and its candidates */
} oc_snap;
static struct {
    int asked, px, tris, area;
    oc_snap *s;                                 /* two: core 0 fills s[fill], core 2 reads the other */
    int fill, busy;
    uint32_t vpgen;                             /* core 0: cl.vpgen when the last world was noted */
    int vpnew;                                  /* core 0: a view x projection noted since the last world */
    uint32_t frame;                             /* core 0: the frame being noted */
    uint32_t ready;                             /* the frame whose verdicts are published (release by core 2) */
    struct oc_sl { uint32_t verd; float t[3]; } *sl;   /* per slot, one 16-byte line: the verdict's frame << 2 | 1 outside,
                                                   2 hidden, 3 past the cut; its world's translation when judged */
    uint64_t s_moved;                           /* core 0: verdicts refused, the instance elsewhere */
    float cut;                                  /* core 2: the draw limit's depth (inf: none) */
    float *cd;                                  /* core 2: the candidates' depths, and a copy to select in */
    uint32_t *cid, *ord;
    float *oarea;
    float (*ct)[3];
    /* core 2's own */
    float m[OC_WORLDS][16];                     /* the job's matrices */
    float zb[OC_H][OC_W], ze[OC_H][OC_W];      /* 1/w; ze the first erosion pass, then zb the eroded buffer */
    float (*sv)[3];                             /* the occluder's vertices: x, y in texels, 1/w (or w < 0: behind) */
    struct oc_hist { float x0, y0, x1, y1, w; uint32_t frame; } *hist;   /* by slot */
    /* counts */
    uint64_t s_outv, s_stale, s_cpu, s_jobs, s_late, s_tested, s_hidden, s_used, s_tris, s_ns, s_verts, s_small, s_ns_v, s_ns_r, s_ns_t;
} oc;

static int oc_init(void)
{
    if (oc.asked)
        return oc.s != NULL;
    oc.asked = 1;
    if (!(cl.box || cl.occ || cl.limit) || !cl.b)
        return 0;
    oc.px = hal_option("vis_occ_px", 1);
    oc.tris = hal_option("vis_occ_tris", 1500);
    oc.area = hal_option("vis_occ_area", 64);
    oc.s = calloc(2, sizeof *oc.s);
    oc.sl = calloc((size_t)cl.b_n * OC_K, sizeof *oc.sl);
    oc.cd = malloc(2 * OC_RECS * sizeof *oc.cd);
    oc.cid = malloc(OC_RECS * sizeof *oc.cid);
    oc.ord = malloc(OC_RECS * sizeof *oc.ord);
    oc.oarea = malloc(OC_RECS * sizeof *oc.oarea);
    oc.ct = malloc(OC_RECS * sizeof *oc.ct);
    oc.cut = __builtin_inff();
    oc.hist = calloc((size_t)cl.b_n * OC_K, sizeof *oc.hist);
    oc.sv = malloc(OC_VERTS * sizeof *oc.sv);
    if (!oc.s || !oc.sl || !oc.hist || !oc.sv || !oc.cd || !oc.cid || !oc.ct || !oc.ord || !oc.oarea) {
        fprintf(stderr, "[cull] vis_occ: no memory, off\n");
        free(oc.s), oc.s = NULL, cl.occ = 0;
        return 0;
    }
    oc.frame = 2;
    fprintf(stderr, "[cull] vis_occ: the frozen meshes hidden behind the opaque ones found on the auxiliary worker a frame "
            "early (%dx%d depth, margin %d texels, %d triangles at most)\n", OC_W, OC_H, oc.px, oc.tris);
    return 1;
}

/* core 0: core 2's verdict on the mesh at the frame just before (published): 0 none, 1 outside the
 * view, 2 hidden, 3 past the draw limit's cut */
/* core 0: this draw's slot: its mesh and its rank among the frame's draws of that mesh (a mesh drawn in
 * several places: trees, posts, banners; the game's order of them is the same frame to frame; a rank
 * that changed shows as a jump of its rectangle, and gets no verdict: occ.c's oc_run) */
static inline uint32_t oc_slot(uint32_t id)
{
    struct cl_idn *n = &cl.idn[id];
    if (n->kf != oc.frame)
        n->kf = oc.frame, n->kn = 0;
    const uint32_t k = n->kn;
    n->kn = (uint8_t)(k < 255 ? k + 1 : k);
    return k < OC_K ? id * OC_K + k : UINT32_MAX;
}

static inline uint32_t oc_verdict(uint32_t slot, const float *w)
{
    if (slot == UINT32_MAX)
        return 0;
    const uint32_t r = __atomic_load_n(&oc.ready, __ATOMIC_ACQUIRE);
    if (!r || r + 1 != oc.frame) {
        oc.s_stale++;
        return 0;
    }
    const struct oc_sl *q = &oc.sl[slot];
    const uint32_t v = q->verd;
    if (v >> 2 != r)
        return 0;
    /* the same instance: its place (the world's translation, in the view) within 5 % of its distance and
     * a unit of where it was judged (2026-11-30: a tree's instances drawn in another order took one
     * another's verdict, a whole tree missing in two shots of 211) */
    const float *t = q->t;
    const float dx = w[12] - t[0], dy = w[13] - t[1], dz = w[14] - t[2];
    const float d2 = dx * dx + dy * dy + dz * dz, far2 = t[0] * t[0] + t[1] * t[1] + t[2] * t[2];
    if (d2 > 0.0025f * far2 + 1.0f) {
        oc.s_moved++;
        return 0;
    }
    return v & 3u;
}

/* core 0: a frozen draw that passed the box test, its world w and clip volume c; drawn: it will write
 * its depth. The world is noted once while it stays the same; core 2 makes world x view x projection
 * with the clip volume folded in (x and y over [-1, 1] on the viewport: the game's own volume is a
 * small window, -0.03 to 0.03 in x on champ10_1) */
static void oc_note(uint32_t id, uint32_t slot, const float *w, const cl_mesh *m, const float *c, int drawn)
{
    oc_snap *s = &oc.s[oc.fill];
    if (s->n >= OC_RECS || slot == UINT32_MAX)
        return;
    /* no memcpy / memcmp here (2026-11-30: on the Vita each small one is a call of fastmem.c's): words */
    if (oc.vpgen != cl.vpgen || !s->nvp) {
        if (s->nvp >= 16)
            return;
        float *o = s->vp[s->nvp++];
        for (int k = 0; k < 16; k++)
            o[k] = cl.vp[k];
        oc.vpgen = cl.vpgen;                    /* a new world entry below */
        oc.vpnew = 1;
    }
    int same = s->nw && !oc.vpnew;
    if (same) {
        const uint32_t *a = (const uint32_t *)(const void *)s->w[s->nw - 1], *b = (const uint32_t *)(const void *)w;
        const uint32_t *ca = (const uint32_t *)(const void *)s->clip[s->nw - 1], *cb = (const uint32_t *)(const void *)c;
        uint32_t d = (ca[0] ^ cb[0]) | (ca[1] ^ cb[1]) | (ca[2] ^ cb[2]) | (ca[3] ^ cb[3]);
        for (int k = 0; k < 16; k++)
            d |= a[k] ^ b[k];
        same = !d;
    }
    if (!same) {
        if (s->nw >= OC_WORLDS)
            return;
        float *o = s->w[s->nw];
        for (int k = 0; k < 16; k++)
            o[k] = w[k];
        for (int k = 0; k < 4; k++)
            s->clip[s->nw][k] = c[k];
        s->vpi[s->nw++] = (uint8_t)(s->nvp - 1);
        oc.vpnew = 0;
    }
    oc_rec *r = &s->r[s->n++];
    r->slot = slot, r->id = (uint16_t)id, r->world = (uint16_t)(s->nw - 1), r->zs = m ? m->zs : 0;
    r->occ = drawn && m && m->zs == 3 && (m->prim >= 4 && m->prim <= 6) && m->stride >= 12;
    if (r->occ)
        r->verts = m->verts, r->idx = m->idx, r->nv = m->nv, r->ni = m->ni, r->stride = m->stride, r->prim = m->prim;
}

/* ceil and floor of a float well inside int's range, without libm (a call on the Vita's VFP and on
 * x86 without SSE4.1: they were most of a triangle's cost) */
static inline int oc_ceil(float x)
{
    const int i = (int)x;
    return i + ((float)i < x);
}
static inline int oc_floor(float x)
{
    const int i = (int)x;
    return i - ((float)i > x);
}

/* core 2: a triangle into the depth buffer, which holds 1/w (the nearest: the largest; 0 nothing): the
 * texel centres covered, 1/w interpolated (linear on the screen), edge functions stepped a texel at a
 * time (no division in the loop) */
static void oc_tri(const float *a, const float *b, const float *c)
{
    float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    if (!(area > 1e-6f || area < -1e-6f))
        return;
    if (area < 0.0f) {                          /* one winding: every inside point has e0, e1, e2 >= 0 */
        const float *t = b;
        b = c, c = t, area = -area;
    }
    float mnx = a[0] < b[0] ? a[0] : b[0], mxx = a[0] > b[0] ? a[0] : b[0];
    float mny = a[1] < b[1] ? a[1] : b[1], mxy = a[1] > b[1] ? a[1] : b[1];
    mnx = c[0] < mnx ? c[0] : mnx, mxx = c[0] > mxx ? c[0] : mxx;
    mny = c[1] < mny ? c[1] : mny, mxy = c[1] > mxy ? c[1] : mxy;
    if (mxx < 0.0f || mxy < 0.0f || mnx > (float)OC_W || mny > (float)OC_H)
        return;
    /* the texel centres (k + 0.5) inside the box: none, nothing to do (most triangles far away) */
    if (mnx < -1e6f || mny < -1e6f || mxx > 1e6f || mxy > 1e6f)
        return;                                 /* far off the screen's side (int's range): no occluder */
    int x0 = oc_ceil(mnx - 0.5f), x1 = oc_floor(mxx - 0.5f);
    int y0 = oc_ceil(mny - 0.5f), y1 = oc_floor(mxy - 0.5f);
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > OC_W - 1 ? OC_W - 1 : x1, y1 = y1 > OC_H - 1 ? OC_H - 1 : y1;
    if (x0 > x1 || y0 > y1)
        return;
    /* E(p; u, v) = (v.x - u.x)(p.y - u.y) - (v.y - u.y)(p.x - u.x): e0 on b->c (a's weight), e1 c->a, e2 a->b */
    const float e0x = -(c[1] - b[1]), e0y = c[0] - b[0];
    const float e1x = -(a[1] - c[1]), e1y = a[0] - c[0];
    const float e2x = -(b[1] - a[1]), e2y = b[0] - a[0];
    const float inv = 1.0f / area;
    const float wx = (e1x * (b[2] - a[2]) + e2x * (c[2] - a[2])) * inv, wy = (e1y * (b[2] - a[2]) + e2y * (c[2] - a[2])) * inv;
    const float px0 = (float)x0 + 0.5f, py0 = (float)y0 + 0.5f;
    float r0 = e0y * (py0 - b[1]) + e0x * (px0 - b[0]);
    float r1 = e1y * (py0 - c[1]) + e1x * (px0 - c[0]);
    float r2 = e2y * (py0 - a[1]) + e2x * (px0 - a[0]);
    float rw = a[2] + wx * (px0 - a[0]) + wy * (py0 - a[1]);
    const float ex[3] = {e0x, e1x, e2x};
    const float rx[3] = {e0x != 0.0f ? -1.0f / e0x : 0.0f, e1x != 0.0f ? -1.0f / e1x : 0.0f, e2x != 0.0f ? -1.0f / e2x : 0.0f};
    for (int y = y0; y <= y1; y++) {
        /* the row's span: each edge f + ex k >= 0 for the texel k from x0 (no test in the loop) */
        const float f[3] = {r0, r1, r2};
        float lo = 0.0f, hi = (float)(x1 - x0);
        for (int e = 0; e < 3 && lo <= hi; e++) {
            if (ex[e] > 0.0f) {
                const float k = f[e] * rx[e];
                lo = k > lo ? k : lo;
            } else if (ex[e] < 0.0f) {
                const float k = f[e] * rx[e];
                hi = k < hi ? k : hi;
            } else if (f[e] < 0.0f)
                hi = -1.0f;
        }
        if (lo <= hi) {
            const int k0 = oc_ceil(lo - 1e-4f), k1 = oc_floor(hi + 1e-4f);
            float *row = oc.zb[y] + x0;
            float fw = rw + wx * (float)k0;
            for (int k = k0 < 0 ? 0 : k0; k <= k1 && k <= x1 - x0; k++, fw += wx)
                row[k] = fw > row[k] ? fw : row[k];
        }
        r0 += e0y, r1 += e1y, r2 += e2y, rw += wy;
    }
}

/* core 2: a point through M into texels: x, y, w; 0 when behind the eye or before the near plane */
static inline int oc_proj(const float *M, const float *p, float *o)
{
    const float X = p[0] * M[0] + p[1] * M[4] + p[2] * M[8] + M[12];
    const float Y = p[0] * M[1] + p[1] * M[5] + p[2] * M[9] + M[13];
    const float Z = p[0] * M[2] + p[1] * M[6] + p[2] * M[10] + M[14];
    const float W = p[0] * M[3] + p[1] * M[7] + p[2] * M[11] + M[15];
    if (!(W > 1e-3f) || Z < 0.0f)
        return 0;
    const float iw = 1.0f / W;
    o[0] = (X * iw + 1.0f) * (0.5f * OC_W), o[1] = (1.0f - Y * iw) * (0.5f * OC_H), o[2] = W;
    return 1;
}

#ifndef __vita__
#include <time.h>
static uint64_t oc_cpu_ns(void)                 /* the PC: core 2's own time (llvmpipe's threads take the cores) */
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
#else
#define oc_cpu_ns() 0
#endif

static void oc_run(void *arg)
{
    const oc_snap *s = (const oc_snap *)arg;
    const uint64_t t0 = hal_bench_ns(), c0 = oc_cpu_ns();
    memset(oc.zb, 0, sizeof oc.zb);             /* 1/w 0: nothing */
    for (uint32_t i = 0; i < s->nw; i++) {      /* each world x vp, the clip volume folded: x, y over [-1, 1] */
        float M[16];
        mul(s->w[i], s->vp[s->vpi[i]], M);
        const float *c = s->clip[i];
        const float hx = 0.5f * c[2], hy = 0.5f * c[3], cx = c[0] + hx, cy = c[1] - hy;
        float *o = oc.m[i];
        for (int k = 0; k < 4; k++) {
            const float *r = M + 4 * k;
            o[4 * k] = (r[0] - cx * r[3]) / hx, o[4 * k + 1] = (r[1] - cy * r[3]) / hy;
            o[4 * k + 2] = r[2], o[4 * k + 3] = r[3];
        }
    }
    /* the occluders, the largest on the screen first (their box's rectangle; a corner behind the eye: the
     * largest), small ones left out, the triangles bounded (vis_occ_tris): what hides most is drawn first
     * (2026-11-30, run139: all of them took core 2 9 ms a frame on the console) */
    uint32_t no = 0;
    for (uint32_t i = 0; cl.occ && i < s->n; i++) {
        const oc_rec *r = &s->r[i];
        if (!r->occ || cl.b_ep[r->id] != (uint16_t)s->epoch)
            continue;
        const float *M = oc.m[r->world], *b = cl.b[r->id];
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, area = 1e30f;
        int ok = 1;
        for (int k = 0; k < 8; k++) {
            const float c[3] = {b[k & 1 ? 3 : 0], b[k & 2 ? 4 : 1], b[k & 4 ? 5 : 2]};
            float o[3];
            if (!(ok = oc_proj(M, c, o)))
                break;
            x0 = o[0] < x0 ? o[0] : x0, x1 = o[0] > x1 ? o[0] : x1;
            y0 = o[1] < y0 ? o[1] : y0, y1 = o[1] > y1 ? o[1] : y1;
        }
        if (ok) {
            x0 = x0 < 0.0f ? 0.0f : x0, y0 = y0 < 0.0f ? 0.0f : y0;
            x1 = x1 > (float)OC_W ? (float)OC_W : x1, y1 = y1 > (float)OC_H ? (float)OC_H : y1;
            area = x1 > x0 && y1 > y0 ? (x1 - x0) * (y1 - y0) : 0.0f;
        }
        if (area < (float)oc.area) {
            oc.s_small++;
            continue;
        }
        uint32_t j = no++;                      /* insertion by area, the largest first (a few hundred) */
        while (j && oc.oarea[j - 1] < area)
            oc.oarea[j] = oc.oarea[j - 1], oc.ord[j] = oc.ord[j - 1], j--;
        oc.oarea[j] = area, oc.ord[j] = i;
    }
    int64_t budget = oc.tris;
    for (uint32_t q = 0; q < no && budget > 0; q++) {
        const oc_rec *r = &s->r[oc.ord[q]];
        const float *M = oc.m[r->world];
        const uint8_t *p = (const uint8_t *)hle_ptr(r->verts);
        oc.s_verts += r->nv;
        for (uint32_t k = 0; k < r->nv; k++) {
            const float *v = (const float *)(const void *)(p + (size_t)k * r->stride);   /* 4-aligned; no memcpy call */
            float o[3];
            if (oc_proj(M, v, o))
                oc.sv[k][0] = o[0], oc.sv[k][1] = o[1], oc.sv[k][2] = 1.0f / o[2];   /* 1/w */
            else
                oc.sv[k][2] = -1.0f;
        }
        const uint16_t *ix = r->idx ? (const uint16_t *)hle_ptr(r->idx) : NULL;
        const uint32_t n = ix ? r->ni : r->nv;
        uint32_t tris = r->prim == 4 ? n / 3 : n >= 3 ? n - 2 : 0;
        for (uint32_t t = 0; t < tris && budget > 0; t++, budget--) {
            uint32_t k0, k1, k2;
            if (r->prim == 4)
                k0 = 3 * t, k1 = 3 * t + 1, k2 = 3 * t + 2;
            else if (r->prim == 5)
                k0 = t, k1 = t + 1, k2 = t + 2;
            else
                k0 = 0, k1 = t + 1, k2 = t + 2;
            if (ix)
                k0 = ix[k0], k1 = ix[k1], k2 = ix[k2];
            if (k0 >= r->nv || k1 >= r->nv || k2 >= r->nv)
                continue;
            if (oc.sv[k0][2] < 0.0f || oc.sv[k1][2] < 0.0f || oc.sv[k2][2] < 0.0f)
                continue;                       /* across the near plane: no occluder (fewer hidden) */
            oc_tri(oc.sv[k0], oc.sv[k1], oc.sv[k2]);
            oc.s_tris++;
        }
    }
    const uint64_t tt = hal_bench_ns();
    oc.s_ns_r += tt - t0;                       /* the vertices and the raster, one clock read (388 ns on the Vita) */
    /* each texel the farthest of its 3 x 3, the least 1/w (the screen's border: nothing), in two passes */
    for (int y = 0; y < OC_H; y++)
        for (int x = 0; x < OC_W; x++) {
            const float l = x ? oc.zb[y][x - 1] : 0.0f, r = x + 1 < OC_W ? oc.zb[y][x + 1] : 0.0f, m = oc.zb[y][x];
            const float t = l < r ? l : r;
            oc.ze[y][x] = t < m ? t : m;
        }
    for (int x = 0; x < OC_W; x++) {
        float up = 0.0f, mid = oc.ze[0][x];
        for (int y = 0; y < OC_H; y++) {
            const float down = y + 1 < OC_H ? oc.ze[y + 1][x] : 0.0f;
            float t = up < mid ? up : mid;
            t = down < t ? down : t;
            up = mid, mid = down;
            oc.zb[y][x] = t;                    /* zb now holds the eroded buffer */
        }
    }
    /* the noted meshes: outside the view (vis_box), hidden (vis_occ), else a candidate of the limit */
    uint32_t nd = 0;
    for (uint32_t i = 0; i < s->n; i++) {
        const oc_rec *r = &s->r[i];
        const uint32_t id = r->id;
        struct oc_hist *h = &oc.hist[r->slot];
        if (cl.b_ep[id] != (uint16_t)s->epoch) {
            h->frame = 0;
            continue;                           /* no box: no verdict */
        }
        const float *b = cl.b[id], *M = oc.m[r->world];
        float P[8][4];                          /* the corners in clip space (x, y over [-1, 1] on the viewport) */
        int front = 1;
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, wn = 1e30f, wc = 0.0f;
        for (int k = 0; k < 8; k++) {
            const float c[3] = {b[k & 1 ? 3 : 0], b[k & 2 ? 4 : 1], b[k & 4 ? 5 : 2]};
            for (int j = 0; j < 4; j++)
                P[k][j] = c[0] * M[j] + c[1] * M[4 + j] + c[2] * M[8 + j] + M[12 + j];
            wc += P[k][3];
            if (!(P[k][3] > 1e-3f) || P[k][2] < 0.0f) {
                front = 0;
                continue;
            }
            const float iw = 1.0f / P[k][3];
            const float tx = (P[k][0] * iw + 1.0f) * (0.5f * OC_W), ty = (1.0f - P[k][1] * iw) * (0.5f * OC_H);
            x0 = tx < x0 ? tx : x0, x1 = tx > x1 ? tx : x1, y0 = ty < y0 ? ty : y0, y1 = ty > y1 ? ty : y1;
            wn = P[k][3] < wn ? P[k][3] : wn;
        }
        wc *= 0.125f;                           /* the centre's depth (w is linear) */
        const struct oc_hist was = *h;
        if (front)
            *h = (struct oc_hist){x0, y0, x1, y1, wn, s->frame};
        else
            h->frame = 0;
        if (!front || was.frame + 1 != s->frame)
            continue;                           /* across the eye, or not seen the frame before: no verdict */
        oc.s_tested++;
        float mv = 0.0f;
        const float mvs[4] = {x0 - was.x0, x1 - was.x1, y0 - was.y0, y1 - was.y1};
        for (int k = 0; k < 4; k++)
            mv = (mvs[k] < 0 ? -mvs[k] : mvs[k]) > mv ? (mvs[k] < 0 ? -mvs[k] : mvs[k]) : mv;
        if (mv > 16.0f)
            continue;                           /* a jump: another instance at this rank (or a cut): no verdict */
        const float dw = wn > was.w ? wn - was.w : was.w - wn;
        const float g = 1.5f * mv + (float)oc.px;   /* the margin, in texels */
        uint32_t kind = 0;
        if (cl.box) {                           /* every corner past one plane, the planes moved out by the margin */
            const float gx = 1.0f + g * (2.0f / OC_W), gy = 1.0f + g * (2.0f / OC_H);
            int o[5] = {1, 1, 1, 1, 1};
            int lo = 0, hi = 0;                 /* the corners of least and greatest w */
            for (int k = 0; k < 8; k++) {
                const float X = P[k][0], Y = P[k][1], Z = P[k][2], W = P[k][3];
                o[0] &= X < -gx * W, o[1] &= X > gx * W, o[2] &= Y < -gy * W, o[3] &= Y > gy * W;
                o[4] &= Z < 0.0f;
                lo = W < P[lo][3] ? k : lo, hi = W > P[hi][3] ? k : hi;
            }
            int far_out = 0;
            /* past the far plane: z and w both linear in the view's depth, so z = a w + b on every corner; the
             * far plane is where z = w, at w_f = b / (1 - a); out when the nearest corner's w passes w_f by the
             * margin (its motion and 1 %: a margin on z / w would be far too wide, z / w nearly 1 out there) */
            if (cl.far_ && P[hi][3] - P[lo][3] > 1e-4f * P[hi][3]) {
                const float a = (P[hi][2] - P[lo][2]) / (P[hi][3] - P[lo][3]), bb = P[lo][2] - a * P[lo][3];
                if (a > 1.0f) {                 /* z - w = (a - 1) w + b grows with w: past w_f, beyond the far plane */
                    const float wf = bb / (1.0f - a);
                    far_out = wf > 0.0f && wn > wf * (1.01f + 1.5f * dw / wn);
                }
            }
            if (o[0] | o[1] | o[2] | o[3] | o[4] | far_out)
                kind = 1, oc.s_outv++;
        }
        if (!kind && cl.occ && r->zs) {
            const float wl = wn - 1.5f * dw - 0.06f * wn;   /* 6 %: a pane set back behind a hole narrower than a texel */
            const int ix0 = (int)(x0 - g), ix1 = (int)(x1 + g), iy0 = (int)(y0 - g), iy1 = (int)(y1 + g);
            if (x0 - g >= 0.0f && y0 - g >= 0.0f && ix1 < OC_W && iy1 < OC_H && wl > 0.0f) {
                const float iwl = 1.0f / wl;    /* an occluder nearer: a larger 1/w */
                int hidden = 1;
                for (int y = iy0; y <= iy1 && hidden; y++)
                    for (int x = ix0; x <= ix1; x++)
                        if (!(oc.zb[y][x] > iwl)) {
                            hidden = 0;
                            break;
                        }
                if (hidden)
                    kind = 2, oc.s_hidden++;
            }
        }
        if (kind) {
            struct oc_sl *q = &oc.sl[r->slot];
            q->t[0] = s->w[r->world][12], q->t[1] = s->w[r->world][13], q->t[2] = s->w[r->world][14];
            q->verd = s->frame << 2 | kind;
        }
        else if (cl.limit && wc == wc) {
            oc.ct[nd][0] = s->w[r->world][12], oc.ct[nd][1] = s->w[r->world][13], oc.ct[nd][2] = s->w[r->world][14];
            oc.cd[nd] = wc, oc.cid[nd++] = r->slot;
        }
    }
    /* the draw limit: past draw_max, the farthest candidates left out the next frame (the cut comes down at
     * once, back up 4 % a frame: an object at the edge does not blink) */
    if (cl.limit) {
        float target = __builtin_inff();
        if (s->all > cl.max && nd) {
            const uint32_t others = s->all > s->cand ? s->all - s->cand : 0;
            uint32_t keep = cl.max > others ? cl.max - others : 0;
            if (keep < cl.max / 2)
                keep = cl.max / 2;              /* a frame of other draws keeps its nearest scenery */
            if (keep < nd) {
                memcpy(oc.cd + OC_RECS, oc.cd, nd * sizeof *oc.cd);
                target = cl_select(oc.cd + OC_RECS, nd, keep);
            }
        }
        if (target < oc.cut)
            oc.cut = target;
        else if (oc.cut < target) {
            oc.cut *= 1.04f;
            if (oc.cut >= target || !(oc.cut > 0.0f))
                oc.cut = target;
        }
        for (uint32_t k = 0; k < nd; k++)
            if (oc.cd[k] > oc.cut) {
                struct oc_sl *q = &oc.sl[oc.cid[k]];
                q->t[0] = oc.ct[k][0], q->t[1] = oc.ct[k][1], q->t[2] = oc.ct[k][2];
                q->verd = s->frame << 2 | 3u;
            }
    }
    const uint64_t te = hal_bench_ns();
    oc.s_ns_t += te - tt;
    oc.s_ns += te - t0;
    oc.s_cpu += oc_cpu_ns() - c0;
    __atomic_store_n(&oc.ready, s->frame, __ATOMIC_RELEASE);
    __atomic_store_n(&oc.busy, 0, __ATOMIC_RELEASE);
}

/* core 0, the present: this frame's notes to core 2 (when its last job is done), the next frame's begun */
static void oc_frame(void)
{
    if (!oc.s)
        return;
    oc_snap *s = &oc.s[oc.fill];
    if (s->n && !__atomic_load_n(&oc.busy, __ATOMIC_ACQUIRE)) {
        s->frame = oc.frame, s->epoch = fz_epoch, s->all = cl.all, s->cand = cl.cand;
        __atomic_store_n(&oc.busy, 1, __ATOMIC_RELAXED);
        if (hal_aux_post(oc_run, s) == 0)
            oc.fill ^= 1, oc.s_jobs++;
        else
            __atomic_store_n(&oc.busy, 0, __ATOMIC_RELAXED), oc.s_late++;
    } else if (s->n)
        oc.s_late++;
    oc.s[oc.fill].n = oc.s[oc.fill].nw = oc.s[oc.fill].nvp = 0;
    oc.vpgen = 0;
    oc.frame++;
    if (oc.frame % 600 == 0)
        fprintf(stderr, "[cull] vis_occ: %llu jobs (%llu frames without: core 2 busy), %.2f ms each on core 2, %llu triangles a job; "
                "%llu meshes tested, %llu found outside, %llu found hidden, %llu draws not sent; %llu looked up with no verdict of the frame before, %llu verdicts refused (the instance elsewhere)\n", (unsigned long long)oc.s_jobs,
                (unsigned long long)oc.s_late, oc.s_jobs ? (double)oc.s_ns / 1e6 / (double)oc.s_jobs : 0.0,
                (unsigned long long)(oc.s_jobs ? oc.s_tris / oc.s_jobs : 0), (unsigned long long)oc.s_tested,
                (unsigned long long)oc.s_outv, (unsigned long long)oc.s_hidden, (unsigned long long)oc.s_used,
                (unsigned long long)oc.s_stale, (unsigned long long)oc.s_moved);
    if (oc.frame % 600 == 0 && oc.s_jobs)
        fprintf(stderr, "[cull] vis_occ a job: %.3f ms of the thread's own time (0: unknown); vertices %llu%.0s, small occluders left %llu, vertices + raster %.3f ms, erosion + tests %.3f ms\n",
                (double)oc.s_cpu / 1e6 / (double)oc.s_jobs, (unsigned long long)(oc.s_verts / oc.s_jobs), "",
                (unsigned long long)(oc.s_small / oc.s_jobs), (double)oc.s_ns_r / 1e6 / (double)oc.s_jobs, (double)oc.s_ns_t / 1e6 / (double)oc.s_jobs);
}
