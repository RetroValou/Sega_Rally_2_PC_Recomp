/* d3d/drawcap.c — the draw capture (SR2_DRAWCAP) and its replay (SR2_DRAWBENCH); owner,
 * 2026-11-27: « fait un package spécial psvita qui reproduit tout ce code afin de tester
 * précisément la partie lourde » (d3d_draw, platform/vita/docs/performance-facts.md §4z5).
 * Part of d3d.c, included at its end (every static of src/dx6's drawing is in reach): never
 * compiled alone. Study builds only (study/vita_drawbench/README.md).
 *
 * The capture (a PC run, SR2_DRAWCAP=<file> SR2_DRAWCAP_STEPS=<from>:<to>): from the first
 * present at or after step `from` to the first at or after `to`, every call the game makes into
 * src/dx6's drawing (its entries, d3d.c and its parts; not those made from inside another entry)
 * with its arguments, in order, and the guest memory they read: the whole 128 MB window once at
 * the start, then before each call the bytes it reads that changed (its vertices, indices, the
 * viewport, the texture's surface, the lit source...), and at each present every other byte that
 * changed in the frame. The window must be the Vita's (RECOMP_GUEST_WINDOW): the replay writes
 * those bytes at the same addresses.
 * Host functions handed over (d3d_draw_gen's makers, the deferred lighting's) are recorded by
 * name (D3D_CAP_NAME, dx6.h); the lighting's snapshot by its bytes (what `fill` wrote).
 * Each frame ends with the fingerprints of the jobs src/dx6 put in the command list (draws,
 * matrices, light snapshots, textures), which the replay compares with its own.
 *
 * Both start alike (dcap_begin_common): the frozen scenery forgotten (its tables, the render
 * thread's copies), the fades made, the record's blocks and the lit array forgotten, the view and
 * projection sent: from there the same calls on the same memory make the same jobs. */

#include <stdarg.h>

/* ---- the host functions by name ---- */
#define DCAP_NAMES 32
static struct { const char *name; const void *fn; } dcap_names[DCAP_NAMES];
static int dcap_names_n;
void d3d_cap_name(const char *name, const void *fn)
{
    if (dcap_names_n < DCAP_NAMES)
        dcap_names[dcap_names_n].name = name, dcap_names[dcap_names_n].fn = fn, dcap_names_n++;
}
static __attribute__((unused)) const char *dcap_name_of(const void *fn)
{
    for (int i = 0; i < dcap_names_n; i++)
        if (dcap_names[i].fn == fn)
            return dcap_names[i].name;
    return NULL;
}
static const void *dcap_fn_of(const char *name)
{
    for (int i = 0; i < dcap_names_n; i++)
        if (!strncmp(dcap_names[i].name, name, 23))
            return dcap_names[i].fn;
    return NULL;
}

/* ---- the guest window ---- */
#define DCAP_SPAN ((uint32_t)HLE_SPAN)
static uint8_t *dcap_win(void)
{
    return (uint8_t *)hle_ptr(1) - 1;
}

/* ---- the jobs' fingerprints (both sides) ---- */
static uint32_t dcap_fnv(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}
static int dcap_hashing;                        /* the fingerprints made (the capture, a replay's checking pass) */
static int dcap_game_set;
static __thread int dcap_game;                  /* the game's thread (the one that started) */
static uint32_t *dcap_fp;                       /* this frame's fingerprints */
static uint32_t dcap_fp_n, dcap_fp_cap;
static struct { uint32_t draws, kind, nv; } dcap_last;   /* the last draw job: its kind (dcap_kind) */
enum { DK_NONE, DK_COPY, DK_KEEP, DK_LIT, DK_FROZEN, DK_FROZEN_COL, DK_FROZEN_FADE, DK_GEN, DK_N };
static const char *const DK_NAME[DK_N] = { "no job", "copied", "copied, kept (probation)", "lit (copied)", "frozen (header)",
                                           "frozen + colours", "frozen + fade", "generated" };

static void dcap_fp_add(uint32_t h)
{
    if (dcap_fp_n == dcap_fp_cap) {
        dcap_fp_cap = dcap_fp_cap ? 2 * dcap_fp_cap : 1024;
        dcap_fp = (uint32_t *)realloc(dcap_fp, dcap_fp_cap * sizeof *dcap_fp);
        if (!dcap_fp) {
            fprintf(stderr, "[drawcap] out of memory\n");
            abort();
        }
    }
    dcap_fp[dcap_fp_n++] = h;
}

/* a draw record's fingerprint: its fields and blocks as rec_get reads them, the maker's pointer
 * left out (a host address), then the vertices, indices or colours after it */
static uint32_t dcap_draw_fp(const uint8_t *b, size_t size)
{
    const draw_rec *r = (const draw_rec *)(const void *)b;
    const uint32_t f[11] = { r->nv, r->ni, r->fvf, r->light, r->fz_v, r->fz_i, r->fz_id, r->fz_epoch, r->prim, r->fz_mode,
                             r->fz_fade | (uint32_t)r->flags << 8 };
    uint32_t h = dcap_fnv(2166136261u, f, sizeof f);
    const uint8_t *p = b + sizeof *r;
    const uint32_t fl = r->flags;
    if (fl & DR_GEN)
        p += sizeof(d3d_vgen);
#ifdef SR2_FREEZE_AUDIT
    p += 16;
#endif
    if (fl & DR_FADE)
        h = dcap_fnv(h, p, 12), p += 12;
    if (fl & DR_VP)
        h = dcap_fnv(h, p, DR_VP_BYTES), p += DR_VP_BYTES;
    if (fl & DR_STATE)
        h = dcap_fnv(h, p, DS_CORE), p += DS_CORE;
    if (fl & DR_WORLD)
        h = dcap_fnv(h, p, 64), p += 64;
    if (fl & DR_LIGHTS) {
        uint32_t n;
        memcpy(&n, p + offsetof(lightset, n), sizeof n);
        h = dcap_fnv(h, p, offsetof(lightset, l) + (size_t)n * sizeof(((lightset *)0)->l[0]));
    }
    if (size > r->hdr)
        h = dcap_fnv(h, b + r->hdr, size - r->hdr);
    return h;
}

static void dcap_job_note(void (*fn)(const void *), const uint8_t *data, size_t size)
{
    if (!dcap_game_set || !dcap_game)
        return;
    if (fn == draw_run) {
        const draw_rec *r = (const draw_rec *)(const void *)data;
        dcap_last.draws++, dcap_last.nv = r->nv;
        dcap_last.kind = (r->flags & DR_GEN) ? DK_GEN : r->fz_mode == 2 ? DK_FROZEN : r->fz_mode == 4 ? DK_FROZEN_COL
                       : r->fz_mode == 5 ? DK_FROZEN_FADE : r->light ? DK_LIT : r->fz_mode == 1 ? DK_KEEP : DK_COPY;
        if (dcap_hashing)
            dcap_fp_add(dcap_draw_fp(data, size) ^ 0x10000000u);
        return;
    }
    if (!dcap_hashing)
        return;
    if (fn == mat_run)
        dcap_fp_add(dcap_fnv(2166136261u, data, size) ^ 0x20000000u);
    else if (fn == light_job) {
        const light_hdr *h = (const light_hdr *)(const void *)data;
        const uint32_t f[2] = { h->gen, h->n };
        dcap_fp_add(dcap_fnv(dcap_fnv(2166136261u, f, sizeof f), h + 1, h->n) ^ 0x30000000u);
    } else if (fn == tex_job) {
        const tex_hdr *t = (const tex_hdr *)(const void *)data;
        dcap_fp_add(dcap_fnv(2166136261u, t, size) ^ 0x40000000u);
    }
}

/* ---- the start, alike on both sides ---- */
static void dcap_fz_hard_reset(void)            /* fz_reset without its « same course: kept » */
{
#ifdef SR2_FAST_INACCURACY
    fz_alloc();
    hal_gfx_sync();
    memset(fz_tab, 0, FZ_TAB * sizeof *fz_tab);
    memset(fz_src, 0, FZ_SRC * sizeof *fz_src);
    memset(fz_fade, 0, FZ_FADE * sizeof *fz_fade);
    memset(fz_mobile, 0, sizeof fz_mobile), fz_mobile_n = 0;
    fz_next = 1;
    fz_epoch = fz_epoch % 0x3FFFu + 1;
    const uint8_t none = 0;
    hal_gfx_job(fz_reset_job, &none, sizeof none);
#endif
}

static void dcap_begin_common(int make_fades)
{
    defaults();
#ifdef SR2_FAST_INACCURACY
    fz_alloc();
    if (make_fades)
        d3d_fade_flush_why(0, 0xFFFFFFFFu, 6);
    else
        fd_n = 0;
    dcap_fz_hard_reset();
#else
    (void)make_fades;
#endif
    rec_sent.valid = 0;
    dl.on = 0, dl.slo = dl.shi = 0, dl.direct = 0;
    mat_send(2, view);
    mat_send(3, proj);
}

/* ---- the host state src/dx6 keeps between calls: tagged blocks ---- */
typedef struct { uint8_t *p; size_t n, cap; } dcap_buf;
static void dcap_buf_put(dcap_buf *b, const void *d, size_t n)
{
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap : 1 << 16;
        while (c < b->n + n)
            c *= 2;
        b->p = (uint8_t *)realloc(b->p, c);
        b->cap = c;
        if (!b->p) {
            fprintf(stderr, "[drawcap] out of memory (%lu bytes)\n", (unsigned long)c);
            abort();
        }
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
}
static void dcap_buf_u32(dcap_buf *b, uint32_t v)
{
    dcap_buf_put(b, &v, 4);
}

enum { ST_RS = 1, ST_WORLD, ST_VIEW, ST_PROJ, ST_VP, ST_TEX, ST_HANDLES, ST_DIG, ST_MATS, ST_HMAT, ST_LIGHTS, ST_VPL, ST_MATH,
       ST_AMB, ST_SHINT, ST_DLGEN, ST_EPOCH, ST_FRAME, ST_SKY, ST_PRESENTS, ST_END };
static void dcap_state_block(dcap_buf *b, uint32_t tag, const void *p, uint32_t n)
{
    dcap_buf_u32(b, tag), dcap_buf_u32(b, n), dcap_buf_put(b, p, n);
}
static __attribute__((unused)) void dcap_state_write(dcap_buf *b)
{
    dcap_state_block(b, ST_RS, rs, sizeof rs);
    dcap_state_block(b, ST_WORLD, world, sizeof world);
    dcap_state_block(b, ST_VIEW, view, sizeof view);
    dcap_state_block(b, ST_PROJ, proj, sizeof proj);
    dcap_state_block(b, ST_VP, &cur_vp, 4);
    dcap_state_block(b, ST_TEX, &cur_tex, 4);
    dcap_state_block(b, ST_HANDLES, handle_surf, sizeof handle_surf);
#ifdef SR2_FAST_INACCURACY
    dcap_state_block(b, ST_DIG, &st_dig, sizeof st_dig);
#endif
    if (mats) {
        dcap_state_block(b, ST_MATS, mats, mats_n * (uint32_t)sizeof *mats);
        dcap_state_block(b, ST_HMAT, handle_mat, mats_n * 4u);
        dcap_state_block(b, ST_LIGHTS, lights, lights_n * (uint32_t)sizeof *lights);
    }
    dcap_state_block(b, ST_VPL, vp_lights, sizeof vp_lights);
    dcap_state_block(b, ST_MATH, &material_handle, 4);
    dcap_state_block(b, ST_AMB, &ambient_rgb, 4);
    dcap_state_block(b, ST_SHINT, &shint, sizeof shint);
    dcap_state_block(b, ST_DLGEN, &dl.gen, 4);
#ifdef SR2_FAST_INACCURACY
    dcap_state_block(b, ST_EPOCH, &fz_epoch, 4);
    dcap_state_block(b, ST_FRAME, &fz_frame, 4);
#endif
    dcap_state_block(b, ST_SKY, &sky_layer, sizeof sky_layer);
    dcap_state_block(b, ST_PRESENTS, &presents, 4);
    dcap_state_block(b, ST_END, NULL, 0);
}

/* the blocks read back into their statics; 0 when one does not fit this build */
static int dcap_state_read(const uint8_t *p, size_t n)
{
    const uint8_t *e = p + n;
    while (p + 8 <= e) {
        uint32_t tag, len;
        memcpy(&tag, p, 4), memcpy(&len, p + 4, 4);
        p += 8;
        if (p + len > e)
            return 0;
        void *to = NULL;
        size_t want = len;
        switch (tag) {
        case ST_RS: to = rs, want = sizeof rs; break;
        case ST_WORLD: to = world, want = sizeof world; break;
        case ST_VIEW: to = view, want = sizeof view; break;
        case ST_PROJ: to = proj, want = sizeof proj; break;
        case ST_VP: to = &cur_vp, want = 4; break;
        case ST_TEX: to = &cur_tex, want = 4; break;
        case ST_HANDLES: to = handle_surf, want = sizeof handle_surf; break;
#ifdef SR2_FAST_INACCURACY
        case ST_DIG: to = &st_dig, want = sizeof st_dig; break;
        case ST_EPOCH: to = &fz_epoch, want = 4; break;
        case ST_FRAME: to = &fz_frame, want = 4; break;
#endif
        case ST_MATS: lighting_alloc(), to = mats, want = mats_n * sizeof *mats; break;
        case ST_HMAT: lighting_alloc(), to = handle_mat, want = mats_n * 4u; break;
        case ST_LIGHTS: lighting_alloc(), to = lights, want = lights_n * sizeof *lights; break;
        case ST_VPL: to = vp_lights, want = sizeof vp_lights; break;
        case ST_MATH: to = &material_handle, want = 4; break;
        case ST_AMB: to = &ambient_rgb, want = 4; break;
        case ST_SHINT: to = &shint, want = sizeof shint; break;
        case ST_DLGEN: to = &dl.gen, want = 4; break;
        case ST_SKY: to = &sky_layer, want = sizeof sky_layer; break;
        case ST_PRESENTS: to = &presents, want = 4; break;
        case ST_END: return 1;
        default: break;                         /* a block of another build: left */
        }
        if (to) {
            if (want != len) {
                fprintf(stderr, "[drawbench] state block %u: %u bytes, this build's %u\n", tag, len, (unsigned)want);
                return 0;
            }
            memcpy(to, p, len);
        }
        p += len;
    }
    return 1;
}

/* the file: "SR2DCAP1", its version, the window's size, then records (op, bytes, payload) */
#define DCAP_MAGIC "SR2DCAP1"
#define DCAP_VERSION 2u                   /* 2: DC_KEPT_SEND (2026-12-03) */

#ifdef SR2_DRAWCAP
/* ======================================================================== the capture (PC) */
static FILE *dcap_out;
static int dcap_on, dcap_tried, dcap_done, dcap_depth;
static uint32_t dcap_from, dcap_to, dcap_frames, dcap_other_thread;
static uint8_t *dcap_shadow;                    /* the window as the replay will have it */
static dcap_buf dcap_mem;                       /* the runs waiting for the next record */
static uint64_t dcap_bytes, dcap_mem_bytes;
static uint32_t dcap_tex[4096], dcap_tex_hal[4096], dcap_tex_n;

static void dcap_put(uint32_t op, const void *p, uint32_t n)
{
    const uint32_t h[2] = { op, n };
    fwrite(h, 4, 2, dcap_out);
    if (n)
        fwrite(p, 1, n, dcap_out);
    dcap_bytes += 8 + n;
}

/* the changed 64-byte blocks of [a, e) (both multiples of 64) as runs, into dcap_mem */
static void dcap_diff(uint32_t a, uint32_t e)
{
    uint8_t *w = dcap_win(), *s = dcap_shadow;
    uint32_t run = 0, in = 0;
    for (uint32_t b = a; b < e; b += 64) {
        const int diff = memcmp(w + b, s + b, 64) != 0;
        if (diff && !in)
            run = b, in = 1;
        if (!diff && in) {
            dcap_buf_u32(&dcap_mem, run), dcap_buf_u32(&dcap_mem, b - run), dcap_buf_put(&dcap_mem, w + run, b - run);
            memcpy(s + run, w + run, b - run);
            dcap_mem_bytes += b - run;
            in = 0;
        }
    }
    if (in) {
        dcap_buf_u32(&dcap_mem, run), dcap_buf_u32(&dcap_mem, e - run), dcap_buf_put(&dcap_mem, w + run, e - run);
        memcpy(s + run, w + run, e - run);
        dcap_mem_bytes += e - run;
    }
}
static void dcap_region(uint32_t va, uint64_t n)
{
    if (!n || va >= DCAP_SPAN)
        return;
    uint64_t end = (uint64_t)va + n;
    if (end > DCAP_SPAN)
        end = DCAP_SPAN;
    dcap_diff(va & ~63u, (uint32_t)((end + 63) & ~(uint64_t)63));
}
static void dcap_mem_flush(void)
{
    if (dcap_mem.n)
        dcap_put(DC_MEM, dcap_mem.p, (uint32_t)dcap_mem.n), dcap_mem.n = 0;
}
static void dcap_frame_delta(void)              /* every byte the frame changed and no call read */
{
    uint8_t *w = dcap_win(), *s = dcap_shadow;
    for (uint32_t pg = 0; pg < DCAP_SPAN; pg += 4096)
        if (memcmp(w + pg, s + pg, 4096))
            dcap_diff(pg, pg + 4096);
    dcap_mem_flush();
}

static void dcap_note_tex(uint32_t t)
{
    if (!t)
        return;
    for (uint32_t i = 0; i < dcap_tex_n; i++)
        if (dcap_tex[i] == t)
            return;
    if (dcap_tex_n < 4096)
        dcap_tex[dcap_tex_n] = t, dcap_tex_hal[dcap_tex_n] = MEM32(t + S_HAL), dcap_tex_n++;
}

static int dcap_enter(void)
{
    if (!dcap_on)
        return 0;
    if (!dcap_game) {
        dcap_other_thread++;
        return 0;
    }
    return dcap_depth++ == 0 ? 1 : 2;
}
static void dcap_leave(int *v)
{
    if (*v)
        dcap_depth--;
}

/* the guest bytes an entry reads now, recorded before it */
static void dcap_reads(int op, const uint32_t *a)
{
    switch (op) {
    case DC_DRAW: {
        const uint32_t fvf = a[1], verts = a[2], nv = a[3], idx = a[4], ni = a[5];
        const uint64_t vb = (uint64_t)nv * fvf_size(fvf);
        dcap_region(verts, vb);
        if (idx)
            dcap_region(idx, (uint64_t)ni * 2);
        if (dl.on && verts >= dl.lo && verts < dl.hi)
            dcap_region(dl.src + (verts - dl.lo), vb);
        if (dl.slo || dl.shi)
            dcap_region(dl.slo, 4);
        if (cur_vp)
            dcap_region(cur_vp, 64);
        if (cur_tex) {
            dcap_region(cur_tex, 96);
            dcap_note_tex(cur_tex);
        }
        break;
    }
    case DC_RS:
        if (a[0] == 1 && a[1] && a[1] < MAX_HANDLES && handle_surf[a[1]])
            dcap_region(handle_surf[a[1]], 96), dcap_note_tex(handle_surf[a[1]]);
        break;
    case DC_COURSE_BEGIN:
    case DC_KEPT_SEND:                          /* draw_state's reads (the vertices are the freeze's) */
        if (dl.slo || dl.shi)
            dcap_region(dl.slo, 4);
        if (cur_vp)
            dcap_region(cur_vp, 64);
        if (cur_tex) {
            dcap_region(cur_tex, 96);
            dcap_note_tex(cur_tex);
        }
        break;
    case DC_TEXTURE:
    case DC_SURF_LOCKED:
    case DC_SURF_GONE:
        if (a[0])
            dcap_region(a[0], 96);
        if (op == DC_TEXTURE)
            dcap_note_tex(a[0]);
        break;
    case DC_SURF_WRITTEN:
        if (a[0]) {
            dcap_region(a[0], 96);
            dcap_region(MEM32(a[0] + S_MEM), (uint64_t)MEM32(a[0] + S_PITCH) * MEM32(a[0] + S_H));
        }
        break;
    case DC_CLEAR:
        dcap_region(a[2], (uint64_t)a[1] * 16);
        break;
    case DC_NATIVE_BG:
        dcap_region(a[0], (uint64_t)a[3] * a[2]);
        break;
    case DC_DEFER_LIGHT:
        dcap_region(a[0], (uint64_t)a[1] - a[0]);
        dcap_region(a[2], (uint64_t)a[1] - a[0]);
        break;
    case DC_FADE_DEFER:
        dcap_region(a[0], (uint64_t)a[3] * 32);
        dcap_region(a[1], (uint64_t)a[3] * 32);
        dcap_region(a[2], (uint64_t)a[3] * 32);
        break;
    case DC_FADE_FLUSH:
    case DC_FADE_FLUSH_WHY:
        if (a[1] > a[0] && a[1] - a[0] <= (4u << 20))
            dcap_region(a[0], (uint64_t)a[1] - a[0]);
        break;
    case DC_PRESENT:
        dcap_frame_delta();
        break;
    default:
        break;
    }
}

/* a call recorded: [the guest bytes it reads], then op, its 32-bit arguments, its blob */
static void dcap_call(int v, int op, const void *blob, uint32_t blob_n, int n, ...)
{
    if (v != 1)
        return;
    uint32_t a[12] = { 0 };
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n && i < 12; i++)
        a[i] = va_arg(ap, uint32_t);
    va_end(ap);
    dcap_reads(op, a);
    dcap_mem_flush();
    static dcap_buf r;
    r.n = 0;
    dcap_buf_u32(&r, (uint32_t)n);
    dcap_buf_put(&r, a, (size_t)n * 4);
    if (blob_n)
        dcap_buf_put(&r, blob, blob_n);
    dcap_put((uint32_t)op, r.p, (uint32_t)r.n);
}

static void dcap_open(void)
{
    dcap_tried = 1;
    const char *path = getenv("SR2_DRAWCAP"), *steps = getenv("SR2_DRAWCAP_STEPS");
    unsigned a, b;
    if (!path || !steps || sscanf(steps, "%u:%u", &a, &b) != 2 || b <= a) {
        if (path)
            fprintf(stderr, "[drawcap] SR2_DRAWCAP_STEPS=<from>:<to> missing\n");
        return;
    }
    if ((uint64_t)DCAP_SPAN > (512u << 20)) {
        fprintf(stderr, "[drawcap] the guest's window is %llu bytes: build with RECOMP_GUEST_WINDOW=0x8000000u (the Vita's)\n",
                (unsigned long long)DCAP_SPAN);
        return;
    }
    if (!(dcap_out = fopen(path, "wb"))) {
        fprintf(stderr, "[drawcap] cannot write %s\n", path);
        return;
    }
    setvbuf(dcap_out, NULL, _IOFBF, 8 << 20);
    dcap_from = a, dcap_to = b;
    dcap_game = 1, dcap_game_set = 1;
    fprintf(stderr, "[drawcap] steps %u to %u into %s\n", a, b, path);
}

static void dcap_begin(uint32_t step)
{
    dcap_begin_common(1);
    fwrite(DCAP_MAGIC, 1, 8, dcap_out);
    const uint32_t hd[6] = { DCAP_VERSION, DCAP_SPAN, (uint32_t)sizeof(void *), step, HAL_GFX_W, HAL_GFX_H };
    fwrite(hd, 4, 6, dcap_out);
    dcap_buf st = { 0 };
    dcap_state_write(&st);
    dcap_put(DC_STATE, st.p, (uint32_t)st.n);
    free(st.p);
    if (!(dcap_shadow = (uint8_t *)calloc(1, DCAP_SPAN))) {
        fprintf(stderr, "[drawcap] no memory for the window's shadow\n");
        abort();
    }
    uint8_t *w = dcap_win();                    /* the whole window: its non-zero pages */
    for (uint32_t pg = 0; pg < DCAP_SPAN; pg += 4096) {
        int zero = 1;
        for (uint32_t k = 0; k < 4096 && zero; k += 8) {
            uint64_t q;
            memcpy(&q, w + pg + k, 8);
            zero = q == 0;
        }
        if (zero)
            continue;
        dcap_buf_u32(&dcap_mem, pg), dcap_buf_u32(&dcap_mem, 4096), dcap_buf_put(&dcap_mem, w + pg, 4096);
        memcpy(dcap_shadow + pg, w + pg, 4096);
        if (dcap_mem.n > (16u << 20))
            dcap_mem_flush();
    }
    dcap_mem_flush();
    fprintf(stderr, "[drawcap] started at step %u: %.1f MB of the window\n", step, dcap_bytes / 1048576.0);
    dcap_fp_n = 0, dcap_hashing = 1, dcap_on = 1, dcap_frames = 0;
}

/* d3d_present's end: the frame's fingerprints, the start and the end */
static void dcap_present_end(void)
{
    if (!dcap_tried)
        dcap_open();
    if (!dcap_out || dcap_done)
        return;
    uint32_t step = 0, frame = 0;
    if (dx6_now)
        dx6_now(&step, &frame);
    if (!dcap_on) {
        if (step >= dcap_from)
            dcap_begin(step);
        return;
    }
    static dcap_buf r;
    r.n = 0;
    dcap_buf_u32(&r, step), dcap_buf_u32(&r, dcap_fp_n), dcap_buf_put(&r, dcap_fp, dcap_fp_n * 4u);
    dcap_put(DC_FRAME, r.p, (uint32_t)r.n);
    dcap_fp_n = 0;
    dcap_frames++;
    if (dcap_frames % 60 == 0)
        fprintf(stderr, "[drawcap] step %u: %u frames, %.1f MB (%.1f MB of memory)\n", step, dcap_frames, dcap_bytes / 1048576.0,
                dcap_mem_bytes / 1048576.0);
    if (step >= dcap_to) {
        r.n = 0;
        dcap_buf_u32(&r, dcap_tex_n), dcap_buf_put(&r, dcap_tex, dcap_tex_n * 4u), dcap_buf_put(&r, dcap_tex_hal, dcap_tex_n * 4u);
        dcap_put(DC_TEXLIST, r.p, (uint32_t)r.n);
        dcap_put(DC_END, NULL, 0);
        fclose(dcap_out);
        {                                       /* the list again in <capture>.tex: the replay reads it first */
            char tp[600];
            snprintf(tp, sizeof tp, "%s.tex", getenv("SR2_DRAWCAP"));
            FILE *t = fopen(tp, "wb");
            if (t)
                fwrite(r.p, 1, r.n, t), fclose(t);
        }
        dcap_on = 0, dcap_done = 1, dcap_hashing = 0;
        fprintf(stderr, "[drawcap] done at step %u: %u frames, %.1f MB, %u textures; calls from other threads not recorded: %u\n",
                step, dcap_frames, dcap_bytes / 1048576.0, dcap_tex_n, dcap_other_thread);
    }
}

/* the deferred lighting's record: after `fill` wrote its snapshot into the job */
static void dcap_defer_light(int v, uint32_t lo, uint32_t hi, uint32_t src, const void *fn, const void *to_gpu, int arg,
                             uint32_t n, int direct, const void *snap)
{
    if (v != 1)
        return;
    char names[48] = { 0 };
    const char *a = fn ? dcap_name_of(fn) : "", *b = to_gpu ? dcap_name_of(to_gpu) : "";
    if (!a || !b) {
        fprintf(stderr, "[drawcap] the deferred lighting's functions have no name (D3D_CAP_NAME)\n");
        abort();
    }
    strncpy(names, a, 23), strncpy(names + 24, b, 23);
    static dcap_buf blob;
    blob.n = 0;
    dcap_buf_put(&blob, names, sizeof names);
    if (n && snap)
        dcap_buf_put(&blob, snap, n);
    dcap_call(v, DC_DEFER_LIGHT, blob.p, (uint32_t)blob.n, 7, lo, hi, src, (uint32_t)arg, n, (uint32_t)direct, snap ? 1u : 0u);
}
static void dcap_draw_gen(int v, uint32_t prim, uint32_t fvf, uint32_t nv, uint32_t ni, int indexed, d3d_vgen gen,
                          const void *payload, uint32_t bytes)
{
    if (v != 1)
        return;
    char name[24] = { 0 };
    const char *a = dcap_name_of((const void *)gen);
    if (!a) {
        fprintf(stderr, "[drawcap] a generated draw's maker has no name (D3D_CAP_NAME)\n");
        abort();
    }
    strncpy(name, a, 23);
    static dcap_buf blob;
    blob.n = 0;
    dcap_buf_put(&blob, name, sizeof name);
    dcap_buf_put(&blob, payload, bytes);
    dcap_call(v, DC_DRAW_GEN, blob.p, (uint32_t)blob.n, 6, prim, fvf, nv, ni, (uint32_t)indexed, bytes);
}
#endif /* SR2_DRAWCAP */

#ifdef SR2_DRAWBENCH
/* ======================================================================== the replay */
/* Passes over the capture, each a few loops of it; each call timed alone (the clock's own cost
 * measured and taken off), the guest bytes it read written before its clock starts. A pass:
 *   hash=1        the jobs' fingerprints made and compared with the capture's (exactness; the
 *                 hashing is inside the timed calls: such a pass's times are not the code's)
 *   thrash_kb=K   K KB of a 4 MB buffer read and written before each draw (the game's own
 *                 work between two draws, which leaves the caches to d3d_draw cold)
 *   gap_us=U      U us waited before each draw (the render thread draws meanwhile, as in a game)
 *   pace_us=U     each frame's present waits until U us after the last one (outside the clock): the
 *                 frames at the game's pace, so core 1 is not fed faster than the display takes them
 *   c1split=1     core 1's time split by op and by job function (gfx_thread.c; two clock reads an op)
 *   c1split=2     also core 1's draws by part, exclusive times (gfx_gl.h SR2_DS_*: our draw_exec, the
 *                 backend's batching, vitaGL's state calls, the draw call itself; two clock reads a region)
 *   laps=1        the work laps inside d3d_draw (work.h, WORK builds: d3d_draw's split by step)
 *   thrash_every=N  the thrash before one draw in N only: those draws (« cold ») timed apart, the
 *                 pass N times quicker (the thrash is the slow part: 256 KB from memory a draw)
 *   icode=1       ~100 KB of straight code run before the draws thrash_every picks (with or without
 *                 thrash_kb): the instruction caches and the L2 emptied of d3d_draw's code, its data
 *                 hardly touched; against thrash_kb: whether a cold draw waits on its code or its data
 *   variant=MASK  d3d.c's variants of the drawing (DB_VAR: 1 the prefetch, 2 the state's memo)
 *   warm=MASK     after the thrash, what the coming draw will read touched again, outside the clock:
 *                 1 src/dx6's state (render states, world, the last record's blocks, the viewport's
 *                 and the texture's guest structures, the lit array's), 2 the freeze's slots for
 *                 this draw (its mesh's entry, its pages' generations and mobile bits, its fade
 *                 slot, its dirty mark, the prefetch sequence), 8 its guest vertices and indices.
 *                 A cold draw's time less the same with warm=X: what X's cache misses cost
 * Its file: drawbench.txt beside the capture, one pass a line (« pass NAME key=value... »); the
 * results: drawbench_out.txt (a summary a pass and loop), drawbench_frames.csv (each frame). */
typedef struct {
    char name[32];
    int loops, hash, thrash_kb, gap_us, laps;
    int thrash_every;                           /* the thrash before one draw in N (those draws' times apart) */
    int warm;                                   /* after the thrash, what the next draw reads made warm again (db_warm) */
    int variant;                                /* d3d.c's DB_VAR bits: the drawing's variants tried */
    int icode;                                  /* ~100 KB of code run before the sampled draws (db_icode) */
    int pace_us, c1split;                       /* the frames at U us each; core 1's split (see above) */
} db_pass;

static struct {
    FILE *f;
    dcap_buf rec;                               /* the record read */
    uint32_t op;
    uint64_t clk_ns;                            /* a clock read's cost */
    uint8_t *thrash;
    uint32_t thrash_at;
    uint32_t tex[4096], tex_hal[4096], tex_n;
    const uint8_t *snap;                        /* the deferred lighting's snapshot to give its `fill` */
    uint32_t snap_n;
} db;

static void db_fill(void *dst, int arg)
{
    (void)arg;
    if (db.snap_n)
        memcpy(dst, db.snap, db.snap_n);
}

/* a DC_MEM record's runs read from the file straight into the window (the console has ~15 MB
 * free beside the guest's 128 MB: no buffer the size of the window's snapshot) */
static int db_mem_stream(uint32_t len)
{
    uint8_t *w = dcap_win();
    while (len >= 8) {
        uint32_t run[2];
        if (fread(run, 4, 2, db.f) != 2)
            return 0;
        len -= 8;
        if (run[1] > len || (uint64_t)run[0] + run[1] > DCAP_SPAN)
            return 0;
        if (fread(w + run[0], 1, run[1], db.f) != run[1])
            return 0;
        len -= run[1];
    }
    return len == 0;
}

static int db_read(void)                        /* the next record: 0 at the end */
{
    uint32_t h[2];
    if (fread(h, 4, 2, db.f) != 2)
        return 0;
    db.op = h[0];
    db.rec.n = 0;
    if (h[0] == DC_MEM)
        return db_mem_stream(h[1]);             /* applied as read: before the calls that read it, not timed */
    if (h[1] > db.rec.cap) {
        free(db.rec.p);
        db.rec.p = (uint8_t *)malloc(h[1]);
        db.rec.cap = db.rec.p ? h[1] : 0;
        if (!db.rec.p) {
            fprintf(stderr, "[drawbench] out of memory for a record of %u bytes\n", h[1]);
            return 0;
        }
    }
    if (h[1] && fread(db.rec.p, 1, h[1], db.f) != h[1])
        return 0;
    db.rec.n = h[1];
    return 1;
}

static uint64_t db_now(void)
{
    return hal_bench_ns();
}

/* the statistics of a pass's loop */
#define DB_OPS DC_OPS
typedef struct {
    uint64_t ns[DB_OPS], n[DB_OPS];
    uint64_t kns[DK_N], kn[DK_N], kverts[DK_N];
    uint64_t cns[DK_N], cn[DK_N];               /* the draws after a thrash (thrash_every > 1) */
    uint32_t frames, fp_equal, fp_frames, draws, kept_draws, course_draws;   /* kept_draws: the draws DC_KEPT_SEND's calls sent */
    uint64_t frame_ns_sum;
    uint32_t *frame_us;                         /* each frame's core-0 time, for the percentiles */
    uint32_t frame_cap;
    uint32_t *c1_us;                            /* core 1's time between two frame ends (the lists carried out, swaps apart) */
    uint64_t c1_ns_sum, swap_ns_sum;
    uint64_t op0_ns[12], op0_n[12], job0_ns[16], job0_n[16];   /* core 1's split at the loop's start (c1split) */
    uint64_t ds0_ns[16], ds0_n[16], ds0_v[16];     /* core 1's draws by part at the loop's start (c1split=2) */
    uint64_t laps[8];
} db_stats;

static const char *const DB_OPNAME[DB_OPS] = {
    [DC_RS] = "render state", [DC_XFORM] = "transform", [DC_MULXFORM] = "multiply transform", [DC_VIEWPORT] = "viewport",
    [DC_RESIZED] = "target resized", [DC_MATERIAL] = "material", [DC_MAT_HANDLE] = "material handle", [DC_LIGHT] = "light",
    [DC_VP_LIGHT] = "viewport light", [DC_LIGHT_STATE] = "light state", [DC_TEXTURE] = "texture",
    [DC_TEX_HANDLE] = "texture handle", [DC_DRAW] = "draw", [DC_DRAW_GEN] = "generated draw", [DC_CLEAR] = "clear",
    [DC_SURF_LOCKED] = "surface locked", [DC_SURF_WRITTEN] = "surface written", [DC_SURF_GONE] = "surface gone",
    [DC_NATIVE_BG] = "native bg", [DC_STATIC_HINT] = "static hint", [DC_DEFER_LIGHT] = "deferred lighting",
    [DC_FADE_DEFER] = "fade deferred", [DC_FADE_FLUSH] = "fade flush", [DC_FADE_FLUSH_WHY] = "fade flush (why)",
    [DC_FADE_HINT] = "fade hint", [DC_VERTS_WRITTEN] = "vertices written", [DC_VERTS_MOBILE] = "vertices mobile",
    [DC_SKY_LAYER] = "sky layer", [DC_PRESENT] = "present (its waits included)", [DC_MEM_FREED] = "memory freed", [DC_KEPT_SEND] = "kept draws (scenery)",
    [DC_COURSE_BEGIN] = "course job begin", [DC_COURSE_ADD] = "course job node", [DC_COURSE_END] = "course job sent",
};

extern volatile int sr2_gfx_busy_on;             /* platform/gl/gfx_thread.c: core 1's time, counted for the bench */
extern volatile uint64_t sr2_gfx_busy_ns, sr2_gfx_swap_ns;
uintptr_t sr2_gfx_carry_out_addr(void);          /* gfx_thread.c: a known function, to name the jobs' offsets */
#define SR2_GFX_JOBFN 16
extern volatile uint64_t sr2_gfx_op_ns[12], sr2_gfx_op_n[12];
extern volatile uintptr_t sr2_gfx_job_fn[SR2_GFX_JOBFN];
extern volatile uint64_t sr2_gfx_job_ns[SR2_GFX_JOBFN], sr2_gfx_job_n[SR2_GFX_JOBFN];
#define DB_DS_N 15                              /* platform/gl/gfx_gl.h SR2_DS_N: core 1's draws by part (c1split=2) */
extern volatile uint64_t sr2_gfx_ds_ns[], sr2_gfx_ds_n[], sr2_gfx_ds_v[];   /* SR2_DS_N of them; the first DB_DS_N reported */
/* a render-thread job's function by name (c1split's report) */
static const char *db_job_name(uintptr_t fn)
{
    static const struct { const char *n; void (*f)(const void *); } t[] = {
        { "draw_run", draw_run }, { "mat_run", mat_run }, { "tex_job", tex_job }, { "write_job", write_job },
        { "nbg_tex_job", nbg_tex_job }, { "light_job", light_job },
#ifdef SR2_FAST_INACCURACY
        { "course_run", course_run }, { "fz_reset_job", fz_reset_job },
#endif
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if ((uintptr_t)t[i].f == fn)
            return t[i].n;
    return NULL;
}
static uint32_t db_course_draws;                /* the course job's draws queued (DC_COURSE_ADD) */
/* one call carried out, as the game made it */
static void db_call(uint32_t op, const uint32_t *a, uint32_t na, const uint8_t *blob, uint32_t blob_n)
{
    float m[16];
    (void)na;
    switch (op) {
    case DC_RS: d3d_render_state(a[0], a[1]); break;
    case DC_XFORM: memcpy(m, blob, 64), d3d_transform(a[0], m); break;
    case DC_MULXFORM: memcpy(m, blob, 64), d3d_multiply_transform(a[0], m); break;
    case DC_VIEWPORT: d3d_viewport(a[0]); break;
    case DC_RESIZED: d3d_target_resized(); break;
    case DC_MATERIAL: { uint32_t w[20]; memcpy(w, blob, 80); d3d_material(a[0], w); break; }
    case DC_MAT_HANDLE: d3d_material_handle(a[0], a[1]); break;
    case DC_LIGHT: { uint32_t w[20]; memcpy(w, blob, 80); d3d_light(a[0], w); break; }
    case DC_VP_LIGHT: d3d_viewport_light(a[0], a[1], (int)a[2]); break;
    case DC_LIGHT_STATE: d3d_light_state(a[0], a[1]); break;
    case DC_TEXTURE: d3d_texture(a[0]); break;
    case DC_TEX_HANDLE: d3d_texture_handle(a[0], a[1]); break;
    case DC_DRAW: d3d_draw(a[0], a[1], a[2], a[3], a[4], a[5]); break;
#ifdef SR2_FAST_INACCURACY
    case DC_DRAW_GEN: {
        char name[24];
        memcpy(name, blob, 24), name[23] = 0;
        d3d_vgen gen = (d3d_vgen)(uintptr_t)dcap_fn_of(name);
        if (!gen) {
            fprintf(stderr, "[drawbench] no maker named %s in this build\n", name);
            break;
        }
        if (a[4])
            d3d_draw_gen_indexed(a[0], a[1], a[2], a[3], gen, blob + 24, a[5]);
        else
            d3d_draw_gen(a[0], a[1], a[2], gen, blob + 24, a[5]);
        break;
    }
#endif
    case DC_CLEAR: { float z; memcpy(&z, &a[5], 4); d3d_clear(a[0], a[1], a[2], a[3], a[4], z); break; }
    case DC_SURF_LOCKED: d3d_surface_locked(a[0]); break;
    case DC_SURF_WRITTEN: d3d_surface_written(a[0]); break;
    case DC_SURF_GONE: d3d_surface_gone(a[0]); break;
    case DC_NATIVE_BG: d3d_native_bg(a[0], a[1], a[2], a[3], (int)a[4]); break;
    case DC_STATIC_HINT: d3d_static_hint(a[0], a[1], a[2], a[3]); break;
    case DC_DEFER_LIGHT: {
        char n1[24], n2[24];
        memcpy(n1, blob, 24), memcpy(n2, blob + 24, 24), n1[23] = n2[23] = 0;
        void (*fn)(const void *, uint8_t *) = n1[0] ? (void (*)(const void *, uint8_t *))(uintptr_t)dcap_fn_of(n1) : NULL;
        int (*tg)(const void *, hal_light *) = n2[0] ? (int (*)(const void *, hal_light *))(uintptr_t)dcap_fn_of(n2) : NULL;
        db.snap = blob + 48, db.snap_n = a[6] ? a[4] : 0;
        (void)d3d_defer_light(a[0], a[1], a[2], fn, tg, a[6] ? db_fill : NULL, (int)a[3], a[4], (int)a[5]);
        break;
    }
    case DC_FADE_DEFER: { float t; memcpy(&t, &a[4], 4); (void)d3d_fade_defer(a[0], a[1], a[2], a[3], t); break; }
    case DC_FADE_FLUSH: d3d_fade_flush(a[0], a[1]); break;
    case DC_FADE_FLUSH_WHY: d3d_fade_flush_why(a[0], a[1], (int)a[2]); break;
    case DC_FADE_HINT: d3d_fade_hint(a[0], a[1]); break;
    case DC_VERTS_WRITTEN: d3d_vertices_written(a[0], a[1]); break;
    case DC_VERTS_MOBILE: d3d_vertices_mobile(a[0], a[1]); break;
    case DC_SKY_LAYER: d3d_sky_layer((int)a[0]); break;
    case DC_PRESENT: d3d_present(); break;
    case DC_MEM_FREED: hle_memory_freed(a[0], a[1]); break;
#ifdef SR2_FAST_INACCURACY
    case DC_KEPT_SEND: {                        /* d3d_kept_send's sending, its checks passed in the game */
        static d3d_kept *k;
        static uint32_t kn;
        if (a[0] > kn) {
            kn = a[0] * 2;
            if (!(k = (d3d_kept *)realloc(k, kn * sizeof *k)))
                abort();
        }
        if (blob_n < a[0] * KEPT_REC)
            break;
        for (uint32_t i = 0; i < a[0]; i++)
            kept_unpack(&k[i], blob + i * KEPT_REC);
        (void)kept_send_body(k, (int)a[0]);
        break;
    }
    case DC_COURSE_BEGIN: (void)d3d_course_begin((int)a[0]); break;
    case DC_COURSE_ADD: {                       /* a node's kept draws and its kept state */
        d3d_kept k[64];
        if (a[0] > 64 || blob_n < a[0] * KEPT_REC + DS_CORE)
            break;
        for (uint32_t i = 0; i < a[0]; i++)
            kept_unpack(&k[i], blob + i * KEPT_REC);
        if (d3d_course_add(k, (int)a[0], blob + a[0] * KEPT_REC))
            db_course_draws += a[0];
        break;
    }
    case DC_COURSE_END: d3d_course_end(); break;
#endif
    default:
        fprintf(stderr, "[drawbench] op %u unknown\n", op);
        break;
    }
    (void)blob_n;
}

static void db_thrash(int kb)                   /* kb KB of the scratch read and written */
{
    if (!db.thrash || kb <= 0)
        return;
    const uint32_t n = (uint32_t)kb * 1024u, size = 4u << 20;
    if (db.thrash_at + n > size)
        db.thrash_at = 0;
    volatile uint32_t *p = (volatile uint32_t *)(void *)(db.thrash + db.thrash_at);
    for (uint32_t i = 0; i < n / 4; i += 8)
        p[i] += 1;                              /* a line in 32 bytes: read and dirtied */
    db.thrash_at += n;
}

/* db_icode: 8 000 distinct read-add-writes of a 64-byte array, ~100 KB of Thumb code with no loop */
#define DBI_R(n) p[(n) & 15] += (uint32_t)(n) * 2654435761u;
#define DBI_D(x) DBI_R(x##0) DBI_R(x##1) DBI_R(x##2) DBI_R(x##3) DBI_R(x##4) DBI_R(x##5) DBI_R(x##6) DBI_R(x##7) DBI_R(x##8) DBI_R(x##9)
#define DBI_C(x) DBI_D(x##0) DBI_D(x##1) DBI_D(x##2) DBI_D(x##3) DBI_D(x##4) DBI_D(x##5) DBI_D(x##6) DBI_D(x##7) DBI_D(x##8) DBI_D(x##9)
#define DBI_M(x) DBI_C(x##0) DBI_C(x##1) DBI_C(x##2) DBI_C(x##3) DBI_C(x##4) DBI_C(x##5) DBI_C(x##6) DBI_C(x##7) DBI_C(x##8) DBI_C(x##9)
static volatile uint32_t db_ibuf[16];
static __attribute__((noinline)) void db_icode(void)
{
    volatile uint32_t *p = db_ibuf;
    DBI_M(1) DBI_M(2) DBI_M(3) DBI_M(4) DBI_M(5) DBI_M(6) DBI_M(7) DBI_M(8)
}

static volatile uint32_t db_sink;
static void db_touch(const void *p, size_t n)
{
    const volatile uint8_t *b = (const volatile uint8_t *)p;
    uint32_t s = 0;
    if (!p || !n)
        return;
    for (size_t i = 0; i < n; i += 32)
        s += b[i];
    db_sink += s + b[n - 1];
}

/* what draw a[] will read, touched (warm=MASK: the pass's note above) */
static void db_warm(int mask, const uint32_t *a)
{
    const uint32_t fvf = a[1], verts = a[2], nv = a[3], idx = a[4], ni = a[5];
    const uint32_t stride = fvf_size(fvf), vb = nv * stride, ib = idx ? ni * 2 : 0;
    if (mask & 1) {
        db_touch(rs, sizeof rs), db_touch(world, sizeof world), db_touch(&rec_sent, sizeof rec_sent);
        db_touch(&dl, sizeof dl), db_touch(&shint, sizeof shint), db_touch(&r_job, 64);
        if (cur_vp)
            db_touch(hle_ptr(cur_vp), 64);
        if (cur_tex)
            db_touch(hle_ptr(cur_tex), 96);
    }
#ifdef SR2_FAST_INACCURACY
    if ((mask & 2) && fz_tab) {
        uint32_t v = verts;
        if (light_of(verts, vb, stride))
            v = dl.src + (verts - dl.lo);
        uint32_t k = (v * 2654435761u ^ idx * 40503u ^ vb) & (FZ_TAB - 1);
        fz_ent *e = NULL;
        for (uint32_t p = 0; p < 4; p++, k = (k + 1) & (FZ_TAB - 1)) {
            db_touch(&fz_tab[k], sizeof fz_tab[k]);
            if (!e && fz_tab[k].used && fz_tab[k].v == v && fz_tab[k].vb == vb && fz_tab[k].i == idx && fz_tab[k].ib == ib)
                e = &fz_tab[k];
        }
        const uint32_t lo[2] = { v, idx }, n[2] = { vb, ib };
        for (int r = 0; r < 2; r++)
            for (uint32_t pg = lo[r] >> 12; n[r] && pg <= (lo[r] + n[r] - 1) >> 12; pg++)
                db_touch(&fz_pg[fz_pg_slot(pg)], 4), db_touch(&fz_mobile[pg >> 5], 4);
        db_touch(&fz_fade[(v * 2654435761u >> 11) & (FZ_FADE - 1)], 2 * sizeof *fz_fade);
        db_touch(&fz_src[(v * 2654435761u >> 13) & (FZ_SRC - 1)], 2 * sizeof *fz_src);
        if (e && e->id)
            db_touch((const void *)&fz_dirty[e->id], 2);
        const uint32_t cur = fz_frame & 1, d = fz_seq_frame == fz_frame ? fz_seq_n : 0;
        if (d + 1 < FZ_SEQ)
            db_touch(&fz_seq[cur][d], sizeof *fz_seq[0]), db_touch(&fz_seq[cur ^ 1][d + 1], sizeof *fz_seq[0]);
    }
#endif
    if (mask & 8) {
        db_touch(hle_ptr(verts), vb);
        if (ib)
            db_touch(hle_ptr(idx), ib);
    }
}

static void db_wait(int us)
{
    if (us <= 0)
        return;
    const uint64_t t = db_now() + (uint64_t)us * 1000u;
    while (db_now() < t)
        ;
}

static int db_cmp_u32(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* one loop of a pass over the whole capture */
static int db_loop(const char *cap, const db_pass *ps, int loop, int first, db_stats *S, FILE *csv)
{
    if (!(db.f = fopen(cap, "rb"))) {
        fprintf(stderr, "[drawbench] cannot read %s\n", cap);
        return 0;
    }
    setvbuf(db.f, NULL, _IOFBF, 1 << 20);
    char magic[8];
    uint32_t hd[6] = { 0 };
    if (fread(magic, 1, 8, db.f) != 8 || memcmp(magic, DCAP_MAGIC, 8) || fread(hd, 4, 6, db.f) != 6 || hd[0] != DCAP_VERSION ||
        hd[1] != DCAP_SPAN) {
        fprintf(stderr, "[drawbench] %s: not a capture of this version and window (window %u, ours %u)\n", cap, hd[1], DCAP_SPAN);
        fclose(db.f);
        return 0;
    }
    if (hd[4] != HAL_GFX_W || hd[5] != HAL_GFX_H) {     /* the capture's target size (its viewports are) */
        hal_gfx_resize(hd[4], hd[5]);
        fprintf(stderr, "[drawbench] the target at the capture's %ux%u\n", hd[4], hd[5]);
    }
    memset(S, 0, offsetof(db_stats, frame_us));
    db_course_draws = 0;
    sr2_gfx_busy_on = ps->c1split >= 2 ? 3 : ps->c1split ? 2 : 1;
    for (int k = 0; k < DB_DS_N; k++)
        S->ds0_ns[k] = sr2_gfx_ds_ns[k], S->ds0_n[k] = sr2_gfx_ds_n[k], S->ds0_v[k] = sr2_gfx_ds_v[k];
    for (int k = 0; k < 12; k++)
        S->op0_ns[k] = sr2_gfx_op_ns[k], S->op0_n[k] = sr2_gfx_op_n[k];
    for (int k = 0; k < SR2_GFX_JOBFN; k++)
        S->job0_ns[k] = sr2_gfx_job_ns[k], S->job0_n[k] = sr2_gfx_job_n[k];
    S->frame_us = NULL, S->c1_us = NULL, S->frame_cap = 0, S->c1_ns_sum = S->swap_ns_sum = 0;
    dcap_game = 1, dcap_game_set = 1;
    dcap_hashing = ps->hash;
    db_variant = (uint32_t)ps->variant;
    dsm.valid = 0;
#ifdef SR2_WORK
    sr2_work_laps = (uint32_t)ps->laps;
#endif
    uint64_t frame_ns = 0, waits = 0;
    uint32_t frame_draws = 0, mismatched_shown = 0;
    int ok = 1, started = 0;
    const uint64_t t_start = db_now();
    while (db_read()) {
        const uint32_t op = db.op;
        const uint8_t *p = db.rec.p;
        if (op == DC_END)
            break;
        if (op == DC_STATE) {
            defaults();
            if (!dcap_state_read(p, db.rec.n)) {
                ok = 0;
                break;
            }
#ifdef SR2_FAST_INACCURACY
            const uint32_t epoch = fz_epoch;
            dcap_begin_common(0);
            fz_epoch = epoch;                   /* the capture's, after its own reset */
#else
            dcap_begin_common(0);
#endif
            memset(dcap_win(), 0, DCAP_SPAN);   /* the window as the capture's start had it (below) */
            continue;
        }
        if (op == DC_MEM)
            continue;                           /* written into the window as it was read (db_read) */
        if (!started) {                         /* the window's snapshot applied: the textures given their ids */
            started = 1;
            for (uint32_t i = 0; first && i < db.tex_n; i++) {
                const uint32_t s = db.tex[i], id = MEM32(s + S_HAL);
                if (id && hal_gfx_texture_id((int)id) == (int)id)
                    MEM32(s + S_DIRTY) = 1;     /* uploaded at its first draw, under the capture's id */
            }
            dcap_fp_n = 0;
        }
        if (op == DC_FRAME) {
            uint32_t step, n;
            memcpy(&step, p, 4), memcpy(&n, p + 4, 4);
            int equal = -1;
            if (ps->hash) {
                equal = n == dcap_fp_n && !memcmp(p + 8, dcap_fp, (size_t)n * 4);
                S->fp_frames++, S->fp_equal += (uint32_t)equal;
                if (!equal && mismatched_shown < 20) {
                    uint32_t k = 0;
                    while (k < n && k < dcap_fp_n && !memcmp(p + 8 + 4 * k, &dcap_fp[k], 4))
                        k++;
                    fprintf(stderr, "[drawbench] %s loop %d step %u: jobs differ from the capture's at job %u (capture %u jobs, here %u)\n",
                            ps->name, loop, step, k, n, dcap_fp_n);
                    mismatched_shown++;
                }
            }
            dcap_fp_n = 0;
            if (S->frames == S->frame_cap) {
                S->frame_cap = S->frame_cap ? 2 * S->frame_cap : 1024;
                S->frame_us = (uint32_t *)realloc(S->frame_us, S->frame_cap * sizeof *S->frame_us);
                S->c1_us = (uint32_t *)realloc(S->c1_us, S->frame_cap * sizeof *S->c1_us);
            }
            const uint32_t fus = (uint32_t)(frame_ns / 1000);
            if (S->frame_us)
                S->frame_us[S->frames] = fus;
            {                                   /* core 1: what it carried out since the last frame's end */
                static uint64_t busy0, swap0;
                const uint64_t b = sr2_gfx_busy_ns, w = sr2_gfx_swap_ns;
                if (S->frames) {                /* the lists less the swaps (the present's op) */
                    const uint64_t c1 = (b - busy0) - (w - swap0);
                    if (S->c1_us)
                        S->c1_us[S->frames - 1] = (uint32_t)(c1 / 1000);
                    S->c1_ns_sum += c1, S->swap_ns_sum += w - swap0;
                }
                busy0 = b, swap0 = w;
            }
            S->frames++, S->frame_ns_sum += frame_ns;
            if (S->frames % 600 == 0)
                fprintf(stderr, "[drawbench] %s loop %d: %u frames (step %u)\n", ps->name, loop, S->frames, step);
            if (csv)
                fprintf(csv, "%s,%d,%u,%u,%u,%u,%d\n", ps->name, loop, step, frame_draws, fus, (uint32_t)(waits / 1000), equal);
            frame_ns = 0, waits = 0, frame_draws = 0;
            continue;
        }
        if (op == DC_TEXLIST)
            continue;
        if (op < DC_RS || op >= DC_OPS || db.rec.n < 4) {
            fprintf(stderr, "[drawbench] a record of op %u: the capture is not this build's\n", op);
            ok = 0;
            break;
        }
        uint32_t na, a[12] = { 0 };
        memcpy(&na, p, 4);
        if (na > 12 || 4 + na * 4 > db.rec.n) {
            ok = 0;
            break;
        }
        memcpy(a, p + 4, na * 4);
        const uint8_t *blob = p + 4 + na * 4;
        const uint32_t blob_n = (uint32_t)db.rec.n - 4 - na * 4;
        const int is_draw = op == DC_DRAW || op == DC_DRAW_GEN;
        int cold = 0;
        if (is_draw) {
            static uint32_t nth;
            if ((ps->thrash_kb || ps->icode) && (ps->thrash_every <= 1 || ++nth % (uint32_t)ps->thrash_every == 0)) {
                db_thrash(ps->thrash_kb);
                if (ps->icode)
                    db_icode();
                cold = ps->thrash_every > 1;
                if (ps->warm && op == DC_DRAW)
                    db_warm(ps->warm, a);
            }
            db_wait(ps->gap_us);
        }
        if (op == DC_PRESENT && ps->pace_us > 0) {   /* the game's pace: wait for the frame's slot */
            static uint64_t last;
            const uint64_t until = last + (uint64_t)ps->pace_us * 1000u;
            while (last && db_now() < until)
                ;
            last = db_now();
        }
        const uint32_t before = dcap_last.draws;
        const uint64_t t0 = db_now();
        db_call(op, a, na, blob, blob_n);
        const uint64_t t1 = db_now();
        uint64_t dt = t1 - t0;
        dt = dt > db.clk_ns ? dt - db.clk_ns : 0;
        if (op == DC_PRESENT)
            waits += dt;
        else
            frame_ns += dt;
        S->ns[op] += dt, S->n[op]++;
        if (op == DC_KEPT_SEND)
            S->kept_draws += a[0];
        if (op == DC_COURSE_ADD)
            S->course_draws = db_course_draws;
        if (is_draw) {
            const uint32_t k = dcap_last.draws != before ? dcap_last.kind : DK_NONE;
            S->kns[k] += dt, S->kn[k]++, S->kverts[k] += a[op == DC_DRAW ? 3 : 2];
            if (cold)
                S->cns[k] += dt, S->cn[k]++;
            frame_draws++, S->draws++;
        }
    }
    fclose(db.f);
    db.f = NULL;
    dcap_hashing = 0;
#ifdef SR2_WORK
    for (int k = 0; k < 7; k++)
        S->laps[k] = sr2_work[WK_D_LITOF_NS + k], sr2_work[WK_D_LITOF_NS + k] = 0;
    sr2_work_laps = 0;
#endif
    fprintf(stderr, "[drawbench] %s loop %d: %u frames in %.1f s; the state's memo: %u of %u draws\n", ps->name, loop, S->frames,
            (db_now() - t_start) / 1e9, dsm_hits, dsm_tries);
    dsm_hits = dsm_tries = 0;
    return ok;
}

static void db_report(FILE *o, const db_pass *ps, int loop, db_stats *S)
{
    if (!S->frames)
        return;
    qsort(S->frame_us, S->frames, sizeof *S->frame_us, db_cmp_u32);
    const double mean = S->frame_ns_sum / 1e3 / S->frames;
    fprintf(o, "\n== pass %s, loop %d (hash %d, thrash %d KB every %d draws, icode %d, warm %d, variant %d, gap %d us, laps %d, pace %d us, c1split %d)\n", ps->name,
            loop, ps->hash, ps->thrash_kb, ps->thrash_every > 1 ? ps->thrash_every : 1, ps->icode, ps->warm, ps->variant, ps->gap_us,
            ps->laps, ps->pace_us, ps->c1split);
    fprintf(o, "frames %u, draws %u (%.1f a frame); core 0 in src/dx6 a frame (present's waits apart): mean %.0f us, p50 %u, p90 %u, p99 %u, max %u\n",
            S->frames, S->draws, (double)S->draws / S->frames, mean, S->frame_us[S->frames / 2], S->frame_us[S->frames * 9 / 10],
            S->frame_us[S->frames * 99 / 100], S->frame_us[S->frames - 1]);
    if (S->c1_ns_sum && S->frames > 2 && S->c1_us) {
        const uint32_t m = S->frames - 1;       /* the last frame's core-1 work is not in yet */
        qsort(S->c1_us, m, sizeof *S->c1_us, db_cmp_u32);
        fprintf(o, "core 1 (the render thread's lists, swaps apart) a frame: mean %.0f us, p50 %u, p90 %u, p99 %u, max %u; swaps %.0f us\n",
                S->c1_ns_sum / 1e3 / m, S->c1_us[m / 2], S->c1_us[m * 9 / 10], S->c1_us[m * 99 / 100], S->c1_us[m - 1],
                S->swap_ns_sum / 1e3 / m);
    }
    if (ps->c1split && S->frames > 1) {
        static const char *const opn[11] = { "ready", "target", "texture", "texture free", "clear", "draw", "read", "write",
                                             "present (swap)", "job", "list end" };
        const double fr = S->frames;
        fprintf(o, "core 1 by op (a frame: us, count):");
        for (int k = 0; k < 11; k++) {
            const uint64_t n = sr2_gfx_op_n[k] - S->op0_n[k];
            if (n)
                fprintf(o, " %s %.0f us %.1f;", opn[k], (sr2_gfx_op_ns[k] - S->op0_ns[k]) / 1e3 / fr, n / fr);
        }
        fprintf(o, "\ncore 1's jobs by function (a frame: us, count; unnamed: the offset from gfx_thread.c's carry_out):");
        for (int k = 0; k < SR2_GFX_JOBFN && sr2_gfx_job_fn[k]; k++) {
            const uint64_t n = sr2_gfx_job_n[k] - S->job0_n[k];
            if (!n)
                continue;
            const char *nm = db_job_name(sr2_gfx_job_fn[k]);
            if (nm)
                fprintf(o, " %s", nm);
            else
                fprintf(o, " %+lld", (long long)((intptr_t)sr2_gfx_job_fn[k] - (intptr_t)sr2_gfx_carry_out_addr()));
            fprintf(o, " %.0f us %.1f;", (sr2_gfx_job_ns[k] - S->job0_ns[k]) / 1e3 / fr, n / fr);
        }
        fputc('\n', o);
    }
    if (ps->c1split >= 2 && S->frames > 1) {    /* core 1's draws by part, exclusive times (gfx_gl.h SR2_DS_*) */
        static const char *const dsn[DB_DS_N] = { "our draw_exec (less the parts below)", "backend batching (held, sort, merge)",
                                                  "vitaGL state (draw_now less the call)", "draw call, client arrays",
                                                  "draw call, GPU buffers", "frozen mesh upload", "the swap",
                                                  "render-thread jobs (own)", "draw_exec: generated vertices",
                                                  "draw_exec: handed-over fade", "draw_exec: frozen check (fz_raw)",
                                                  "draw_exec: CPU lighting", "draw_exec: matrix products",
                                                  "draw_exec: state, kept conversion lookup", "draw_exec: vertex conversion" };
        const double fr = S->frames;
        uint64_t regions = 0, all = 0;
        for (int k = 0; k < DB_DS_N; k++)
            regions += sr2_gfx_ds_n[k] - S->ds0_n[k], all += sr2_gfx_ds_ns[k] - S->ds0_ns[k];
        fprintf(o, "core 1's draws by part (exclusive; a frame: us, regions, us each, vertices): %.0f us in all, clock reads %.0f a "
                   "frame (~%.0f us of them at %.2f us a read)\n",
                all / 1e3 / fr, 2.0 * regions / fr, 2.0 * regions * db.clk_ns / 1e3 / fr, db.clk_ns / 1e3);
        for (int k = 0; k < DB_DS_N; k++) {
            const uint64_t n = sr2_gfx_ds_n[k] - S->ds0_n[k], ns = sr2_gfx_ds_ns[k] - S->ds0_ns[k];
            if (n)
                fprintf(o, "  %-44s %8.0f us %7.1f %7.2f us %9.0f\n", dsn[k], ns / 1e3 / fr, n / fr, ns / 1e3 / n,
                        (sr2_gfx_ds_v[k] - S->ds0_v[k]) / fr);
        }
    }
    if (S->kept_draws)
        fprintf(o, "kept draws (the course's cached nodes, d3d_kept_send): %u (%.1f a frame)\n", S->kept_draws,
                (double)S->kept_draws / S->frames);
    if (S->course_draws)
        fprintf(o, "course job's draws (course_native): %u (%.1f a frame)\n", S->course_draws, (double)S->course_draws / S->frames);
    if (S->fp_frames)
        fprintf(o, "jobs equal to the capture's: %u of %u frames\n", S->fp_equal, S->fp_frames);
    fprintf(o, "%-30s %9s %10s %9s %10s\n", "call", "calls", "us/frame", "us/call", "share");
    uint64_t all = 0;
    for (int k = DC_RS; k < DC_OPS; k++)
        if (k != DC_PRESENT)
            all += S->ns[k];
    for (int k = DC_RS; k < DC_OPS; k++)
        if (S->n[k])
            fprintf(o, "%-30s %9llu %10.1f %9.2f %9.1f%%\n", DB_OPNAME[k] ? DB_OPNAME[k] : "?", (unsigned long long)S->n[k],
                    S->ns[k] / 1e3 / S->frames, S->ns[k] / 1e3 / S->n[k], k == DC_PRESENT ? 0.0 : 100.0 * S->ns[k] / (all ? all : 1));
    fprintf(o, "%-30s %9s %10s %9s %10s\n", "draw, by what it became", "draws", "us/frame", "us/draw", "verts/draw");
    for (int k = 0; k < DK_N; k++)
        if (S->kn[k])
            fprintf(o, "%-30s %9llu %10.1f %9.2f %10.1f\n", DK_NAME[k], (unsigned long long)S->kn[k], S->kns[k] / 1e3 / S->frames,
                    S->kns[k] / 1e3 / S->kn[k], (double)S->kverts[k] / S->kn[k]);
    if (ps->thrash_every > 1 && (ps->thrash_kb || ps->icode)) {
        fprintf(o, "%-30s %9s %9s   (the draws right after a thrash; the others are in the table above)\n", "cold draw, by what it became",
                "draws", "us/draw");
        for (int k = 0; k < DK_N; k++)
            if (S->cn[k])
                fprintf(o, "%-30s %9llu %9.2f\n", DK_NAME[k], (unsigned long long)S->cn[k], S->cns[k] / 1e3 / S->cn[k]);
    }
#ifdef SR2_WORK
    if (ps->laps) {
        static const char *const LAP[7] = { "light_of", "record (viewport, world, lights)", "draw_state", "freeze decision",
                                            "fades", "record + copy", "light_still" };
        fprintf(o, "d3d_draw's laps (one draw in four, x4; the clock's cost taken off): us a frame\n");
        for (int k = 0; k < 7; k++)
            fprintf(o, "  %-34s %8.1f\n", LAP[k], S->laps[k] / 1e3 / S->frames);
    }
#endif
    fflush(o);
}

static int db_parse_passes(const char *path, db_pass *ps, int max)
{
    FILE *f = fopen(path, "r");
    int n = 0;
    char line[256];
    while (f && fgets(line, sizeof line, f) && n < max) {
        if (strncmp(line, "pass ", 5))
            continue;
        db_pass *p = &ps[n];
        memset(p, 0, sizeof *p);
        p->loops = 1;
        char *tok = strtok(line + 5, " \t\r\n");
        if (!tok)
            continue;
        snprintf(p->name, sizeof p->name, "%s", tok);
        while ((tok = strtok(NULL, " \t\r\n"))) {
            int v;
            if (sscanf(tok, "loops=%d", &v) == 1) p->loops = v;
            else if (sscanf(tok, "hash=%d", &v) == 1) p->hash = v;
            else if (sscanf(tok, "thrash_kb=%d", &v) == 1) p->thrash_kb = v;
            else if (sscanf(tok, "gap_us=%d", &v) == 1) p->gap_us = v;
            else if (sscanf(tok, "pace_us=%d", &v) == 1) p->pace_us = v;
            else if (sscanf(tok, "c1split=%d", &v) == 1) p->c1split = v;
            else if (sscanf(tok, "laps=%d", &v) == 1) p->laps = v;
            else if (sscanf(tok, "thrash_every=%d", &v) == 1) p->thrash_every = v;
            else if (sscanf(tok, "warm=%d", &v) == 1) p->warm = v;
            else if (sscanf(tok, "variant=%d", &v) == 1) p->variant = v;
            else if (sscanf(tok, "icode=%d", &v) == 1) p->icode = v;
        }
        n++;
    }
    if (f)
        fclose(f);
    if (!n) {                                   /* the default plan */
        static const db_pass def[] = {
            { "check", 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { "base", 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { "cold", 1, 0, 256, 0, 0, 8, 0, 0, 0, 0, 0 },
        };
        n = (int)(sizeof def / sizeof def[0]);
        memcpy(ps, def, sizeof def);
    }
    return n;
}

/* the capture's textures (its last records), read once before the passes */
static void db_texlist(const char *cap)
{
    char tp[600];
    snprintf(tp, sizeof tp, "%s.tex", cap);
    FILE *t = fopen(tp, "rb");                  /* the capture's list beside it (its end, without reading it all) */
    if (t) {
        uint32_t n = 0;
        if (fread(&n, 4, 1, t) == 1 && n <= 4096 && fread(db.tex, 4, n, t) == n && fread(db.tex_hal, 4, n, t) == n)
            db.tex_n = n;
        fclose(t);
        return;
    }
    fprintf(stderr, "[drawbench] no %s: the textures' list looked for at the capture's end (slow on a card)\n", tp);
    if (!(db.f = fopen(cap, "rb")))
        return;
    char magic[8];
    uint32_t hd[6];
    if (fread(magic, 1, 8, db.f) == 8 && fread(hd, 4, 6, db.f) == 6) {
        uint32_t h[2];
        while (fread(h, 4, 2, db.f) == 2) {
            if (h[0] == DC_TEXLIST) {
                uint32_t n = 0;
                if (fread(&n, 4, 1, db.f) == 1 && n <= 4096 && fread(db.tex, 4, n, db.f) == n && fread(db.tex_hal, 4, n, db.f) == n)
                    db.tex_n = n;
                break;
            }
            if (fseek(db.f, (long)h[1], SEEK_CUR))
                break;
        }
    }
    fclose(db.f);
    db.f = NULL;
}

int d3d_drawbench_run(const char *dir)
{
    char cap[512], cfg[512], out[512], csvp[512];
    snprintf(cap, sizeof cap, "%s/cap.bin", dir);
    snprintf(cfg, sizeof cfg, "%s/drawbench.txt", dir);
    snprintf(out, sizeof out, "%s/drawbench_out.txt", dir);
    snprintf(csvp, sizeof csvp, "%s/drawbench_frames.csv", dir);
    FILE *o = fopen(out, "w"), *csv = fopen(csvp, "w");
    if (!o) {
        fprintf(stderr, "[drawbench] cannot write %s\n", out);
        return 1;
    }
    if (csv)
        fprintf(csv, "pass,loop,step,draws,core0_us,present_us,jobs_equal\n");
    {                                           /* a clock read's cost: 20 000 in a row (the console's clock has
                                                   1 us steps: a pair's difference is mostly 0) */
        const uint64_t t0 = db_now();
        for (int i = 0; i < 20000; i++)
            (void)db_now();
        db.clk_ns = (db_now() - t0) / 20001;
    }
    db.thrash = (uint8_t *)calloc(1, 4u << 20);   /* the caches' size twice over (L2 2 MB) */
    if (!db.thrash)
        fprintf(stderr, "[drawbench] no memory for the thrash buffer: thrash_kb ignored\n");
    db_texlist(cap);
    db_pass ps[16];
    const int np = db_parse_passes(cfg, ps, 16);
    fprintf(stderr, "[drawbench] %d passes, %u textures, a clock read %llu ns\n", np, db.tex_n, (unsigned long long)db.clk_ns);
    fprintf(o, "drawbench: %s, %d passes; a clock read %llu ns (taken off each call); %u textures in the capture\n", cap, np,
            (unsigned long long)db.clk_ns, db.tex_n);
    fflush(o);
    int first = 1, ok = 1;
    for (int i = 0; i < np && ok; i++)
        for (int l = 1; l <= ps[i].loops && ok; l++) {
            db_stats S;
            ok = db_loop(cap, &ps[i], l, first, &S, csv);
            first = 0;
            db_report(o, &ps[i], l, &S);
            free(S.frame_us), free(S.c1_us);
            if (csv)
                fflush(csv);
        }
    fprintf(o, "\n%s\n", ok ? "done" : "STOPPED: see sr2.log");
    fclose(o);
    if (csv)
        fclose(csv);
    return ok ? 0 : 1;
}
#endif /* SR2_DRAWBENCH */
