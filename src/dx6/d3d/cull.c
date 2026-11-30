/* d3d/cull.c — the frozen meshes' own boxes against the view, and the draw limit (owner, 2026-11-30;
 * fast builds only, D14: picture only, the game's state is not touched). Part of d3d.c, included
 * there in its place (one translation unit: d3d.c's static state is shared); never compiled alone.
 *
 * The box test (`vis_box`, 1 by default). What reaches d3d_draw passed the game's sphere tests
 * (MGameGL 0x10003e30 and its callers: the sphere of a whole item or course node, its four side
 * planes only, against the far distance the caller gives). The owner's measurements of 2026-11-29
 * (traces/cullstat4, src/dx6/d3d/cullstat.c, champ10_1 on the PC) found ~20 % of a heavy frame's
 * draws (200 and more) entirely outside the view all the same, 12 % of the course's and scenery's,
 * most of them frozen meshes (their vertices fixed: d3d/freeze.c). So each frozen mesh's box (the
 * least and greatest x, y, z of its vertices, in its own space) is made once, when it is frozen
 * (fz_mode 1), and each later draw of it (d3d_draw's frozen draws, the scenery cache's and the
 * course's sends: d3d/skip.c) is tested against the six planes of the clip volume the render thread
 * will use (the draw's world x the view x the projection with draw_far's far plane: mat_send; the
 * viewport's clip volume): a box wholly behind one plane is not drawn. That is exact for the picture
 * (what is behind a plane gives no pixel; a margin of 1e-5 of the terms takes the rounding), made
 * on the game's thread with the matrices of the draw itself, so no frame of lateness and no margin
 * for the camera's motion: ~70 multiplies a draw, against ~19 us of d3d_draw's chain and the render
 * thread's draw it spares (core 1). `vis_box_far` (1): the far plane too (0: the four sides and the
 * near plane only).
 *
 * The draw limit (`draw_limit`, the Enhanced menu's « Limit the objects drawn », 1 there, 0 in
 * Classic; `draw_max` its number, 250 by default: the console's champ10_1 bench of 2026-11-29,
 * fade_f2: the frames over 250 draws were 43 % of the race's frames and held 84 % of its slow frames,
 * 8.8 % of them slow against 1.2 % under). It replaces the adaptive detail (removed 2026-11-30, owner:
 * « a fixed number of draws instead of the distance adapted to core 0's load »). A frame's draws are
 * counted as the bench counts them (every d3d_draw, scenery cache and course send that is drawn); the
 * frozen 3D ones are the candidates, each with its box centre's depth (the clip w). At the present,
 * when the frame's draws passed draw_max, the depth of the (draw_max - the others)-th nearest
 * candidate (at least half of draw_max: a frame of other draws keeps its nearest scenery) is the
 * next frames' cut: a candidate past it is not drawn (the farthest first). The cut comes down at
 * once and goes back up 4 % a frame (an object at the edge does not blink from frame to frame); the
 * selection is a quickselect over at most CL_W candidates on core 0 at the present (~5 us for 400:
 * less than handing it to core 2 and back). The draws it drops are counted as drawn for the next
 * cut (the frame as it would be without the limit). */
#ifdef SR2_FAST_INACCURACY
#define CL_W 8192u
static struct {
    int asked, box, far_, limit;
    uint32_t max;
    float (*b)[6];                              /* each freeze id's box: lo x y z, hi x y z */
    uint16_t *b_ep;                             /* the epoch it was made in (fz_epoch), 0 none */
    uint32_t b_n;
    int mdirty;                                 /* the view or the projection changed */
    float vp[16];                               /* view x projection (draw_far's far plane) */
    float w_last[16], clip_last[4];             /* the planes below were made for this world and clip volume */
    int planes_ok, planes_far;
    float pa[6][4], pabs[6][3];                 /* each plane's a (x, y, z, 1) and |a| */
    float wcol[4];                              /* the clip w's column: the depth of a point */
    float cut;                                  /* the draws' depth past which candidates are dropped (inf: none) */
    float *w;                                   /* this frame's candidates' depths */
    uint32_t wn, all, cand;                     /* this frame: candidates kept, draws (as drawn), candidates */
    uint64_t s_tested, s_out, s_drop, s_frames, s_cut_frames;
} cl = {.cut = __builtin_inff()};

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
    if (cl.box)
        fprintf(stderr, "[cull] vis_box: each frozen mesh's box tested against the view (%s)\n",
                cl.far_ ? "six planes" : "the far plane left out");
    if (cl.limit)
        fprintf(stderr, "[cull] draw_limit: at most %u draws a frame, the farthest frozen meshes left out\n", cl.max);
}

static inline int cl_any(void)
{
    cl_init();
    return cl.box || cl.limit;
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
        cl.w = malloc(CL_W * sizeof *cl.w);
        if (!cl.b || !cl.b_ep || !cl.w) {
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
    cl.b_ep[id] = (uint16_t)fz_epoch;
}

/* the six planes (left, right, top, bottom, near, far) for world w and clip volume c: plane value
 * a . (x, y, z) + a[3] >= 0 inside, clip = (x y z 1) (w view proj), row vectors */
static void cl_planes(const float *w, const float *c)
{
    if (cl.mdirty) {
        float p[16];
        memcpy(p, proj, sizeof p);
        if (far_k_max() != 1.0f)
            far_plane_out(p, far_k_max());      /* as mat_send hands it to the render thread */
        mul(view, p, cl.vp);
        cl.mdirty = 0, cl.planes_ok = 0;
    }
    if (cl.planes_ok && !memcmp(cl.w_last, w, sizeof cl.w_last) && !memcmp(cl.clip_last, c, sizeof cl.clip_last))
        return;
    float M[16];
    mul(w, cl.vp, M);
    const float x0 = c[0], x1 = c[0] + c[2], y1 = c[1], y0 = c[1] - c[3];
    for (int i = 0; i < 4; i++) {               /* i: the row (x, y, z, then the translation) */
        const float X = M[4 * i], Y = M[4 * i + 1], Z = M[4 * i + 2], W = M[4 * i + 3];
        cl.pa[0][i] = X - x0 * W;               /* x >= x0 w */
        cl.pa[1][i] = x1 * W - X;               /* x <= x1 w */
        cl.pa[2][i] = y1 * W - Y;               /* y <= y1 w */
        cl.pa[3][i] = Y - y0 * W;               /* y >= y0 w */
        cl.pa[4][i] = Z;                        /* z >= 0 */
        cl.pa[5][i] = W - Z;                    /* z <= w */
        cl.wcol[i] = W;
    }
    for (int k = 0; k < 6; k++)
        for (int i = 0; i < 3; i++)
            cl.pabs[k][i] = cl.pa[k][i] < 0 ? -cl.pa[k][i] : cl.pa[k][i];
    memcpy(cl.w_last, w, sizeof cl.w_last), memcpy(cl.clip_last, c, sizeof cl.clip_last);
    cl.planes_ok = 1;
}

/* a frozen 3D draw of freeze id `id` with world w, clip volume c, already counted (cl_count): 1 not
 * drawn (outside the view: its count taken back; or past the draw limit's cut: still counted, the
 * frame as it would be without the limit), 0 drawn */
static int cl_skip(uint32_t id, const float *w, const float *c)
{
    if (!cl_any())
        return 0;
    if (!cl.b || id >= cl.b_n || cl.b_ep[id] != (uint16_t)fz_epoch || !(c[2] > 0.0f) || !(c[3] > 0.0f))
        return 0;
    cl_planes(w, c);
    const float *b = cl.b[id];
    const float cx = 0.5f * (b[0] + b[3]), cy = 0.5f * (b[1] + b[4]), cz = 0.5f * (b[2] + b[5]);
    const float ex = 0.5f * (b[3] - b[0]), ey = 0.5f * (b[4] - b[1]), ez = 0.5f * (b[5] - b[2]);
    if (cl.box) {
        cl.s_tested++;
        const int planes = cl.far_ ? 6 : 5;
        for (int k = 0; k < planes; k++) {
            const float *a = cl.pa[k], *s = cl.pabs[k];
            const float d = a[0] * cx + a[1] * cy + a[2] * cz + a[3];
            const float r = s[0] * ex + s[1] * ey + s[2] * ez;
            const float ad = d < 0 ? -d : d, a3 = a[3] < 0 ? -a[3] : a[3];
            if (d + r < -1e-5f * (ad + r + a3) - 1e-30f) {
                cl.s_out++, cl.all -= cl.all != 0;
                WORK_ADD(WK_CL_OUT, 1);
                return 1;
            }
        }
    }
    if (!cl.limit)
        return 0;
    const float depth = cl.wcol[0] * cx + cl.wcol[1] * cy + cl.wcol[2] * cz + cl.wcol[3];
    if (!(depth == depth))
        return 0;
    cl.cand++;
    if (cl.wn < CL_W)
        cl.w[cl.wn++] = depth;
    if (depth > cl.cut) {
        cl.s_drop++;
        WORK_ADD(WK_CL_DROP, 1);
        return 1;
    }
    return 0;
}

/* every draw, at its start (as the bench's draws): counted for the limit */
static inline void cl_count(void)
{
    cl.all++;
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

/* the present: the next frames' cut from this frame's draws */
static void cl_frame(void)
{
    if (!cl.asked)
        return;
    cl.s_frames++;
    float target = __builtin_inff();
    if (cl.limit && cl.all > cl.max && cl.wn) {
        const uint32_t others = cl.all - cl.cand;
        uint32_t keep = cl.max > others ? cl.max - others : 0;
        if (keep < cl.max / 2)
            keep = cl.max / 2;                  /* a frame of other draws keeps its nearest scenery */
        if (keep < cl.wn)
            target = cl_select(cl.w, cl.wn, keep);
    }
    if (target < cl.cut)
        cl.cut = target;                        /* down at once */
    else if (cl.cut < target) {
        cl.cut *= 1.04f;                        /* up 4 % a frame */
        if (cl.cut >= target || !(cl.cut > 0.0f))
            cl.cut = target;
    }
    cl.s_cut_frames += cl.cut < __builtin_inff();
    WORK_SET(WK_CL_DRAWS, cl.all);
    WORK_SET(WK_CL_CUT, cl.cut < 1e9f ? (uint32_t)(cl.cut * 10.0f) : 0u);
    if (cl.s_frames % 600 == 0 && (cl.box || cl.limit))
        fprintf(stderr, "[cull] %llu frames: frozen draws tested %llu, outside the view %llu (%.1f %%); past the draw limit %llu "
                "(%llu frames with a cut; the last frame %u draws, %u frozen)\n", (unsigned long long)cl.s_frames,
                (unsigned long long)cl.s_tested, (unsigned long long)cl.s_out,
                cl.s_tested ? 100.0 * (double)cl.s_out / (double)cl.s_tested : 0.0, (unsigned long long)cl.s_drop,
                (unsigned long long)cl.s_cut_frames, cl.all, cl.cand);
    cl.wn = cl.all = cl.cand = 0;
}

/* the Vita's overlay (options.txt log=1): the draw limit now */
int d3d_cull_now(uint32_t *max, float *cut, int *limit)
{
    if (!cl.asked)
        return 0;
    *max = cl.max, *cut = cl.cut, *limit = cl.limit;
    return 1;
}
#else
static void cl_matrices_changed(void) {}
static inline void cl_frame(void) {}
static inline void cl_count(void) {}
#endif
