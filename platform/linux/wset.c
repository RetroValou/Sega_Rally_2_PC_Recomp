/* wset.c — the write set of a stretch of guest calls, measured (Linux, WSET=1 builds only; a
 * study tool, never in a shipped build). Between sr2_wset_begin and sr2_wset_end the guest's
 * committed writable memory is read-only: the first write to a page faults, the page is copied
 * and made writable again. At the end every copied page is compared with what it holds now: the
 * bytes that changed (a write of the same value changes nothing, so it does not count: what a
 * skip of those calls would leave different), less the dead stack below the calls' esp, are
 * counted by word into class `cls` (0..WSET_CLASSES-1). sr2_wset_report prints, per class, the
 * written words merged into ranges with their counts. A thread other than the game's that writes
 * the guest during a measure is counted too (named in the report: the faults off the game's
 * thread). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <signal.h>
#include <ucontext.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <pthread.h>

#define WSET_CLASSES 4
#define PAGE 4096u

static uintptr_t mbase;                         /* the host address of guest 0 */
static struct { uintptr_t lo, hi; } rng[512];   /* the guest's committed writable ranges (host) */
static int nrng, active;
static pthread_t game;
static unsigned long foreign;
static struct { uintptr_t page; uint8_t *copy; uintptr_t rip; } pg[4096];
static int npg;
static uint8_t *pool;                           /* the pages' copies */

/* the counts: an open table of written words (guest address) by class */
#define WT (1u << 20)
static uint32_t *w_addr, *w_cnt[WSET_CLASSES];
static uintptr_t *w_rip;
static unsigned long calls[WSET_CLASSES];

static void on_segv(int sig, siginfo_t *si, void *uc)
{
    (void)sig;
    const uintptr_t a = (uintptr_t)si->si_addr & ~(uintptr_t)(PAGE - 1);
    if (active)
        for (int i = 0; i < nrng; i++)
            if (a >= rng[i].lo && a < rng[i].hi) {
                if (npg < (int)(sizeof pg / sizeof pg[0])) {
                    pg[npg].page = a, pg[npg].copy = pool + (size_t)npg * PAGE;
                    pg[npg].rip = (uintptr_t)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RIP];
                    memcpy(pg[npg].copy, (const void *)a, PAGE);
                    npg++;
                }
                if (!pthread_equal(pthread_self(), game))
                    foreign++;
                mprotect((void *)a, PAGE, PROT_READ | PROT_WRITE);
                return;
            }
    signal(SIGSEGV, SIG_DFL);                   /* not ours: the default (a crash, as without us) */
}

/* the guest's committed read-write mappings, from /proc/self/maps (once per call of this) */
static void ranges(void)
{
    FILE *f = fopen("/proc/self/maps", "r");
    char line[512];
    nrng = 0;
    while (f && fgets(line, sizeof line, f) && nrng < (int)(sizeof rng / sizeof rng[0])) {
        unsigned long lo, hi;
        char perm[8];
        if (sscanf(line, "%lx-%lx %7s", &lo, &hi, perm) != 3 || perm[0] != 'r' || perm[1] != 'w')
            continue;
        if (lo < mbase || hi > mbase + 0x100000000ull)
            continue;                           /* outside the guest's 4 GB */
        rng[nrng].lo = lo, rng[nrng].hi = hi, nrng++;
    }
    if (f)
        fclose(f);
}

void sr2_wset_init(uintptr_t guest0)
{
    if (pool)
        return;
    mbase = guest0, game = pthread_self();
    pool = (uint8_t *)malloc((size_t)PAGE * (sizeof pg / sizeof pg[0]));
    w_addr = (uint32_t *)calloc(WT, 4);
    w_rip = (uintptr_t *)calloc(WT, sizeof *w_rip);
    for (int c = 0; c < WSET_CLASSES; c++)
        w_cnt[c] = (uint32_t *)calloc(WT, 4);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv, sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &sa, NULL);
    fprintf(stderr, "[wset] write sets measured (WSET=1 build)\n");
}

void sr2_wset_begin(int remap)
{
    if (remap || !nrng)
        ranges();
    npg = 0, active = 1;
    for (int i = 0; i < nrng; i++)
        mprotect((void *)rng[i].lo, rng[i].hi - rng[i].lo, PROT_READ);
}

static void count(uint32_t ga, int cls, uintptr_t rip)
{
    uint32_t h = (ga >> 2) * 2654435761u >> 12 & (WT - 1);
    for (unsigned k = 0; k < WT; k++, h = (h + 1) & (WT - 1))
        if (!w_addr[h] || w_addr[h] == ga) {
            w_addr[h] = ga;
            if (!w_rip[h])
                w_rip[h] = rip;
            w_cnt[cls][h]++;
            return;
        }
}

/* the end of a measure: esp_lo the calls' esp (the stack below it dead after them) */
void sr2_wset_end(int cls, uint32_t esp_lo)
{
    for (int i = 0; i < nrng; i++)
        mprotect((void *)rng[i].lo, rng[i].hi - rng[i].lo, PROT_READ | PROT_WRITE);
    active = 0;
    calls[cls]++;
    for (int p = 0; p < npg; p++)
        for (uint32_t o = 0; o < PAGE; o += 4) {
            const uint32_t ga = (uint32_t)(pg[p].page + o - mbase);
            if (ga < esp_lo && ga >= esp_lo - 0x10000u)
                continue;                       /* the dead frames below the calls */
            if (memcmp(pg[p].copy + o, (const void *)(pg[p].page + o), 4))
                count(ga, cls, pg[p].rip);
        }
}

void sr2_wset_report(const char *const names[WSET_CLASSES])
{
    for (int c = 0; c < WSET_CLASSES; c++) {
        if (!calls[c])
            continue;
        /* the written words sorted by address, merged into ranges */
        uint32_t n = 0;
        static uint32_t a[WT];
        for (uint32_t h = 0; h < WT; h++)
            if (w_addr[h] && w_cnt[c][h])
                a[n++] = h;
        int cmp(const void *x, const void *y)
        {
            const uint32_t u = w_addr[*(const uint32_t *)x], v = w_addr[*(const uint32_t *)y];
            return u < v ? -1 : u > v;
        }
        qsort(a, n, 4, cmp);
        fprintf(stderr, "[wset] class %d (%s): %lu measures, %u words written; %lu faults off the game's thread\n", c,
                names[c], calls[c], n, foreign);
        for (uint32_t i = 0; i < n;) {
            uint32_t j = i + 1, lo = w_addr[a[i]], hi = lo + 4, mx = w_cnt[c][a[i]];
            while (j < n && w_addr[a[j]] <= hi + 12) {
                hi = w_addr[a[j]] + 4;
                if (w_cnt[c][a[j]] > mx)
                    mx = w_cnt[c][a[j]];
                j++;
            }
            Dl_info di;
            const uintptr_t off = dladdr((void *)w_rip[a[i]], &di) ? w_rip[a[i]] - (uintptr_t)di.dli_fbase : 0;
            fprintf(stderr, "[wset]   %08x-%08x (%u bytes) written in up to %u measures; its page first at %s+0x%lx\n", lo, hi,
                    hi - lo, mx, off ? di.dli_fname : "?", (unsigned long)off);
            i = j;
        }
    }
}

/* d3d.c's count of the draws in a measure, and of those frozen and unchanged (fz_mode 2), unlit */
uint32_t sr2_wset_draws, sr2_wset_frozen;
long sr2_wset_call46;
