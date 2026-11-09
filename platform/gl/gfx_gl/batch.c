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

static void flush_held(void)
{
    if (!n_held)
        return;
    qsort(held, (size_t)n_held, sizeof *held, by_texture);
    for (int k = 0; k < n_held; k++) {
        const held_draw *h = &held[k];
        if (h->mv)
            draw_now(&h->s, h->prim, h->mv, h->nv, h->mi, h->ni, 1);
        else
            draw_now(&h->s, h->prim, held_v + h->v, h->nv, h->ni ? held_i + h->i : NULL, h->ni, 0);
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
#endif
