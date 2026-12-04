/* gfx_gl/occstat.c — SR2_OCCSTAT: how much of what goes through the whole draw chain (src/dx6's
 * d3d_draw, its copy, the render thread's draw_now) is in fact not seen: hidden by other geometry.
 * A diagnostic of the PC build, never on by default: `make OCCSTAT=1` (platform/linux/Makefile,
 * -DSR2_OCCSTAT) and the option `occstat=1` (SR2_OPT_OCCSTAT=1) at run time. Not for the Vita
 * (vitaGL has no occlusion query that this relies on: nothing here is compiled there).
 * Part of gfx_gl.c, included there in its place (one translation unit: its static GL state is
 * shared); never compiled alone.
 *
 * It completes src/dx6/d3d/cullstat.c, which counts the draws that are entirely OUTSIDE the view
 * frustum (judged on the vertices, on the game's thread). What stays after that and still does not
 * show is measured here on the GPU's own verdict, with GL occlusion queries (GL_SAMPLES_PASSED)
 * around each draw that draw_now makes. Two queries a draw whose depth test is on:
 *   - the draw once more with the depth test, the colour and the depth writes OFF (the shadow draw:
 *     no pixel of the picture changes): its count is the fragments RASTERISED, after the clip, the
 *     face culling, the scissor and the shader's discard (the colour key), before the depth test;
 *   - the draw itself: its count is the fragments that KEPT the depth test.
 * So, for each draw (an « object »: one d3d_draw, its triangles the « polygons »):
 *   no fragment   rasterised 0: clipped, culled (back faces), under a pixel, scissored, keyed out
 *                 (the part of cullstat's « outside » that reached here, and the rest)
 *   occluded      rasterised > 0, kept 0: every fragment lost the depth test: hidden, and all the
 *                 chain's work for nothing (this is the occlusion)
 *   partly        some fragments lost it, some did not
 *   visible       none lost it (or the depth test is off)
 * and the fragments: rasterised, kept, the share lost to the depth test (overdraw that the depth
 * test throws away).
 *
 * The polygons: a draw is the game's unit (a mesh, a batch of up to 4 000 vertices), and a mesh
 * can be half hidden; the triangles inside it are told apart only by a query each. `occstat_tri=N`
 * does that on one frame in N (default 0: never): each triangle of a triangle list is drawn alone
 * (the same triangles in the same order: the same picture), with its two queries; at most 65 536
 * triangles a frame (the draws past that are measured as a whole). Slow (a few ms per thousand
 * triangles): the sampled frames are not for timing. Strips and fans are measured as a whole.
 *
 * To count objects and not the batches the render thread makes from them, draws are not merged
 * (merge_draws is taken as 0 with occstat=1: batch.c merge_on).
 *
 * Classes: 0 3D opaque (xform 1, no blending), 1 3D blended, 2 the rest (pretransformed 2D, clip
 * space: the HUD, the menus, the background picture).
 *
 * Output on stderr (the render thread's present counts the frames):
 *   [occstat]  every `occstat_report` presents (default 600): the averages of those frames, by class.
 *   [occpoly]  the same window, the triangles told apart one by one (occstat_tri only).
 *   [occframe] one line per heavy frame (options occstat_min, default 150 draws; occstat_max,
 *              default 300 lines).
 * Each frame's results are read at its present (the GPU is waited for there, once a frame): the
 * run goes slower, its pictures and its counts of draws are the normal build's. */
#if defined(SR2_OCCSTAT) && !defined(__vita__)
#define OCC_CLS 3
#define OCC_TRI_MAX 65536u
#define OCC_US_PER_DRAW 19e-3           /* cullstat.c's estimate of what d3d_draw costs a draw (µs -> ms) */

typedef struct {
    uint64_t draws, tris;
    uint64_t d_norast, t_norast;        /* no fragment at all */
    uint64_t d_occl, t_occl;            /* rasterised, every fragment lost the depth test */
    uint64_t d_part, d_vis;             /* some lost it / none lost it */
    uint64_t smp_rast, smp_kept;        /* fragments rasterised, fragments that kept the depth test */
    uint64_t p_tris, p_norast, p_occl;  /* triangles told apart one by one (occstat_tri): no fragment, occluded */
} occ_cnt;

typedef struct {
    GLuint qr, qp;                      /* rasterised, kept; qr 0: the depth test is off (rasterised = kept) */
    uint32_t tris;
    uint32_t t0, nt;                    /* per-triangle records [t0, t0 + nt) when measured one by one */
    uint8_t cls, flow;                  /* flow: 0 course, 1 sorted items and buckets (scenery, cars), 2 other (SCENETAG) */
} occ_rec;
typedef struct { GLuint qr, qp; } occ_trec;

static struct {
    int asked, on, ready;
    int tri_every;                      /* occstat_tri */
    uint32_t report, min_draws, max_lines, lines;
    uint32_t presents, window;
    int tri_frame;                      /* this frame's polygons are told apart */
    uint32_t tri_used;
    PFNGLGENQUERIESPROC gen;
    PFNGLDELETEQUERIESPROC del;
    PFNGLBEGINQUERYPROC begin;
    PFNGLENDQUERYPROC end;
    PFNGLGETQUERYOBJECTUIVPROC get;
    GLuint *pool;                       /* free query objects */
    size_t n_pool, cap_pool;
    occ_rec *rec;
    size_t n_rec, cap_rec;
    occ_trec *trec;
    size_t n_trec, cap_trec;
    occ_cnt fr[OCC_CLS], win[OCC_CLS];
    uint32_t tri_frames;                /* frames of the window whose triangles were told apart */
} occ;

static int occ_active(void)
{
    if (!occ.asked) {
        occ.asked = 1;
        occ.on = hal_option("occstat", 0) != 0;
        if (occ.on) {
            occ.tri_every = hal_option("occstat_tri", 0);
            occ.report = (uint32_t)hal_option("occstat_report", 600);
            occ.min_draws = (uint32_t)hal_option("occstat_min", 150);
            occ.max_lines = (uint32_t)hal_option("occstat_max", 300);
            if (!occ.report)
                occ.report = 600;
            *(void **)&occ.gen = gl_host_proc("glGenQueries");
            *(void **)&occ.del = gl_host_proc("glDeleteQueries");
            *(void **)&occ.begin = gl_host_proc("glBeginQuery");
            *(void **)&occ.end = gl_host_proc("glEndQuery");
            *(void **)&occ.get = gl_host_proc("glGetQueryObjectuiv");
            occ.ready = occ.gen && occ.del && occ.begin && occ.end && occ.get;
            fprintf(stderr, "[occstat] %s (occstat_tri=%d, report every %u presents, draws not merged)\n",
                    occ.ready ? "on: occlusion queries around each draw" : "no GL occlusion query here: off", occ.tri_every,
                    occ.report);
            if (!occ.ready)
                occ.on = 0;
        }
    }
    return occ.on;
}

static int grow_arr(void **p, size_t *cap, size_t need, size_t size)
{
    if (need <= *cap)
        return 1;
    size_t c = *cap ? *cap : 1024;
    while (c < need)
        c *= 2;
    void *q = realloc(*p, c * size);
    if (!q)
        return 0;
    *p = q, *cap = c;
    return 1;
}

static GLuint occ_q(void)
{
    if (!occ.n_pool) {
        GLuint ids[256];
        occ.gen(256, ids);
        if (!grow_arr((void **)&occ.pool, &occ.cap_pool, occ.n_pool + 256, sizeof *occ.pool))
            return 0;
        for (int i = 0; i < 256; i++)
            occ.pool[occ.n_pool++] = ids[i];
    }
    return occ.pool[--occ.n_pool];
}

/* the draw as the caller makes it, indices `first`.. of n (indexed: from ptr, a client pointer or a buffer offset) */
static void occ_gl(GLenum mode, int indexed, int first, int n, const void *ptr)
{
    if (indexed)
        glDrawElements(mode, n, GL_UNSIGNED_SHORT, (const void *)((uintptr_t)ptr + (uintptr_t)first * 2u));
    else
        glDrawArrays(mode, first, n);
}

/* the draw once more, nothing written, the depth test off, its fragments counted in the query qr */
static void occ_shadow(GLuint qr, GLenum mode, int indexed, int first, int n, const void *ptr)
{
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    occ.begin(GL_SAMPLES_PASSED, qr);
    occ_gl(mode, indexed, first, n, ptr);
    occ.end(GL_SAMPLES_PASSED);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(gc.zmask ? GL_TRUE : GL_FALSE);
    glEnable(GL_DEPTH_TEST);            /* only a draw whose depth test is on gets a shadow */
}

/* one part of a draw (all of it, or one triangle): the shadow when the depth test is on, then the draw, each in its query */
static void occ_part(const hal_draw_state *s, GLenum mode, int indexed, int first, int n, const void *ptr, GLuint *qr, GLuint *qp)
{
    *qr = 0;
    if (s->z_test)
        occ_shadow(*qr = occ_q(), mode, indexed, first, n, ptr);
    *qp = occ_q();
    occ.begin(GL_SAMPLES_PASSED, *qp);
    occ_gl(mode, indexed, first, n, ptr);
    occ.end(GL_SAMPLES_PASSED);
}

/* draw_now's draw (its glDrawElements when indexed, else its glDrawArrays), measured */
static void occ_draw(const hal_draw_state *s, int prim, int nv, int ni, GLenum mode, int indexed, const void *ptr)
{
    const int n = indexed ? ni : nv;
    const uint32_t tris = n < 0 ? 0 : prim == HAL_TRIANGLES ? (uint32_t)n / 3 : (prim == HAL_TRIANGLE_STRIP || prim == HAL_TRIANGLE_FAN) && n >= 3 ? (uint32_t)n - 2 : 0;
    if (n <= 0 || !grow_arr((void **)&occ.rec, &occ.cap_rec, occ.n_rec + 1, sizeof *occ.rec)) {
        occ_gl(mode, indexed, 0, n, ptr);
        return;
    }
    occ_rec *r = &occ.rec[occ.n_rec++];
    memset(r, 0, sizeof *r);
    r->cls = (uint8_t)(s->xform == 1 ? (s->blend ? 1 : 0) : 2);
    r->flow = (uint8_t)(s->flow == 1 ? 0 : (s->flow >= 2 && s->flow != 15) ? 1 : 2);
    r->tris = tris;
    if (occ.tri_frame && prim == HAL_TRIANGLES && tris && occ.tri_used + tris <= OCC_TRI_MAX &&
        grow_arr((void **)&occ.trec, &occ.cap_trec, occ.n_trec + tris, sizeof *occ.trec)) {
        r->t0 = (uint32_t)occ.n_trec, r->nt = tris;
        for (uint32_t t = 0; t < tris; t++) {
            occ_trec *q = &occ.trec[occ.n_trec++];
            occ_part(s, mode, indexed, (int)(3 * t), 3, ptr, &q->qr, &q->qp);
        }
        occ.tri_used += tris;
        return;
    }
    occ_part(s, mode, indexed, 0, n, ptr, &r->qr, &r->qp);
}

static uint32_t occ_result(GLuint q)
{
    GLuint v = 0;
    occ.get(q, GL_QUERY_RESULT, &v);
    return v;
}

static void occ_give_back(GLuint q)
{
    if (q && grow_arr((void **)&occ.pool, &occ.cap_pool, occ.n_pool + 1, sizeof *occ.pool))
        occ.pool[occ.n_pool++] = q;
}

static void occ_sum(occ_cnt *t, const occ_cnt *s)
{
    t->draws += s->draws, t->tris += s->tris, t->d_norast += s->d_norast, t->t_norast += s->t_norast;
    t->d_occl += s->d_occl, t->t_occl += s->t_occl, t->d_part += s->d_part, t->d_vis += s->d_vis;
    t->smp_rast += s->smp_rast, t->smp_kept += s->smp_kept;
    t->p_tris += s->p_tris, t->p_norast += s->p_norast, t->p_occl += s->p_occl;
}

static const char *const OCC_NAME[OCC_CLS] = { "3D opaque ", "3D blended", "2D / other " };

static double occ_pc(uint64_t a, uint64_t b)
{
    return b ? 100.0 * (double)a / (double)b : 0.0;
}

static void occ_report(void)
{
    const double f = occ.window ? (double)occ.window : 1.0;
    for (int c = 0; c < OCC_CLS; c++) {
        const occ_cnt *w = &occ.win[c];
        if (!w->draws)
            continue;
        fprintf(stderr,
                "[occstat] %s: %.1f draws, %.0f triangles a frame | no fragment %.1f%% of the draws (%.1f%% of the triangles) | "
                "OCCLUDED %.1f%% (%.1f%% of the triangles) | partly %.1f%% | visible %.1f%% | fragments %.0f a frame, %.1f%% lost to the depth test "
                "(rasterised x%.2f of what stays) | d3d_draw's ~19 us on the occluded: %.2f ms a frame\n",
                OCC_NAME[c], w->draws / f, w->tris / f, occ_pc(w->d_norast, w->draws), occ_pc(w->t_norast, w->tris),
                occ_pc(w->d_occl, w->draws), occ_pc(w->t_occl, w->tris), occ_pc(w->d_part, w->draws), occ_pc(w->d_vis, w->draws),
                w->smp_rast / f, occ_pc(w->smp_rast - w->smp_kept, w->smp_rast),
                w->smp_kept ? (double)w->smp_rast / (double)w->smp_kept : 0.0, w->d_occl * OCC_US_PER_DRAW / f);
    }
    occ_cnt all = { 0 };
    for (int c = 0; c < OCC_CLS; c++)
        occ_sum(&all, &occ.win[c]);
    fprintf(stderr, "[occstat] all       : %.1f draws a frame | no fragment %.1f%% | OCCLUDED %.1f%% (%.1f%% of the triangles) | partly %.1f%% | visible %.1f%% (%u frames)\n",
            all.draws / f, occ_pc(all.d_norast, all.draws), occ_pc(all.d_occl, all.draws), occ_pc(all.t_occl, all.tris),
            occ_pc(all.d_part, all.draws), occ_pc(all.d_vis, all.draws), occ.window);
    if (occ.tri_frames)
        for (int c = 0; c < OCC_CLS; c++) {
            const occ_cnt *w = &occ.win[c];
            if (w->p_tris)
                fprintf(stderr, "[occpoly] %s: %llu triangles told apart one by one (%u frames): no fragment %.1f%%, OCCLUDED %.1f%%, visible %.1f%%\n",
                        OCC_NAME[c], (unsigned long long)w->p_tris, occ.tri_frames, occ_pc(w->p_norast, w->p_tris),
                        occ_pc(w->p_occl, w->p_tris), occ_pc(w->p_tris - w->p_norast - w->p_occl, w->p_tris));
        }
    memset(occ.win, 0, sizeof occ.win);
    occ.window = occ.tri_frames = 0;
}

/* the frame's end, at its present (all its draws made): the results read, the queries given back */
static void occ_frame_end(void)
{
    if (!occ_active())
        return;
    memset(occ.fr, 0, sizeof occ.fr);
    uint32_t fl[3][3] = {{0}};                 /* per flow: draws, no fragment, occluded */
    for (size_t i = 0; i < occ.n_rec; i++) {
        const occ_rec *r = &occ.rec[i];
        occ_cnt *c = &occ.fr[r->cls];
        uint64_t rast = 0, kept = 0;
        if (r->nt) {                    /* told apart: the draw's totals are its triangles' */
            for (uint32_t t = r->t0; t < r->t0 + r->nt; t++) {
                const occ_trec *q = &occ.trec[t];
                const uint32_t k = occ_result(q->qp), a = q->qr ? occ_result(q->qr) : k;
                rast += a, kept += k;
                c->p_tris++;
                if (!a)
                    c->p_norast++;
                else if (!k)
                    c->p_occl++;
                occ_give_back(q->qr), occ_give_back(q->qp);
            }
        } else {
            kept = occ_result(r->qp), rast = r->qr ? occ_result(r->qr) : kept;
            occ_give_back(r->qr), occ_give_back(r->qp);
        }
        c->draws++, c->tris += r->tris, c->smp_rast += rast, c->smp_kept += kept;
        fl[r->flow][0]++, fl[r->flow][1] += !rast, fl[r->flow][2] += rast && !kept;
        if (!rast)
            c->d_norast++, c->t_norast += r->tris;
        else if (!kept)
            c->d_occl++, c->t_occl += r->tris;
        else if (kept < rast)
            c->d_part++;
        else
            c->d_vis++;
    }
    occ_cnt all = { 0 };
    for (int c = 0; c < OCC_CLS; c++)
        occ_sum(&all, &occ.fr[c]), occ_sum(&occ.win[c], &occ.fr[c]);
    if (all.draws && all.draws >= occ.min_draws && occ.lines < occ.max_lines) {
        occ.lines++;
        fprintf(stderr,
                "[occframe] present %u: %llu draws | no fragment %llu | OCCLUDED %llu (%.1f%%) | partly %llu | visible %llu | triangles %llu, "
                "in the occluded draws %llu (%.1f%%) | fragments lost to the depth test %.1f%%%s | ~%.2f ms"
                " | flows draws/none/occluded: course %u/%u/%u scene %u/%u/%u other %u/%u/%u\n",
                occ.presents, (unsigned long long)all.draws, (unsigned long long)all.d_norast, (unsigned long long)all.d_occl,
                occ_pc(all.d_occl, all.draws), (unsigned long long)all.d_part, (unsigned long long)all.d_vis,
                (unsigned long long)all.tris, (unsigned long long)all.t_occl, occ_pc(all.t_occl, all.tris),
                occ_pc(all.smp_rast - all.smp_kept, all.smp_rast), occ.tri_frame ? ", triangles told apart" : "",
                all.d_occl * OCC_US_PER_DRAW, fl[0][0], fl[0][1], fl[0][2], fl[1][0], fl[1][1], fl[1][2], fl[2][0], fl[2][1], fl[2][2]);
    }
    occ.n_rec = occ.n_trec = 0, occ.tri_used = 0;
    if (all.draws)
        occ.window++, occ.tri_frames += occ.tri_frame != 0;
    occ.presents++;
    if (occ.window >= occ.report)
        occ_report();
    occ.tri_frame = occ.tri_every > 0 && occ.presents % (uint32_t)occ.tri_every == 0;
}
#define OCC_FRAME_END() occ_frame_end()
/* draw_now's two ways to draw (its locals s, prim, nv, ni and MODE) */
#define GL_DRAW_ELEMS(ptr)                                                                      \
    do {                                                                                        \
        if (occ_active())                                                                       \
            occ_draw(s, prim, nv, ni, MODE[prim], 1, (ptr));                                    \
        else                                                                                    \
            glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, (ptr));                           \
    } while (0)
#define GL_DRAW_ARRAYS()                                                                        \
    do {                                                                                        \
        if (occ_active())                                                                       \
            occ_draw(s, prim, nv, ni, MODE[prim], 0, NULL);                                     \
        else                                                                                    \
            glDrawArrays(MODE[prim], 0, nv);                                                    \
    } while (0)
#else
static inline int occ_active(void)
{
    return 0;
}
#define OCC_FRAME_END() ((void)0)
#define GL_DRAW_ELEMS(ptr) glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, (ptr))
#define GL_DRAW_ARRAYS() glDrawArrays(MODE[prim], 0, nv)
#endif
#ifdef SR2_DRAWBENCH
/* the bench's split (gfx_gl.h): the draw call alone, from client arrays or from GPU buffers, with its
 * vertices (a client draw's are copied by vitaGL inside the call) */
#define DS_CALL_PART() (draw_vb ? SR2_DS_CALL_VB : SR2_DS_CALL_CL)
#define GL_DRAW_ELEMS_T(ptr)                                                                    \
    do {                                                                                        \
        const int ds_p_ = DS_CALL_PART();                                                       \
        sr2_gfx_ds_v[ds_p_] += (uint64_t)nv;                                                    \
        SR2_DS_WRAP(ds_p_, GL_DRAW_ELEMS(ptr));                                                 \
    } while (0)
#define GL_DRAW_ARRAYS_T()                                                                      \
    do {                                                                                        \
        const int ds_p_ = DS_CALL_PART();                                                       \
        sr2_gfx_ds_v[ds_p_] += (uint64_t)nv;                                                    \
        SR2_DS_WRAP(ds_p_, GL_DRAW_ARRAYS());                                                   \
    } while (0)
#else
#define GL_DRAW_ELEMS_T(ptr) GL_DRAW_ELEMS(ptr)
#define GL_DRAW_ARRAYS_T() GL_DRAW_ARRAYS()
#endif
