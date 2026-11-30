/* d3d/cull.c — the frozen meshes left out when they cannot show: outside the view (`vis_box`), hidden
 * behind other geometry (`vis_occ`, d3d/occ.c), past the draw limit (`draw_limit`, `draw_max`). Owner,
 * 2026-11-30; fast builds only, D14: picture only, the game's state is not touched. Part of d3d.c,
 * included there in its place (one translation unit: d3d.c's static state is shared); never compiled
 * alone.
 *
 * What reaches d3d_draw passed the game's sphere tests (MGameGL 0x10003e30: a whole item's or course
 * node's sphere, four side planes, the caller's far distance). The owner's measurements of 2026-11-29
 * (traces/cullstat4, occstat1) and 2026-11-30 (traces/oc150_champ10_1): ~20 % of a heavy frame's draws
 * wholly outside the view (most of them frozen meshes, mostly past the far plane), and at Enhanced
 * 150 % 27 % of a heavy race frame's draws wholly hidden.
 *
 * Each frozen mesh's box (the least and greatest x, y, z of its vertices) is made once, when it is
 * frozen (fz_mode 1: cl_note). Every later draw of it (d3d_draw's frozen draws, the scenery cache's and
 * the course's sends: d3d/skip.c) goes through cl_skip, which only reads the verdict core 2 made for it
 * on the frame before and notes the draw for core 2's next job (occ.c: the tests, their margins, the
 * instances). The box tested exactly here, on the game's thread, was the first version (c83f214): exact
 * for the picture, but ~1.7 us a frozen draw on the console, +0.31 ms of core 0 a frame for -1.05 ms of
 * core 1 (run135 against run133): slower, core 0 bounding the frame.
 *
 * `vis_box_far` (1): the far plane too. The draw limit (the Enhanced menu's « Limit the objects drawn »,
 * 1 there, 0 in Classic; `draw_max`, 250 by default: the console's champ10_1 bench run130, the frames
 * over 250 draws were 43 % of the race's frames and held 84 % of its slow frames): core 2 takes the
 * depth of the (draw_max - the others)-th nearest candidate as the cut (at least half of draw_max: a
 * frame of other draws keeps its nearest scenery); candidates past it are left out the next frame; the
 * cut comes down at once and back up 4 % a frame. The draws counted as the bench counts them; those it
 * leaves out count as drawn. It replaced the adaptive detail (removed 2026-11-30). */
#ifdef SR2_FAST_INACCURACY
static struct {
    int asked, box, far_, limit;
    uint32_t max;
    float (*b)[6];                              /* each freeze id's box: lo x y z, hi x y z */
    uint16_t *b_ep;                             /* the epoch it was made in (fz_epoch), 0 none (core 2 reads it) */
    /* core 0's per mesh, in one 8-byte line (2026-11-30, run140: five tables read a draw cost core 0
     * ~1.6 us a frozen draw on the console, their misses): the box's epoch, the frame of its last draw
     * and its draws in that frame (occ.c oc_slot) */
    struct cl_idn { uint32_t kf; uint16_t ep; uint8_t kn, pad; } *idn;
    uint32_t b_n;
    int mdirty;                                 /* the view or the projection changed */
    float vp[16];                               /* view x projection (draw_far's far plane) */
    uint32_t vpgen;                             /* raised when vp is made again */
    int occ;                                    /* vis_occ (the hidden draws, below) */
    uint32_t all, cand;                         /* this frame: draws (as drawn, as the limit counts them), candidates */
    uint64_t s_tested, s_out, s_drop, s_frames, s_cut_frames;
} cl;

static void cl_init(void)
{
    if (cl.asked)
        return;
    cl.asked = 1;
    cl.box = hal_option("vis_box", 1) != 0;
    cl.far_ = hal_option("vis_box_far", 1) != 0;
    cl.limit = hal_option("draw_limit", SR2_ENH(0, 1)) != 0;
    const int m = hal_option("draw_max", 250);
    cl.max = (uint32_t)(m < 20 ? 20 : m);
    cl.mdirty = 1;
    cl.occ = hal_option("vis_occ", 1) != 0;
    if (cl.box)
        fprintf(stderr, "[cull] vis_box: each frozen mesh's box tested against the view (%s)\n",
                cl.far_ ? "six planes" : "the far plane left out");
    if (cl.limit)
        fprintf(stderr, "[cull] draw_limit: at most %u draws a frame, the farthest frozen meshes left out\n", cl.max);
}

static inline int cl_any(void)
{
    cl_init();
    return cl.box || cl.limit || cl.occ;
}

/* the view or the projection changed (d3d_transform) */
static void cl_matrices_changed(void)
{
    cl.mdirty = 1;
}

/* a mesh newly frozen (fz_mode 1): its box from its vertices' positions */
static void cl_note(uint32_t id, uint32_t verts, uint32_t nv, uint32_t stride, uint32_t pos)
{
    if (!cl_any() || pos != 0x2 || stride < 12 || !nv)
        return;
    if (!cl.b) {
        cl.b_n = FZ_IDS;
        cl.b = calloc(cl.b_n, sizeof *cl.b);
        cl.b_ep = calloc(cl.b_n, sizeof *cl.b_ep);
        cl.idn = calloc(cl.b_n, sizeof *cl.idn);
        if (!cl.b || !cl.b_ep || !cl.idn) {
            fprintf(stderr, "[cull] no memory for the boxes: off\n");
            cl.box = cl.limit = 0;
            return;
        }
    }
    if (id >= cl.b_n)
        return;
    const uint8_t *p = (const uint8_t *)hle_ptr(verts);
    float lo[3], hi[3];
    memcpy(lo, p, 12);
    memcpy(hi, p, 12);
    for (uint32_t k = 1; k < nv; k++) {
        float v[3];
        memcpy(v, p + (size_t)k * stride, 12);
        for (int i = 0; i < 3; i++) {
            lo[i] = v[i] < lo[i] ? v[i] : lo[i];
            hi[i] = v[i] > hi[i] ? v[i] : hi[i];
        }
    }
    for (int i = 0; i < 3; i++)
        if (!(lo[i] <= hi[i]) || hi[i] - lo[i] > 1e30f)
            return;                             /* a NaN or an infinity: no box, always drawn */
    memcpy(cl.b[id], lo, 12), memcpy(cl.b[id] + 3, hi, 12);
    cl.b_ep[id] = (uint16_t)fz_epoch, cl.idn[id].ep = (uint16_t)fz_epoch;
}

/* view x projection as the render thread has it (draw_far's far plane), made again when the view or the projection changed */
static void cl_vp(void)
{
    if (!cl.mdirty)
        return;
    float p[16];
    memcpy(p, proj, sizeof p);
    if (far_k_max() != 1.0f)
        far_plane_out(p, far_k_max());          /* as mat_send hands it to the render thread */
    mul(view, p, cl.vp);
    cl.mdirty = 0, cl.vpgen++;
}

/* the k-th smallest of v[0..n) (0-based, k < n), v reordered: a three-way quickselect */
static float cl_select(float *v, uint32_t n, uint32_t k)
{
    uint32_t lo = 0, hi = n;                    /* [lo, hi) holds the k-th */
    while (hi - lo > 1) {
        const float piv = v[lo + (hi - lo) / 2];
        uint32_t lt = lo, i = lo, gt = hi;
        while (i < gt) {
            const float x = v[i];
            if (x < piv)
                v[i++] = v[lt], v[lt++] = x;
            else if (x > piv)
                v[i] = v[--gt], v[gt] = x;
            else
                i++;
        }
        if (k < lt)
            hi = lt;
        else if (k >= gt)
            lo = gt;
        else
            return piv;
    }
    return v[lo];
}

#include "occ.c"

/* a draw state (its first DS_CORE bytes): 1 depth-tested (less, less or equal: hidden behind what is
 * nearer; anything else may show through: never culled as hidden, 2026-11-30: the rain's streaks over a
 * building changed when such draws were), 3 also writing an opaque surface's depth (an occluder) */
static int cl_opaque(const uint8_t *core)
{
#define CL_F(f) core[offsetof(hal_draw_state, f)]
    if (!CL_F(z_test) || (CL_F(z_func) != 2 && CL_F(z_func) != 4))
        return 0;
    return !CL_F(blend) && !CL_F(colorkey) && CL_F(z_write) ? 3 : 1;
#undef CL_F
}

/* a frozen 3D draw of freeze id `id` with world w, clip volume c, already counted (cl_count): 1 not
 * drawn, 0 drawn. The tests are core 2's, made on the frame before (occ.c: outside the view, hidden,
 * past the draw limit's cut, each with a margin for the motion); here a table read and the draw noted
 * for the next job (2026-11-30, run135: the box tested here, exact, cost core 0 ~1.7 us a frozen draw,
 * +0.31 ms a frame, more than core 1 gained). m: its mesh (an occluder when m->zs is 3) */
static int cl_skip(uint32_t id, const float *w, const float *c, const cl_mesh *m)
{
    if (!cl_any())
        return 0;
    if (!cl.b || id >= cl.b_n || cl.idn[id].ep != (uint16_t)fz_epoch || !(c[2] > 0.0f) || !(c[3] > 0.0f) || !oc_init())
        return 0;
    cl_vp();
    cl.s_tested++;
    const uint32_t slot = oc_slot(id), v = oc_verdict(slot, w);
    if (v == 1 && cl.box) {
        cl.s_out++, cl.all -= cl.all != 0;
        WORK_ADD(WK_CL_OUT, 1);
    } else if (v == 2 && cl.occ && m && m->zs) {
        oc.s_used++, cl.all -= cl.all != 0;
        WORK_ADD(WK_CL_OCC, 1);
    } else if (v == 3 && cl.limit) {
        cl.cand++, cl.s_drop++;                 /* counted as drawn: the frame as it would be without the limit */
        WORK_ADD(WK_CL_DROP, 1);
    } else {
        cl.cand++;
        oc_note(id, slot, w, m, c, 1);
        return 0;
    }
    oc_note(id, slot, w, m, c, 0);              /* tested again at the next job */
    return 1;
}

/* the lines cl_skip will read for freeze id `id`, asked of the cache ahead (the Vita's misses: ~0.3 us
 * each) */
static inline void cl_prefetch(uint32_t id)
{
    if (cl.idn && id < cl.b_n && oc.sl) {
        __builtin_prefetch(&cl.idn[id], 1);
        __builtin_prefetch(&oc.sl[id * OC_K]);
    }
}

/* every draw, at its start (as the bench's draws): counted for the limit */
static inline void cl_count(void)
{
    cl.all++;
}

/* the present: the next frames' cut from this frame's draws */
static void cl_frame(void)
{
    if (!cl.asked)
        return;
    cl.s_frames++;
    const float cut = oc.s ? oc.cut : __builtin_inff();
    cl.s_cut_frames += cut < __builtin_inff();
    oc_frame();
    WORK_SET(WK_CL_DRAWS, cl.all);
    WORK_SET(WK_CL_CUT, cut < 1e9f ? (uint32_t)(cut * 10.0f) : 0u);
    if (cl.s_frames % 600 == 0 && (cl.box || cl.limit || cl.occ))
        fprintf(stderr, "[cull] %llu frames: frozen draws looked up %llu, outside the view %llu (%.1f %%), hidden %llu; past the draw "
                "limit %llu (%llu frames with a cut; the last frame %u draws, %u frozen)\n", (unsigned long long)cl.s_frames,
                (unsigned long long)cl.s_tested, (unsigned long long)cl.s_out,
                cl.s_tested ? 100.0 * (double)cl.s_out / (double)cl.s_tested : 0.0, (unsigned long long)oc.s_used,
                (unsigned long long)cl.s_drop, (unsigned long long)cl.s_cut_frames, cl.all, cl.cand);
    cl.all = cl.cand = 0;
}

/* the Vita's overlay (options.txt log=1): the draw limit now */
int d3d_cull_now(uint32_t *max, float *cut, int *limit)
{
    if (!cl.asked)
        return 0;
    *max = cl.max, *cut = oc.s ? oc.cut : __builtin_inff(), *limit = cl.limit;
    return 1;
}
#else
static void cl_matrices_changed(void) {}
static inline void cl_frame(void) {}
static inline void cl_count(void) {}
#endif
