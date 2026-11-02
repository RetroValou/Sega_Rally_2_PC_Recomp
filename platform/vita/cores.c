/* cores.c — each thread on a core of its own kind (owner, 2026-11-01). The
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

#define CORE_GAME SCE_KERNEL_CPU_MASK_USER_0
#define CORE_OTHERS SCE_KERNEL_CPU_MASK_USER_2
#define CORE_RENDER SCE_KERNEL_CPU_MASK_USER_1

int __real_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*start)(void *), void *arg);

struct start {
    void *(*start)(void *);
    void *arg;
};

static void *pinned(void *p)
{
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
    int r = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), CORE_RENDER);
    fprintf(stderr, "[cores] render thread on core 1%s\n", r < 0 ? " FAILED" : "");
}

/* the calling thread (main: the game's) onto core 0 */
void sr2_cores_pin_game(void)
{
    int r = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), CORE_GAME);
    fprintf(stderr, "[cores] game thread on core 0%s; the render thread on core 1, the others on core 2\n",
            r < 0 ? " FAILED" : "");
}
