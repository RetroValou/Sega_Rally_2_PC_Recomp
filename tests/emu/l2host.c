/* l2host.c — the lifted side of the level-2 test (tests/emu/l2.py): one
 * lifted function run natively on Linux (x86-64) from a capture of the
 * original's entry, its result printed as the JSON tests/emu/l2.py prints
 * for the original under Unicorn.
 *
 *     l2host <capture folder> <name> <k> <entry> <map> <modules>

 * <map>: the capture's whole map (tests/emu/l2.py rebuilds it from the
 * per-capture deltas): one line per page, address, content hash, protection.
 * <modules>: one line per lifted module of the capture: its .so
 * (build/emu/mods/, l2mod.c and the module's lift), base in the capture,
 * preferred base, size. Calls between modules go through l2_lookup_global.
 *
 * The guest's 4 GB address space is one reservation; the captured pages are
 * placed at their addresses in it and g_mem_base points at its start
 * (pcrecomp's ADDR(): every lifted memory access adds it). Registers come
 * from the captured CONTEXT: general, x87 (the FSAVE area, 80-bit -> double,
 * x87ext.h), MXCSR and xmm0-7 (the FXSAVE area), fs: the thread's TEB.
 * The lifted function is found in the lift's dispatch table and called; a
 * call or jump to an address with no lifted body ends the run "not pure"
 * (level 2 judges functions whose whole call tree is lifted, like the
 * original side, which stops at the first fetch outside the game's
 * modules). Output: the registers at the return, the bytes that differ from
 * the capture, the x87 stack top. Built by tests/emu/Makefile against a
 * module's lift (generated/, game-derived, never committed). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "recomp_types.h"
#include "../oracle/sub/x87ext.h"

/* ---- pcrecomp's machine state ---- */
uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp;
ptrdiff_t g_mem_base;
uint32_t g_cur_func;
double g_st[8];
int g_fp_top;
uint16_t g_fpu_cw;
xmm_t g_xmm[8];
uint32_t g_mxcsr;
uint64_t g_mm[8];
uint32_t g_fs_base, g_gs_base, g_es_base;
uint32_t g_call_site, g_jump_slot;
uint16_t g_seg_cs, g_seg_ds, g_seg_es, g_seg_fs, g_seg_gs, g_seg_ss;
uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE], g_icall_trace_idx, g_icall_count;

#define PAGE 4096u
#define CTX_SIZE 0x2cc
static uint8_t *guest;                  /* the 4 GB reservation */
static jmp_buf stop;
static char stop_why[160];

static void die(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(2);
}

/* ---- the modules (each a .so: l2mod.c + its lift) ---- */
typedef recomp_func_t (*lookup_fn)(uint32_t);
static struct { lookup_fn lookup; uint32_t base, size; } mods[64];
static int nmods;

/* a function of any lifted module, by the address where it is now */
recomp_func_t l2_lookup_global(uint32_t va)
{
    int i;
    for (i = 0; i < nmods; i++)
        if (va - mods[i].base < mods[i].size)
            return mods[i].lookup(va);
    return NULL;
}

void l2_stop(uint32_t va)
{
    snprintf(stop_why, sizeof stop_why, "not pure: no lifted body at 0x%08x (from 0x%08x)", va, g_cur_func);
    longjmp(stop, 1);
}

static void load_modules(const char *list)
{
    FILE *f = fopen(list, "r");
    char so[1024];
    unsigned b, p, s;
    if (!f)
        die("cannot open %s", list);
    while (fscanf(f, "%1023s %x %x %x", so, &b, &p, &s) == 4) {
        void *h = dlopen(so, RTLD_NOW | RTLD_LOCAL);
        void (*init)(uint32_t, uint32_t, uint32_t);
        if (!h)
            die("%s", dlerror());
        *(void **)&init = dlsym(h, "l2mod_init");
        *(void **)&mods[nmods].lookup = dlsym(h, "l2mod_lookup");
        if (!init || !mods[nmods].lookup)
            die("%s: not a level-2 module", so);
        init(b, p, s);
        mods[nmods].base = b;
        mods[nmods].size = s;
        if (++nmods == 64)
            break;
    }
    fclose(f);
}

/* ---- the capture ---- */
static uint8_t *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long len;
    if (!f)
        die("cannot open %s", path);
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)len + 1);
    if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len)
        die("cannot read %s", path);
    fclose(f);
    buf[len] = 0;
    *n = (size_t)len;
    return buf;
}

typedef struct { unsigned long long hash, off; } idx_entry;

static int by_hash(const void *a, const void *b)
{
    unsigned long long x = ((const idx_entry *)a)->hash, y = ((const idx_entry *)b)->hash;
    return x < y ? -1 : x > y;
}

static uint8_t *orig;                   /* the captured content of each mapped page, for the diff */
static uint32_t *mapped;                /* their addresses */
static size_t nmapped;

static void load_pages(const char *dir, const char *mapfile)
{
    char path[1024], *line, *save;
    size_t n, ni = 0, cap = 1024, npack;
    uint8_t *pack;
    idx_entry *idx = malloc(cap * sizeof *idx);
    snprintf(path, sizeof path, "%s/pages.pack", dir);
    pack = slurp(path, &npack);
    snprintf(path, sizeof path, "%s/pages.idx", dir);
    for (line = strtok_r((char *)slurp(path, &n), "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        if (ni == cap)
            idx = realloc(idx, (cap *= 2) * sizeof *idx);
        sscanf(line, "%llx %llu", &idx[ni].hash, &idx[ni].off);
        ni++;
    }
    qsort(idx, ni, sizeof *idx, by_hash);
    {
        char *text = (char *)slurp(mapfile, &n);
        size_t lines = 0, i;
        for (i = 0; i < n; i++)
            lines += text[i] == '\n';
        mapped = malloc(lines * sizeof *mapped);
        orig = malloc(lines * PAGE);
        for (line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
            unsigned addr, prot;
            idx_entry key, *e;
            if (sscanf(line, "%x %llx %x", &addr, &key.hash, &prot) != 3)
                continue;
            if (!(e = bsearch(&key, idx, ni, sizeof *idx, by_hash)) || e->off + PAGE > npack)
                die("page 0x%08x: content %016llx not in the pack", addr, key.hash);
            memcpy(guest + addr, pack + e->off, PAGE);
            memcpy(orig + nmapped * PAGE, pack + e->off, PAGE);
            mapped[nmapped++] = addr;
        }
    }
}

static void load_context(const char *dir, const char *name, int k, uint32_t *teb)
{
    char path[1024];
    size_t n;
    const uint8_t *c;
    uint32_t v[12];
    uint16_t sw, tw;
    int top, i;
    snprintf(path, sizeof path, "%s/%s_%d.ctx", dir, name, k);
    c = slurp(path, &n);
    if (n < CTX_SIZE + 8)
        die("%s: short", path);
    memcpy(v, c + 0x9c, sizeof v);      /* edi esi ebx edx ecx eax ebp eip cs eflags esp ss */
    g_edi = v[0]; g_esi = v[1]; g_ebx = v[2]; g_edx = v[3]; g_ecx = v[4]; g_eax = v[5]; g_ebp = v[6];
    g_esp = v[10];
    memcpy(teb, c + CTX_SIZE, 4);
    /* x87: the FSAVE area of the CONTEXT (control, status, tag words, then
     * ST(0)..ST(7) in stack order), as sub_rt.c's fpu_in */
    g_fpu_cw = (uint16_t)(c[0x1c] | c[0x1d] << 8);
    sw = (uint16_t)(c[0x20] | c[0x21] << 8);
    tw = (uint16_t)(c[0x24] | c[0x25] << 8);
    top = sw >> 11 & 7;
    for (i = 0; i < 8 && (tw >> 2 * ((top + i) & 7) & 3) != 3; i++)
        g_st[i] = ext_to_double(c + 0x1c + 28 + 10 * i);
    g_fp_top = i;
    for (; i < 8; i++)
        g_st[i] = 0.0;
    memcpy(&g_mxcsr, c + 0xcc + 24, 4);  /* the FXSAVE area */
    memcpy(g_xmm, c + 0xcc + 160, sizeof g_xmm);
}

int main(int argc, char **argv)
{
    uint32_t entry, teb, ret;
    recomp_func_t fn;
    size_t i;
    int b, first = 1;
    if (argc != 7)
        die("usage: l2host <capture folder> <name> <k> <entry> <map> <modules>");
    entry = (uint32_t)strtoul(argv[4], NULL, 0);
    guest = mmap(NULL, 1ull << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (guest == MAP_FAILED)
        die("cannot reserve the guest's 4 GB");
    g_mem_base = (ptrdiff_t)(uintptr_t)guest;
    load_pages(argv[1], argv[5]);
    load_context(argv[1], argv[2], atoi(argv[3]), &teb);
    g_fs_base = teb;
    ret = MEM32(g_esp);
    load_modules(argv[6]);
    if (!(fn = l2_lookup_global(entry)))
        die("0x%08x: in no lifted module's dispatch table", entry);
    if (!setjmp(stop)) {
        g_cur_func = entry;
        fn();
        stop_why[0] = 0;
        if (getenv("L2_FAULT"))         /* the deliberate fault: the check must fail */
            g_eax += 1;
    }
    printf("{\n \"entry\": \"0x%08x\",\n \"return_to\": \"0x%08x\",\n", entry, ret);
    if (stop_why[0])
        printf(" \"stop\": \"%s\",\n", stop_why);
    else
        printf(" \"stop\": null,\n");
    printf(" \"regs\": {\"eax\": \"0x%08x\", \"ecx\": \"0x%08x\", \"edx\": \"0x%08x\", \"ebx\": \"0x%08x\", "
           "\"esp\": \"0x%08x\", \"ebp\": \"0x%08x\", \"esi\": \"0x%08x\", \"edi\": \"0x%08x\"},\n",
           g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    printf(" \"fpu_depth\": %d,\n \"changed\": [", g_fp_top);
    for (i = 0; i < nmapped; i++) {
        const uint8_t *now = guest + mapped[i], *was = orig + i * PAGE;
        if (!memcmp(now, was, PAGE))
            continue;
        for (b = 0; b < (int)PAGE; ) {
            int e;
            if (now[b] == was[b]) {
                b++;
                continue;
            }
            for (e = b; e < (int)PAGE && now[e] != was[e]; e++)
                ;
            printf("%s\n  [\"0x%08x\", \"", first ? "" : ",", mapped[i] + b);
            for (; b < e; b++)
                printf("%02x", now[b]);
            printf("\"]");
            first = 0;
        }
    }
    printf("\n ]\n}\n");
    return 0;
}
