/* prof_wrap.c — the probe's view of the game's thread asleep or waiting
 * (PROF=1 only: the Makefile links with --wrap for these three; the Switch's
 * copy of platform/vita/measure/prof_wrap.c). On the Vita sched_yield sleeps
 * (pthread-embedded: pte_osThreadSleep), and
 * win32hle hands its machine lock over in sched_yield loops and waits in
 * usleep: time the profile's "guest" bucket would otherwise hide. Only the
 * game's thread is counted (sr2_prof_main_thread). */
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include "prof.h"

int __real_sched_yield(void);
int __real_usleep(useconds_t us);
int __real_pthread_mutex_lock(pthread_mutex_t *m);

int __wrap_sched_yield(void)
{
    if (!sr2_prof_main_thread())
        return __real_sched_yield();
    uint64_t t = sr2_prof_now();
    int r = __real_sched_yield();
    sr2_prof_add(PROF_B_SLEEP, t);
    return r;
}

int __wrap_usleep(useconds_t us)
{
    if (!sr2_prof_main_thread())
        return __real_usleep(us);
    uint64_t t = sr2_prof_now();
    int r = __real_usleep(us);
    sr2_prof_add(PROF_B_SLEEP, t);
    return r;
}

int __wrap_pthread_mutex_lock(pthread_mutex_t *m)
{
    if (!sr2_prof_main_thread())
        return __real_pthread_mutex_lock(m);
    uint64_t t = sr2_prof_now();
    int r = __real_pthread_mutex_lock(m);
    sr2_prof_add(PROF_B_LOCK, t);
    return r;
}
