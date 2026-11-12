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
    GLuint vb, ib;                      /* a static draw's GPU buffers instead (gfxgl_draw_static) */
} held_draw;
static held_draw held[HELD_MAX];
static int n_held;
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
 * Up to 65 535 vertices a draw (u16 indices), drawn as client arrays (draw_joined). */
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
    if (h->vb) {                                /* from its GPU buffers */
        draw_vb = h->vb, draw_ib = h->ib;
        draw_now(&h->s, h->prim, NULL, h->nv, NULL, h->ni);
        draw_vb = draw_ib = 0;
        return;
    }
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
        in_place = held[q].v == held[q - 1].v + (size_t)held[q - 1].nv;
    if ((!in_place && !grow((void **)&own_v, &cap_ov, (size_t)nv, sizeof *own_v)) ||
        !grow((void **)&own_i, &cap_oi, (size_t)ni, sizeof *own_i))
        return 0;
    hal_vertex *mv = in_place ? held_v + held[k].v : own_v;
    uint16_t *mi = own_i;
    int at = 0, ai = 0;
    for (int q = k; q < e; q++) {
        const held_draw *h = &held[q];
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
    draw_now(&held[k].s, HAL_TRIANGLES, mv, nv, mi, ni);
    merged_in += (unsigned long)(e - k), merged_out++, merged_in_place += (unsigned long)in_place;
    if (!(++merged_runs & 4095))
        fprintf(stderr, "[gfx] draws merged: %lu draws into %lu (merge_draws), %lu of them drawn in place\n", merged_in, merged_out,
                merged_in_place);
    return 1;
}

/* can held[e] join the run that starts at h */
static int joins(const held_draw *h, const held_draw *n, int nv)
{
    return n->prim == HAL_TRIANGLES && !h->vb && !n->vb && nv + n->nv <= 65535 && same_state(&n->s, &h->s);
}

static void flush_held(void)
{
    if (!n_held) {
        static_reap();
        return;
    }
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
    static_reap();                              /* the static buffers given up, now unread */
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
    h->vb = h->ib = 0;
    h->i = used_i;
    if (nidx)
        memcpy(held_i + used_i, idx, nidx * sizeof *idx);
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

/* a static draw (gfxgl_draw_static): held and sorted as the others when it would be, from its
 * GPU buffers (vb, ib), never merged; else drawn at once, as gfxgl_draw would */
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
