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
 *  - only meshes of `static_min` vertices or more (32; 64 until run G1, 2026-12-04): smaller ones stay client arrays and merge;
 *    lit by the GPU (never merged), `static_min_lit` (4 since run K2, 2026-12-04: core 1 -0.23 ms on the console)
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

static int st_min = -1, st_min_lit, st_age, st_ban;   /* static_min, static_min_lit, static_age, static_ban: read once */
static uint32_t st_frame = 1;                   /* frames presented (gfxgl_present: static_frame) */
static void static_frame(void) { st_frame++; }
static void static_opts(void)
{
    if (st_min >= 0)
        return;
    st_min = hal_option("static_min", 32), st_min_lit = hal_option("static_min_lit", 4), st_age = hal_option("static_age", 8), st_ban = hal_option("static_ban", 60);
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

/* The merged runs of small frozen meshes in GPU buffers of their own (`run_vbo`, 2026-11-28; study/
 * draw-chain-review.md « A »). A run batch.c merges (flush_held: consecutive opaque triangle lists of
 * one state after the sort by texture) whose every draw is a small frozen mesh (under static_min
 * vertices, drawn as client arrays: id and version from gfxgl_draw_static) is the same vertices and
 * indices whenever it is the same list of (id, version): its merged arrays are kept in two buffers
 * once the same run has come `run_age` times in a row, and drawn from them, the state its first
 * draw's as draw_joined's. The same triangles in the same order with the same state: the same
 * picture; vitaGL's copy of the client arrays (~3.5 µs a KB on the console's core 1, gpubench run 1)
 * and the index rebasing are not made again. An id's mesh (its vertices and indices) is fixed for a
 * stage (the freeze's entry keys both; a change is a new version); the runs are forgotten at the
 * stage's end with the meshes' buffers (gfxgl_static_reset). A run's buffers not drawn for
 * `run_keep` frames make room for another (deleted then: vitaGL frees a buffer it drew in its
 * last frames only once the GPU is done); no more than `run_kb` KB in all. */
#define RUNS_N 4096u
static struct run_t {
    uint32_t key, n, nv, ni;                    /* key 0: free */
    uint32_t last, seen;                        /* the frame last drawn or seen, the times seen in a row */
    uint32_t bytes;
    GLuint vb, ib;
} *runs;
static uint32_t runs_bytes;
static struct { unsigned long hits, made, seen, evicted, over; } rst;
static int run_on = -1, run_age, run_keep, run_kb;

static void runs_opts(void)
{
    if (run_on >= 0)
        return;
    run_on = hal_option("run_vbo", 0) != 0;   /* no gain on the console (performance-facts §4z10): apart, off */
    run_age = hal_option("run_age", 3), run_keep = hal_option("run_keep", 120), run_kb = hal_option("run_kb", 16384);
    if (run_on)
        fprintf(stderr, "[gfx] merged runs of small frozen meshes drawn from GPU buffers (run_vbo): after %d frames the "
                        "same, given up after %d frames unused, %d KB at most\n", run_age, run_keep, run_kb);
}

static void run_drop(struct run_t *r)            /* unused for run_keep frames, or the stage done (glFinish) */
{
    if (r->vb)
        p_glDeleteBuffers(1, &r->vb);
    if (r->ib)
        p_glDeleteBuffers(1, &r->ib);
    runs_bytes -= r->bytes;
    memset(r, 0, sizeof *r);
}

static void runs_reset(void)                    /* gfxgl_static_reset: after glFinish, before the graveyard goes */
{
    if (!runs)
        return;
    for (uint32_t k = 0; k < RUNS_N; k++)
        if (runs[k].key)
            run_drop(&runs[k]);
    runs_bytes = 0;
    fprintf(stderr, "[gfx] merged runs' buffers: a stage ended; %lu runs drawn from buffers, %lu made, %lu given up, %lu over "
                    "the size\n", rst.hits, rst.made, rst.evicted, rst.over);
}

static uint32_t run_key(int k, int e)
{
    uint32_t h = 2166136261u ^ (uint32_t)(e - k);
    for (int q = k; q < e; q++) {
        const held_draw *d = &HS(q);
        if (!d->fid)
            return 0;
        h = (h ^ (uint32_t)d->fid) * 16777619u;
        h = (h ^ d->fver) * 16777619u;
        h = (h ^ ((uint32_t)d->nv << 16 ^ (uint32_t)d->ni)) * 16777619u;
    }
    return h ? h : 1;
}

/* held[k, e) drawn from its run's buffers: 1 done, 0 not (draw_joined draws it) */
static int run_cached(int k, int e, int nv, int ni)
{
    runs_opts();
    if (!run_on || !static_on())
        return 0;
    const uint32_t key = run_key(k, e);
    if (!key)
        return 0;
    if (!runs && !(runs = calloc(RUNS_N, sizeof *runs)))
        return 0;
    const uint32_t n = (uint32_t)(e - k);
    struct run_t *r = NULL, *spare = NULL;
    for (uint32_t s = key & (RUNS_N - 1), p = 0; p < 8; p++, s = (s + 1) & (RUNS_N - 1)) {
        struct run_t *c = &runs[s];
        if (c->key == key && c->n == n && c->nv == (uint32_t)nv && c->ni == (uint32_t)ni) {
            r = c;
            break;
        }
        if (!spare && (!c->key || st_frame - c->last > (uint32_t)run_keep))
            spare = c;
    }
    if (!r || !r->vb)
        WORK_R_ADD(WR_RUN_MISS, 1);
    if (!r) {                                   /* first seen: counted from now */
        if (!spare)
            return 0;
        if (spare->key) {
            rst.evicted++;
            run_drop(spare);
        }
        r = spare;
        r->key = key, r->n = n, r->nv = (uint32_t)nv, r->ni = (uint32_t)ni, r->seen = 1, r->last = st_frame;
        rst.seen++;
        return 0;
    }
    if (!r->vb) {
        r->seen = r->last == st_frame - 1 || r->last == st_frame ? r->seen + 1 : 1;
        r->last = st_frame;
        if (r->seen < (uint32_t)run_age)
            return 0;
        const uint32_t bytes = (uint32_t)nv * (uint32_t)sizeof(hal_vertex) + (uint32_t)ni * 2u;
        if (runs_bytes + bytes > (uint32_t)run_kb * 1024u) {
            rst.over++;
            return 0;
        }
        WORK_R_T0(t_run);                       /* bench.csv's r_run_made* (work.h) */
        /* the run's arrays as draw_joined makes them */
        static hal_vertex *rv;
        static uint16_t *ri;
        static size_t cap_rv, cap_ri;
        if (!grow((void **)&rv, &cap_rv, (size_t)nv, sizeof *rv) || !grow((void **)&ri, &cap_ri, (size_t)ni, sizeof *ri))
            return 0;
        int at = 0, ai = 0;
        for (int q = k; q < e; q++) {
            const held_draw *h = &HS(q);
            const uint16_t *ix = h->ni ? held_i + h->i : NULL;
            memcpy(rv + at, held_v + h->v, (size_t)h->nv * sizeof *rv);
            if (ix)
                for (int t = 0; t < h->ni; t++)
                    ri[ai + t] = (uint16_t)(ix[t] + at);
            else
                for (int t = 0; t < h->nv; t++)
                    ri[ai + t] = (uint16_t)(at + t);
            ai += ix ? h->ni : h->nv;
            at += h->nv;
        }
        p_glGenBuffers(1, &r->vb);
        p_glBindBuffer(GL_ARRAY_BUFFER, r->vb);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * sizeof *rv), rv, GL_STATIC_DRAW);
        p_glBindBuffer(GL_ARRAY_BUFFER, 0);
        p_glGenBuffers(1, &r->ib);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, r->ib);
        p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * 2), ri, GL_STATIC_DRAW);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        r->bytes = bytes, runs_bytes += bytes;
        rst.made++;
        WORK_R_NS(WR_RUN_MADE_NS, t_run);
        WORK_R_ADD(WR_RUN_MADE, 1);
    }
    r->last = st_frame;
    WORK_R_ADD(WR_RUN_HITS, 1);
    draw_vb = r->vb, draw_ib = r->ib;
    draw_now(&HS(k).s, HAL_TRIANGLES, NULL, nv, NULL, ni);
    draw_vb = draw_ib = 0;
    merged_in += n, merged_out++;
    if (!(++rst.hits & 8191))
        fprintf(stderr, "[gfx] merged runs from buffers: %lu drawn, %lu made, %lu seen, %lu given up, %lu over the size, %u KB\n",
                rst.hits, rst.made, rst.seen, rst.evicted, rst.over, runs_bytes / 1024);
    return 1;
}

/* The course's arena (4c, `course_vbo`, 2026-11-28; TODO « 4, the design »). The course's nodes drawn
 * natively (src/dx6 course_run, hal.h sr2_gfx_course) are frozen meshes fixed for the stage, small (the
 * per-mesh buffers above take 64 vertices or more, unmerged) and drawn sorted and merged: their
 * converted vertices go once into a few large buffers of 65 535 vertices, appended where nothing was
 * written yet (glMapBufferRange, unsynchronized: the GPU reads no byte being written; vitaGL maps in
 * place), and a run of one buffer with one state is one glDrawElements with our indices rebased. The
 * same triangles in the same order with the same state as the client arrays' merge: the same picture;
 * vitaGL's copy of the vertices (~3.5 µs a KB on the console's core 1) is not made. A mesh enters after
 * `course_age` draws of one version (2); a new version takes new room (the old wasted until the stage
 * ends, gfxgl_static_reset: glFinish, then the buffers deleted); `course_kb` (16384, owner 2026-11-29) bounds the room. */
#define AR_V 65535u
#define AR_MAX 64
static struct { GLuint vb; uint32_t used; } ar[AR_MAX];
static int ar_n;
static struct ar_slot { uint32_t ver, seen_ver, base; uint16_t chunk, seen; } *ar_slot;
static int ar_on = -1, ar_age, ar_chunks;
static struct { unsigned long draws, uploads, kb, full, young; } ast;

static int arena_on(void)
{
    if (ar_on < 0) {
        ar_on = hal_option("course_vbo", 1) != 0 && p_mapr && p_unmap;
        ar_age = hal_option("course_age", 2);
        ar_chunks = (int)(((size_t)hal_option("course_kb", 16384) * 1024u) / ((size_t)AR_V * sizeof(hal_vertex)));
        ar_chunks = ar_chunks < 1 ? 1 : ar_chunks > AR_MAX ? AR_MAX : ar_chunks;
        if (ar_on)
            fprintf(stderr, "[gfx] the course's nodes from one arena of GPU buffers (course_vbo): %d buffers of %u vertices at "
                            "most, after %d draws\n", ar_chunks, AR_V, ar_age);
    }
    return ar_on;
}

/* id's mesh (version ver) held from the arena: 1, else 0 (drawn as usual) */
static int arena_draw(const hal_draw_state *s, int id, uint32_t ver, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    if (!arena_on() || s->light || !sortable(s) || (uint32_t)nv > AR_V)
        return 0;
    if (!ar_slot && !(ar_slot = calloc(stat_max, sizeof *ar_slot)))
        return 0;
    struct ar_slot *a = &ar_slot[id];
    if (a->ver != ver) {
        if (a->seen_ver != ver)
            a->seen_ver = ver, a->seen = 0;
        if (++a->seen < ar_age) {
            ast.young++;
            return 0;
        }
        if (!ar_n || ar[ar_n - 1].used + (uint32_t)nv > AR_V) {
            if (ar_n == ar_chunks) {
                ast.full++;
                return 0;
            }
            GLuint b = 0;
            p_glGenBuffers(1, &b);
            p_glBindBuffer(GL_ARRAY_BUFFER, b);
            p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)AR_V * sizeof(hal_vertex)), NULL, GL_STATIC_DRAW);
            p_glBindBuffer(GL_ARRAY_BUFFER, 0);
            ar[ar_n].vb = b, ar[ar_n].used = 0, ar_n++;
        }
        const int c = ar_n - 1;
        const size_t at = (size_t)ar[c].used * sizeof(hal_vertex), bytes = (size_t)nv * sizeof(hal_vertex);
        WORK_R_T0(t_up);
        p_glBindBuffer(GL_ARRAY_BUFFER, ar[c].vb);
        void *p = p_mapr(GL_ARRAY_BUFFER, (GLintptr)at, (GLsizeiptr)bytes,
                         GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT | GL_MAP_INVALIDATE_RANGE_BIT);
        if (p) {
            memcpy(p, v, bytes);
            p_unmap(GL_ARRAY_BUFFER);
        }
        p_glBindBuffer(GL_ARRAY_BUFFER, 0);
        if (!p) {
            fprintf(stderr, "[gfx] the course's arena: no mapping, turned off\n");
            ar_on = 0;
            return 0;
        }
        a->ver = ver, a->chunk = (uint16_t)c, a->base = ar[c].used;
        ar[c].used += (uint32_t)nv;
        ast.uploads++, ast.kb += bytes / 1024;
        WORK_R_NS(WR_GPU_UP_NS, t_up);
        WORK_R_ADD(WR_GPU_UP, 1);
        WORK_R_ADD(WR_GPU_UP_BYTES, bytes);
    }
    if (n_held == HELD_MAX)
        flush_held();
    const size_t nidx = idx ? (size_t)ni : 0;
    if (!grow((void **)&held_i, &cap_i, used_i + nidx, sizeof *held_i))
        return 0;
    held_draw *h = &held[n_held];
    h->s = *s, h->prim = HAL_TRIANGLES, h->nv = nv, h->ni = (int)nidx, h->order = n_held;
    h->v = 0, h->i = used_i, h->vb = ar[a->chunk].vb, h->ib = 0, h->arena = 1, h->base = a->base;
    h->fid = 0, h->fver = 0;
    if (nidx)
        memcpy(held_i + used_i, idx, nidx * sizeof *idx);
    used_i += nidx;
    n_held++;
    ast.draws++;
    return 1;
}

static void draw_arena(int k, int e, int ni)
{
    static uint16_t *ai;
    static size_t cap_ai;
    if (!grow((void **)&ai, &cap_ai, (size_t)ni, sizeof *ai))
        return;
    int at = 0;
    for (int q = k; q < e; q++) {
        const held_draw *h = &HS(q);
        const uint16_t b = (uint16_t)h->base;
        if (h->ni) {
            const uint16_t *ix = held_i + h->i;
            for (int t = 0; t < h->ni; t++)
                ai[at + t] = (uint16_t)(ix[t] + b);
            at += h->ni;
        } else {
            for (int t = 0; t < h->nv; t++)
                ai[at + t] = (uint16_t)(b + t);
            at += h->nv;
        }
    }
    draw_vb = HS(k).vb;
    draw_now(&HS(k).s, HAL_TRIANGLES, NULL, 0, ai, at);
    draw_vb = 0;
    if (e - k >= 2)
        merged_in += (unsigned long)(e - k), merged_out++;
    if (!(ast.draws & 0xFFFFF) && ast.draws)
        fprintf(stderr, "[gfx] the course's arena: %lu draws, %lu meshes put (%lu KB), %d buffers, %lu not put (full)\n", ast.draws,
                ast.uploads, ast.kb, ar_n, ast.full);
}

void gfxgl_static_free(int id)
{
    if (ar_slot && id > 0 && (uint32_t)id < stat_max)
        ar_slot[id].ver = 0;                    /* its room in the arena wasted until the stage ends */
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
    runs_reset();
    for (int c = 0; c < ar_n; c++)
        p_glDeleteBuffers(1, &ar[c].vb);
    if (ar_n || ast.draws)
        fprintf(stderr, "[gfx] the course's arena: a stage ended; %lu draws, %lu meshes put (%lu KB), %d buffers, %lu not put "
                        "(full)\n", ast.draws, ast.uploads, ast.kb, ar_n, ast.full);
    ar_n = 0;
    if (ar_slot)
        memset(ar_slot, 0, (size_t)stat_max * sizeof *ar_slot);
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
    h->v = h->i = 0, h->vb = vb, h->ib = ib, h->arena = 0;
    h->fid = 0, h->fver = 0;
    n_held++;
}

static int gfxgl_draw_static_body(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                                  const uint16_t *idx, int ni);
int gfxgl_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                      const uint16_t *idx, int ni)
{
    int r;
    SR2_DS_WRAP(SR2_DS_BATCH, r = gfxgl_draw_static_body(s, prim, id, ver, v, nv, idx, ni));   /* the bench's split */
    return r;
}

static int gfxgl_draw_static_body(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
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
    if (sr2_gfx_course && prim == HAL_TRIANGLES && arena_draw(s, id, ver, v, nv, idx, ni))
        return 1;
    const size_t st_nb = (size_t)nv * (s->light ? sizeof(hal_lit_vertex) : sizeof(hal_vertex));
    (void)st_nb;                                /* bench.csv r_st_* only (work.h) */
    /* a mesh lit by the GPU is never merged (same_state): static_min, kept for the merges, need not
     * apply to it (static_min_lit; the small lit meshes were ~52 KB a frame of client arrays, PC
     * champ10_1 enhanced, 2026-12-04) */
    if (nv < (s->light ? st_min_lit : st_min)) {
        sst.small++;
        WORK_R_ADD(WR_ST_SMALL, st_nb);
        if (s->light)
            WORK_R_ADD(WR_ST_SMALL_LIT, st_nb);
        pend_fid = id, pend_fver = ver;         /* drawn as client arrays next: its identity for run_cached */
        return 0;
    }
    struct stat_buf_t *b = &stat_buf[id];
    if (b->banned) {
        WORK_R_ADD(WR_ST_BANNED, st_nb);
        return 0;
    }
    if (b->ver != ver) {
        if (b->vb)                              /* its contents changed: the old buffers given up */
            gfxgl_static_free(id);
        if (b->banned)
            return 0;
        if (b->seen_ver != ver)
            b->seen_ver = ver, b->seen = 0;
        if (++b->seen < st_age) {
            sst.young++;
            WORK_R_ADD(WR_ST_YOUNG, st_nb);
            return 0;                           /* drawn as client arrays until it has stayed the same */
        }
        const size_t vs = s->light ? sizeof(hal_lit_vertex) : sizeof(hal_vertex);
        WORK_R_T0(t_up);                        /* bench.csv's r_gpu_up* (work.h) */
#ifdef SR2_C1SPLIT
        const int ds_up = sr2_ds_push(SR2_DS_UPLOAD);
#endif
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
#ifdef SR2_C1SPLIT
        sr2_ds_pop(ds_up);
#endif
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
