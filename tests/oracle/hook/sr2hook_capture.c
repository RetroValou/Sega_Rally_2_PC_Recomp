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
#include <tlhelp32.h>

#define PAGE 4096u
#define TABLE (1u << 21)                /* stored hashes: open addressing */
#define NPAGES 0x80000u                 /* pages below 0x80000000 */

static uint64_t *table;                 /* hash of every stored page, 0 = empty */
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
 * (its int3 sites, and the one-shot cover/capture sites still armed) */
static void page_copy(uint32_t base)
{
    int i, lo = 0, hi = T.ncovers;
    memcpy(page_buf, (const void *)(uintptr_t)base, PAGE);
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
}

void capture_at(const char *name, uint32_t k, CONTEXT *ctx)
{
    char file[SR2T_NAME + 16];
    uint32_t addr = 0x10000, pages = 0, fresh = 0, delta = 0, teb, p;
    MEMORY_BASIC_INFORMATION mi;
    HANDLE map, ctxf, mods, snap;
    MODULEENTRY32 me;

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
                    page_copy(p);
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
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    me.dwSize = sizeof me;
    if (snap != INVALID_HANDLE_VALUE && Module32First(snap, &me))
        do
            putf(mods, "%08x %x %s\n", (unsigned)(uintptr_t)me.modBaseAddr, (unsigned)me.modBaseSize, me.szModule);
        while (Module32Next(snap, &me));
    if (snap != INVALID_HANDLE_VALUE)
        CloseHandle(snap);
    CloseHandle(mods);
    putf(order, "%s %u\n", name, k);
    sr2t_event(&T, "capture %s %u: %u pages, %u changed, %u new", name, k, pages, delta, fresh);
}
