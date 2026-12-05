/* sr2hook_capture.c — "capture <name> <addr> <N>" (trace format v8): the
 * first N entries of a guest function are captured for the level-2 test
 * (docs/testing/recomp-tests.md: the original under Unicorn against the
 * lifted function, from the same memory and registers; tests/emu/).
 *
 * At each captured entry (the counter's breakpoint, so the registers are
 * those of the function's first instruction and [esp] its return address):
 *   <outdir>/capture/<name>_<k>.ctx   the CONTEXT, the thread's TEB address,
 *                                     the step;
 *   <outdir>/capture/<name>_<k>.map   the pages that changed since the
 *                                     previous capture: address, hash,
 *                                     protection (hash 0: no longer mapped);
 *   <outdir>/capture/order.txt        "<name> <k>" per capture, in order:
 *                                     a capture's whole map is the deltas
 *                                     before it applied in that order;
 *   <outdir>/capture/<name>_<k>.mods  the loaded modules: base, size, name;
 *   <outdir>/capture/pages.pack       the pages' bytes, each content once,
 *   <outdir>/capture/pages.idx        and where: hash, offset.
 * Every committed, readable page of the process is taken; a page whose
 * content was already stored costs one line of the map. The hook's int3
 * sites are written with the bytes they displace, so the code is the
 * game's. Nothing here uses the C heap (the game's heap layout is state:
 * docs/issues.md): VirtualAlloc, CreateFile, WriteFile. Captures are game
 * data: they stay in traces/ (rules.md #9). */
#include "sr2hook.h"
#include <stdarg.h>

#define PAGE 4096u
#define TABLE (1u << 21)                /* stored hashes: open addressing */
#define NPAGES 0x80000u                 /* pages below 0x80000000 */

static uint64_t *table;                 /* hash of every stored page, 0 = empty */

/* DLL functions of the list (T.dllcaps): one-shot sites armed where their
 * module is loaded, at every load until captured (a screen DLL comes and
 * goes); forgotten, not restored, when the module is freed */
typedef struct {
    uint32_t at;                        /* 0: not armed */
    uint8_t byte;
    uint8_t done;                       /* captured: never armed again */
} dllsite;
static dllsite dsites[SR2T_MAX_DLLCAP];
static volatile LONG dlock;

/* the loaded modules, kept from the load and unload notifications: a
 * capture lists them from here, not with CreateToolhelp32Snapshot, which
 * takes the loader lock (a capture on another thread waited for it while
 * the thread holding it waited for the capture lock: the game hung) */
#define MAXMODS 128
static struct { uint32_t base, size; char name[64]; } mods_now[MAXMODS];
static int nmods_now;

static uint32_t image_size(HMODULE h)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)h;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)((const uint8_t *)h + dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage;
}
static uint64_t *last;                  /* the previous capture's hash of each page, 0 = not mapped */
static HANDLE order;
static HANDLE pack, idx;
static uint64_t pack_off;
static uint8_t *page_buf;

static uint64_t page_hash(const uint8_t *p)
{
    const uint64_t *w = (const uint64_t *)p;
    uint64_t h = 0x9e3779b97f4a7c15ull;
    unsigned i;
    for (i = 0; i < PAGE / 8; i++) {
        h ^= w[i];
        h *= 0x100000001b3ull;
        h ^= h >> 29;
    }
    return h ? h : 1;
}

static int stored(uint64_t h)           /* marks it stored, says whether it was */
{
    uint32_t i = (uint32_t)(h >> 11) & (TABLE - 1);
    while (table[i]) {
        if (table[i] == h)
            return 1;
        i = (i + 1) & (TABLE - 1);
    }
    table[i] = h;
    return 0;
}

static HANDLE open_out(const char *file, DWORD disposition)
{
    char path[MAX_PATH + 64];
    snprintf(path, sizeof path, "%s\\capture\\%s", outdir, file);
    return CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, disposition, FILE_ATTRIBUTE_NORMAL, NULL);
}

static void put(HANDLE h, const void *data, DWORD n)
{
    DWORD w;
    WriteFile(h, data, n, &w, NULL);
}

static void putf(HANDLE h, const char *fmt, ...)
{
    char line[320];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n > 0)
        put(h, line, (DWORD)(n < (int)sizeof line ? n : (int)sizeof line - 1));
}

static int init(void)
{
    char dir[MAX_PATH + 16];
    if (table)
        return 1;
    snprintf(dir, sizeof dir, "%s\\capture", outdir);
    CreateDirectoryA(dir, NULL);
    table = VirtualAlloc(NULL, TABLE * sizeof *table, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    last = VirtualAlloc(NULL, NPAGES * sizeof *last, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    order = open_out("order.txt", CREATE_ALWAYS);
    page_buf = VirtualAlloc(NULL, PAGE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    pack = open_out("pages.pack", CREATE_ALWAYS);
    idx = open_out("pages.idx", CREATE_ALWAYS);
    if (!table || !last || !page_buf || pack == INVALID_HANDLE_VALUE || idx == INVALID_HANDLE_VALUE ||
        order == INVALID_HANDLE_VALUE) {
        table = NULL;
        sr2t_event(&T, "ERROR capture: cannot set up %s", dir);
        return 0;
    }
    return 1;
}

/* the page's bytes as the game has them: the hook's breakpoints undone
 * (its int3 sites, and the one-shot cover/capture sites still armed).
 * 0 if the page is gone: the game's other threads run during a capture and
 * may free a region between VirtualQuery and the copy (a memcpy faulted
 * there, champ10_1 step 1613, 2026-10-26); ReadProcessMemory fails instead */
static int page_copy(uint32_t base)
{
    int i, lo = 0, hi = T.ncovers;
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), (const void *)(uintptr_t)base, page_buf, PAGE, &got) || got != PAGE)
        return 0;
    for (i = 0; i < nsites; i++) {
        uint32_t at = (uint32_t)(uintptr_t)sites[i].at;
        if (sites[i].armed && at - base < PAGE && page_buf[at - base] == 0xcc)
            page_buf[at - base] = sites[i].byte;
    }
    while (lo < hi) {                   /* T.covers is sorted: the first one in the page */
        int mid = (lo + hi) / 2;
        if (T.covers[mid] < base)
            lo = mid + 1;
        else
            hi = mid;
    }
    for (i = lo; i < T.ncovers && T.covers[i] - base < PAGE; i++)
        if (page_buf[T.covers[i] - base] == 0xcc)
            page_buf[T.covers[i] - base] = cover_byte[i];
    for (i = 0; i < T.ndllcaps; i++)
        if (dsites[i].at && dsites[i].at - base < PAGE && page_buf[dsites[i].at - base] == 0xcc)
            page_buf[dsites[i].at - base] = dsites[i].byte;
    return 1;
}

/* the module's preferred base, from its file (the header in memory may
 * hold the base it was loaded at) */
static uint32_t preferred_base(HMODULE h)
{
    char path[MAX_PATH];
    uint8_t head[1024];
    DWORD got = 0;
    HANDLE f;
    uint32_t pe;
    if (!GetModuleFileNameA(h, path, sizeof path))
        return 0;
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    ReadFile(f, head, sizeof head, &got, NULL);
    CloseHandle(f);
    if (got < 0x40 || (pe = *(uint32_t *)(head + 0x3c)) + 0x38 > got)
        return 0;
    return *(uint32_t *)(head + pe + 0x34);     /* OptionalHeader.ImageBase */
}

void capture_module_loaded(const char *name, HMODULE h)
{
    const char *file = strrchr(name, '\\');
    uint32_t pref = 0, base = (uint32_t)(uintptr_t)h;
    int i, armed = 0;
    file = file ? file + 1 : name;
    for (i = 0; i < nmods_now && mods_now[i].base != base; i++)
        ;
    if (i == nmods_now && nmods_now < MAXMODS)
        nmods_now++;
    if (i < MAXMODS) {
        mods_now[i].base = base;
        mods_now[i].size = image_size(h);
        lstrcpynA(mods_now[i].name, file, sizeof mods_now[i].name);
    }
    for (i = 0; i < T.ndllcaps; i++) {
        if (dsites[i].done || lstrcmpiA(T.dllcaps[i].module, file))
            continue;
        if (!pref && !(pref = preferred_base(h)))
            return;
        if (dsites[i].at == T.dllcaps[i].pref - pref + base)
            continue;                   /* told twice about one load (the module list, then the
                                           notification): its byte is already our int3 */
        dsites[i].at = T.dllcaps[i].pref - pref + base;
        dsites[i].byte = *(volatile uint8_t *)(uintptr_t)dsites[i].at;
        poke((volatile uint8_t *)(uintptr_t)dsites[i].at, 0xcc);
        armed++;
    }
    if (armed)
        sr2t_event(&T, "capture module %s at %p: %d sites armed", file, (void *)h, armed);
}

void capture_module_unloaded(HMODULE h, uint32_t size)
{
    uint32_t base = (uint32_t)(uintptr_t)h;
    int i;
    for (i = 0; i < T.ndllcaps; i++)
        if (dsites[i].at && dsites[i].at - base < size)
            dsites[i].at = 0;
    for (i = 0; i < nmods_now; i++)
        if (mods_now[i].base == base)
            mods_now[i] = mods_now[--nmods_now];
}

int capture_dll_hit(uint32_t addr, CONTEXT *ctx)
{
    int i, found = 0;
    for (i = 0; i < T.ndllcaps && !found; i++)
        if (dsites[i].at == addr) {
            char name[SR2T_NAME + 16];
            int mine = 0;
            /* the site is claimed under the lock, captured after it: game code may run
             * on this thread during a capture (an APC) and reach another site */
            while (InterlockedCompareExchange(&dlock, 1, 0))
                ;
            if (dsites[i].at == addr && *(volatile uint8_t *)(uintptr_t)addr == 0xcc) {
                poke((volatile uint8_t *)(uintptr_t)addr, dsites[i].byte);
                dsites[i].at = 0;
                dsites[i].done = 1;
                mine = 1;
            }
            InterlockedExchange(&dlock, 0);
            if (mine) {
                snprintf(name, sizeof name, "%s_%08x", T.dllcaps[i].module, T.dllcaps[i].pref);
                capture_at(name, 0, ctx);
            }
            found = 1;
        }
    return found;
}

static volatile LONG capture_owner;     /* one capture at a time (the thread id, 0 when free): they
                                           share the page buffer and the previous map, and DLL
                                           functions run on other threads too */

static void capture_locked(const char *name, uint32_t k, CONTEXT *ctx);

void capture_at(const char *name, uint32_t k, CONTEXT *ctx)
{
    LONG tid = (LONG)GetCurrentThreadId();
    if (capture_owner == tid) {         /* game code run by this thread during its own capture
                                           (an APC): waiting would never end (champ10_1, 2026-10-26) */
        sr2t_event(&T, "capture %s %u skipped: nested in a capture on its thread", name, k);
        return;
    }
    while (InterlockedCompareExchange(&capture_owner, tid, 0))
        Sleep(0);
    capture_locked(name, k, ctx);
    InterlockedExchange(&capture_owner, 0);
}

static void capture_locked(const char *name, uint32_t k, CONTEXT *ctx)
{
    char file[SR2T_NAME + 16];
    uint32_t addr = 0x10000, pages = 0, fresh = 0, delta = 0, teb, p;
    MEMORY_BASIC_INFORMATION mi;
    HANDLE map, ctxf, mods;

    if (!init())
        return;
    __asm__ volatile("movl %%fs:0x18, %0" : "=r"(teb));
    snprintf(file, sizeof file, "%s_%u.ctx", name, k);
    ctxf = open_out(file, CREATE_ALWAYS);
    put(ctxf, ctx, sizeof *ctx);
    put(ctxf, &teb, 4);
    put(ctxf, &T.frame, 4);
    CloseHandle(ctxf);

    snprintf(file, sizeof file, "%s_%u.map", name, k);
    map = open_out(file, CREATE_ALWAYS);
    /* `seen`: one bit per page mapped now (VirtualAlloc'd once), to find the
     * pages gone since the previous capture */
    {
        static uint8_t *seen;
        if (!seen)
            seen = VirtualAlloc(NULL, NPAGES / 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        memset(seen, 0, NPAGES / 8);
        while (addr < 0x7fff0000u && VirtualQuery((void *)(uintptr_t)addr, &mi, sizeof mi)) {
            uint32_t base = (uint32_t)(uintptr_t)mi.BaseAddress, end = base + (uint32_t)mi.RegionSize;
            int readable = mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && mi.Protect;
            /* the hook's own tables are left out: they are not the game's */
            int ours = (uint32_t)(uintptr_t)table - base < end - base || (uint32_t)(uintptr_t)last - base < end - base ||
                       (uint32_t)(uintptr_t)seen - base < end - base;
            if (readable && !ours)
                for (p = base; p < end; p += PAGE) {
                    uint64_t h;
                    if (!page_copy(p))
                        continue;               /* freed meanwhile: not seen, so reported gone */
                    h = page_hash(page_buf);
                    if (!stored(h)) {
                        put(pack, page_buf, PAGE);
                        putf(idx, "%016llx %llu\n", (unsigned long long)h, (unsigned long long)pack_off);
                        pack_off += PAGE;
                        fresh++;
                    }
                    seen[p >> 15] |= (uint8_t)(1u << (p >> 12 & 7));
                    if (last[p >> 12] != h) {
                        putf(map, "%08x %016llx %x\n", p, (unsigned long long)h, (unsigned)mi.Protect);
                        last[p >> 12] = h;
                        delta++;
                    }
                    pages++;
                }
            if (end <= addr)
                break;
            addr = end;
        }
        for (p = 0; p < NPAGES; p++)                    /* pages gone since the previous capture */
            if (last[p] && !(seen[p >> 3] & (1u << (p & 7)))) {
                putf(map, "%08x 0 0\n", p << 12);
                last[p] = 0;
                delta++;
            }
    }
    CloseHandle(map);

    snprintf(file, sizeof file, "%s_%u.mods", name, k);
    mods = open_out(file, CREATE_ALWAYS);
    for (p = 0; p < (uint32_t)nmods_now; p++)
        putf(mods, "%08x %x %s\n", mods_now[p].base, mods_now[p].size, mods_now[p].name);
    CloseHandle(mods);
    putf(order, "%s %u\n", name, k);
    sr2t_event(&T, "capture %s %u: %u pages, %u changed, %u new", name, k, pages, delta, fresh);
}
