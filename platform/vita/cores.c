/* cores.c — each thread on a core of its own kind. The
 * game's thread (the lifted code, sequential: it cannot be split without
 * changing the game) runs alone on user core 0; every thread made by
 * pthread_create — the game's CreateThread and winmm's timers through
 * win32hle, vitaGL's own — on user core 2. Core 1 is the render thread's
 * (platform/gl/gfx_thread.c: every vitaGL call); core 3 is the system's. Linked with
 * -Wl,--wrap=pthread_create (Makefile): this file's __wrap_pthread_create
 * is called instead, and __real_pthread_create is the library's. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>
#include "vita.h"
#include "hal.h"

#define CORE_GAME SCE_KERNEL_CPU_MASK_USER_0
#define CORE_OTHERS SCE_KERNEL_CPU_MASK_USER_2
#define CORE_RENDER SCE_KERNEL_CPU_MASK_USER_1

int __real_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*start)(void *), void *arg);

struct start {
    void *(*start)(void *);
    void *arg;
};

/* the VFP's mode as x86's SSE and x87 compute (IEEE): FPSCR's flush-to-zero (FZ, bit 24) and
 * default-NaN (DN, bit 25) cleared, so a denormal stays one and a NaN keeps its payload as on the PC;
 * IEEE costs ~1.5 % a frame on the console (run59 against run60), hence RunFast in fast builds. NEON keeps its own flush whatever this
 * says (d3d.c, cull.c: guarded). FPSCR is per thread: each thread sets its own. Returns the old one. */
static int ieee_on(void)
{
    /* options.txt `ieee_fp`: 1 IEEE (FZ, DN cleared, as x86), 0 the FPSCR left as the system sets it
     * (RunFast: denormals flushed, the default NaN). The default: IEEE in exact builds, RunFast in
     * fast-inaccuracy ones (owner, 2026-11-15: run60 against run59, champ10_1, −1.5 % a frame) */
#ifdef SR2_FAST_INACCURACY
    enum { IEEE_DEF = 0 };
#else
    enum { IEEE_DEF = 1 };
#endif
    static int on = -1;
    if (on < 0)
        on = hal_option("ieee_fp", IEEE_DEF) != 0;
    return on;
}

static unsigned ieee_fpscr(void)
{
    const int on = ieee_on();
    unsigned v;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(v));
    const unsigned w = on ? v & ~(3u << 24) : v;
    if (w != v)
        __asm__ volatile("vmsr fpscr, %0" : : "r"(w));
    return v;
}

static void *pinned(void *p)
{
    ieee_fpscr();
    struct start s = *(struct start *)p;
    free(p);
    int r = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), CORE_OTHERS);
    if (r < 0)
        fprintf(stderr, "[cores] thread 0x%x: affinity failed 0x%x\n", (unsigned)sceKernelGetThreadId(), (unsigned)r);
    return s.start(s.arg);
}

int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*start)(void *), void *arg)
{
    static int made;
    struct start *s = malloc(sizeof *s);
    if (!s)
        return __real_pthread_create(t, attr, start, arg);
    s->start = start, s->arg = arg;
    int r = __real_pthread_create(t, attr, pinned, s);
    if (r)
        free(s);
    else
        fprintf(stderr, "[cores] thread %d made, on core 2\n", ++made);
    return r;
}

/* the calling thread (gfx_thread.c's render thread, which does every
 * vitaGL call) onto core 1, kept for it */
void sr2_cores_pin_render(void)
{
    const unsigned f = ieee_fpscr();
    int r = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), CORE_RENDER);
    fprintf(stderr, "[cores] render thread on core 1%s (fpscr 0x%08x%s)\n", r < 0 ? " FAILED" : "", f, ieee_on() ? ", FZ DN cleared" : ", left (RunFast)");
}

/* the calling thread (main: the game's) onto core 0 */
void sr2_cores_pin_game(void)
{
    const unsigned f = ieee_fpscr();
    int r = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), CORE_GAME);
    fprintf(stderr, "[cores] game thread on core 0%s; the render thread on core 1, the others on core 2 (fpscr 0x%08x%s)\n",
            r < 0 ? " FAILED" : "", f, ieee_on() ? ", FZ DN cleared" : ", left (RunFast)");
}
