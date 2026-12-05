/* aux_worker.c — hal_aux_post (src/hal/hal.h): one thread for the work the
 * game's thread hands off and never waits for (rules.md « Game HLE off core
 * 0 »). Made by pthread_create, so on the PS Vita it runs on core 2 with the
 * other threads (platform/vita/system/cores.c). Its wake-up is the platform's
 * semaphore (aux_host_wait / aux_host_wake: a kernel semaphore on the Vita,
 * sem_t on Linux, both counting), never a condition variable (HANDOFF.md « What
 * not to re-propose »). A ring of AUX_JOBS jobs, carried out in the order they
 * were posted (2026-11-30: vis_defer's verdicts and the weather's update share
 * the worker; with one job at a time each refused the other's frame): posting
 * to a full ring is refused. One poster (the game's thread), one worker. */
#include <pthread.h>
#include <stdio.h>
#include "hal.h"
#include "prof.h"

void aux_host_wait(void);   /* the platform's (hal_vita.c, hal_sdl3.c) */
void aux_host_wake(void);

#define AUX_JOBS 8u         /* a power of two */
static struct {
    void (*fn)(void *);
    void *arg;
} ring[AUX_JOBS];
static unsigned head;       /* written by the poster: the jobs posted */
static unsigned tail;       /* written by the worker: the jobs finished */
static int started;         /* 0 not yet, 1 running, -1 could not be made */

static void *aux_main(void *unused)
{
    (void)unused;
    PROF_CORE2();
    for (;;) {
        aux_host_wait();                        /* one signal a job; a job already run makes it a spurious one */
        unsigned t = __atomic_load_n(&tail, __ATOMIC_RELAXED);
        while (t != __atomic_load_n(&head, __ATOMIC_ACQUIRE)) {
            void (*fn)(void *) = ring[t % AUX_JOBS].fn;
            void *arg = ring[t % AUX_JOBS].arg;
            PROF_BEGIN(t_aux);
            fn(arg);
            PROF_END(PROF_B_AUX, t_aux);
            __atomic_store_n(&tail, ++t, __ATOMIC_RELEASE);
        }
    }
    return NULL;
}

int hal_aux_post(void (*fn)(void *arg), void *arg)
{
    if (!started) {
        pthread_t t;
        started = pthread_create(&t, NULL, aux_main, NULL) == 0 ? 1 : -1;
        if (started > 0)
            pthread_detach(t);
        fprintf(stderr, "[aux] the auxiliary worker %s\n", started > 0 ? "made" : "could not be made");
    }
    const unsigned h = head;
    if (started < 0 || h - __atomic_load_n(&tail, __ATOMIC_ACQUIRE) >= AUX_JOBS)
        return -1;
    ring[h % AUX_JOBS].fn = fn, ring[h % AUX_JOBS].arg = arg;
    __atomic_store_n(&head, h + 1, __ATOMIC_RELEASE);
    aux_host_wake();
    return 0;
}
