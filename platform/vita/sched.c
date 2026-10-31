/* sched.c — sched_yield that yields. pthread-embedded's (VitaSDK's
 * libpthread) is pte_osThreadSleep(1): sceKernelDelayThread(1000), a whole
 * millisecond asleep. win32hle hands its machine lock to the game's other
 * threads in sched_yield loops and answers Sleep(0) with it, so the game's
 * thread slept 70 ms of a 131 ms frame in a race (the owner's profile,
 * 2026-10-31). Defined here, this one is linked instead of the library's. */
#include <sched.h>
#include <psp2/kernel/threadmgr.h>

int sched_yield(void)
{
    sceKernelDelayThread(0);
    return 0;
}
