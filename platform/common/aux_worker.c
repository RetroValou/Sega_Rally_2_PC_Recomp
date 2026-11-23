/* aux_worker.c — hal_aux_post (src/hal/hal.h): one thread for the work the
 * game's thread hands off and never waits for (rules.md « Game HLE off core
 * 0 »). Made by pthread_create, so on the PS Vita it runs on core 2 with the
 * other threads (platform/vita/system/cores.c). Its wake-up is the platform's
 * semaphore (aux_host_wait / aux_host_wake: a kernel semaphore on the Vita,
 * sem_t on Linux), never a condition variable (HANDOFF.md « What not to
 * re-propose »). One job at a time: posting while it runs is refused. */
#include <pthread.h>
#include <stdio.h>
#include "hal.h"
#include "prof.h"

void aux_host_wait(void);   /* the platform's (hal_vita.c, hal_sdl3.c) */
void aux_host_wake(void);

static void (*job_fn)(void *);
static void *job_arg;
static int busy;            /* set by the poster, cleared by the worker after fn */
static int started;         /* 0 not yet, 1 running, -1 could not be made */

static void *aux_main(void *unused)
{
    (void)unused;
    PROF_CORE2();
    for (;;) {
        aux_host_wait();
        void (*fn)(void *) = __atomic_load_n(&job_fn, __ATOMIC_ACQUIRE);
        if (!fn)
            continue;                           /* a spurious wake-up */
        void *arg = job_arg;
        __atomic_store_n(&job_fn, NULL, __ATOMIC_RELAXED);
        PROF_BEGIN(t_aux);
        fn(arg);
        PROF_END(PROF_B_AUX, t_aux);
        __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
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
    if (started < 0 || __atomic_load_n(&busy, __ATOMIC_ACQUIRE))
        return -1;
    busy = 1;
    job_arg = arg;
    __atomic_store_n(&job_fn, fn, __ATOMIC_RELEASE);
    aux_host_wake();
    return 0;
}
