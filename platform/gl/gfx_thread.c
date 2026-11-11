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
#include "hal.h"
#include "prof.h"
#include "work.h"

#ifndef SR2_GFX_THREAD_DEFAULT
#define SR2_GFX_THREAD_DEFAULT 0
#endif

uint32_t hal_gfx_w = 640, hal_gfx_h = 480;   /* the render target's size (hal.h), the callers' view */

enum { OP_READY, OP_TARGET, OP_TEXTURE, OP_TEXTURE_FREE, OP_CLEAR, OP_DRAW, OP_READ, OP_WRITE, OP_PRESENT, OP_JOB,
       OP_JOB2,                         /* a job in two halves: prepared on core 2, issued here (hal_gfx_job2_space) */
       OP_JOBC };                       /* pure computation the preparations depend on: core 2, in order (hal_gfx_job_cpu) */

typedef struct {
    uint8_t *p;
    size_t n, cap;
    uint32_t tv, ti, nprep;             /* the two-halves jobs' vertex and index hints, the core-2 entries */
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
            fprintf(stderr, "[gfx] out of memory for the command list (%zu bytes)\n", cap);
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

/* ---- the preparing thread (core 2; owner, 2026-11-11: the render thread was the limit in
 * the release's first championship race) ----
 * A two-halves job (hal_gfx_job2_space) is prepared here: all its computation (the vertices,
 * the lighting, the frozen copies, the fades), its vertices and indices written into one
 * block of GPU memory the render thread takes for the whole list; the render thread then
 * issues it (its GL calls) as soon as it is prepared, in the list's order: both threads work
 * at once, the frame's drawing takes the longer of the two instead of their sum, no frame of
 * latency more. The pure computations the preparations depend on (hal_gfx_job_cpu: the
 * matrices, the lights, the frozen store's reset) run here too, in order. The same
 * computations as before on another core: the same picture. `prep=0` (hal_option) keeps it
 * all on the render thread. */
#define PREP_ALIGN(x) (((x) + 15) & ~(size_t)15)
static const cmdlist *volatile prep_list;       /* the list to prepare, published by the render thread */
static uint32_t prep_done;                      /* its core-2 entries done (atomic) */
static volatile int render_waits_prep;
static uint8_t *pblk;                           /* the list's block: vertices and indices */
static size_t pblk_at, pblk_cap;
static int pblk_mapped;                         /* 1: GPU scratch memory; 0: the host's (no scratch: Linux) */
static uint8_t *host_blk;
static size_t host_cap;
static __thread int on_prep;

static int prep_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("prep", 1) != 0;
    return on;
}

static void *prep_space(size_t bytes)
{
    if (!on_prep)
        return NULL;
    bytes = PREP_ALIGN(bytes);
    if (pblk_at + bytes > pblk_cap) {
        fprintf(stderr, "[gfx] preparing: the list's block is too small (%zu + %zu > %zu)\n", pblk_at, bytes, pblk_cap);
        abort();                                /* the hints are an upper bound: a bug */
    }
    void *p = pblk + pblk_at;
    pblk_at += bytes;
    return p;
}

hal_vertex *hal_gfx_prep_space(int nv)
{
    if (!on_prep)
        return hal_gfx_vertex_space(nv);       /* no preparing thread: as before */
    return (hal_vertex *)prep_space((size_t)nv * sizeof(hal_vertex));
}

uint16_t *hal_gfx_prep_index(int ni)
{
    return on_prep && ni > 0 ? (uint16_t *)prep_space((size_t)ni * 2) : NULL;
}

int hal_gfx_prep_mapped(void)
{
    return on_prep ? pblk_mapped : -1;
}

static void prep_walk(const cmdlist *l)
{
    uint32_t done = 0;
    for (size_t at = 0; at < l->n;) {
        const uint32_t *h = (const uint32_t *)(l->p + at);
        const uint8_t *d = (const uint8_t *)(h + 2);
        at += 8 + ((h[1] + 7) & ~7u);
        if (h[0] == OP_JOB2) {
            void (*prep)(const void *, void *);
            uint32_t rec;
            memcpy(&prep, d, sizeof prep);
            memcpy(&rec, d + 16, 4);
            prep(d + 24 + rec, (void *)(uintptr_t)(d + 24));
        } else if (h[0] == OP_JOBC) {
            void (*fn)(const void *);
            memcpy(&fn, d, sizeof fn);
            fn(d + 8);
        } else
            continue;
        __atomic_store_n(&prep_done, ++done, __ATOMIC_RELEASE);
        if (render_waits_prep)
            gl_host_wake(GL_HOST_RENDER);
    }
}

static void *prep_thread(void *arg)
{
    (void)arg;
    on_prep = 1;
    PROF_CORE2();
    for (;;) {
        const cmdlist *l;
        while (!(l = __atomic_load_n(&prep_list, __ATOMIC_ACQUIRE)))
            gl_host_wait(GL_HOST_PREP, 1000);
        prep_walk(l);
        __atomic_store_n(&prep_list, NULL, __ATOMIC_RELEASE);
    }
    return NULL;
}

/* the render thread: the list's block taken and the preparing thread started on it; 0 when
 * it cannot be (no thread, no memory): the list carried out here alone, as before */
static int prep_begin(const cmdlist *l)
{
    static int started;
    if (!l->nprep || !prep_on())
        return 0;
    if (!started) {
        pthread_t t;
        started = pthread_create(&t, NULL, prep_thread, NULL) == 0 ? 1 : -1;
        fprintf(stderr, "[gfx] %s\n", started > 0 ? "a preparing thread (core 2) makes the draws' vertices" : "no preparing thread");
    }
    if (started < 0)
        return 0;
    const size_t bytes = PREP_ALIGN((size_t)l->tv * sizeof(hal_vertex) + 16 * (size_t)l->nprep) + PREP_ALIGN((size_t)l->ti * 2 + 16 * (size_t)l->nprep);
    pblk = (uint8_t *)gl_host_scratch(bytes);
    pblk_mapped = pblk != NULL;
    if (!pblk) {
        if (host_cap < bytes) {
            free(host_blk);
            host_blk = (uint8_t *)malloc(bytes);
            host_cap = host_blk ? bytes : 0;
        }
        pblk = host_blk;
        if (!pblk)
            return 0;
    }
    pblk_at = 0, pblk_cap = bytes;
    __atomic_store_n(&prep_done, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&prep_list, l, __ATOMIC_RELEASE);
    gl_host_wake(GL_HOST_PREP);
    return 1;
}

/* the render thread waits until the preparing thread has done n of the list's core-2 entries */
static void prep_wait(uint32_t n)
{
    if (__atomic_load_n(&prep_done, __ATOMIC_ACQUIRE) >= n)
        return;
    PROF_BEGIN(t_pw);
    render_waits_prep = 1;
    while (__atomic_load_n(&prep_done, __ATOMIC_ACQUIRE) < n)
        gl_host_wait(GL_HOST_RENDER, 100);
    render_waits_prep = 0;
    PROF_END(PROF_B_PREPWAIT, t_pw);
}

/* ---- the render thread ---- */
static void carry_out(const cmdlist *l)
{
    const int prep = prep_begin(l);
    uint32_t k = 0;                             /* core-2 entries met so far */
    for (size_t at = 0; at < l->n;) {
        const uint32_t *h = (const uint32_t *)(l->p + at);
        const uint8_t *d = (const uint8_t *)(h + 2);
        at += 8 + ((h[1] + 7) & ~7u);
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
            const uint16_t *idx = a[2] ? (const uint16_t *)(v + a[1]) : NULL;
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
            gfxgl_present();
            break;
        }
        case OP_JOB: {
            void (*fn)(const void *);
            memcpy(&fn, d, sizeof fn);
            fn(d + 8);
            break;
        }
        case OP_JOB2: {
            void (*prepf)(const void *, void *), (*issue)(const void *, const void *);
            uint32_t rec;
            memcpy(&prepf, d, sizeof prepf);
            memcpy(&issue, d + 8, sizeof issue);
            memcpy(&rec, d + 16, 4);
            k++;
            if (prep)
                prep_wait(k);
            else
                prepf(d + 24 + rec, (void *)(uintptr_t)(d + 24));
            issue(d + 24 + rec, d + 24);
            break;
        }
        case OP_JOBC: {
            k++;
            if (!prep) {
                void (*fn)(const void *);
                memcpy(&fn, d, sizeof fn);
                fn(d + 8);
            }
            break;
        }
        }
    }
    if (prep) {
        prep_wait(k);                           /* the list is read by the preparing thread until then */
        while (__atomic_load_n(&prep_list, __ATOMIC_ACQUIRE))
            gl_host_wait(GL_HOST_RENDER, 50);
    }
}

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
        carry_out(&lists[k]);
        PROF_END(PROF_B_BUSY, t_busy);
        doing_op = -1;
        lists_done++;
        pthread_mutex_lock(&lock);
        drawing = 0;
        lists[k].n = 0, lists[k].tv = lists[k].ti = lists[k].nprep = 0;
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
    lists[filling].n = 0, lists[filling].tv = lists[filling].ti = lists[filling].nprep = 0;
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
    size_t vb = (size_t)nv * sizeof *v, ib = idx ? (size_t)ni * 2 : 0;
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
                fprintf(stderr, "[gfx] out of memory for a job (%zu bytes)\n", size);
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

static void (*job2_prep)(const void *, void *);
static void (*job2_issue)(const void *, const void *);
static size_t job2_rec;

void *hal_gfx_job2_space(void (*prep)(const void *data, void *rec), void (*issue)(const void *data, const void *rec),
                         size_t size, size_t rec_size, int nv, int ni)
{
    rec_size = (rec_size + 7) & ~(size_t)7;
    if (!use_thread() || on_render) {
        uint8_t *b = hal_gfx_job_space(NULL, rec_size + size);
        job_now = NULL;
        job2_prep = prep, job2_issue = issue, job2_rec = rec_size;
        return b + rec_size;
    }
    job_now = NULL, job2_prep = NULL;
    cmdlist *l = &lists[filling];
    uint8_t *d = put(OP_JOB2, 24 + rec_size + size);
    const uint32_t r = (uint32_t)rec_size, zero = 0;
    memcpy(d, &prep, sizeof prep);
    memcpy(d + 8, &issue, sizeof issue);
    memcpy(d + 16, &r, 4);
    memcpy(d + 20, &zero, 4);
    l->tv += (uint32_t)(nv > 0 ? nv : 0), l->ti += (uint32_t)(ni > 0 ? ni : 0), l->nprep++;
    return d + 24 + rec_size;
}

void hal_gfx_job_cpu(void (*fn)(const void *data), const void *data, size_t size)
{
    if (!use_thread() || on_render) {
        fn(data);
        return;
    }
    uint8_t *d = put(OP_JOBC, 8 + size);
    memcpy(d, &fn, sizeof fn);
    memcpy(d + 8, data, size);
    lists[filling].nprep++;
}

void *hal_gfx_job_cpu_space(void (*fn)(const void *data), size_t size)
{
    if (!use_thread() || on_render)
        return hal_gfx_job_space(fn, size);
    job_now = NULL, job2_prep = NULL;
    uint8_t *d = put(OP_JOBC, 8 + size);
    memcpy(d, &fn, sizeof fn);
    lists[filling].nprep++;
    return d + 8;
}

void hal_gfx_job_done(void)
{
    if (job_now) {
        void (*fn)(const void *) = job_now;
        job_now = NULL;
        fn(job_buf);
    } else if (job2_prep) {
        void (*prep)(const void *, void *) = job2_prep;
        job2_prep = NULL;
        prep(job_buf + job2_rec, job_buf);
        job2_issue(job_buf + job2_rec, job_buf);
    }
}

void hal_gfx_draw_prepared(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni, int mapped)
{
    if (mapped < 0) {                           /* not prepared apart: as hal_gfx_draw */
        hal_gfx_draw(s, prim, v, nv, idx, ni);
        return;
    }
    gfxgl_draw_mapped(s, prim, v, nv, idx, ni, mapped);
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
