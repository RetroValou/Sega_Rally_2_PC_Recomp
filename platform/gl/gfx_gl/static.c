/* gfx_gl/static.c — the frozen meshes drawn from GPU buffers of their own (fast builds, D14;
 * platform/vita/docs/performance-facts.md §4s (e), §1b, §4g).
 * Part of gfx_gl.c, included there after batch.c (one translation unit: its static GL state is
 * shared); never compiled alone.
 *
 * A frozen mesh's vertices, once converted (src/dx6 fz_conv_put, a version `ver`), and its indices
 * are put in GPU buffers once; its later draws copy nothing, neither here nor in vitaGL (whose copy
 * of client arrays costs core 1 ~3.5 µs a KB, gpubench run 1). It was done once (plan 2b, 2026-11-12)
 * and removed on 2026-11-15 for one-frame polygons that turned out to be the crowd's (§4g corrected);
 * vita_gpubench found vitaGL's buffers right in every pattern tried. Kept careful all the same:
 *  - only meshes of `static_min` vertices or more (64): smaller ones stay client arrays and merge
 *    (every frozen mesh in a buffer, never merged, made core 1 wait 3.6-4.2 ms at the swap, run28-30;
 *    the 2026-11-13 threshold, 256, held only 15-25 % of the frozen bytes: on the PC a frame draws
 *    ~95 frozen meshes, 126-183 KB, of which 64 vertices or more ~20 draws and 60-75 % of the bytes);
 *  - a version is put in a buffer only after `static_age` draws (8): a mesh being faded (a new
 *    version at each draw) never uploads;
 *  - a mesh whose buffer is given up again within `static_ban` frames (60) of the last time keeps its
 *    client arrays for the stage (a churn); one given up now and then is uploaded again (Riviera's
 *    meshes switch between lit by the GPU and unlit as its lights come and go, a new conversion each
 *    time, ~0.17 a frame: banning at the second give-up took 117 of its meshes out, run99);
 *  - no buffer deleted while a stage is drawn: a given-up one waits in the graveyard until the
 *    stage's end (gfxgl_static_reset: glFinish, then every buffer deleted). A full graveyard
 *    deletes through vitaGL, which defers the frees of buffers drawn in its last 4 frames;
 *  - `static_vbo=0` (options) turns it all off.
 * The buffers given up wait in the graveyard until the stage's end: Riviera ~1 000 of them, a few MB.
 * Drawn as gfxgl_draw would: held and sorted with the opaque run when sortable (never merged), a lit
 * opaque one at once, the rest after the run. */
#ifdef SR2_FAST_INACCURACY
uint32_t sr2_gfx_static_max = 16384;            /* the frozen ids that may have buffers (a global: no limit in the code) */
static struct stat_buf_t {
    GLuint vb, ib;
    uint32_t ver;                               /* the version in the buffers (0: none) */
    uint32_t seen_ver;                          /* the version being counted, and its draws */
    uint16_t seen;
    uint8_t banned;
    uint32_t given_frame;                       /* the frame of the last give-up (0: never) */
} *stat_buf;
static uint32_t stat_max;
static GLuint *grave;
static int ngrave, grave_cap;
static struct { unsigned long draws, uploads, bytes, given_up, banned, small, young, grave_full, over; } sst;

static int st_min = -1, st_age, st_ban;        /* static_min, static_age, static_ban: read once */
static uint32_t st_frame = 1;                   /* frames presented (gfxgl_present: static_frame) */
static void static_frame(void) { st_frame++; }
static void static_opts(void)
{
    if (st_min >= 0)
        return;
    st_min = hal_option("static_min", 64), st_age = hal_option("static_age", 8), st_ban = hal_option("static_ban", 60);
}

static int static_on(void)
{
    static int on = -1;
    if (on < 0) {
        on = hal_option("static_vbo", 1) != 0;
        fprintf(stderr, "[gfx] frozen meshes %s\n", on ? "drawn from GPU buffers of their own (static_vbo)" : "copied at each draw (static_vbo=0)");
    }
    return on;
}

static void static_bury(GLuint b)
{
    if (!b)
        return;
    if (ngrave == grave_cap) {
        const int cap = grave_cap ? grave_cap * 2 : 1024;
        GLuint *g = cap <= 65536 ? realloc(grave, (size_t)cap * sizeof *g) : NULL;
        if (!g) {                               /* deleted now: vitaGL keeps a buffer drawn lately until it is done */
            p_glDeleteBuffers(1, &b);
            sst.grave_full++;
            return;
        }
        grave = g, grave_cap = cap;
    }
    grave[ngrave++] = b;
}

void gfxgl_static_free(int id)
{
    if (!stat_buf || id <= 0 || (uint32_t)id >= stat_max || !stat_buf[id].vb)
        return;
    struct stat_buf_t *b = &stat_buf[id];
    static_bury(b->vb), static_bury(b->ib);
    b->vb = b->ib = 0, b->ver = 0;
    sst.given_up++;
    static_opts();
    if (b->given_frame && st_frame - b->given_frame <= (uint32_t)st_ban && !b->banned)
        b->banned = 1, sst.banned++;
    b->given_frame = st_frame;
}

void gfxgl_static_reset(void)
{
    if (!stat_buf || !current())
        return;
    FLUSH_HELD();                               /* nothing held reads a buffer any more */
    glFinish();                                 /* the GPU done with every frame drawn so far */
    for (uint32_t k = 1; k < stat_max; k++) {
        if (stat_buf[k].vb)
            p_glDeleteBuffers(1, &stat_buf[k].vb);
        if (stat_buf[k].ib)
            p_glDeleteBuffers(1, &stat_buf[k].ib);
    }
    memset(stat_buf, 0, (size_t)stat_max * sizeof *stat_buf);
    if (ngrave)
        p_glDeleteBuffers(ngrave, grave);
    fprintf(stderr, "[gfx] frozen meshes' buffers: a stage ended; %lu draws from buffers, %lu uploads (%lu KB), %lu given up, %lu "
                    "meshes banned, %lu graveyard buffers deleted now, %lu deleted early (graveyard full), %lu ids past the limit\n",
            sst.draws, sst.uploads, sst.bytes / 1024, sst.given_up, sst.banned, (unsigned long)ngrave, sst.grave_full, sst.over);
    ngrave = 0;
}

/* a static draw held or drawn as gfxgl_draw would */
static void static_draw(const hal_draw_state *s, int prim, GLuint vb, GLuint ib, int nv, int ni)
{
    if (s->light || !sortable(s)) {             /* as gfxgl_draw: a lit opaque one at once, the rest after the run */
        if (!sortable(s))
            flush_held();
        draw_vb = vb, draw_ib = ib;
        draw_now(s, prim, NULL, nv, NULL, ni);
        draw_vb = draw_ib = 0;
        return;
    }
    if (n_held == HELD_MAX)
        flush_held();
    held_draw *h = &held[n_held];
    h->s = *s, h->prim = prim, h->nv = nv, h->ni = ni, h->order = n_held;
    h->v = h->i = 0, h->vb = vb, h->ib = ib;
    n_held++;
}

int gfxgl_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                      const uint16_t *idx, int ni)
{
    if (!static_on() || id <= 0 || !ver || nv <= 0 || !v || !current() || prim < 1 || prim > 6)
        return 0;
    static_opts();
    if (!stat_buf) {
        stat_max = sr2_gfx_static_max < 2 ? 2 : sr2_gfx_static_max;
        if (!(stat_buf = calloc(stat_max, sizeof *stat_buf)))
            stat_max = 0;
        fprintf(stderr, "[gfx] frozen meshes with buffers of their own: ids under %u, %d vertices or more, after %d draws, kept "
                        "as client arrays "
                        "when given up twice within %d frames\n", stat_max, st_min, st_age, st_ban);
    }
    if ((uint32_t)id >= stat_max) {
        sst.over++;
        return 0;
    }
    if (nv < st_min) {
        sst.small++;
        return 0;
    }
    struct stat_buf_t *b = &stat_buf[id];
    if (b->banned)
        return 0;
    if (b->ver != ver) {
        if (b->vb)                              /* its contents changed: the old buffers given up */
            gfxgl_static_free(id);
        if (b->banned)
            return 0;
        if (b->seen_ver != ver)
            b->seen_ver = ver, b->seen = 0;
        if (++b->seen < st_age) {
            sst.young++;
            return 0;                           /* drawn as client arrays until it has stayed the same */
        }
        const size_t vs = s->light ? sizeof(hal_lit_vertex) : sizeof(hal_vertex);
        WORK_R_T0(t_up);                        /* bench.csv's r_gpu_up* (work.h) */
        p_glGenBuffers(1, &b->vb);
        p_glBindBuffer(GL_ARRAY_BUFFER, b->vb);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * vs), v, GL_STATIC_DRAW);
        p_glBindBuffer(GL_ARRAY_BUFFER, 0);
        b->ib = 0;
        if (idx && ni > 0) {
            p_glGenBuffers(1, &b->ib);
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->ib);
            p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * 2), idx, GL_STATIC_DRAW);
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
        b->ver = ver;
        sst.uploads++, sst.bytes += (size_t)nv * vs + (idx && ni > 0 ? (size_t)ni * 2 : 0);
        WORK_R_NS(WR_GPU_UP_NS, t_up);
        WORK_R_ADD(WR_GPU_UP, 1);
        WORK_R_ADD(WR_GPU_UP_BYTES, (size_t)nv * vs + (idx && ni > 0 ? (size_t)ni * 2 : 0));
    }
    sst.draws++;
    static_draw(s, prim, b->vb, b->ib, nv, idx && ni > 0 ? ni : 0);
    return 1;
}
#else
static void static_frame(void) {}
int gfxgl_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                      const uint16_t *idx, int ni)
{
    (void)s, (void)prim, (void)id, (void)ver, (void)v, (void)nv, (void)idx, (void)ni;
    return 0;
}
void gfxgl_static_free(int id) { (void)id; }
void gfxgl_static_reset(void) {}
#endif
