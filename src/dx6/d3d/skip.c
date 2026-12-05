/* d3d/skip.c — the scenery's frozen draws sent again without d3d_draw (fast builds, the `scene_skip`
 * option; owner, 2026-11-23: « sauter d3d pour ce qui reste gelé »). Part of d3d.c, included after
 * freeze.c (one translation unit: d3d.c's static state is shared); never compiled alone.
 *
 * What may make such a draw wrong, and how each is caught: docs/game/hle/exe/scene_skip.md.
 *
 * exe 0x46cfc0's shim (src/hle/exe/objects.c) brackets an item's mesh_draw with d3d_capture_begin
 * and d3d_capture_end(item): when every call reaching d3d_draw was a frozen header alone (fz_mode 2,
 * not lit, no generated vertices, no fade), at most 8 of them, and nothing changed a state, the
 * item's draws are kept (their arguments and the freeze's entry of each). The next time the item
 * comes with the same state (the shim checks the digest, the material and texture, MGameGL's words),
 * d3d_replay(item) checks each kept draw against the freeze (the same entry, its id, epoch, pages,
 * no mark, not mobile, no fade generation moved, no handed-over fade over it, not in the lit
 * path's output) and, when all hold, sends their records as d3d_draw would have: the current
 * viewport, world matrix and draw state (the fog's distances), the frozen id. Nothing else of
 * d3d_draw runs (the lit path's lookups, the device lights, the freeze's hash probe, the fade's
 * work), and MGameGL's mesh_draw and MGameD3D's draw path do not run at all (the shim sets the
 * words they write). When a check fails nothing is sent and the item is drawn as before.
 * A lit item (2026-11-24, `scene_skip_lit`): every draw lit by the one d3d_defer_light of its
 * mesh_draw; its replay has MGameGL make that lighting again first (lit_prep: the words mesh_draw
 * writes before its draw, the snapshot of the lights of now), then sends the headers lit with it. */
#ifdef SR2_FAST_INACCURACY
#include "../../hle/gfx_native.h"                /* d3d_kept, the compact cache's API */
#define SK_DRAWS 8
#define SK_SLOTS 16384u
typedef struct {
    uint32_t prim, fvf, verts, nv, idx, ni, vb, ib, stride;
    uint32_t out;                               /* where the draw read its vertices: verts, or for a lit draw the lit path's output */
    uint8_t st[DS_CORE];                        /* its draw state (course_native) */
    fz_ent *e;
    uint16_t id;
    uint8_t lit;                                /* lit where it runs (d3d_defer_light): verts its source, the freeze's key */
} sk_draw;
typedef struct {
    uint32_t item, epoch, frees, n;
    uint32_t lit, dl_lo, dl_hi, dl_src, dl_direct;   /* a lit item: its one d3d_defer_light's range, made again by the prep */
    sk_draw d[SK_DRAWS];
} sk_item;
static sk_item *sk_tab;
static struct {
    uint32_t calls, n, bad, lit_frozen, lit_other;
    uint32_t bad_mode, bad_light, bad_gen, bad_fd;  /* the last refused draw (scene_cache_verify's report) */
    uint64_t ns[2];                             /* the study: the item's time in d3d_draw, in the light's snapshot */
    sk_draw d[SK_DRAWS];
} skc;
static struct { unsigned long replayed, lit, draws, refused, kept, why[10]; } sk_stat;

static sk_item *sk_find(uint32_t item, int make)
{
    if (!sk_tab && !(sk_tab = (sk_item *)calloc(SK_SLOTS, sizeof *sk_tab)))
        return NULL;
    for (uint32_t k = (item * 2654435761u) >> 18, n = 0; n < SK_SLOTS; k = (k + 1) & (SK_SLOTS - 1), n++) {
        if (sk_tab[k].item == item)
            return &sk_tab[k];
        if (!sk_tab[k].item)
            return make ? (sk_tab[k].item = item, &sk_tab[k]) : NULL;
    }
    return NULL;
}

uint64_t d3d_state_digest(void)
{
    defaults();
    return st_dig;
}

void d3d_capture_begin(void)
{
    sk_capturing = 1, sk_changes = sk_xforms = 0, sk_dl_n = 0;
    skc.calls = skc.n = skc.bad = skc.lit_frozen = skc.lit_other = 0;
    skc.bad_mode = skc.bad_light = skc.bad_gen = skc.bad_fd = 0;
    skc.ns[0] = skc.ns[1] = 0;
}

/* draw_body: each call while capturing (counted before anything can return) */
static inline void sk_call(void)
{
    skc.calls += sk_capturing;
}

/* draw_body: a draw about to be sent (its decision made) */
static inline void sk_note(const draw_job *j, uint32_t verts, uint32_t idx, uint32_t vb, uint32_t ib)
{
    if (!sk_capturing)
        return;
    fz_ent *e = (fz_ent *)fz_cur_e;
    if (j->light) {                             /* the study (scene_lit_stat): a lit draw sent frozen, or not */
        if ((j->fz_mode == 2 || j->fz_mode == 5) && !j->gen && !j->fd_apply)
            skc.lit_frozen++;
        else
            skc.lit_other++;
    }
    /* a lit draw kept: lit by this item's own d3d_defer_light (its generation), colours in the
     * vertices (no device lights to snapshot), sent frozen as a header alone */
    const int lit_ok = j->light && j->light == dl.gen && sk_dl_n == 1 && j->stride == 32 && !((j->fvf & 0x10) && !(j->fvf & 0x40));
    /* a faded unlit mesh's draw (fz_mode 5: its fade's parameters alone) is kept too (F2, 2026-11-29): the
     * course's job sends it the same way (d3d_course_add) */
    /* a lit mesh frozen early (fz_lit_early) is not kept before its probation's end: a record's replay
     * does not check its hash */
    if ((j->fz_mode != 2 && !(j->fz_mode == 5 && !j->light)) || (j->light && !lit_ok) || j->gen || j->fd_apply || !e || e->id != j->fz_id ||
        (e && e->lit == 3) || skc.n >= SK_DRAWS) {
        skc.bad++;
        skc.bad_mode = j->fz_mode, skc.bad_light = j->light != 0, skc.bad_gen = j->gen != NULL, skc.bad_fd = j->fd_apply != 0;
        return;
    }
    sk_draw *d = &skc.d[skc.n++];
    d->prim = j->prim, d->fvf = j->fvf, d->verts = j->fz_v, d->nv = j->nv, d->idx = j->has_idx ? idx : 0, d->ni = j->ni;
    d->vb = vb, d->ib = ib, d->stride = j->stride, d->e = e, d->id = (uint16_t)j->fz_id;
    d->out = verts, d->lit = j->light != 0;
    memcpy(d->st, j->s_core, DS_CORE);
}

/* the capture so far (scene_lit_stat): the calls, the draws kept (frozen unlit), the lit ones sent
 * frozen and not, the state changes */
/* the study (scene_lit_stat): a part's time added to the item under capture (0 d3d_draw, 1 the snapshot) */
int sr2_lit_study;                              /* scene_lit_stat on: the parts timed (objects.c sets it) */
int sr2_skip_lit = 1;                           /* scene_skip_lit: the lit items kept too (objects.c sets it) */
void d3d_study_add(int k, uint64_t ns)
{
    if (sk_capturing && k >= 0 && k < 2)
        skc.ns[k] += ns;
}
void d3d_capture_parts(uint64_t *draw_ns, uint64_t *snap_ns)
{
    *draw_ns = skc.ns[0], *snap_ns = skc.ns[1];
}

void d3d_capture_stats(uint32_t *calls, uint32_t *kept, uint32_t *lit_frozen, uint32_t *lit_other, uint32_t *changes)
{
    *calls = skc.calls, *kept = skc.n, *lit_frozen = skc.lit_frozen, *lit_other = skc.lit_other;
    *changes = sk_changes + (sk_xforms > 1);
}

/* the item's capture ended: 1 when its draws were kept */
int d3d_capture_end(uint32_t item)
{
    sk_capturing = 0;
    uint32_t nl = 0;
    for (uint32_t k = 0; k < skc.n; k++)
        nl += skc.d[k].lit;
    /* a lit item: every draw lit by its one lighting call; an unlit one: no lighting call (the
     * replay would leave the lit path's range as the item found it) */
    const int ok = skc.calls && skc.n == skc.calls && !skc.bad && !sk_changes && sk_xforms <= 1 &&
                   (nl ? nl == skc.n && sk_dl_n == 1 && sr2_skip_lit : !sk_dl_n);
    sk_item *r = sk_find(item, ok);
    if (!r)
        return 0;
    if (!ok) {
        r->n = 0;
        return 0;
    }
    r->epoch = fz_epoch, r->frees = fz_frees, r->n = skc.n;
    r->lit = nl != 0, r->dl_lo = sk_dl_lo, r->dl_hi = sk_dl_hi, r->dl_src = sk_dl_src, r->dl_direct = sk_dl_direct;
    memcpy(r->d, skc.d, skc.n * sizeof r->d[0]);
    sk_stat.kept++;
    WORK_ADD(WK_SK_KEPT, 1);
    return 1;
}

/* a handed-over fade over [v, v + n) that d3d_draw would make now (it makes none for a frozen
 * draw whose mesh's fade covers it whole) */
static int sk_fade_pending(uint32_t v, uint32_t n)
{
    if (!fd_n)
        return 0;
    const fd_ent *fd = fd_find(v);
    if (fd && n <= fd->n * 32u)
        return 0;
    uint32_t i = fd_lower(v);
    if (i > 0 && fd_list[i - 1].v + fd_list[i - 1].n * 32u > v)
        return 1;
    return i < fd_n && fd_list[i].v < v + n;
}

/* a lit draw: a handed-over fade that d3d_draw would make now over the lit path's source (it makes
 * none when one fade holds the source whole: fd_cover) */
static int sk_lit_fade(uint32_t src, uint32_t n)
{
    if (!fd_n || fd_cover(src, n))
        return 0;
    uint32_t i = fd_lower(src);
    if (i > 0 && fd_list[i - 1].v + fd_list[i - 1].n * 32u > src)
        return 1;
    return i < fd_n && fd_list[i].v < src + n;
}

/* the kept draw still the freeze's, as fz_decide would find it now: 0 why, or the reason + 1 */
static int sk_check(const sk_draw *d, int pages)
{
    const fz_ent *e = d->e;
    if (d->lit && (!freeze_lit_on() || fz_src_banned(d->verts, d->vb)))
        return 8;                               /* fz_decide would not freeze its source */
    if (!e->used || e->id != d->id || e->v != d->verts || e->vb != d->vb || e->i != d->idx || e->ib != d->ib || e->mobile)
        return 1;
    const uint16_t mark = fz_dirty[e->id];
    if (mark && (mark & 0x3FFFu) == fz_epoch)
        return 2;
    if (fz_is_mobile(d->verts, d->vb))
        return 3;
    if (pages && fz_pages(d->verts, d->vb) + fz_pages(d->idx, d->ib) * 3u != e->pg)
        return 4;
    if (d->stride == 32) {
        const uint32_t *fg = fade_gen(d->verts, d->vb, 0, 0);
        if (fg && e->cgen != *fg)
            return 5;                           /* new colours to send: d3d_draw's fz_mode 4 */
    }
    if (d->lit ? sk_lit_fade(d->verts, d->vb) : sk_fade_pending(d->verts, d->vb))
        return 6;
    if (!d->lit && dl.on && d->verts < dl.hi && d->verts + d->vb > dl.lo)
        return 7;                               /* in the lit path's output: light_of would light it */
    return 0;
}

/* the item's kept draws sent: 1 done (or nothing to draw, as d3d_draw would draw nothing), 0 not
 * (nothing sent: the caller draws it as before). A lit item's lighting is made first by prep(a, b)
 * (MGameGL's lit_prep: what mesh_draw writes up to its draw, and d3d_defer_light with the lights of
 * now); it must leave the lit path's range as the record's, every draw inside it */
int d3d_replay(uint32_t item, int (*prep)(uint32_t, uint32_t), uint32_t a, uint32_t b)
{
    sk_item *r = sk_find(item, 0);
    if (!r || !r->n || r->epoch != fz_epoch || !freeze_on())
        return 0;
    const int pages = r->frees != fz_frees;
    for (uint32_t k = 0; k < r->n; k++) {
        const int why = sk_check(&r->d[k], pages);
        if (why) {
            sk_stat.refused++, sk_stat.why[why]++;
            WORK_ADD(WK_SK_REFUSED, 1);
            return 0;
        }
    }
    if (r->lit) {
        int ok = prep && prep(a, b) && dl.on && dl.lo == r->dl_lo && dl.hi == r->dl_hi && dl.src == r->dl_src &&
                 (uint32_t)dl.direct == r->dl_direct;
        for (uint32_t k = 0; ok && k < r->n; k++)
            ok = light_of(r->d[k].out, r->d[k].vb, 32) == dl.gen && dl.src + (r->d[k].out - dl.lo) == r->d[k].verts;
        if (!ok) {                              /* the caller's mesh_draw makes the same writes and lighting again */
            sk_stat.refused++, sk_stat.why[9]++;
            return 0;
        }
    }
    r->frees = fz_frees;
    defaults();
    if (hal_gfx_ready())
        return 1;                               /* d3d_draw would send nothing either */
    static draw_job hdr;
    draw_job *j = &hdr;
    float minz, maxz;
    viewport_of(&j->vx, &j->vy, &j->vw, &j->vh, j->clip, &minz, &maxz);
    for (uint32_t k = 0; k < r->n; k++) {
        const sk_draw *d = &r->d[k];
        WORK_ADD(WK_DRAWS, 1), WORK_DRAW_TAG();
        WORK_ADD(WK_DRAW_VERTS, d->nv);
        const uint32_t pos = d->fvf & 0xe;
        j->prim = d->prim, j->fvf = d->fvf, j->nv = d->nv, j->ni = d->ni, j->stride = d->stride, j->pos = pos;
        j->has_idx = d->idx != 0, j->tw = HAL_GFX_W, j->th = HAL_GFX_H;
        j->gen = NULL, j->light = 0, j->lights.n = 0;
        if (d->lit) {                           /* lit where it runs with this item's lighting, as d3d_draw sends it */
            (void)lit_read_from(d->out, d->vb, dl.gen);
            j->light = dl.gen;
        }
        memcpy(j->world, world, sizeof world);
        {
            hal_draw_state ds_;
            draw_state(&ds_, pos == 0x4, j->vx, j->vy, j->vw, j->vh, minz, maxz);
            memcpy(j->s_core, &ds_, DS_CORE);
        }
        fz_ent *e = d->e;
        e->last = fz_frame;
        j->fz_mode = 2, j->fz_id = e->id, j->fz_v = d->verts, j->fz_i = d->idx, j->fz_epoch = fz_epoch;
        j->fz_fade = d->stride == 32 && fade_gen(d->verts, d->vb, 0, 0) != NULL;
        j->fd_apply = 0;
        draw_rec *rec;
        rec_put(j, 0, &rec);
        hal_gfx_job_done();
        WORK_ADD(WK_DRAW_FROZEN, 1);
        fz_stat.frozen_b += d->vb + d->ib;
        target_drawn();
    }
    sk_stat.replayed++, sk_stat.lit += r->lit, sk_stat.draws += r->n;
    WORK_ADD(WK_SK_SENT, 1);
    if (!(sk_stat.replayed & (sk_stat.replayed - 1)))
        fprintf(stderr, "[skip] %lu items sent from their record (%lu lit, %lu draws), %lu refused (entry %lu, mark %lu, mobile %lu, "
                "pages %lu, colours %lu, fade %lu, in the lit output %lu, lit source %lu, lighting %lu), %lu records kept\n",
                sk_stat.replayed, sk_stat.lit, sk_stat.draws, sk_stat.refused, sk_stat.why[1], sk_stat.why[2], sk_stat.why[3],
                sk_stat.why[4], sk_stat.why[5], sk_stat.why[6], sk_stat.why[7], sk_stat.why[8], sk_stat.why[9], sk_stat.kept);
    return 1;
}
/* The compact cache (`scene_cache`, 2026-11-28; study/draw-chain-review.md §8): the item's record is
 * the caller's (src/hle/exe/objects.c, one small record an item found by a direct table), and the
 * freeze's checks of each kept draw are made once a generation (fz_gen: d3d/freeze.c), not at every
 * replay: course_bake's replay was slower on the console (performance-facts §4z10), its two large
 * tables and its checks a draw cold lines as d3d_draw's were. */
_Static_assert(DS_CORE <= D3D_KEPT_STATE, "the kept state's room");

/* the last capture's common draw state: 1 when every kept draw had the same, opaque */
int d3d_capture_state(uint8_t *state)
{
    if (!skc.n)
        return 0;
    for (uint32_t k = 1; k < skc.n; k++)
        if (memcmp(skc.d[k].st, skc.d[0].st, DS_CORE))
            return 0;
    hal_draw_state ds;
    memset(&ds, 0, sizeof ds);
    memcpy(&ds, skc.d[0].st, DS_CORE);
    if (ds.blend || !ds.z_test || !ds.z_write || (ds.z_func != 2 && ds.z_func != 4))
        return 0;                               /* only what the render thread sorts by texture anyway */
    memcpy(state, skc.d[0].st, DS_CORE);
    return 1;
}

/* 4b, the course's job (2026-11-28): the natively drawn nodes of a pass as one render-thread job
 * instead of one record a draw. The game's thread checks and counts each node as a draw record would
 * be, and writes its draws as small entries (freeze id, vertices, indices, counts, its state's index)
 * after the pass's common blocks (viewport, world, the distinct states); course_run on the render
 * thread makes each draw_job from them and carries it out as draw_run does (draw_exec). It leaves
 * r_job and rec_sent alone: the records after it are rebuilt as before. */
typedef struct {
    uint32_t fz_v, fz_i, fvf, vb_ib;            /* vb_ib: the frozen bytes (the counters' only) */
    uint16_t nv, ni, fz_id, st;
    uint8_t prim, stride, fade, mode;           /* mode: fz_mode, 2, or 5 with the fade's parameters below (F2) */
    uint32_t fd_from, fd_to;
    float fd_t;
} cr_draw;
typedef struct {
    uint32_t n, ns, tw, th, fz_epoch;
    float vp[8];
    float world[16];
} cr_head;
#define CR_DRAWS 8192
#define CR_STATES 64
static struct {
    int open, use_now;
    cr_head h;
    hal_draw_state now;                         /* the pass's fog, viewport and depth range */
    uint8_t st[CR_STATES][DS_CORE];
    cr_draw d[CR_DRAWS];
} cr;

#if defined(SR2_DRAWCAP) || defined(SR2_DRAWBENCH)
/* DC_KEPT_SEND's blob: each kept draw as 40 bytes whatever the pointers' size (the PC's capture, the
 * console's replay), its freeze entry as its index in fz_tab (the capture starts with the freeze
 * forgotten, so the replay makes the same entries) */
#define KEPT_REC 40u
static void kept_pack(uint8_t *o, const d3d_kept *c)
{
    const uint32_t e = c->e ? (uint32_t)((const fz_ent *)c->e - fz_tab) : 0xFFFFFFFFu;
    const uint32_t w[7] = { c->fvf, c->verts, c->idx, c->vb, c->ib, c->out, e };
    o[0] = c->prim, o[1] = c->stride, o[2] = c->fade, o[3] = c->lit;
    memcpy(o + 4, &c->nv, 2), memcpy(o + 6, &c->ni, 2), memcpy(o + 8, &c->id, 2), memcpy(o + 10, &c->pad2, 2);
    memcpy(o + 12, w, 28);
}
static __attribute__((unused)) void kept_unpack(d3d_kept *c, const uint8_t *o)
{
    uint32_t w[7];
    c->prim = o[0], c->stride = o[1], c->fade = o[2], c->lit = o[3];
    memcpy(&c->nv, o + 4, 2), memcpy(&c->ni, o + 6, 2), memcpy(&c->id, o + 8, 2), memcpy(&c->pad2, o + 10, 2);
    memcpy(w, o + 12, 28);
    c->fvf = w[0], c->verts = w[1], c->idx = w[2], c->vb = w[3], c->ib = w[4], c->out = w[5];
    c->e = w[6] < FZ_TAB && fz_tab ? (void *)&fz_tab[w[6]] : NULL;
}
#endif

static void course_run(const void *data)
{
    const cr_head *h = (const cr_head *)data;
    const uint8_t *st = (const uint8_t *)(h + 1);
    const cr_draw *d = (const cr_draw *)(const void *)(st + (size_t)h->ns * DS_CORE);
    static draw_job j;
    j.vx = h->vp[0], j.vy = h->vp[1], j.vw = h->vp[2], j.vh = h->vp[3];
    memcpy(j.clip, h->vp + 4, sizeof j.clip);
    j.tw = h->tw, j.th = h->th;
    memcpy(j.world, h->world, sizeof j.world);
    j.gen = NULL, j.light = 0, j.lights.n = 0, j.fd_apply = 0;
    j.fz_mode = 2, j.fz_epoch = h->fz_epoch;
    uint32_t cur = 0xFFFFFFFFu;
    for (uint32_t k = 0; k < h->n; k++) {
        const cr_draw *c = &d[k];
        if (c->st != cur)
            memcpy(j.s_core, st + (size_t)c->st * DS_CORE, DS_CORE), cur = c->st;
        j.prim = c->prim, j.fvf = c->fvf, j.nv = c->nv, j.ni = c->ni, j.stride = c->stride, j.pos = c->fvf & 0xe;
        j.has_idx = c->fz_i != 0;
        j.fz_id = c->fz_id, j.fz_v = c->fz_v, j.fz_i = c->fz_i, j.fz_fade = c->fade;
        j.fz_mode = c->mode, j.fd_from = c->fd_from, j.fd_to = c->fd_to, j.fd_t = c->fd_t;
        sr2_gfx_course = 1;
        draw_exec(&j, NULL);
        sr2_gfx_course = 0;
    }
}

/* the pass opened: its viewport, world matrix and fog (now's when use_now, else the last pass's) */
int d3d_course_begin(int use_now)
{
    static hal_draw_state fog_last;
    static int fog_have;
    if (!freeze_on())
        return 0;
    DCAP(DC_COURSE_BEGIN, NULL, 0, 1, (uint32_t)use_now);
    defaults();
    cr.open = 1, cr.h.n = cr.h.ns = 0;
    float minz, maxz;
    viewport_of(&cr.h.vp[0], &cr.h.vp[1], &cr.h.vp[2], &cr.h.vp[3], cr.h.vp + 4, &minz, &maxz);
    draw_state(&cr.now, 0, cr.h.vp[0], cr.h.vp[1], cr.h.vp[2], cr.h.vp[3], minz, maxz);
    if (use_now)
        fog_last = cr.now, fog_have = 1;
    else if (fog_have)
        cr.now.fog = fog_last.fog, cr.now.fog_color = fog_last.fog_color, cr.now.fog_start = fog_last.fog_start,
        cr.now.fog_end = fog_last.fog_end;
    cr.h.tw = HAL_GFX_W, cr.h.th = HAL_GFX_H, cr.h.fz_epoch = fz_epoch;
    memcpy(cr.h.world, world, sizeof world);
    return 1;
}

/* F2 (2026-11-29): a node's kept draws as the course's job can send them now: 1, else 0. As
 * d3d_kept_sendable, but a faded mesh whose colours are new (its copy's colour generation behind) is sent
 * as d3d_draw would send it, its fade's parameters alone (fz_mode 5), when one handed-over fade holds it
 * whole; m5 (n bytes, or NULL): which */
static int cr_ok(const d3d_kept *d, int n, uint8_t *m5)
{
    if (!freeze_on())
        return 0;
    for (int k = 0; k < n; k++) {
        const d3d_kept *c = &d[k];
        if (c->lit || (fd_n && sk_fade_pending(c->verts, c->vb)) || (dl.on && c->verts < dl.hi && c->verts + c->vb > dl.lo))
            return 0;
        int m = 0;
        if (c->fade) {
            const uint32_t *fg = fade_gen(c->verts, c->vb, 0, 0);
            if (!fg)
                return 0;
            if (((const fz_ent *)c->e)->cgen != *fg) {
                const fd_ent *fd = fd_find(c->verts);
                if (!fd || c->vb > fd->n * 32u)
                    return 0;                   /* its colours in guest memory: d3d_draw sends them (fz_mode 4) */
                m = 1;
            }
        }
        if (m5)
            m5[k] = (uint8_t)m;
    }
    return 1;
}

int d3d_course_ok(const d3d_kept *d, int n)
{
    return cr_ok(d, n, NULL);
}

/* a node's kept draws with its kept state: 1 queued in the pass's job, 0 not drawn this frame */
int d3d_course_add(const d3d_kept *d, int n, const uint8_t *state)
{
    uint8_t m5[64];
#ifdef SR2_DRAWCAP
    DCAP_HOLD();
    if (cr.open && n > 0 && n <= 64) {          /* the node's draws and its kept state (the replay calls this again) */
        static uint8_t blob[64 * KEPT_REC + DS_CORE];
        for (int k = 0; k < n; k++)
            kept_pack(blob + (size_t)k * KEPT_REC, &d[k]);
        memcpy(blob + (size_t)n * KEPT_REC, state, DS_CORE);
        DCAP_NOW(DC_COURSE_ADD, blob, (uint32_t)n * KEPT_REC + DS_CORE, 1, (uint32_t)n);
    }
#endif
    if (!cr.open || n > 64 || !cr_ok(d, n, m5) || cr.h.n + (uint32_t)n > CR_DRAWS)
        return 0;
    hal_draw_state ds;
    memset(&ds, 0, sizeof ds);
    memcpy(&ds, state, DS_CORE);
    const hal_draw_state *w = &cr.now;
    ds.fog = w->fog, ds.fog_color = w->fog_color, ds.fog_start = w->fog_start, ds.fog_end = w->fog_end;
    ds.vp_x = w->vp_x, ds.vp_y = w->vp_y, ds.vp_w = w->vp_w, ds.vp_h = w->vp_h, ds.z_min = w->z_min, ds.z_max = w->z_max;
    uint32_t si = cr.h.ns;
    for (uint32_t i = cr.h.ns; i-- > 0;)        /* the nodes come sorted by material: the last state first */
        if (!memcmp(cr.st[i], &ds, DS_CORE)) {
            si = i;
            break;
        }
    if (si == cr.h.ns) {
        if (si == CR_STATES)
            return 0;
        memcpy(cr.st[si], &ds, DS_CORE), cr.h.ns++;
    }
    for (int k = 0; k < n; k++) {
        const d3d_kept *c = &d[k];
        if (c->lit || (c->fvf & 0xe) == 0x4)
            return 0;                           /* unlit 3D only (checked at the take) */
    }
    for (int k = 0; k < n; k++) {
        const d3d_kept *c = &d[k];
        cr_draw *o = &cr.d[cr.h.n++];
        o->fz_v = c->verts, o->fz_i = c->idx, o->fvf = c->fvf, o->vb_ib = c->vb + c->ib;
        o->nv = c->nv, o->ni = c->ni, o->fz_id = c->id, o->st = (uint16_t)si;
        o->prim = c->prim, o->stride = c->stride, o->fade = c->fade, o->mode = 2;
        o->fd_from = o->fd_to = 0, o->fd_t = 0.0f;
        if (m5[k]) {                            /* as d3d_draw: fz_mode 4 made 5, the copy's colour generation taken */
            const fd_ent *fd = fd_find(c->verts);
            fz_ent *e = (fz_ent *)c->e;
            o->mode = 5, o->fd_from = fd->from, o->fd_to = fd->to, o->fd_t = fd->t;
            e->cgen = *fade_gen(c->verts, c->vb, 0, 0);
            fd_stat.sent++;
        }
        WORK_ADD(WK_DRAWS, 1), WORK_DRAW_TAG();
        WORK_ADD(WK_DRAW_VERTS, c->nv);
        WORK_ADD(WK_DRAW_FROZEN, 1);
        fz_stat.frozen_b += c->vb + c->ib;
        target_drawn();
    }
    WORK_ADD(WK_SK_SENT, 1);
    return 1;
}

/* the pass's job sent (nothing when no draw) */
void d3d_course_end(void)
{
    if (!cr.open)
        return;
    DCAP(DC_COURSE_END, NULL, 0, 0);
    cr.open = 0;
    if (!cr.h.n || hal_gfx_ready())
        return;
    const size_t sb = (size_t)cr.h.ns * DS_CORE, sz = sizeof cr.h + ((sb + 3) & ~(size_t)3) + (size_t)cr.h.n * sizeof cr.d[0];
    uint8_t *b = (uint8_t *)hal_gfx_job_space(course_run, sz);
    memcpy(b, &cr.h, sizeof cr.h);
    memcpy(b + sizeof cr.h, cr.st, sb);
    memcpy(b + sizeof cr.h + ((sb + 3) & ~(size_t)3), cr.d, (size_t)cr.h.n * sizeof cr.d[0]);
    hal_gfx_job_done();
}

/* why the last capture was not kept (scene_cache_verify) */
void d3d_capture_why(char *buf, size_t n)
{
    snprintf(buf, n, "calls %u kept %u bad %u (last: fz_mode %u light %u gen %u fade %u) changes %u xforms %u lightings %u",
             skc.calls, skc.n, skc.bad, skc.bad_mode, skc.bad_light, skc.bad_gen, skc.bad_fd, sk_changes, sk_xforms, sk_dl_n);
}

int d3d_capture_take(d3d_kept *out, int max, d3d_kept_light *L)
{
    sk_capturing = 0;
    uint32_t nl = 0;
    for (uint32_t k = 0; k < skc.n; k++)
        nl += skc.d[k].lit;
    /* unlit: no lighting call; lit: every draw lit by its one lighting call (as d3d_capture_end) */
    const int ok = skc.calls && skc.n == skc.calls && !skc.bad && !sk_changes && sk_xforms <= 1 && skc.n <= (uint32_t)max &&
                   (nl ? nl == skc.n && sk_dl_n == 1 && sr2_skip_lit : !sk_dl_n);
    if (!ok)
        return -1;
    L->lo = nl ? sk_dl_lo : 0, L->hi = sk_dl_hi, L->src = sk_dl_src, L->direct = sk_dl_direct;
    for (uint32_t k = 0; k < skc.n; k++) {
        const sk_draw *d = &skc.d[k];
        if (d->nv > 0xFFFF || d->ni > 0xFFFF)
            return -1;
        d3d_kept *o = &out[k];
        o->prim = (uint8_t)d->prim, o->stride = (uint8_t)d->stride, o->fade = 0, o->lit = d->lit;
        o->nv = (uint16_t)d->nv, o->ni = (uint16_t)d->ni, o->id = d->id, o->pad2 = 0;
        o->fvf = d->fvf, o->verts = d->verts, o->idx = d->idx, o->vb = d->vb, o->ib = d->ib, o->e = d->e, o->out = d->out;
        o->fade = d->stride == 32 && fade_gen(d->verts, d->vb, 0, 0) != NULL;
    }
    WORK_ADD(WK_SK_KEPT, 1);
    return (int)skc.n;
}

uint32_t d3d_kept_gen(void)
{
    return fz_gen + fz_dirty_gen + fz_epoch + tex_gen;
}

int d3d_kept_check(const d3d_kept *d, int n)
{
    static unsigned long calls;
    ++calls;
    if (!(calls & (calls - 1)))
        fprintf(stderr, "[freeze] generation %u (+ the render thread's marks %u): raised by frees on mesh pages %lu, fades %lu, "
                "entries made new %lu, made mobile %lu, spares %lu, pages made mobile %lu, stage loads %lu, lit sources banned %lu "
                "(%lu checks; faded meshes faded again %lu, not counted; frozen draws by the shortcut %lu)\n",
                fz_gen, fz_dirty_gen, fz_gen_src[0], fz_gen_src[1], fz_gen_src[2], fz_gen_src[3], fz_gen_src[4], fz_gen_src[5],
                fz_gen_src[6], fz_gen_src[7], calls, fz_fade_ticks, fz_fast);
    if (!freeze_on())
        return 0;
    for (int k = 0; k < n; k++) {
        sk_draw t;
        t.prim = d[k].prim, t.fvf = d[k].fvf, t.verts = d[k].verts, t.nv = d[k].nv, t.idx = d[k].idx, t.ni = d[k].ni;
        t.vb = d[k].vb, t.ib = d[k].ib, t.stride = d[k].stride, t.out = d[k].out, t.e = (fz_ent *)d[k].e;
        t.id = d[k].id, t.lit = d[k].lit;
        if (sk_check(&t, 1) || (d[k].stride == 32 && (fade_gen(d[k].verts, d[k].vb, 0, 0) != NULL) != d[k].fade)) {
            WORK_ADD(WK_SK_REFUSED, 1);
            return 0;
        }
    }
    return 1;
}

/* what a generation does not cover: this frame's handed fades, the lit output (1: may be sent) */
int d3d_kept_sendable(const d3d_kept *d, int n)
{
    if (!freeze_on())
        return 0;
    for (int k = 0; k < n; k++) {
        if (fd_n && (d[k].lit ? sk_lit_fade(d[k].verts, d[k].vb) : sk_fade_pending(d[k].verts, d[k].vb)))
            return 0;
        if (!d[k].lit && dl.on && d[k].verts < dl.hi && d[k].verts + d[k].vb > dl.lo)
            return 0;
        if (d[k].fade) {                        /* a faded mesh: its colour generation is its own, not fz_gen's */
            const uint32_t *fg = fade_gen(d[k].verts, d[k].vb, 0, 0);
            if (!fg || ((const fz_ent *)d[k].e)->cgen != *fg)
                return 0;                       /* new colours: d3d_draw sends them (fz_mode 4) */
        }
    }
    return 1;
}

/* the sending itself (d3d_kept_send once its checks passed; the draw bench's replay of DC_KEPT_SEND) */
static int kept_send_body(const d3d_kept *d, int n);


int d3d_kept_send(const d3d_kept *d, int n, const d3d_kept_light *L, int (*prep)(uint32_t, uint32_t), uint32_t a, uint32_t b)
{
    if (!d3d_kept_sendable(d, n))
        return 0;
    if (L && L->lo) {                           /* the item's lighting made again, with the lights of now */
        int ok = prep && prep(a, b) && dl.on && dl.lo == L->lo && dl.hi == L->hi && dl.src == L->src &&
                 (uint32_t)dl.direct == L->direct;
        for (int k = 0; ok && k < n; k++)
            ok = light_of(d[k].out, d[k].vb, 32) == dl.gen && dl.src + (d[k].out - dl.lo) == d[k].verts;
        if (!ok)
            return 0;                           /* the caller's mesh_draw makes the same writes and lighting again */
    }
#ifdef SR2_DRAWCAP
    {                                           /* recorded here: the prep's own calls into src/dx6 are already */
        static uint8_t *blob;
        static size_t cap;
        if ((size_t)n * KEPT_REC > cap) {
            cap = (size_t)n * KEPT_REC * 2;
            if (!(blob = (uint8_t *)realloc(blob, cap)))
                abort();
        }
        for (int k = 0; k < n; k++)
            kept_pack(blob + (size_t)k * KEPT_REC, &d[k]);
        DCAP(DC_KEPT_SEND, blob, (uint32_t)n * KEPT_REC, 1, (uint32_t)n);
        return kept_send_body(d, n);
    }
#endif
    return kept_send_body(d, n);
}

static int kept_send_body(const d3d_kept *d, int n)
{
    defaults();
    if (hal_gfx_ready())
        return 1;                               /* d3d_draw would send nothing either */
    static draw_job hdr;
    draw_job *j = &hdr;
    float minz, maxz;
    viewport_of(&j->vx, &j->vy, &j->vw, &j->vh, j->clip, &minz, &maxz);
    hal_draw_state ds_;
    uint32_t ds_pos = 0xFFFFFFFFu;
    for (int k = 0; k < n; k++) {
        const d3d_kept *c = &d[k];
        WORK_ADD(WK_DRAWS, 1), WORK_DRAW_TAG();
        WORK_ADD(WK_DRAW_VERTS, c->nv);
        const uint32_t pos = c->fvf & 0xe;
        if (pos != ds_pos) {                    /* the same state for every draw of the item: made once */
            draw_state(&ds_, pos == 0x4, j->vx, j->vy, j->vw, j->vh, minz, maxz);
            ds_pos = pos;
        }
        j->prim = c->prim, j->fvf = c->fvf, j->nv = c->nv, j->ni = c->ni, j->stride = c->stride, j->pos = pos;
        j->has_idx = c->idx != 0, j->tw = HAL_GFX_W, j->th = HAL_GFX_H;
        j->gen = NULL, j->light = 0, j->lights.n = 0;
        if (c->lit) {                           /* lit where it runs with this item's lighting, as d3d_draw sends it */
            (void)lit_read_from(c->out, c->vb, dl.gen);
            j->light = dl.gen;
        }
        memcpy(j->world, world, sizeof world);
        memcpy(j->s_core, &ds_, DS_CORE);
        j->fz_mode = 2, j->fz_id = c->id, j->fz_v = c->verts, j->fz_i = c->idx, j->fz_epoch = fz_epoch;
        j->fz_fade = c->fade;
        j->fd_apply = 0;
        draw_rec *rec;
        rec_put(j, 0, &rec);
        hal_gfx_job_done();
        WORK_ADD(WK_DRAW_FROZEN, 1);
        fz_stat.frozen_b += c->vb + c->ib;
        target_drawn();
    }
    WORK_ADD(WK_SK_SENT, 1);
    return 1;
}
#else
static inline void sk_call(void) {}
#define sk_note(j, v, i, vb, ib) ((void)0)
#endif
