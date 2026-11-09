/* d3d/defer_light.c — MGameGL's lighting deferred to where the draws run (fast builds, D14).
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's
 * static state is shared); never compiled alone. */

/* Lighting deferred to where the draws run (src/hle/gfx_native.h,
 * d3d_defer_light; fast-inaccuracy builds only call it). The game's thread
 * keeps the range of guest memory the vertex loop left unlit and where it
 * copied it from (dl); the render thread keeps the lighting's inputs of the
 * latest such loop (lcur), sent in order with the draws (light_job). A draw
 * whose vertices lie in the range and still equal their source is lit in
 * its own copy, before anything reads it; any other draw is left alone. */
static struct { int on; uint32_t lo, hi, src, gen; } dl;
static struct {
    uint32_t gen;
    void (*fn)(const void *, uint8_t *);
    int (*to_gpu)(const void *, hal_light *);
    uint8_t *snap;
    size_t cap;
} lcur;
typedef struct {
    uint32_t gen, n;
    void (*fn)(const void *, uint8_t *);
    int (*to_gpu)(const void *, hal_light *);
} light_hdr;

static void light_job(const void *data)
{
    const light_hdr *h = (const light_hdr *)data;
    if (lcur.cap < h->n) {
        free(lcur.snap);
        lcur.snap = (uint8_t *)malloc(h->n);
        lcur.cap = lcur.snap ? h->n : 0;
    }
    if (!lcur.snap) {
        lcur.gen = 0;
        return;
    }
    memcpy(lcur.snap, h + 1, h->n);
    lcur.gen = h->gen, lcur.fn = h->fn, lcur.to_gpu = h->to_gpu;
}

int d3d_defer_light(uint32_t lo, uint32_t hi, uint32_t src, void (*fn)(const void *snap, uint8_t *vertex),
                    int (*to_gpu)(const void *snap, hal_light *out), const void *snap, uint32_t n)
{
    dl.on = 0;
    if (hal_gfx_ready() || !fn || hi <= lo)
        return 0;
    once("vertices lit where the draws run (fast-inaccuracy: MGameGL's lighting deferred)");
    light_hdr *h = (light_hdr *)hal_gfx_job_space(light_job, sizeof *h + n);
    h->gen = ++dl.gen ? dl.gen : ++dl.gen, h->n = n, h->fn = fn, h->to_gpu = to_gpu;
    memcpy(h + 1, snap, n);
    hal_gfx_job_done();
    dl.on = 1, dl.lo = lo, dl.hi = hi, dl.src = src;
    return 1;
}

/* the deferred generation a draw of vbytes at verts may get, or 0: inside
 * the range; whether its vertices still equal their source is asked of
 * their copy in the job (light_still), one read of guest memory fewer */
static uint32_t light_of(uint32_t verts, size_t vbytes, uint32_t stride)
{
    if (!dl.on || stride != 32 || verts < dl.lo || verts + vbytes > dl.hi || ((verts - dl.lo) & 31))
        return 0;
    return dl.gen;
}
/* the job's copy of the vertices (made with no guest code run since the
 * draw's call: the same bytes) against their source */
static int light_still(const uint8_t *copy, uint32_t verts, size_t vbytes)
{
    PROF_BEGIN(t_lcmp);
    int same = !memcmp(copy, hle_ptr(dl.src + (verts - dl.lo)), vbytes);   /* else written since by someone else: as it is */
    WORK_ADD(WK_CMP_BYTES, vbytes);
    PROF_END(PROF_B_LCMP, t_lcmp);
    return same;
}
