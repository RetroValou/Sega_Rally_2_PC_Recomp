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
    size_t v, i;
    const hal_vertex *mv;               /* mapped: the vertices and indices where they are, not copied */
    const uint16_t *mi;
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
 * transform rows, no GPU lighting) go to the GPU as one draw: their vertices end to end, their
 * indices moved by each one's first vertex (a draw without indices gets 0..n-1). The same
 * triangles in the same order with the same state: the same picture, fewer vitaGL calls on
 * the render thread. Up to 65 535 vertices a draw; without scratch memory for the joined
 * copy, drawn one by one as before. */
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

static unsigned long merged_in, merged_out, merged_runs;

static void draw_held(const held_draw *h)
{
    if (h->mv)
        draw_now(&h->s, h->prim, h->mv, h->nv, h->mi, h->ni, 1);
    else
        draw_now(&h->s, h->prim, held_v + h->v, h->nv, h->ni ? held_i + h->i : NULL, h->ni, 0);
}

/* held[k, e) joined into one draw; 0 when the scratch memory cannot hold the copy */
static int draw_joined(int k, int e, int nv, int ni)
{
    hal_vertex *mv = (hal_vertex *)gl_host_scratch((size_t)nv * sizeof *mv);
    uint16_t *mi = mv ? (uint16_t *)gl_host_scratch((size_t)ni * sizeof *mi) : NULL;
    if (!mv || !mi)
        return 0;
    int at = 0, ai = 0;
    for (int q = k; q < e; q++) {
        const held_draw *h = &held[q];
        const hal_vertex *v = h->mv ? h->mv : held_v + h->v;
        const uint16_t *ix = h->mv ? h->mi : h->ni ? held_i + h->i : NULL;
        memcpy(mv + at, v, (size_t)h->nv * sizeof *v);
        if (ix)
            for (int t = 0; t < h->ni; t++)
                mi[ai + t] = (uint16_t)(ix[t] + at);
        else
            for (int t = 0; t < h->nv; t++)
                mi[ai + t] = (uint16_t)(at + t);
        ai += ix ? h->ni : h->nv;
        at += h->nv;
    }
    draw_now(&held[k].s, HAL_TRIANGLES, mv, nv, mi, ni, 1);
    merged_in += (unsigned long)(e - k), merged_out++;
    if (!(++merged_runs & 4095))
        fprintf(stderr, "[gfx] draws merged: %lu draws into %lu (merge_draws)\n", merged_in, merged_out);
    return 1;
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
            while (e < n_held && held[e].prim == HAL_TRIANGLES && nv + held[e].nv <= 65535 && same_state(&held[e].s, &h->s)) {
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
    int mapped = map_draw(v, &idx, ni);
    gfxgl_draw_mapped(s, prim, v, nv, idx, ni, mapped);
}

void gfxgl_draw_mapped(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni, int mapped)
{
    if (!sortable(s) || nv <= 0 || s->light) {     /* lit by the GPU: its lighting and normals are for now */
        flush_held();
        draw_now(s, prim, v, nv, idx, ni, mapped);
        return;
    }
    if (n_held == HELD_MAX)
        flush_held();
    size_t nidx = idx ? (size_t)ni : 0;
    if (mapped) {
        held_draw *h = &held[n_held++];
        h->s = *s, h->prim = prim, h->nv = nv, h->ni = (int)nidx, h->order = n_held - 1;
        h->mv = v, h->mi = idx;
        return;
    }
    if (!grow((void **)&held_v, &cap_v, used_v + (size_t)nv, sizeof *held_v) ||
        !grow((void **)&held_i, &cap_i, used_i + nidx, sizeof *held_i)) {
        flush_held();
        draw_now(s, prim, v, nv, idx, ni, 0);
        return;
    }
    held_draw *h = &held[n_held];
    h->s = *s, h->prim = prim, h->nv = nv, h->ni = (int)nidx, h->order = n_held;
    h->v = used_v, h->i = used_i, h->mv = NULL, h->mi = NULL;
    memcpy(held_v + used_v, v, (size_t)nv * sizeof *v);
    if (nidx)
        memcpy(held_i + used_i, idx, nidx * sizeof *idx);
    used_v += (size_t)nv, used_i += nidx;
    n_held++;
}
#else
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    int mapped = map_draw(v, &idx, ni);
    draw_now(s, prim, v, nv, idx, ni, mapped);
}

void gfxgl_draw_mapped(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni, int mapped)
{
    draw_now(s, prim, v, nv, idx, ni, mapped);
}
#endif
