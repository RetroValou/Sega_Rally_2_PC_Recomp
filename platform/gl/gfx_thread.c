/* gfx_thread.c — src/hal's picture calls (hal.h), carried out either right
 * away on the calling thread, or by a render thread that owns the GL
 * context and does every GL call (on the PS Vita: every vitaGL call, on a
 * core of its own; study/vita-optimisation.md C1).
 *
 * With the thread, each call is recorded, with copies of what it points to
 * (the draw state, vertices, indices, texels), into the frame's command
 * list; at present the list goes to the render thread, which draws it while
 * the game makes the next frame: the picture is shown one frame late, the
 * game's state is untouched (no guest code moves). The game waits only
 * where it needs the result: a read of the render target (a Lock of the
 * back buffer), the first readiness check, hal_gfx_sync (the test harness's
 * screenshots), and at present when the previous frame is not drawn yet.
 *
 * On by default where the platform asks (SR2_GFX_THREAD_DEFAULT=1: the
 * Vita); SR2_GFX_THREAD=1 or 0 in the environment overrides (Linux: off
 * unless asked, so a test run's pictures are made as before). */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <stdint.h>
#include "gfx_gl.h"
#include "gl_host.h"

/* the draw bench's core-1 time (study/vita_drawbench; set on by src/dx6/d3d/drawcap.c's replay, else no
 * clock read): the frame lists carried out (swaps included) and the present's swaps, in ns */
volatile int sr2_gfx_busy_on;                   /* 1 the lists timed whole, 2 also each op (the bench's c1split), 3 also
                                                   each draw's parts (c1split=2) */
volatile uint64_t sr2_gfx_busy_ns, sr2_gfx_swap_ns;
volatile uint64_t sr2_gfx_op_ns[12], sr2_gfx_op_n[12];   /* by op (gfx_thread.c's OP_*), [10] the list's end */
#define SR2_GFX_JOBFN 16
volatile uintptr_t sr2_gfx_job_fn[SR2_GFX_JOBFN];       /* OP_JOB's functions, their time and count */
volatile uint64_t sr2_gfx_job_ns[SR2_GFX_JOBFN], sr2_gfx_job_n[SR2_GFX_JOBFN];
#ifdef SR2_C1SPLIT
/* c1split=2 (sr2_gfx_busy_on 3): core 1's draws split by part (gfx_gl.h SR2_DS_*), each part's
 * exclusive time: a region's clock runs until a nested one starts, and again after it ends.
 * In the diagnostics bench builds ds_list_on says the list being carried out is timed. */
volatile uint64_t sr2_gfx_ds_ns[SR2_DS_N], sr2_gfx_ds_n[SR2_DS_N], sr2_gfx_ds_v[SR2_DS_N];
static uint64_t ds_t[8];
static int ds_part[8], ds_d;
static int ds_list_on;
int sr2_ds_push(int part)
{
    if ((sr2_gfx_busy_on != 3 && !ds_list_on) || ds_d >= 8)
        return 0;
    const uint64_t now = hal_bench_ns();
    if (ds_d)
        sr2_gfx_ds_ns[ds_part[ds_d - 1]] += now - ds_t[ds_d - 1];
    ds_t[ds_d] = now, ds_part[ds_d] = part, ds_d++;
    return 1;
}
void sr2_ds_pop(int pushed)
{
    if (!pushed)
        return;
    const uint64_t now = hal_bench_ns();
    ds_d--;
    sr2_gfx_ds_ns[ds_part[ds_d]] += now - ds_t[ds_d], sr2_gfx_ds_n[ds_part[ds_d]]++;
    if (ds_d)
        ds_t[ds_d - 1] = now;
}
#endif
static void gfx_job_count(uintptr_t fn, uint64_t ns)
{
    for (int i = 0; i < SR2_GFX_JOBFN; i++)
        if (sr2_gfx_job_fn[i] == fn || !sr2_gfx_job_fn[i]) {
            sr2_gfx_job_fn[i] = fn, sr2_gfx_job_ns[i] += ns, sr2_gfx_job_n[i]++;
            return;
        }
}
#include "hal.h"
#include "prof.h"
#include "work.h"

#ifndef SR2_GFX_THREAD_DEFAULT
#define SR2_GFX_THREAD_DEFAULT 0
#endif

uint32_t hal_gfx_w = 640, hal_gfx_h = 480;   /* the render target's size (hal.h), the callers' view */

enum { OP_READY, OP_TARGET, OP_TEXTURE, OP_TEXTURE_FREE, OP_CLEAR, OP_DRAW, OP_READ, OP_WRITE, OP_PRESENT, OP_JOB };

typedef struct {
    uint8_t *p;
    size_t n, cap;
} cmdlist;

static int threaded = -1;               /* -1 not decided yet */
static cmdlist lists[2];
static int filling;                     /* the list the callers record into */
static int handed = -1;                 /* the list given to the render thread, -1 none */
static int drawing;                     /* the render thread is carrying out a list */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int ready = -2;                  /* gfxgl_ready()'s answer once known */
static __thread int on_render;          /* this is the render thread: its calls are carried out at once */
volatile int sr2_waiting_render;        /* the game waits for the render thread (sampler.c counts it apart) */
volatile uint64_t sr2_render_wait_us;   /* its total, for the bench (platform/common/harness.c) */
static volatile int doing_op = -1;      /* what the render thread is carrying out, for a stall's report */
static volatile uint32_t lists_done;
static void (*list_end)(void);          /* hal_gfx_on_list_end */

/* Wait for the other thread, the lock held: a short sleep without it, the caller
 * tests again. No pthread_cond: on the PS Vita (VitaSDK's pthread-embedded) a
 * broadcast was lost now and then with the state correct and both threads
 * asleep, the owner's freezes (study/wip.md). Here a wake-up can be
 * late by one sleep, never lost: the sleep is gl_host_wait's, which the
 * platform may end early when the other thread calls gl_host_wake (the Vita: a
 * kernel semaphore waited on with that timeout), else a plain sleep. */
static void wait_changed(int who)
{
    pthread_mutex_unlock(&lock);
    gl_host_wait(who, 100);             /* at most 100 us; at once when the other thread says so */
    pthread_mutex_lock(&lock);
}

/* texture ids, given out here so that a recorded texture has its id at once */
static uint8_t tex_used[GFXGL_MAX_TEX];

static int use_thread(void)
{
    if (threaded < 0) {
        const char *e = getenv("SR2_GFX_THREAD");
        threaded = e ? *e == '1' : SR2_GFX_THREAD_DEFAULT;
    }
    return threaded;
}

/* ---- recording ---- */
static void *put(int op, size_t size)
{
    cmdlist *l = &lists[filling];
    size_t need = l->n + 8 + ((size + 7) & ~(size_t)7);
    if (need > l->cap) {
        size_t cap = l->cap ? l->cap : 1 << 20;
        while (cap < need)
            cap *= 2;
        WORK_ADD(WK_LIST_GROWS, 1);
        uint8_t *p = realloc(l->p, cap);
        if (!p) {
            fprintf(stderr, "[gfx] out of memory for the command list (%lu bytes)\n", (unsigned long)cap);
            abort();
        }
        l->p = p, l->cap = cap;
    }
    uint32_t *h = (uint32_t *)(l->p + l->n);
    h[0] = (uint32_t)op, h[1] = (uint32_t)size;
    l->n = need;
    WORK_ADD(WK_LIST_BYTES, need - (size_t)((uint8_t *)h - l->p));
    return h + 2;
}

/* ---- the render thread ---- */

static void carry_out_op(const uint32_t *h, const uint8_t *d);
static void carry_out(const cmdlist *l)
{
    const int split = sr2_gfx_busy_on >= 2;     /* c1split=1 or 2 */
    for (size_t at = 0; at < l->n;) {
        const uint32_t *h = (const uint32_t *)(l->p + at);
        const uint8_t *d = (const uint8_t *)(h + 2);
        at += 8 + ((h[1] + 7) & ~7u);
        if (!split) {
            carry_out_op(h, d);
            continue;
        }
        const uint64_t t0 = hal_bench_ns();
        carry_out_op(h, d);
        const uint64_t dt = hal_bench_ns() - t0;
        if (h[0] < 10)
            sr2_gfx_op_ns[h[0]] += dt, sr2_gfx_op_n[h[0]]++;
        if (h[0] == OP_JOB) {
            uintptr_t fn;
            memcpy(&fn, d, sizeof fn);
            gfx_job_count(fn, dt);
        }
    }
}

static void carry_out_op(const uint32_t *h, const uint8_t *d)
{
    {
        doing_op = (int)h[0];
        switch (h[0]) {
        case OP_READY: {
            int r = gfxgl_ready();
            pthread_mutex_lock(&lock);
            ready = r;
            pthread_mutex_unlock(&lock);
            break;
        }
        case OP_TARGET: {
            const uint32_t *a = (const uint32_t *)d;
            gfxgl_target(a[0], a[1]);
            break;
        }
        case OP_TEXTURE: {
            const int32_t *a = (const int32_t *)d;
            gfxgl_texture(a[0], a[1], a[2], d + 12);
            break;
        }
        case OP_TEXTURE_FREE:
            gfxgl_texture_free(*(const int32_t *)d);
            break;
        case OP_CLEAR: {
            const int32_t *a = (const int32_t *)d;
            float z;
            memcpy(&z, d + 24, 4);
            gfxgl_clear(a[0], a[1], a[2], a[3], a[4], (uint32_t)a[5], z);
            break;
        }
        case OP_DRAW: {
            const hal_draw_state *s = (const hal_draw_state *)d;
            const int32_t *a = (const int32_t *)(d + sizeof *s);
            const hal_vertex *v = (const hal_vertex *)(d + sizeof *s + 16);
            const size_t vb = (size_t)a[1] * (s->light ? sizeof(hal_lit_vertex) : sizeof *v);
            const uint16_t *idx = a[2] ? (const uint16_t *)(const void *)((const uint8_t *)v + vb) : NULL;
            gfxgl_draw(s, a[0], v, a[1], idx, a[2]);
            break;
        }
        case OP_READ: {
            uint8_t *out;
            memcpy(&out, d, sizeof out);
            gfxgl_read(out);
            break;
        }
        case OP_WRITE:
            gfxgl_write(h[1] ? d : NULL);
            break;
        case OP_PRESENT: {
            /* SR2_GFX_FAULT=stall: 7 s once, a fault on purpose for the stall report */
            static int fault = -1;
            if (fault < 0) {
                const char *f = getenv("SR2_GFX_FAULT");
                fault = f && !strcmp(f, "stall");
                if (fault)
                    sleep(7);
            }
            const uint64_t ts0 = sr2_gfx_busy_on ? hal_bench_ns() : 0;
            gfxgl_present();
            if (sr2_gfx_busy_on)
                sr2_gfx_swap_ns += hal_bench_ns() - ts0;
            break;
        }
        case OP_JOB: {
            void (*fn)(const void *);
            memcpy(&fn, d, sizeof fn);
            SR2_DS_WRAP(SR2_DS_JOB, fn(d + 8));
            break;
        }
        }
    }
}

uintptr_t sr2_gfx_carry_out_addr(void)
{
    return (uintptr_t)carry_out;
}

#if defined(SR2_PROF) && defined(SR2_WORK)
/* options.txt `c1split=N` (0 off, the default): one list in N carried out with core 1's draws timed by
 * part (gfx_gl.h SR2_DS_*), written as bench.csv's r_ds_* columns (work.h); each region's two clock
 * reads taken off its part (their cost measured once) */
static int ds_every = -1;
static unsigned ds_lists;
static uint32_t ds_clk_ns;
static uint64_t ds_seen_ns[SR2_DS_N], ds_seen_n[SR2_DS_N];
static void ds_list_begin(void)
{
    if (ds_every < 0) {
        ds_every = hal_option("c1split", 0);
        if (ds_every < 0)
            ds_every = 0;
        if (ds_every) {
            const uint64_t t0 = hal_bench_ns();
            for (int i = 0; i < 2000; i++)
                (void)hal_bench_ns();
            ds_clk_ns = (uint32_t)((hal_bench_ns() - t0) / 2001);
            fprintf(stderr, "[gfx] c1split: one list in %d timed by part (bench.csv r_ds_*); a clock read %u ns\n", ds_every,
                    ds_clk_ns);
        }
    }
    ds_list_on = ds_every && ds_lists++ % (unsigned)ds_every == 0;
}
static void ds_list_end(void)
{
    if (!ds_list_on)
        return;
    ds_list_on = 0;
    WORK_R_ADD(WR_DS_ON, 1);
    for (int i = 0; i < SR2_DS_N; i++) {
        const uint64_t ns = sr2_gfx_ds_ns[i] - ds_seen_ns[i], n = sr2_gfx_ds_n[i] - ds_seen_n[i], clk = 2 * n * ds_clk_ns;
        ds_seen_ns[i] = sr2_gfx_ds_ns[i], ds_seen_n[i] = sr2_gfx_ds_n[i];
        WORK_R_ADD(WR_DS_OUR + i, ns > clk ? ns - clk : 0);
        if (i == SR2_DS_CALL_CL || i == SR2_DS_CALL_VB)
            WORK_R_ADD(WR_DS_CALLS, n);
    }
}
#endif

static void *render_thread(void *arg)
{
    (void)arg;
    on_render = 1;
    gl_host_render_thread();
    for (;;) {
        pthread_mutex_lock(&lock);
        while (handed < 0)
            wait_changed(GL_HOST_RENDER);
        int k = handed;
        handed = -1, drawing = 1;
        pthread_mutex_unlock(&lock);
        PROF_BEGIN(t_busy);
#if defined(SR2_PROF) && defined(SR2_WORK)
        ds_list_begin();                        /* c1split: this list timed by part, or not */
#endif
        WORK_R_T0(t_rbusy);                     /* bench.csv's r_busy_ns (work.h) */
        const uint64_t tb0 = sr2_gfx_busy_on ? hal_bench_ns() : 0;
        carry_out(&lists[k]);
        const uint64_t te0 = sr2_gfx_busy_on >= 2 ? hal_bench_ns() : 0;
        if (list_end)
            list_end();                         /* before the game's thread may write the list again */
        if (sr2_gfx_busy_on) {
            const uint64_t t = hal_bench_ns();
            sr2_gfx_busy_ns += t - tb0;
            if (sr2_gfx_busy_on >= 2)
                sr2_gfx_op_ns[10] += t - te0, sr2_gfx_op_n[10]++;
        }
        WORK_R_NS(WR_BUSY_NS, t_rbusy);
#if defined(SR2_PROF) && defined(SR2_WORK)
        ds_list_end();
#endif
        PROF_END(PROF_B_BUSY, t_busy);
        doing_op = -1;
        lists_done++;
        pthread_mutex_lock(&lock);
        drawing = 0;
        lists[k].n = 0;
        pthread_mutex_unlock(&lock);
        gl_host_wake(GL_HOST_GAME);
    }
    return NULL;
}

static void start(void)
{
    static int started;
    if (started)
        return;
    started = 1;
    /* its own stack size: a pthread's default is 32 KB on the Vita, and a GL
     * driver (shader patching, compilation) expects the main thread's */
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1u << 20);
    int failed = pthread_create(&t, &at, render_thread, NULL);
    pthread_attr_destroy(&at);
    if (failed) {
        fprintf(stderr, "[gfx] no render thread: drawing on the caller's\n");
        threaded = 0;
        return;
    }
    fprintf(stderr, "[gfx] a render thread owns the GL context\n");
}

/* the list being recorded to the render thread, once it has finished the
 * one before; with wait, also until this one is carried out */
static void hand_over(int wait)
{
    struct timespec t0, t1;
    start();
    PROF_BEGIN(t_wait);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    pthread_mutex_lock(&lock);
    sr2_waiting_render = 1;
    while (handed >= 0 || drawing)
        wait_changed(GL_HOST_GAME);
    handed = filling;
    filling ^= 1;
    lists[filling].n = 0;
    gl_host_wake(GL_HOST_RENDER);
    while (wait && (handed >= 0 || drawing))
        wait_changed(GL_HOST_GAME);
    sr2_waiting_render = 0;
    pthread_mutex_unlock(&lock);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    sr2_render_wait_us += (uint64_t)(((int64_t)t1.tv_sec - t0.tv_sec) * 1000000 + ((int64_t)t1.tv_nsec - t0.tv_nsec) / 1000);
    PROF_END(PROF_B_WAIT, t_wait);
}

/* ---- hal.h ---- */
int hal_gfx_ready(void)
{
    if (!use_thread() || on_render)
        return gfxgl_ready();
    if (ready == -2) {
        start();
        if (!threaded)
            return ready = gfxgl_ready();
        put(OP_READY, 0);
        hand_over(1);
    }
    return ready;
}

void hal_gfx_resize(uint32_t w, uint32_t h)
{
    if ((w == hal_gfx_w && h == hal_gfx_h) || !w || !h || w > 8192 || h > 8192)
        return;
    fprintf(stderr, "[gfx] the picture at %ux%u\n", w, h);
    hal_gfx_w = w, hal_gfx_h = h;
    gl_host_picture(w, h);              /* the window: the caller's thread (SDL's) */
    if (!use_thread() || on_render) {
        gfxgl_target(w, h);
        return;
    }
    uint32_t *a = put(OP_TARGET, 8);
    a[0] = w, a[1] = h;
}

int hal_gfx_texture(int id, int w, int h, const uint8_t *rgba)
{
    if (on_render && id > 0 && id < GFXGL_MAX_TEX) {   /* from a job: the id given out by hal_gfx_texture_id */
        gfxgl_texture(id, w, h, rgba);
        return id;
    }
    if (hal_gfx_ready())
        return id;
    if (id <= 0) {
        for (id = 1; id < GFXGL_MAX_TEX && tex_used[id]; id++)
            ;
        if (id == GFXGL_MAX_TEX) {
            fprintf(stderr, "[gfx] more than %d textures\n", GFXGL_MAX_TEX);
            return 0;
        }
    }
    if (id >= GFXGL_MAX_TEX)
        return 0;
    tex_used[id] = 1;
    if (!use_thread() || on_render) {
        gfxgl_texture(id, w, h, rgba);
        return id;
    }
    size_t bytes = (size_t)w * (size_t)h * 4;
    uint8_t *d = put(OP_TEXTURE, 12 + bytes);
    int32_t a[3] = { id, w, h };
    memcpy(d, a, 12);
    memcpy(d + 12, rgba, bytes);
    return id;
}

int hal_gfx_texture_id(int id)
{
    if (hal_gfx_ready())
        return id;
    if (id <= 0) {
        for (id = 1; id < GFXGL_MAX_TEX && tex_used[id]; id++)
            ;
        if (id == GFXGL_MAX_TEX) {
            fprintf(stderr, "[gfx] more than %d textures\n", GFXGL_MAX_TEX);
            return 0;
        }
    }
    if (id >= GFXGL_MAX_TEX)
        return 0;
    tex_used[id] = 1;
    return id;
}

void hal_gfx_texture_free(int id)
{
    if (id <= 0 || id >= GFXGL_MAX_TEX || !tex_used[id])
        return;
    tex_used[id] = 0;
    if (!use_thread() || on_render) {
        gfxgl_texture_free(id);
        return;
    }
    *(int32_t *)put(OP_TEXTURE_FREE, 4) = id;
}

void hal_gfx_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z)
{
    if (!use_thread() || on_render) {
        gfxgl_clear(x1, y1, x2, y2, flags, argb, z);
        return;
    }
    uint8_t *d = put(OP_CLEAR, 28);
    int32_t a[6] = { x1, y1, x2, y2, flags, (int32_t)argb };
    memcpy(d, a, 24);
    memcpy(d + 24, &z, 4);
}

void hal_gfx_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    if (!use_thread() || on_render) {
        gfxgl_draw(s, prim, v, nv, idx, ni);
        return;
    }
    if (nv <= 0 || !v)
        return;
    size_t vb = (size_t)nv * (s->light ? sizeof(hal_lit_vertex) : sizeof *v), ib = idx ? (size_t)ni * 2 : 0;
    uint8_t *d = put(OP_DRAW, sizeof *s + 16 + vb + ib);
    memcpy(d, s, sizeof *s);
    int32_t a[4] = { prim, nv, idx ? ni : 0, 0 };
    memcpy(d + sizeof *s, a, 16);
    memcpy(d + sizeof *s + 16, v, vb);
    if (ib)
        memcpy(d + sizeof *s + 16 + vb, idx, ib);
}

void hal_gfx_read(uint8_t *rgba)
{
    if (!use_thread() || on_render) {
        gfxgl_read(rgba);
        return;
    }
    memcpy(put(OP_READ, sizeof rgba), &rgba, sizeof rgba);
    hand_over(1);                       /* the caller needs the pixels now */
}

void hal_gfx_write(const uint8_t *rgba)
{
    if (!use_thread() || on_render) {
        gfxgl_write(rgba);
        return;
    }
    size_t bytes = rgba ? (size_t)hal_gfx_w * hal_gfx_h * 4 : 0;
    if (bytes)
        memcpy(put(OP_WRITE, bytes), rgba, bytes);
    else
        put(OP_WRITE, 0);
}

void hal_gfx_present(void)
{
    if (!use_thread() || on_render) {
        gfxgl_present();
        return;
    }
    put(OP_PRESENT, 0);
    hand_over(0);                       /* drawn while the game makes the next frame */
}

int hal_gfx_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                        const uint16_t *idx, int ni)
{
    if (use_thread() && !on_render)
        return 0;                       /* only where GL is: the caller draws as usual */
    return gfxgl_draw_static(s, prim, id, ver, v, nv, idx, ni);
}

void hal_gfx_static_free(int id)
{
    if (!use_thread() || on_render)
        gfxgl_static_free(id);
}

void hal_gfx_static_reset(void)
{
    if (!use_thread() || on_render)
        gfxgl_static_reset();
}

hal_vertex *hal_gfx_vertex_space(int nv)
{
    if (use_thread() && !on_render)
        return NULL;                    /* only a job's draw, carried out where GL is */
    return gfxgl_vertex_space(nv);
}

void hal_gfx_job(void (*fn)(const void *data), const void *data, size_t size)
{
    if (!use_thread() || on_render) {
        fn(data);
        return;
    }
    uint8_t *d = put(OP_JOB, 8 + size);
    memcpy(d, &fn, sizeof fn);
    memcpy(d + 8, data, size);
}

int hal_gfx_job_lives(void)
{
    return on_render && threaded == 1;          /* carried out from a list (carry_out) */
}

void hal_gfx_on_list_end(void (*fn)(void))
{
    list_end = fn;
}

static void (*job_now)(const void *);          /* without the thread: run at hal_gfx_job_done */
static uint8_t *job_buf;
static size_t job_cap;

void *hal_gfx_job_space(void (*fn)(const void *data), size_t size)
{
    if (!use_thread() || on_render) {
        if (job_cap < size) {
            free(job_buf);
            job_buf = malloc(size);
            job_cap = job_buf ? size : 0;
            if (!job_buf) {
                fprintf(stderr, "[gfx] out of memory for a job (%lu bytes)\n", (unsigned long)size);
                abort();
            }
        }
        job_now = fn;
        return job_buf;
    }
    job_now = NULL;
    uint8_t *d = put(OP_JOB, 8 + size);
    memcpy(d, &fn, sizeof fn);
    return d + 8;
}

void hal_gfx_job_done(void)
{
    if (job_now) {
        void (*fn)(const void *) = job_now;
        job_now = NULL;
        fn(job_buf);
    }
}

/* Called about a thousand times a second by the sampling thread (sampler.c,
 * hotprobe.c): the game waiting 3 s for the render thread is a stall, and this
 * says where. Reads without the lock, which a stuck thread may hold. */
void sr2_gfx_stall_check(void)
{
    static const char *const NAME[] = { "ready", "target", "texture", "texture_free", "clear", "draw", "read", "write", "present", "job" };
    static uint32_t waited, seen;
    if (!sr2_waiting_render) {
        if (waited >= 3000)
            fprintf(stderr, "[gfx] the stall ended, after %u ms\n", waited);
        waited = 0;
        return;
    }
    if (++waited % 3000)
        return;
    int op = doing_op;
    fprintf(stderr, "[gfx] STALL: the game has waited %u ms; handed %d drawing %d lists done %u%s; carrying out: %s\n", waited, handed, drawing, lists_done,
            lists_done == seen ? " (no progress)" : "", op >= 0 && op < (int)(sizeof NAME / sizeof *NAME) ? NAME[op] : "nothing");
    seen = lists_done;
    gl_host_thread_report();
}

static void prewarm_job(const void *data)
{
    (void)data;
    gfxgl_prewarm();
}

int hal_gfx_direct(void)
{
    return gfxgl_direct();                      /* a setting fixed at start: any thread */
}

void hal_gfx_prewarm(void)
{
    static int asked;
    if (asked++)
        return;
    const uint8_t none = 0;
    hal_gfx_job(prewarm_job, &none, sizeof none);   /* where the picture calls are carried out */
}

void hal_gfx_sync(void)
{
    if (use_thread() && ready != -2)
        hand_over(1);
}
