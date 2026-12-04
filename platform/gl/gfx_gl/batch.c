/* gfx_gl/batch.c — gfxgl_draw: opaque draws held and sorted by texture (fast builds),
 * else drawn at once.
 * Part of gfx_gl.c, included there in its place (one translation unit: its
 * static GL state is shared); never compiled alone. */

#ifdef SR2_FAST_INACCURACY
/* Opaque draws sorted by texture (--fast-inaccuracy only:
 * the order changes, so pixels where two opaque draws meet at the same depth
 * may differ). A run of consecutive draws with no blending, the depth test
 * LESS or LESSEQUAL and depth writes on is held back, then drawn sorted by
 * texture, in their own order within one texture. Any other draw, and any
 * other call here (clear, read, write, present, a texture's upload or
 * release, a resize), draws the run first. */
enum { HELD_MAX = 2048 };
typedef struct {
    hal_draw_state s;
    int prim, nv, ni, order;
    size_t v, i;                        /* the vertices in held_v, the indices in held_i */
    GLuint vb, ib;                      /* a static draw's GPU buffers instead (static.c), never merged */
    int fid;                            /* a small frozen mesh drawn as client arrays: its id and version (static.c), else 0 */
    uint32_t fver;
    uint32_t base;                      /* arena: its vertices at base in the course's buffer vb, its indices in held_i */
    int arena;
} held_draw;
static int pend_fid;                    /* gfxgl_draw_static's small mesh, for the gfxgl_draw that follows it */
static uint32_t pend_fver;
static int run_cached(int k, int e, int nv, int ni);   /* static.c: a merged run from its GPU buffers */
static void draw_arena(int k, int e, int ni);          /* static.c: a run of the course's arena */
static held_draw held[HELD_MAX];
static int n_held;
/* the held draws in their drawing order (flush_held): sorted as 8-byte keys, the texture then the order
 * they came in, not as the 216-byte structs (2026-11-28, study/draw-chain-review.md §9: qsort moved the
 * whole structs, ~350 KB a frame on the render thread); the same order as by_texture's */
static held_draw *hp[HELD_MAX];
static uint64_t hkey[HELD_MAX];
#define HS(i) (*hp[(i)])
static hal_vertex *held_v;
static uint16_t *held_i;
static size_t cap_v, cap_i, used_v, used_i;

static int held_pending(void)
{
    return n_held != 0;
}

static int sortable(const hal_draw_state *s)
{
    return !s->blend && s->z_test && s->z_write && (s->z_func == 2 || s->z_func == 4);
}

static int by_key(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

/* `merge_draws` (hal_option, 1 by default): after the sort, consecutive held triangle lists
 * whose state is the same in every field (the texture, the render states, the shader's
 * transform rows, no GPU lighting) go to the GPU as one draw. The same triangles in the same
 * order with the same state: the same picture, fewer vitaGL calls on the render thread.
 * Up to 65 535 vertices a draw (u16 indices), drawn as client arrays (draw_joined). */
static int merge_on(void)
{
    if (occ_active())                           /* occstat.c counts the game's draws: none joined */
        return 0;
    static int on = -1;
    if (on < 0)
        on = hal_option("merge_draws", 1) != 0;
    return on;
}

static int same_state(const hal_draw_state *a, const hal_draw_state *b)
{
    return a->texture == b->texture && a->tex_linear_mag == b->tex_linear_mag && a->tex_linear_min == b->tex_linear_min &&
           a->tex_wrap == b->tex_wrap && a->tex_blend == b->tex_blend && a->colorkey == b->colorkey && a->blend == b->blend &&
           a->src_blend == b->src_blend && a->dst_blend == b->dst_blend && a->z_test == b->z_test &&
           a->z_write == b->z_write && a->z_func == b->z_func && a->cull == b->cull && a->specular == b->specular &&
           a->flat == b->flat && a->fog == b->fog && a->fog_color == b->fog_color && a->fog_start == b->fog_start &&
           a->fog_end == b->fog_end && a->vp_x == b->vp_x && a->vp_y == b->vp_y && a->vp_w == b->vp_w &&
           a->vp_h == b->vp_h && a->z_min == b->z_min && a->z_max == b->z_max && a->xform == b->xform &&
           !memcmp(a->xr, b->xr, sizeof a->xr) && !memcmp(a->xfog, b->xfog, sizeof a->xfog) &&
           !memcmp(a->xtl, b->xtl, sizeof a->xtl) && !a->light && !b->light && a->fade == b->fade &&
           (!a->fade || a->fade_t == b->fade_t);
}

static unsigned long merged_in, merged_out, merged_runs, merged_in_place;

static void draw_held(const held_draw *h)
{
    if (h->vb) {                                /* from its GPU buffers */
        draw_vb = h->vb, draw_ib = h->ib;
        draw_now(&h->s, h->prim, NULL, h->nv, NULL, h->ni);
        draw_vb = draw_ib = 0;
        return;
    }
    draw_guard("held", &h->s, h->prim, held_v + h->v, h->nv, h->ni ? held_i + h->i : NULL, h->ni);
    draw_now(&h->s, h->prim, held_v + h->v, h->nv, h->ni ? held_i + h->i : NULL, h->ni);
}

static int grow(void **p, size_t *cap, size_t need, size_t size);

/* held[k, e) joined into one draw, as client arrays (vitaGL copies them inside the call);
 * 0 when no memory can hold it. A run whose vertices follow each other in held_v (draws
 * that came one after another) is drawn from there: only its indices are written. */
static int draw_joined(int k, int e, int nv, int ni)
{
    static hal_vertex *own_v;
    static uint16_t *own_i;
    static size_t cap_ov, cap_oi;
    int in_place = 1;
    for (int q = k + 1; q < e && in_place; q++)
        in_place = HS(q).v == HS(q - 1).v + (size_t)HS(q - 1).nv;
    if ((!in_place && !grow((void **)&own_v, &cap_ov, (size_t)nv, sizeof *own_v)) ||
        !grow((void **)&own_i, &cap_oi, (size_t)ni, sizeof *own_i))
        return 0;
    hal_vertex *mv = in_place ? held_v + HS(k).v : own_v;
    uint16_t *mi = own_i;
    int at = 0, ai = 0;
    for (int q = k; q < e; q++) {
        const held_draw *h = &HS(q);
        const uint16_t *ix = h->ni ? held_i + h->i : NULL;
        if (!in_place)
            memcpy(mv + at, held_v + h->v, (size_t)h->nv * sizeof *mv);
        if (ix)
            for (int t = 0; t < h->ni; t++)
                mi[ai + t] = (uint16_t)(ix[t] + at);
        else
            for (int t = 0; t < h->nv; t++)
                mi[ai + t] = (uint16_t)(at + t);
        ai += ix ? h->ni : h->nv;
        at += h->nv;
    }
    draw_guard("merged", &HS(k).s, HAL_TRIANGLES, mv, nv, mi, ni);
    draw_now(&HS(k).s, HAL_TRIANGLES, mv, nv, mi, ni);
    merged_in += (unsigned long)(e - k), merged_out++, merged_in_place += (unsigned long)in_place;
    WORK_R_ADD(WR_CL_MERGED, e - k);
    if (!in_place)
        WORK_R_ADD(WR_CL_MERGE_COPY, (size_t)nv * sizeof *mv);
    if (!(++merged_runs & 4095))
        fprintf(stderr, "[gfx] draws merged: %lu draws into %lu (merge_draws), %lu of them drawn in place\n", merged_in, merged_out,
                merged_in_place);
    return 1;
}

/* can held[e] join the run that starts at h */
static int joins(const held_draw *h, const held_draw *n, int nv)
{
    return n->prim == HAL_TRIANGLES &&
           (h->arena ? n->arena && n->vb == h->vb : !h->vb && !n->vb && nv + n->nv <= 65535) && same_state(&n->s, &h->s);
}

static void flush_held_body(void);
static void flush_held(void)
{
    if (!n_held)
        return;
    SR2_DS_WRAP(SR2_DS_BATCH, flush_held_body());      /* the bench's split (gfx_gl.h) */
}

static void flush_held_body(void)
{
    for (int i = 0; i < n_held; i++)              /* by_texture's order: the texture (signed), then the order */
        hkey[i] = (uint64_t)((uint32_t)held[i].s.texture ^ 0x80000000u) << 32 | (uint32_t)held[i].order;
    qsort(hkey, (size_t)n_held, sizeof *hkey, by_key);
    for (int i = 0; i < n_held; i++)
        hp[i] = &held[(uint32_t)hkey[i]];
    for (int k = 0; k < n_held;) {
        const held_draw *h = &HS(k);
        int e = k + 1, nv = h->nv, ni = h->ni ? h->ni : h->nv;
        if (merge_on() && h->prim == HAL_TRIANGLES)
            while (e < n_held && joins(h, &HS(e), nv)) {
                nv += HS(e).nv, ni += HS(e).ni ? HS(e).ni : HS(e).nv;
                e++;
            }
        if (h->arena) {                         /* the course's arena: one buffer, the indices alone */
            draw_arena(k, e, ni);
            k = e;
            continue;
        }
        if (e - k >= 2 && run_cached(k, e, nv, ni)) {
            k = e;
            continue;
        }
        if (e - k >= 2 && draw_joined(k, e, nv, ni)) {
            k = e;
            continue;
        }
        draw_held(h);
        k++;
    }
    n_held = 0, used_v = used_i = 0;
}

static int grow(void **p, size_t *cap, size_t need, size_t size)
{
    if (need <= *cap)
        return 1;
    size_t c = *cap ? *cap : 4096;
    while (c < need)
        c *= 2;
    void *q = realloc(*p, c * size);
    if (!q)
        return 0;
    *p = q, *cap = c;
    return 1;
}

static void gfxgl_draw_body(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    SR2_DS_WRAP(SR2_DS_BATCH, gfxgl_draw_body(s, prim, v, nv, idx, ni));   /* the bench's split (gfx_gl.h) */
}

static void gfxgl_draw_body(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    draw_guard("in", s, prim, v, nv, idx, ni);
#ifdef SR2_WORK
    {
        const size_t nb = (size_t)(nv > 0 ? nv : 0) * (s->light ? sizeof(hal_lit_vertex) : sizeof(hal_vertex));
        WORK_R_ADD(sr2_draw_src & 1u ? WR_CL_IN_KEPT : sr2_draw_src & 4u ? WR_CL_IN_FZ : sr2_draw_src & 2u ? WR_CL_IN_GEN : WR_CL_IN_OTHER, nb);
        if (s->light)
            WORK_R_ADD(WR_CL_IN_LITGPU, nb);
    }
#endif
    const int fid = pend_fid;               /* a small frozen mesh's identity, from the call just before */
    const uint32_t fver = pend_fver;
    pend_fid = 0;
    const int own = v && v == own_space;    /* written by d3d.c straight into held_v (held_space) */
    own_space = NULL;
    /* an opaque draw lit by the GPU (cars, crowd: its lighting is d3d.c's one static
     * hal_light, its vertices 48 bytes) is drawn at once, the held run left as it is: a
     * reordering of opaque draws, as the sort's (holding them too, 2026-11-12, gained nothing
     * on the console: run26) */
    if (s->light && sortable(s) && nv > 0) {
        draw_now(s, prim, v, nv, idx, ni);
        return;
    }
    if (!sortable(s) || nv <= 0) {
        flush_held();
        draw_now(s, prim, v, nv, idx, ni);
        return;
    }
    if (n_held == HELD_MAX)
        flush_held();
    size_t nidx = idx ? (size_t)ni : 0;
    if (!grow((void **)&held_i, &cap_i, used_i + nidx, sizeof *held_i) ||
        !grow((void **)&held_v, &cap_v, used_v + (size_t)nv, sizeof *held_v)) {
        flush_held();
        draw_now(s, prim, v, nv, idx, ni);
        return;
    }
    held_draw *h = &held[n_held];
    h->s = *s, h->prim = prim, h->nv = nv, h->ni = (int)nidx, h->order = n_held;
    h->vb = h->ib = 0, h->arena = 0;
    h->fid = fid, h->fver = fver;
    h->i = used_i;
    if (nidx)
        memcpy(held_i + used_i, idx, nidx * sizeof *idx);
    WORK_R_ADD(WR_CL_HELD_I, nidx * sizeof *idx);
    if (!own)
        WORK_R_ADD(WR_CL_HELD_V, (size_t)nv * sizeof *v);
    used_i += nidx;
    h->v = used_v;
    /* in place when d3d.c wrote them there; moved down (no reallocation: the space was
     * reserved past it) when a flush since emptied the held list */
    if (!own)
        memcpy(held_v + used_v, v, (size_t)nv * sizeof *v);
    else if (v != held_v + used_v)
        memmove(held_v + used_v, v, (size_t)nv * sizeof *v);
    used_v += (size_t)nv;
    n_held++;
}

/* the next draw's vertex memory when the platform gives none (gfxgl_vertex_space): the
 * end of held_v, so a held draw's vertices are not copied again; NULL without room */
static hal_vertex *held_space(int nv)
{
    if (!grow((void **)&held_v, &cap_v, used_v + (size_t)nv, sizeof *held_v))
        return NULL;
    return held_v + used_v;
}
#else
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    draw_now(s, prim, v, nv, idx, ni);
}
#endif
