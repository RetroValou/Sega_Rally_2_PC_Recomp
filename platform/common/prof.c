/* prof.c — the performance probe's counters and report (src/hal/prof.h).
 * Built only with -DSR2_PROF (platform/vita: `make PROF=1`).
 *
 * One record per presented frame: the frame period, the CPU's time in each
 * bucket, and what the scene asked of the GPU. A window of `interval` frames
 * is reported to stderr (sr2.log on the console) as three lines starting
 * with "[prof]"; the time spent printing is never counted in a frame.
 *
 * prof.cfg (next to the exe, key=value, # comments; all optional):
 *   interval=120   frames per report
 *   settle=30      frames dropped after an ablation change or a mark
 *   area=1         screen area of every triangle (0: draw counts only)
 *   csv=0          N > 0: each mark also records the next N frames to
 *                  prof_frames_<mark>.csv
 *   ablate=0       ablation bits (prof.h) on from the start, kept on whatever
 *                  the cycling does
 *   sync=0         1: glFinish before the swap, timed as "finish" (experimental,
 *                  depends on vitaGL's glFinish)
 *
 * Not thread safe: the game's render calls come from one guest thread at a
 * time (win32hle's machine lock), which is the only caller. */
#ifdef SR2_PROF
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "prof.h"
#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#else
#include <time.h>
#endif

unsigned sr2_prof_ablate_mask;

enum { PX_ALL, PX_BLEND, PX_KEY, PX_FOG, PX_TEX, PX_NOZ, PX_COUNT };
static const char *const B_NAME[PROF_B_COUNT] = { "xform", "draw", "clear", "conv", "texup", "read", "write", "finish", "blit", "swap", "sleep", "lock", "light", "wait", "busy", "rec", "vcopy", "lcmp", "aux", "mix",
                                                   "gen", "fade", "fz", "prod", "flush", "texgl" };
static const char *const ABL_NAME[PROF_ABL_COUNT] = { "nodraw", "tiny", "notex", "noblend", "nofog", "nodiscard", "nearest", "noreadback", "noblit" };
static const char *const PX_NAME[PX_COUNT] = { "all", "blend", "key", "fog", "tex", "noz" };

typedef struct {
    uint32_t us;                        /* the frame period */
    uint32_t b[PROF_B_COUNT];           /* CPU time per bucket, the game's thread (core 0) */
    uint32_t b1[PROF_B_COUNT];          /* the same, the other threads (the render thread, core 1) */
    uint32_t b2[PROF_B_COUNT];          /* the same, the threads marked core 2's (sr2_prof_core2) */
    uint32_t prof;                      /* the probe's own work (area computation) */
    uint32_t draws, verts, tris, big, nearclip, texups, texbytes;
    uint32_t steps;                     /* simulation steps the gate ran (see sr2_prof_step) */
    uint32_t step_us, step_n;            /* summed gaps between two steps with no present between them, and their count */
    float px[PX_COUNT];                 /* screens of 640x480 submitted, by state */
    uint8_t mode;
} rec_t;

static struct {
    int ready, interval, settle, area, csv, sync;
    unsigned base_mask;
    int mode;                           /* 0 none, else the single ablation PROF_ABL_* bit mode - 1 */
    struct { char k[24]; int v; } kv[32];
    int nkv;
} cfg;

static rec_t cur;
static rec_t *win;
static int nwin, cap, settle_left, window_no, mark_no;
static uint64_t last_us;
static rec_t *csv_rec;
static int csv_n, csv_mark;
static uint64_t last_step_us;
static int step_clean;                  /* a step was seen since the last present or mark */

uint64_t sr2_prof_now(void)
{
#ifdef __vita__
    return (uint64_t)sceKernelGetProcessTimeWide();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
#endif
}

static __thread int prof_on_core2;
/* one read of the clock (sceKernelGetProcessTimeWide: a system call, ~1.2 us), measured at
 * sr2_prof_init and taken off each timing; the timings are whole microseconds, so what is
 * taken off is carried per bucket in nanoseconds: the totals are right on average. The carry
 * is kept per kind of thread (the game's, core 2's, the others), never in a __thread: on the
 * PS Vita a __thread is libgcc's emulated TLS, whose first use on a thread takes a mutex, and
 * pthread_mutex_lock is wrapped by prof_wrap.c to call sr2_prof_add: the game thread locked
 * itself out at start (7d244f4, owner 2026-11-13: black screen). The core-2 and other rows
 * are shared by their threads: a carry lost to a race costs under a microsecond. */
static uint32_t prof_clk_ns;
static int64_t prof_carry[3][PROF_B_COUNT];

static uint32_t prof_net(int64_t *carry, uint64_t d_us, uint32_t scale)
{
    int64_t v = ((int64_t)d_us * 1000 - (int64_t)prof_clk_ns) * scale + *carry;
    if (v < 0) {
        *carry = v;
        return 0;
    }
    *carry = v % 1000;
    return (uint32_t)(v / 1000);
}

void sr2_prof_core2(void)
{
    prof_on_core2 = 1;
}

void sr2_prof_add_scaled(int bucket, uint64_t t0, uint32_t scale)
{
    const uint64_t d_us = sr2_prof_now() - t0;
    if (sr2_prof_main_thread())
        cur.b[bucket] += prof_net(&prof_carry[0][bucket], d_us, scale);
    else if (prof_on_core2)
        __atomic_fetch_add(&cur.b2[bucket], prof_net(&prof_carry[2][bucket], d_us, scale), __ATOMIC_RELAXED);
    else
        cur.b1[bucket] += prof_net(&prof_carry[1][bucket], d_us, scale);
}

void sr2_prof_add(int bucket, uint64_t t0)
{
    const uint64_t d_us = sr2_prof_now() - t0;
    if (sr2_prof_main_thread())
        cur.b[bucket] += prof_net(&prof_carry[0][bucket], d_us, 1);
    else if (prof_on_core2)
        __atomic_fetch_add(&cur.b2[bucket], prof_net(&prof_carry[2][bucket], d_us, 1), __ATOMIC_RELAXED);
    else
        cur.b1[bucket] += prof_net(&prof_carry[1][bucket], d_us, 1);
}

int sr2_prof_cfg_int(const char *key, int dflt)
{
    for (int i = 0; i < cfg.nkv; i++)
        if (!strcmp(cfg.kv[i].k, key))
            return cfg.kv[i].v;
    return dflt;
}

static unsigned mask_now(void)
{
    return cfg.base_mask | (cfg.mode ? 1u << (cfg.mode - 1) : 0);
}

static pthread_t main_thread;

int sr2_prof_main_thread(void)
{
    return cfg.ready && pthread_equal(pthread_self(), main_thread);
}

void sr2_prof_init(void)
{
    main_thread = pthread_self();
    {                                           /* the clock's own cost (prof_net) */
        const uint64_t t0 = sr2_prof_now();
        for (int i = 0; i < 2000; i++)
            (void)sr2_prof_now();
        prof_clk_ns = (uint32_t)((sr2_prof_now() - t0) * 1000 / 2001);
        fprintf(stderr, "[prof] a clock read costs %u ns: taken off each timing\n", prof_clk_ns);
    }
    const char *cfgpath = getenv("SR2_PROF_CFG");   /* the PS Vita: its port folder */
    FILE *f = fopen(cfgpath && *cfgpath ? cfgpath : "prof.cfg", "r");
    char line[128];
    while (f && fgets(line, sizeof line, f) && cfg.nkv < 32) {
        char *eq = strchr(line, '='), *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (!eq || *p == '#')
            continue;
        *eq = 0;
        if (strlen(p) >= sizeof cfg.kv[0].k)
            continue;
        strcpy(cfg.kv[cfg.nkv].k, p);
        cfg.kv[cfg.nkv++].v = (int)strtol(eq + 1, NULL, 0);
    }
    if (f)
        fclose(f);
    cfg.interval = sr2_prof_cfg_int("interval", 120);
    cfg.interval = cfg.interval < 1 ? 1 : cfg.interval > 4096 ? 4096 : cfg.interval;
    cfg.settle = sr2_prof_cfg_int("settle", 30);
#ifdef SR2_FAST_INACCURACY
    /* the fast builds draw raw positions (the shader transforms): the screen
     * share would be wrong, and on the Vita the vertices are in GPU memory */
    cfg.area = sr2_prof_cfg_int("area", 0);
#else
    cfg.area = sr2_prof_cfg_int("area", 1);
#endif
    cfg.csv = sr2_prof_cfg_int("csv", 0);
    cfg.csv = cfg.csv < 0 ? 0 : cfg.csv > 8192 ? 8192 : cfg.csv;
    cfg.sync = sr2_prof_cfg_int("sync", 0);
    cfg.base_mask = (unsigned)sr2_prof_cfg_int("ablate", 0) & ((1u << PROF_ABL_COUNT) - 1);
    sr2_prof_ablate_mask = mask_now();
    cap = cfg.interval;
    win = (rec_t *)calloc((size_t)cap, sizeof *win);
    if (cfg.csv)
        csv_rec = (rec_t *)calloc((size_t)cfg.csv, sizeof *csv_rec);
    cfg.ready = win != NULL;
    fprintf(stderr, "[prof] on: interval=%d settle=%d area=%d csv=%d sync=%d ablate=0x%x%s\n", cfg.interval, cfg.settle,
            cfg.area, cfg.csv, cfg.sync, cfg.base_mask, f ? "" : " (no prof.cfg: defaults)");
    fprintf(stderr, "[prof] SELECT alone: report + new window; SELECT+RIGHT/LEFT: next/previous ablation; SELECT+DOWN: none\n");
}

/* ---- the gate ----
 * The game's frame gate (docs/game/runtime.md "Frame loop") runs one step,
 * presents, then up to 4 catch-up steps with no drawing while it is behind
 * its 1/60 s budget. A slow frame therefore holds several steps: the "guest"
 * bucket mixes them with the drawing. This counts the steps and times the
 * catch-up ones: two steps with no present between them are back to back
 * (an input update in between), so the gap is the first one's cost. */
void sr2_prof_step(void)
{
    uint64_t now = sr2_prof_now();
    cur.steps++;
    if (step_clean) {
        cur.step_us += (uint32_t)(now - last_step_us);
        cur.step_n++;
    }
    last_step_us = now;
    step_clean = 1;
}

/* ---- the scene ---- */
static float tri_px(const hal_draw_state *s, const hal_vertex *a, const hal_vertex *b, const hal_vertex *c, uint32_t *nearclip)
{
    if (a->w <= 1e-6f || b->w <= 1e-6f || c->w <= 1e-6f) {       /* crosses the near plane: not measured */
        ++*nearclip;
        return 0;
    }
    /* clip space to the 640x480 target's pixels (y down) */
    float x[3] = { a->x / a->w, b->x / b->w, c->x / c->w }, y[3] = { a->y / a->w, b->y / b->w, c->y / c->w };
    for (int i = 0; i < 3; i++) {
        x[i] = (x[i] + 1.0f) * 0.5f * HAL_GFX_W;
        y[i] = (1.0f - y[i]) * 0.5f * HAL_GFX_H;
    }
    float area = 0.5f * fabsf((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]));
    float x0 = fminf(x[0], fminf(x[1], x[2])), x1 = fmaxf(x[0], fmaxf(x[1], x[2]));
    float y0 = fminf(y[0], fminf(y[1], y[2])), y1 = fmaxf(y[0], fmaxf(y[1], y[2]));
    float bb = (x1 - x0) * (y1 - y0);
    if (bb < 1e-3f)
        return area;
    /* the share of the bounding box inside the scissor, taken as the share of the triangle */
    float cx0 = fmaxf(x0, (float)s->vp_x), cx1 = fminf(x1, (float)(s->vp_x + s->vp_w));
    float cy0 = fmaxf(y0, (float)s->vp_y), cy1 = fminf(y1, (float)(s->vp_y + s->vp_h));
    if (cx1 <= cx0 || cy1 <= cy0)
        return 0;
    return area * ((cx1 - cx0) * (cy1 - cy0)) / bb;
}

void sr2_prof_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    uint64_t t0 = sr2_prof_now();
    cur.draws++;
    cur.verts += (uint32_t)nv;
    if (cfg.area && prim >= HAL_TRIANGLES && prim <= HAL_TRIANGLE_FAN) {
        int n = idx ? ni : nv, nt = prim == HAL_TRIANGLES ? n / 3 : n - 2;
        float total = 0;
        for (int t = 0; t < nt; t++) {
            int i0, i1, i2;
            if (prim == HAL_TRIANGLES)
                i0 = 3 * t, i1 = 3 * t + 1, i2 = 3 * t + 2;
            else if (prim == HAL_TRIANGLE_STRIP)       /* the winding flips, the area does not */
                i0 = t, i1 = t + 1, i2 = t + 2;
            else
                i0 = 0, i1 = t + 1, i2 = t + 2;
            if (idx)
                i0 = idx[i0], i1 = idx[i1], i2 = idx[i2];
            if (i0 >= nv || i1 >= nv || i2 >= nv)
                continue;
            const size_t vs = s->light ? sizeof(hal_lit_vertex) : sizeof *v;   /* a lit draw's are 48 bytes */
#define VAT(i) ((const hal_vertex *)(const void *)((const uint8_t *)v + (size_t)(i) * vs))
            float a = tri_px(s, VAT(i0), VAT(i1), VAT(i2), &cur.nearclip);
#undef VAT
            total += a;
            if (a > 0.25f * HAL_GFX_W * HAL_GFX_H)
                cur.big++;
        }
        cur.tris += (uint32_t)(nt > 0 ? nt : 0);
        float screens = total / (float)(HAL_GFX_W * HAL_GFX_H);
        cur.px[PX_ALL] += screens;
        if (s->blend)
            cur.px[PX_BLEND] += screens;
        if (s->colorkey && s->texture > 0)
            cur.px[PX_KEY] += screens;
        if (s->fog)
            cur.px[PX_FOG] += screens;
        if (s->texture > 0)
            cur.px[PX_TEX] += screens;
        if (!s->z_test)
            cur.px[PX_NOZ] += screens;
    }
    cur.prof += (uint32_t)(sr2_prof_now() - t0);
}

void sr2_prof_texture(int w, int h)
{
    cur.texups++;
    cur.texbytes += (uint32_t)w * (uint32_t)h * 4u;
}

/* ---- the report ---- */
static int cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static const char *mode_name(int mode)
{
    return mode ? ABL_NAME[mode - 1] : "none";
}

volatile uint32_t sr2_prof_writes;

void sr2_prof_wrote(void)
{
    sr2_prof_writes++;
}

static void report(const char *why)
{
    if (nwin <= 0)
        return;
    sr2_prof_writes++;
    uint32_t *us = (uint32_t *)malloc((size_t)nwin * sizeof *us);
    double sum_us = 0, b[PROF_B_COUNT] = { 0 }, b1[PROF_B_COUNT] = { 0 }, b2[PROF_B_COUNT] = { 0 }, guest = 0, prof = 0, px[PX_COUNT] = { 0 };
    double draws = 0, verts = 0, tris = 0, big = 0, nearclip = 0, texups = 0, texbytes = 0, steps = 0, step_us = 0, step_n = 0;
    int over17 = 0, over34 = 0, over50 = 0;
    if (!us)
        return;
    for (int i = 0; i < nwin; i++) {
        const rec_t *r = &win[i];
        double acc = r->prof;
        us[i] = r->us;
        sum_us += r->us;
        over17 += r->us > 16667, over34 += r->us > 33333, over50 += r->us > 50000;
        for (int k = 0; k < PROF_B_COUNT; k++)
            b[k] += r->b[k], acc += r->b[k], b1[k] += r->b1[k], b2[k] += r->b2[k];
        guest += r->us > acc ? r->us - acc : 0;
        prof += r->prof;
        for (int k = 0; k < PX_COUNT; k++)
            px[k] += r->px[k];
        draws += r->draws, verts += r->verts, tris += r->tris, big += r->big, nearclip += r->nearclip;
        texups += r->texups, texbytes += r->texbytes;
        steps += r->steps, step_us += r->step_us, step_n += r->step_n;
    }
    qsort(us, (size_t)nwin, sizeof *us, cmp_u32);
    if (sum_us < 1)
        sum_us = 1;
    double n = nwin, ms = 1.0 / 1000.0;
    fprintf(stderr, "[prof] #%d (%s) mode=%s mask=0x%x frames=%d fps=%.2f | frame ms avg %.2f p50 %.2f p95 %.2f p99 %.2f max %.2f | over 16.7: %d, 33.3: %d, 50: %d\n",
            ++window_no, why, mode_name(cfg.mode), mask_now(), nwin, 1e6 * n / sum_us,
            sum_us / n * ms, us[nwin / 2] * ms, us[(int)(n * 0.95) < nwin ? (int)(n * 0.95) : nwin - 1] * ms,
            us[(int)(n * 0.99) < nwin ? (int)(n * 0.99) : nwin - 1] * ms, us[nwin - 1] * ms, over17, over34, over50);
    fprintf(stderr, "[prof] core 0 ms/frame: guest %.2f", guest / n * ms);
    for (int k = 0; k < PROF_B_COUNT; k++)
        if (b[k] > 0)
            fprintf(stderr, " %s %.2f", B_NAME[k], b[k] / n * ms);
    fprintf(stderr, " | probe %.2f\n", prof / n * ms);
    if (b1[PROF_B_BUSY] > 0) {          /* the render thread: busy, idle, and inside busy */
        double idle = sum_us > b1[PROF_B_BUSY] ? sum_us - b1[PROF_B_BUSY] : 0;
        fprintf(stderr, "[prof] core 1 ms/frame: busy %.2f idle %.2f |", b1[PROF_B_BUSY] / n * ms, idle / n * ms);
        for (int k = 0; k < PROF_B_COUNT; k++)
            if (k != PROF_B_BUSY && b1[k] > 0)
                fprintf(stderr, " %s %.2f", B_NAME[k], b1[k] / n * ms);
        fprintf(stderr, "\n");
    }
    if (b2[PROF_B_AUX] > 0 || b2[PROF_B_MIX] > 0)  /* core 2: what is measured there (vitaGL's GC and the sampler are not) */
        fprintf(stderr, "[prof] core 2 ms/frame: aux %.2f mix %.2f (vitaGL's GC, the sampler: not counted)\n",
                b2[PROF_B_AUX] / n * ms, b2[PROF_B_MIX] / n * ms);
    double wait = b[PROF_B_SWAP] + b[PROF_B_READ] + b[PROF_B_FINISH] + b1[PROF_B_SWAP] + b1[PROF_B_READ] + b1[PROF_B_FINISH],
           frac = wait / sum_us;
    fprintf(stderr, "[prof] cpu waits on the gpu (swap+read+finish): %.2f ms = %.0f%% of the frame: %s\n", wait / n * ms,
            100.0 * frac, frac > 0.25 ? "GPU-bound likely" : frac < 0.10 ? "CPU-bound likely" : "mixed");
    fprintf(stderr, "[prof] scene/frame: draws %.0f verts %.0f tris %.0f (>25%% screen %.1f, near-clipped %.0f) texups %.1f (%.2f MB) | screens drawn:",
            draws / n, verts / n, tris / n, big / n, nearclip / n, texups / n, texbytes / n / 1048576.0);
    for (int k = 0; k < PX_COUNT; k++)
        fprintf(stderr, " %s %.2f", PX_NAME[k], px[k] / n);
    fprintf(stderr, "\n");
    if (steps > 0 && step_n > 0) {
        double per = step_us / step_n * ms;
        fprintf(stderr, "[prof] gate: steps/frame %.2f | one catch-up step %.2f ms (%.0f samples) | steps x cost %.2f ms of the %.2f ms frame (the rest: drawing, present, spin)\n",
                steps / n, per, step_n, steps / n * per, sum_us / n * ms);
    } else if (steps > 0)
        fprintf(stderr, "[prof] gate: steps/frame %.2f | no catch-up step in this window (one step per frame: its cost is not separable)\n", steps / n);
    else
        fprintf(stderr, "[prof] gate: no step seen (menus, or the entry probe is not built in)\n");
    free(us);
}

static void csv_flush(void)
{
    char name[48];
    snprintf(name, sizeof name, "prof_frames_%d.csv", csv_mark);
    FILE *f = fopen(name, "w");
    if (!f)
        return;
    sr2_prof_writes++;
    fprintf(f, "frame,mode,us,guest");
    for (int k = 0; k < PROF_B_COUNT; k++)
        fprintf(f, ",%s", B_NAME[k]);
    fprintf(f, ",probe,draws,verts,tris,big,nearclip,texups,texbytes");
    for (int k = 0; k < PX_COUNT; k++)
        fprintf(f, ",screens_%s", PX_NAME[k]);
    fprintf(f, "\n");
    for (int i = 0; i < csv_n; i++) {
        const rec_t *r = &csv_rec[i];
        uint32_t acc = r->prof;
        for (int k = 0; k < PROF_B_COUNT; k++)
            acc += r->b[k];
        fprintf(f, "%d,%s,%u,%u", i, mode_name(r->mode), r->us, r->us > acc ? r->us - acc : 0);
        for (int k = 0; k < PROF_B_COUNT; k++)
            fprintf(f, ",%u", r->b[k]);
        fprintf(f, ",%u,%u,%u,%u,%u,%u,%u,%u", r->prof, r->draws, r->verts, r->tris, r->big, r->nearclip, r->texups, r->texbytes);
        for (int k = 0; k < PX_COUNT; k++)
            fprintf(f, ",%.4f", r->px[k]);
        fprintf(f, "\n");
    }
    fclose(f);
    fprintf(stderr, "[prof] wrote %s (%d frames)\n", name, csv_n);
    csv_n = -1;                         /* done */
}

static void new_window(void)
{
    nwin = 0;
    settle_left = cfg.settle;
}

void sr2_prof_frame(void)
{
    uint64_t now = sr2_prof_now();
    step_clean = 0;                     /* the catch-up steps come after the present */
    if (!cfg.ready)
        return;
    if (last_us) {
        rec_t r = cur;
        r.us = (uint32_t)(now - last_us);
        r.mode = (uint8_t)cfg.mode;
        if (csv_rec && csv_n >= 0 && csv_n < cfg.csv && csv_mark > 0)
            csv_rec[csv_n++] = r;
        if (csv_rec && csv_n == cfg.csv)
            csv_flush();
        if (settle_left > 0)
            settle_left--;
        else {
            win[nwin++] = r;
            if (nwin >= cap) {
                report("window");
                new_window();
                settle_left = 0;
                now = sr2_prof_now();   /* the printing is not a frame's time */
            }
        }
    }
    memset(&cur, 0, sizeof cur);
    last_us = now;
}

void sr2_prof_mark(void)
{
    if (!cfg.ready)
        return;
    step_clean = 0;
    fprintf(stderr, "[prof] mark %d\n", ++mark_no);
    report("mark");
    new_window();
    if (csv_rec) {
        csv_mark = mark_no;
        csv_n = 0;
    }
    last_us = 0;                        /* the printing is not a frame's time */
}

void sr2_prof_next_mode(int step)
{
    if (!cfg.ready)
        return;
    report("before mode change");
    cfg.mode = step == 0 ? 0 : (cfg.mode + step + PROF_ABL_COUNT + 1) % (PROF_ABL_COUNT + 1);
    sr2_prof_ablate_mask = mask_now();
    fprintf(stderr, "[prof] ablation -> %s (mask 0x%x); the first %d frames are dropped\n", mode_name(cfg.mode),
            sr2_prof_ablate_mask, cfg.settle);
    new_window();
    last_us = 0;
}
#endif
