/* cores.c — each thread on a core of its own kind, as on the PS Vita
 * (platform/vita/system/cores.c). An application has cores 0 to 2 (core 3 is
 * the system's). The game's thread (the lifted code, sequential) runs alone
 * on core 0; the render thread (platform/gl/gfx_thread.c: every GL call) on
 * core 1; every other thread made by pthread_create — the game's CreateThread
 * and winmm's timers through win32hle, the auxiliary worker, the sound — on
 * core 2. libnx makes a pthread on the process's default core (core 0, beside
 * the game) unless told: linked with -Wl,--wrap=pthread_create (Makefile),
 * this file's __wrap_pthread_create is called instead and moves the new
 * thread to core 2 before it runs its function.
 *
 * Floating point: AArch64's FPCR starts at 0 here (no flush to zero, no
 * default NaN: IEEE, as x86's SSE and x87); it is said at start and left. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <switch.h>
#include "nx_host.h"

int __real_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*start)(void *), void *arg);

struct start {
    void *(*start)(void *);
    void *arg;
};

static int pin(int core)
{
    return R_SUCCEEDED(svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core));
}

static unsigned long fpcr(void)
{
    unsigned long v;
    __asm__ volatile("mrs %0, fpcr" : "=r"(v));
    return v;
}

void sr2_cores_pin_others(void)
{
    if (!pin(2))
        fprintf(stderr, "[cores] a thread could not be moved to core 2\n");
}

static void *pinned(void *p)
{
    struct start s = *(struct start *)p;
    free(p);
    sr2_cores_pin_others();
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

/* the calling thread (gfx_thread.c's render thread) onto core 1 */
void sr2_cores_pin_render(void)
{
    const int ok = pin(1);
    fprintf(stderr, "[cores] render thread on core 1%s (fpcr 0x%lx)\n", ok ? "" : " FAILED", fpcr());
}

/* the calling thread (main.c's game thread) onto core 0 */
void sr2_cores_pin_game(void)
{
    const int ok = pin(0);
    fprintf(stderr, "[cores] game thread on core 0%s; the render thread on core 1, the others on core 2 (fpcr 0x%lx)\n",
            ok ? "" : " FAILED", fpcr());
}
