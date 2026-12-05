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
static struct {
    int on, direct;      /* direct (`lit_direct`): the array not written, the draw reads the source */
    uint32_t lo, hi, src, gen;
    uint32_t slo, shi;   /* the part of the array left unwritten since it was last made whole */
    uint32_t stamp;      /* the word put at the array's start (slo) by the last direct loop */
} dl;
static struct { uint32_t made, outside; } dl_stat;   /* lit_direct: arrays made for a partial draw; draws over a stale part */
static struct {
    uint32_t gen;
    void (*fn)(const void *, uint8_t *);
    int (*to_gpu)(const void *, hal_light *, const float *);
    const uint8_t *snap;    /* the snapshot: in the command list being carried out, or in own */
    uint32_t n;
    uint8_t *own;           /* a copy of it kept past its list (light_keep), or made where there is no list */
    size_t cap;
} lcur;
typedef struct {
    uint32_t gen, n;
    void (*fn)(const void *, uint8_t *);
    int (*to_gpu)(const void *, hal_light *, const float *);
} light_hdr;

/* the snapshot copied into lcur.own; 0 without memory (the generation dropped: its draws unlit) */
static int light_own(const uint8_t *from, uint32_t n)
{
    if (lcur.cap < n) {
        free(lcur.own);
        lcur.own = (uint8_t *)malloc(n);
        lcur.cap = lcur.own ? n : 0;
    }
    if (!lcur.own) {
        lcur.gen = 0, lcur.snap = NULL;
        return 0;
    }
    memcpy(lcur.own, from, n);
    lcur.snap = lcur.own;
    return 1;
}

/* the end of a command list (gfx_thread.c, the render thread): a snapshot still read from it is
 * copied, the list being written again next (a draw of the next list may still be lit with it) */
static void light_keep(void)
{
    if (lcur.gen && lcur.snap && lcur.snap != lcur.own)
        light_own(lcur.snap, lcur.n);
}

/* The snapshot read where the command list holds it (2026-11-20, performance-facts.md §4s (c): it
 * was copied again here for every lit mesh), until the list's end (light_keep); copied when the
 * job's data does not outlive the job (no render thread: hal_gfx_job_lives) */
static void light_job(const void *data)
{
    const light_hdr *h = (const light_hdr *)data;
    lcur.gen = h->gen, lcur.fn = h->fn, lcur.to_gpu = h->to_gpu, lcur.n = h->n;
    if (hal_gfx_job_lives()) {
        static int hooked;
        if (!hooked)
            hal_gfx_on_list_end(light_keep), hooked = 1;
        lcur.snap = (const uint8_t *)(h + 1);
    } else
        light_own((const uint8_t *)(h + 1), h->n);
}

int d3d_defer_light(uint32_t lo, uint32_t hi, uint32_t src, void (*fn)(const void *snap, uint8_t *vertex),
                    int (*to_gpu)(const void *snap, hal_light *out, const float *sphere), void (*fill)(void *dst, int arg), int arg, uint32_t n,
                    int direct)
{
    DCAP_HOLD();
    dl.on = 0;
    if (hal_gfx_ready() || !fn || !fill || hi <= lo) {
#ifdef SR2_DRAWCAP
        dcap_defer_light(dcap_v_, lo, hi, src, NULL, NULL, arg, n, direct, NULL);
#endif
        return 0;
    }
    once("vertices lit where the draws run (fast-inaccuracy: MGameGL's lighting deferred)");
    light_hdr *h = (light_hdr *)hal_gfx_job_space(light_job, sizeof *h + n);
    h->gen = ++dl.gen ? dl.gen : ++dl.gen, h->n = n, h->fn = fn, h->to_gpu = to_gpu;
    fill(h + 1, arg);                           /* the snapshot written in the list (no copy of it here) */
#ifdef SR2_DRAWCAP
    dcap_defer_light(dcap_v_, lo, hi, src, (const void *)fn, (const void *)to_gpu, arg, n, direct, h + 1);
#endif
    hal_gfx_job_done();
    dl.on = 1, dl.lo = lo, dl.hi = hi, dl.src = src, dl.direct = direct;
    if (direct) {
        /* a NaN the game never stores, at the array's first word: every
         * writer of that array (the loop, the faces 0x1000cf30, their lifted
         * code) starts there, so a draw finding it gone knows the array was
         * written since and takes it as before (light_still) */
        dl.stamp = 0xFFA50000u | (dl.gen & 0xFFFFu);
        if (dl.slo != dl.shi && lo != dl.slo)
            dl.slo = dl.shi = 0;                /* another array: the stamp tells only of its own */
        memcpy(hle_ptr(lo), &dl.stamp, 4);
        if (dl.slo == dl.shi)
            dl.slo = lo, dl.shi = hi;
        else
            dl.slo = lo < dl.slo ? lo : dl.slo, dl.shi = hi > dl.shi ? hi : dl.shi;
    } else if (lo <= dl.slo && hi >= dl.shi)
        dl.slo = dl.shi = 0;
#ifdef SR2_FAST_INACCURACY
    if (sk_capturing)                           /* the scenery's skip: the item's lighting (skip.c, a lit record) */
        sk_dl_n++, sk_dl_lo = lo, sk_dl_hi = hi, sk_dl_src = src, sk_dl_direct = (uint32_t)direct;
#endif
    return 1;
}

/* lit_direct: where a draw of vbytes at verts reads its vertices. Inside the
 * range lit now (light_of): its source. Over another part of that range: the
 * range made whole first (the copy the loop skipped), then as before. Over a
 * part of the array left unwritten by an earlier loop: counted (it reads what
 * an earlier copy left; the proof runs fill it with 0xff to show it). */
static uint32_t lit_read_from(uint32_t verts, size_t vbytes, uint32_t light)
{
    if (!dl.slo && !dl.shi)
        return verts;
    uint32_t w;
    memcpy(&w, hle_ptr(dl.slo), 4);
    if (w != dl.stamp) {                        /* written since by another: as before */
        dl.slo = dl.shi = 0, dl.direct = 0;
        return verts;
    }
    if (dl.on && dl.direct && light)
        return dl.src + (verts - dl.lo);
    if (verts >= dl.shi || verts + vbytes <= dl.slo)
        return verts;
    if (dl.on && dl.direct && verts < dl.hi && verts + vbytes > dl.lo) {
        memmove(hle_ptr(dl.lo), hle_ptr(dl.src), dl.hi - dl.lo);
        dl.direct = 0, dl_stat.made++;
        if (dl.lo <= dl.slo && dl.hi >= dl.shi)
            dl.slo = dl.shi = 0;
        if (verts >= dl.lo && verts + vbytes <= dl.hi)
            return verts;
    }
    dl_stat.outside++;
    return verts;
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
#ifdef SR2_FAST_INACCURACY
    /* fz_equal: NEON, 64 bytes a loop; newlib's memcmp is a byte loop on the Vita (the same answer) */
    int same = fz_equal(copy, (const uint8_t *)hle_ptr(dl.src + (verts - dl.lo)), vbytes);
#else
    int same = !memcmp(copy, hle_ptr(dl.src + (verts - dl.lo)), vbytes);   /* else written since by someone else: as it is */
#endif
    WORK_ADD(WK_CMP_BYTES, vbytes);
    PROF_END(PROF_B_LCMP, t_lcmp);
    return same;
}
