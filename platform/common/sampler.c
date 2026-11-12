/* sampler.c — which guest function runs, sampled (study/vita-optimisation.md
 * A1). A thread of its own reads g_cur_func, which every lifted function sets
 * on entry and a call restores on return (pcrecomp's RECOMP_ENTER,
 * RECOMP_CALL): the innermost lifted function running, whichever guest thread
 * holds the machine. About a thousand samples a second, counted per
 * function; every few seconds the hottest are written to stderr ("[sample]")
 * and the counts start again. The game's thread pays nothing: it already
 * stores g_cur_func. On the PS Vita the thread lands on core 2 (cores.c).
 *
 * On in the profiling build (SR2_PROF: the Vita's --diagnostics), or with
 * SR2_SAMPLE=1 in the environment; SR2_SAMPLE_SECONDS sets the report's
 * period (default 5). A DLL's address is its preferred one: the report names
 * the loaded modules whose lift has a function there (modules.c).
 *
 * Two biases, so read it with care: g_cur_func is one for every guest
 * thread, so a game thread waiting in host code (a shim, a wait) is counted
 * as whichever guest function was entered last, maybe another thread's; and
 * the time the game waits for the render thread (gfx_thread.c) is counted
 * apart, as "waiting for the render thread", since on a PC whose GL is
 * llvmpipe (a test run) that wait is the GPU's work done on the CPU. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "recomp_types.h"                  /* g_cur_func */
#include "work.h"                          /* the bench's per-frame counters: the phases (SR2_WORK) */
extern volatile int sr2_waiting_render;    /* platform/gl/gfx_thread.c */
void sr2_gfx_stall_check(void);            /* gfx_thread.c */
#define WAIT_RENDER 0xfffffff0u           /* a pseudo address for those samples */
void sr2_modules_of(uint32_t va, char *out, size_t n);   /* modules.c */

#define SLOTS 16384                     /* a power of two; distinct functions per report */
#define TOP 30
static struct { uint32_t va, n; } tab[SLOTS];
static uint32_t total, overflow;

static void count(uint32_t va)
{
    uint32_t h = (va * 2654435761u) & (SLOTS - 1);
    for (int probe = 0; probe < 64; probe++, h = (h + 1) & (SLOTS - 1)) {
        if (tab[h].va == va && tab[h].n) {
            tab[h].n++;
            return;
        }
        if (!tab[h].n) {
            tab[h].va = va, tab[h].n = 1;
            return;
        }
    }
    overflow++;
}

static int by_count(const void *a, const void *b)
{
    uint32_t x = ((const uint32_t *)a)[1], y = ((const uint32_t *)b)[1];
    return x < y ? 1 : x > y ? -1 : 0;
}

static void report(unsigned period)
{
    static uint32_t list[SLOTS][2];
    int n = 0;
    for (int i = 0; i < SLOTS; i++)
        if (tab[i].n)
            list[n][0] = tab[i].va, list[n][1] = tab[i].n, n++;
    qsort(list, (size_t)n, sizeof list[0], by_count);
    fprintf(stderr, "[sample] %u samples in %u s, %d functions%s; the hottest:\n", total, period, n,
            overflow ? " (some not counted: the table was full)" : "");
    uint32_t shown = 0;
    for (int i = 0; i < n && i < TOP; i++) {
        char mods[160];
        if (list[i][0] == WAIT_RENDER)
            snprintf(mods, sizeof mods, "(the game waiting for the render thread)");
        else if (list[i][0])
            sr2_modules_of(list[i][0], mods, sizeof mods);
        else
            snprintf(mods, sizeof mods, "(no lifted function: host code)");
        shown += list[i][1];
        fprintf(stderr, "[sample] %5.1f%%  0x%08x  %s\n", 100.0 * list[i][1] / (total ? total : 1), list[i][0], mods);
    }
    fprintf(stderr, "[sample] the %d shown: %.1f%% of the samples\n", n < TOP ? n : TOP, 100.0 * shown / (total ? total : 1));
    /* by module (a function several modules could hold counts for the first) */
    struct { char name[32]; uint32_t n; } by[40];
    int nb = 0;
    for (int i = 0; i < n; i++) {
        char mods[160], *bar;
        if (list[i][0] == WAIT_RENDER)
            snprintf(mods, sizeof mods, "(waiting for the render thread)");
        else if (list[i][0])
            sr2_modules_of(list[i][0], mods, sizeof mods);
        else
            snprintf(mods, sizeof mods, "(host code)");
        if ((bar = strchr(mods, '|')))
            *bar = 0;
        int k = 0;
        while (k < nb && strcmp(by[k].name, mods))
            k++;
        if (k == nb && nb < 40)
            snprintf(by[nb].name, sizeof by[nb].name, "%.31s", mods), by[nb++].n = 0;
        if (k < nb)
            by[k].n += list[i][1];
    }
    fprintf(stderr, "[sample] by module:");
    for (int k = 0; k < nb; k++)
        fprintf(stderr, " %s %.1f%%", by[k].name, 100.0 * by[k].n / (total ? total : 1));
    fprintf(stderr, "\n");
    memset(tab, 0, sizeof tab);
    total = overflow = 0;
}

static void *run(void *arg)
{
    unsigned period = (unsigned)(uintptr_t)arg;
    struct timespec t0, now;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
#ifdef SR2_WORK
        usleep(250);                    /* the phases want more samples: ~60 a frame */
        {                               /* the game thread's phase into this frame's bench line */
            const unsigned ph = sr2_waiting_render ? WK_PH_WAIT - WK_PH_GAME : sr2_phase;
            if (ph < WK_PH_COUNT)
                __atomic_fetch_add(&sr2_work[WK_PH_GAME + ph], 1u, __ATOMIC_RELAXED);
        }
#else
        usleep(1000);
#endif
        sr2_gfx_stall_check();
        count(sr2_waiting_render ? WAIT_RENDER : *(volatile uint32_t *)&g_cur_func);
        total++;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((unsigned)(now.tv_sec - t0.tv_sec) >= period) {
            report(period);
            t0 = now;
        }
    }
    return NULL;
}

void sr2_sampler_start(void)
{
#ifdef SR2_HOTPROBE
    void sr2hp_start(void);             /* hotprobe.c: the shadow stacks say more than g_cur_func */
    sr2hp_start();
    return;
#endif
    const char *on = getenv("SR2_SAMPLE"), *sec = getenv("SR2_SAMPLE_SECONDS");
#ifdef SR2_PROF
    int want = !on || *on != '0';
#else
    int want = on && *on == '1';
#endif
    if (!want)
        return;
    unsigned period = sec && atoi(sec) > 0 ? (unsigned)atoi(sec) : 5;
    pthread_t t;
    if (pthread_create(&t, NULL, run, (void *)(uintptr_t)period) == 0)
        fprintf(stderr, "[sample] the guest functions sampled every millisecond, reported every %u s\n", period);
}
