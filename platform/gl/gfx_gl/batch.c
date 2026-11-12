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
    size_t v, i;                        /* in held_v (not mapped), and the indices in held_i (always) */
    const hal_vertex *mv;               /* mapped: the vertices where they are (the arena), not copied */
    const hal_vertex *base;             /* mapped: their arena block; they start at base + off */
    int off;
} held_draw;
static held_draw held[HELD_MAX];
static int n_held;
static hal_vertex *held_v;
static uint16_t *held_i;
static size_t cap_v, cap_i, used_v, used_i;

static int sortable(const hal_draw_state *s)
{
    return !s->blend && s->z_test && s->z_write && (s->z_func == 2 || s->z_func == 4);
}

static int by_texture(const void *a, const void *b)
{
    const held_draw *x = a, *y = b;
    if (x->s.texture != y->s.texture)
        return x->s.texture < y->s.texture ? -1 : 1;
    return x->order - y->order;
}

/* `merge_draws` (hal_option, 1 by default): after the sort, consecutive held triangle lists
 * whose state is the same in every field (the texture, the render states, the shader's
 * transform rows, no GPU lighting) go to the GPU as one draw. The same triangles in the same
 * order with the same state: the same picture, fewer vitaGL calls on the render thread.
 * Mapped draws of one arena block (gfx_gl.c gfxgl_vertex_space) are drawn from the block's
 * start, their indices moved by each draw's place in it: no vertex copied, and the scratch
 * memory not read back (it is uncached on the Vita: run22's draw_joined, which copied the
 * vertices out of it, made core 1 the limit). The indices are read from held_i (ordinary
 * memory). Draws not mapped are joined by copying their vertices out of held_v, up to
 * 65 535 vertices a draw, into the scratch memory when there is some, else into buffers of
 * our own drawn as client arrays (draw_joined). */
static int merge_on(void)
{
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
           !memcmp(a->xtl, b->xtl, sizeof a->xtl) && !a->light && !b->light;
}

static unsigned long merged_in, merged_out, merged_runs, merged_in_place;

static void draw_held(const held_draw *h)
{
    const uint16_t *ix = h->ni ? held_i + h->i : NULL;
    if (h->mv) {
        int mapped = map_idx(&ix, h->ni);
        draw_now(&h->s, h->prim, h->mv, h->nv, ix, h->ni, mapped);
    } else
        draw_now(&h->s, h->prim, held_v + h->v, h->nv, ix, h->ni, 0);
}

static int grow(void **p, size_t *cap, size_t need, size_t size);

/* held[k, e) joined into one draw; 0 when no memory can hold it. Without scratch memory
 * (the Vita's default since 2026-11-11, and Linux) the joined vertices and indices go
 * into buffers of our own, drawn as client arrays: vitaGL copies them inside the call. */
static int draw_joined(int k, int e, int nv, int ni)
{
    static hal_vertex *own_v;
    static uint16_t *own_i;
    static size_t cap_ov, cap_oi;
    const hal_vertex *base = held[k].base;
    hal_vertex *mv = NULL;
    uint16_t *mi = NULL;
    int in_scratch = 1;
    if (!base && !(mv = (hal_vertex *)gl_host_scratch((size_t)nv * sizeof *mv)))
        in_scratch = 0;
    if (in_scratch && !(mi = (uint16_t *)gl_host_scratch((size_t)ni * sizeof *mi))) {
        if (base)
            return 0;                   /* mapped vertices need their indices beside them */
        in_scratch = 0;
    }
    /* without scratch memory, a run whose vertices follow each other in held_v (draws that
     * came one after another) is drawn from there: only its indices are written */
    int in_place = 0;
    if (!in_scratch) {
        in_place = 1;
        for (int q = k + 1; q < e && in_place; q++)
            in_place = held[q].v == held[q - 1].v + (size_t)held[q - 1].nv;
        if ((!in_place && !grow((void **)&own_v, &cap_ov, (size_t)nv, sizeof *own_v)) ||
            !grow((void **)&own_i, &cap_oi, (size_t)ni, sizeof *own_i))
            return 0;
        mv = in_place ? held_v + held[k].v : own_v, mi = own_i;
    }
    int at = 0, ai = 0, top = 0;
    for (int q = k; q < e; q++) {
        const held_draw *h = &held[q];
        const uint16_t *ix = h->ni ? held_i + h->i : NULL;
        const int first = base ? h->off : at;           /* the draw's first vertex in what is drawn */
        if (!base && !in_place)
            memcpy(mv + at, held_v + h->v, (size_t)h->nv * sizeof *mv);
        if (ix)
            for (int t = 0; t < h->ni; t++)
                mi[ai + t] = (uint16_t)(ix[t] + first);
        else
            for (int t = 0; t < h->nv; t++)
                mi[ai + t] = (uint16_t)(first + t);
        ai += ix ? h->ni : h->nv;
        at += h->nv;
        if (first + h->nv > top)
            top = first + h->nv;
    }
    draw_now(&held[k].s, HAL_TRIANGLES, base ? base : mv, base ? top : nv, mi, ni, in_scratch);
    merged_in += (unsigned long)(e - k), merged_out++, merged_in_place += (unsigned long)in_place;
    if (!(++merged_runs & 4095))
        fprintf(stderr, "[gfx] draws merged: %lu draws into %lu (merge_draws), %lu of them drawn in place\n", merged_in, merged_out,
                merged_in_place);
    return 1;
}

/* can held[e] join the run that starts at h */
static int joins(const held_draw *h, const held_draw *n, int nv)
{
    return n->prim == HAL_TRIANGLES && n->base == h->base && (h->base || nv + n->nv <= 65535) && same_state(&n->s, &h->s);
}

static void flush_held(void)
{
    if (!n_held)
        return;
    qsort(held, (size_t)n_held, sizeof *held, by_texture);
    for (int k = 0; k < n_held;) {
        const held_draw *h = &held[k];
        int e = k + 1, nv = h->nv, ni = h->ni ? h->ni : h->nv;
        if (merge_on() && h->prim == HAL_TRIANGLES)
            while (e < n_held && joins(h, &held[e], nv)) {
                nv += held[e].nv, ni += held[e].ni ? held[e].ni : held[e].nv;
                e++;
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

void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    const hal_vertex *base;
    int mapped = take_space(v, &base);
    const int own = v && v == own_space;    /* written by d3d.c straight into held_v (held_space) */
    own_space = NULL;
    /* `lit_flush` (hal_option, 0 by default): an opaque draw lit by the GPU (cars, crowd) is
     * drawn at once without drawing the held run first: one more reordering of opaque draws,
     * as the sort's, instead of cutting the run (and its merges) at every lit model */
    static int lit_flush = -1;
    if (lit_flush < 0)
        lit_flush = hal_option("lit_flush", 0) != 0;
    if (s->light && !lit_flush && sortable(s) && nv > 0) {
        draw_now(s, prim, v, nv, idx, ni, mapped && map_idx(&idx, ni));
        return;
    }
    if (!sortable(s) || nv <= 0 || s->light) {     /* lit by the GPU: its lighting and normals are for now */
        flush_held();
        draw_now(s, prim, v, nv, idx, ni, mapped && map_idx(&idx, ni));
        return;
    }
    if (n_held == HELD_MAX)
        flush_held();
    size_t nidx = idx ? (size_t)ni : 0;
    /* the indices kept in ordinary memory (read again at the flush); the vertices too when
     * not mapped */
    if (!grow((void **)&held_i, &cap_i, used_i + nidx, sizeof *held_i) ||
        (!mapped && !grow((void **)&held_v, &cap_v, used_v + (size_t)nv, sizeof *held_v))) {
        flush_held();
        draw_now(s, prim, v, nv, idx, ni, mapped && map_idx(&idx, ni));
        return;
    }
    held_draw *h = &held[n_held];
    h->s = *s, h->prim = prim, h->nv = nv, h->ni = (int)nidx, h->order = n_held;
    h->i = used_i;
    if (nidx)
        memcpy(held_i + used_i, idx, nidx * sizeof *idx);
    used_i += nidx;
    if (mapped) {
        h->mv = v, h->base = base, h->off = (int)(v - base), h->v = 0;
    } else {
        h->mv = NULL, h->base = NULL, h->off = 0, h->v = used_v;
        /* in place when d3d.c wrote them there; moved down (no reallocation: the space was
         * reserved past it) when a flush since emptied the held list */
        if (!own)
            memcpy(held_v + used_v, v, (size_t)nv * sizeof *v);
        else if (v != held_v + used_v)
            memmove(held_v + used_v, v, (size_t)nv * sizeof *v);
        used_v += (size_t)nv;
    }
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
    int mapped = map_draw(v, &idx, ni);
    draw_now(s, prim, v, nv, idx, ni, mapped);
}
#endif
