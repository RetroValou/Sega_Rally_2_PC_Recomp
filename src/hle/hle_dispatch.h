/* hle_dispatch.h — a module's dispatcher HLE_DISPATCH(name, module) over its
 * table `hle_table`, and the check: in a check build (SR2_GAME_HLE_CHECK) each
 * call runs natively, the machine is put back, the lifted code runs and the
 * registers, flags, the x87 window, the xmm registers, MXCSR, the frames' memory
 * and the memory named by hle_touch are compared; the lifted result is kept,
 * `[hle] <module> check: ...` in the log. Included by hle_common.h. */
#ifndef SR2_HLE_DISPATCH_H
#define SR2_HLE_DISPATCH_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"
#include "recomp_funcs.h"

typedef struct {
    uint32_t va;
    int (*native)(void);                        /* 1: done, the machine as the lifted code leaves it; 0: declined */
    void (*lifted)(void);
} hle_entry;

/* A routine whose native code calls lifted code that writes state hle_touch
 * cannot name (exe 0x479040's family: the terrain's caches, under lifted callees)
 * is not run twice by the check: the lifted code run again from the touched
 * state alone does not give the same game (the check's champ10_1 trace diverged
 * at step 2233, then stalled at 5958; the lifted code run twice differs as well,
 * traces/kxc_*). Its proof is the fast build's traces and shots against the exact
 * build's, and gate 1 (docs/readable-layer.md §7).
 *
 * A routine of the same module called while another runs natively under the check
 * (through lifted code it calls) runs natively, unchecked, its touches in the outer
 * routine's log: checked on its own it restarted that log, and the outer routine's
 * writes before it were never put back (2026-11-17; fixed with exe 0x47bb00's own
 * touches, missing until then: its second run appended its chain entries twice and
 * the game left at step 1418). */
static inline int hle_trace_only(uint32_t va)
{
#ifdef HLE_TRACE_ONLY_VAS                       /* the module's list, before it includes this file */
    static const uint32_t list[] = {HLE_TRACE_ONLY_VAS};
    for (unsigned i = 0; i < sizeof list / sizeof list[0]; i++)
        if (list[i] == va)
            return 1;
#endif
    (void)va;
    return 0;
}

/* A DLL's routine called by its address where the module is now (a method's address read from a
 * vtable), from native code of another module: va translated to the lift's own address, the
 * dispatcher called as the lifted entry would call it (sp the return slot, written; esp put
 * back when it declines). Saves the lifted entry (its nine-register frame) and the lookup.
 * 1 done, 0 not one of its routines (the caller then calls the lifted function). */
#ifdef SR2_HLE_STAT
#define HLE_FROM_NATIVE(v) (sr2_hle_from_native = (v))
#else
#define HLE_FROM_NATIVE(v) ((void)0)
#endif
#if !defined(SR2_HLE_MODULE_exe)
extern uint32_t mod_base, mod_pref, mod_size;  /* platform/common/module_glue.c */
#define HLE_MOD_AT(fn, name)                                                    \
    static __attribute__((unused)) int fn(uint32_t va, uint32_t sp)                                   \
    {                                                                           \
        const uint32_t o = va - mod_base;                                       \
        if (o >= mod_size)                                                      \
            return 0;                                                           \
        const uint32_t e = g_esp;                                               \
        g_esp = sp;                                                             \
        HLE_FROM_NATIVE(1);                                                     \
        const int done_ = name(o + mod_pref);                                   \
        HLE_FROM_NATIVE(0);                                                     \
        if (done_)                                                              \
            return 1;                                                           \
        g_esp = e;                                                              \
        return 0;                                                               \
    }
#endif

/* a native call made without a dispatcher (a function pointer, a module's own helper) put on
 * the hot probe's shadow stack as the dispatcher's are (below, SR2HP_NATIVE):
 * HLE_HP_BEGIN(module, va) ... HLE_HP_END() in one block; nothing in other builds */
#if defined(SR2HP_NATIVE) && !defined(SR2_GAME_HLE_CHECK)
uint32_t sr2hp_native_push(const char *module, uint32_t va);
void sr2hp_native_pop(uint32_t depth);
#define HLE_HP_BEGIN(module, va) const uint32_t hp_d_ = sr2hp_native_push(module, va)
#define HLE_HP_END() sr2hp_native_pop(hp_d_)
#else
#define HLE_HP_BEGIN(module, va) ((void)0)
#define HLE_HP_END() ((void)0)
#endif

#ifndef SR2_GAME_HLE_CHECK
/* a routine names the memory it writes outside the stack before writing it
 * (the check puts it back and compares it); nothing in a normal build */
#define hle_touch(a, n) ((void)0)
/* the routine of an entry address: a hash of the table (256 slots, open addressing; a module's table
 * stays under 192 routines, checked when the slots are made; 1024 slots cost the console ~0.1 ms a
 * frame, run83, 2026-11-20) made
 * when the module is loaded, instead of a scan of the whole table at each call (with ~30
 * routines the scan was 1.5 % of the game thread's instructions, the PC's perf count of
 * 2026-11-11); the same routine either way */
#define HLE_SLOT(va) (((uint32_t)(va) * 2654435761u) >> 24)
/* SR2_HLE_SKIP=<va>[,<va>...] (a measurement, never a setting): those routines left out of the
 * table when the module loads, so their lifted code runs; the same build measured with and
 * without one routine (rules.md « Game HLE »: each is measured) */
static int hle_skipped(uint32_t va, const char *module)
{
    const char *e = getenv("SR2_HLE_SKIP");
    for (; e && *e; e += strcspn(e, ","), e += *e == ',') {
        if ((uint32_t)strtoul(e, NULL, 16) == va) {
            fprintf(stderr, "[hle] %s 0x%08x left to the lifted code (SR2_HLE_SKIP)\n", module, va);
            return 1;
        }
    }
    return 0;
}
/* SR2_HLE_STAT (a study build, Linux HLESTAT=1, 2026-11-18): each routine's calls counted, and
 * how many came from native code (a native caller sets sr2_hle_from_native before the dispatcher;
 * the count reads and clears it) against those from lifted code: which callers an inlined copy
 * of a small routine would reach (TODO NEXT 0 (a3)). The table lives in the exe (exe_shim.h). */
#ifdef SR2_HLE_STAT
extern int sr2_hle_from_native;
void sr2_hle_stat(const char *module, uint32_t va);
#define HLE_STAT(module, va) sr2_hle_stat(module, va)
#else
#define HLE_STAT(module, va) ((void)0)
#endif

/* SR2HP_NATIVE (probe builds only, HOTPROBE=1, 2026-11-19): each routine run through a dispatcher
 * goes on the hot probe's shadow stack as « n:<module> » while its native code runs, so the
 * sampler gives a native routine its own time even when another native called it directly
 * (platform/common/hotprobe.c sr2hp_native_push; read with study/tools/hot_now.py). */
#ifdef SR2HP_NATIVE
uint32_t sr2hp_native_push(const char *module, uint32_t va);
void sr2hp_native_pop(uint32_t depth);
#define HLE_HP_CALL(module, va, fn)                                             \
    do {                                                                        \
        const uint32_t d_ = sr2hp_native_push(module, va);                      \
        const int r_ = fn();                                                    \
        sr2hp_native_pop(d_);                                                   \
        return r_;                                                              \
    } while (0)
#else
#define HLE_HP_CALL(module, va, fn) return fn()
#endif

/* what a module does once its slots are made (MGameD3D: publish its calls by address) */
#ifndef HLE_ON_MADE
#define HLE_ON_MADE() ((void)0)
#endif
/* the slots are made at the first call, not by a constructor: SR2_HLE_SKIP can then be set by
 * the platform's main (the PS Vita's hle_skip_set option, platform/vita/system/main.c). That first call
 * goes out of line (noinline, cold): compiled into the dispatcher, its getenv and strtoul made
 * every call save and restore nine registers (the Vita's objects, 2026-11-18,
 * platform/vita/docs/performance-facts.md §4h); the hot path is now a hash and a tail jump. */
#define HLE_DISPATCH(name, module)                                              \
    static const hle_entry *hle_slot_[256];                                     \
    static int hle_made_;                                                       \
    int name(uint32_t va);                                                      \
    static __attribute__((noinline, cold)) int hle_first_(uint32_t va)          \
    {                                                                           \
        _Static_assert(sizeof hle_table / sizeof hle_table[0] < 192, "a module's routines: 256 slots"); \
        for (unsigned i = 0; i < sizeof hle_table / sizeof hle_table[0]; i++) { \
            if (hle_skipped(hle_table[i].va, module))                           \
                continue;                                                       \
            uint32_t k = HLE_SLOT(hle_table[i].va);                             \
            while (hle_slot_[k])                                                \
                k = (k + 1) & 255;                                              \
            hle_slot_[k] = &hle_table[i];                                       \
        }                                                                       \
        hle_made_ = 1;                                                          \
        HLE_ON_MADE();                                                          \
        return name(va);                                                        \
    }                                                                           \
    int name(uint32_t va)                                                       \
    {                                                                           \
        if (__builtin_expect(!hle_made_, 0))                                    \
            return hle_first_(va);                                              \
        for (uint32_t k = HLE_SLOT(va); hle_slot_[k]; k = (k + 1) & 255)        \
            if (hle_slot_[k]->va == va) {                                       \
                HLE_STAT(module, va);                                           \
                HLE_HP_CALL(module, va, hle_slot_[k]->native);                  \
            }                                                                   \
        return 0;                                                               \
    }
#else
typedef struct {
    uint32_t r[8], fk, fa, fb, fcf, mxcsr;
    int top;
    double st[8];
    int64_t si[8];
    xmm_t xmm[8];
    uint8_t mem[0x40];                          /* [esp - 0x30, esp + 0x10): the frames and arguments */
} hle_machine;

/* the memory a routine writes outside the stack, logged by hle_touch before
 * each write: its bytes before (put back before the lifted code runs) and as
 * the routine left them (compared with the lifted code's). A log that
 * overflows makes the call unchecked in memory (counted). */
#define HLE_TOUCH_MAX 16384
#define HLE_TOUCH_BYTES (1u << 18)
static struct { uint32_t a, n, off; } hle_tr[HLE_TOUCH_MAX];
static uint8_t hle_tb_old[HLE_TOUCH_BYTES], hle_tb_new[HLE_TOUCH_BYTES];
static unsigned hle_tn, hle_tused;
static int hle_tover;

static void hle_touch(uint32_t a, uint32_t n)
{
    if (hle_tn >= HLE_TOUCH_MAX || hle_tused + n > HLE_TOUCH_BYTES) {
        hle_tover = 1;
        return;
    }
    hle_tr[hle_tn].a = a, hle_tr[hle_tn].n = n, hle_tr[hle_tn].off = hle_tused;
    memcpy(hle_tb_old + hle_tused, (const void *)ADDR(a), n);
    hle_tn++, hle_tused += n;
}

static void hle_touch_keep_and_undo(void)        /* after the routine: its bytes kept, the old put back */
{
    for (unsigned i = 0; i < hle_tn; i++)
        memcpy(hle_tb_new + hle_tr[i].off, (const void *)ADDR(hle_tr[i].a), hle_tr[i].n);
    for (unsigned i = hle_tn; i-- > 0;)
        memcpy((void *)ADDR(hle_tr[i].a), hle_tb_old + hle_tr[i].off, hle_tr[i].n);
}

static int hle_touch_same(const char *module, uint32_t va, int report)  /* the lifted code's bytes equal? */
{
    int same = 1;
    for (unsigned i = 0; i < hle_tn; i++)
        if (memcmp(hle_tb_new + hle_tr[i].off, (const void *)ADDR(hle_tr[i].a), hle_tr[i].n)) {
            if (report && same)
                fprintf(stderr, "[hle] %s 0x%08x differs (native/lifted): memory at", module, va);
            if (report)
                fprintf(stderr, " 0x%08x+%u", hle_tr[i].a, hle_tr[i].n);
            same = 0;
        }
    if (!same && report)
        fprintf(stderr, "\n");
    return same;
}

static void hle_save(hle_machine *m, uint32_t sp)
{
    uint32_t r[8] = {g_eax, g_ecx, g_edx, g_ebx, g_esp, g_esi, g_edi, g_ebp};
    memcpy(m->r, r, sizeof r);
    m->fk = g_flag_k, m->fa = g_flag_a, m->fb = g_flag_b, m->fcf = g_flag_cf, m->mxcsr = g_mxcsr;
    m->top = g_fp_top;
    for (int i = 0; i < 8; i++)
        m->st[i] = g_st[i], m->si[i] = g_st_i64[i], m->xmm[i] = g_xmm[i];
    memcpy(m->mem, (const void *)ADDR(sp - 0x30), sizeof m->mem);
}

static void hle_load(const hle_machine *m, uint32_t sp)
{
    g_eax = m->r[0], g_ecx = m->r[1], g_edx = m->r[2], g_ebx = m->r[3];
    g_esp = m->r[4], g_esi = m->r[5], g_edi = m->r[6], g_ebp = m->r[7];
    g_flag_k = m->fk, g_flag_a = m->fa, g_flag_b = m->fb, g_flag_cf = m->fcf, g_mxcsr = m->mxcsr;
    g_fp_top = m->top;
    for (int i = 0; i < 8; i++)
        g_st[i] = m->st[i], g_st_i64[i] = m->si[i], g_xmm[i] = m->xmm[i];
    memcpy((void *)ADDR(sp - 0x30), m->mem, sizeof m->mem);
}

static int hle_same(const hle_machine *h, const hle_machine *l)
{
    return !memcmp(h->r, l->r, sizeof h->r) && h->fk == l->fk && h->fa == l->fa && h->fb == l->fb &&
           h->fcf == l->fcf && h->mxcsr == l->mxcsr && h->top == l->top && !memcmp(h->st, l->st, sizeof h->st) &&
           !memcmp(h->si, l->si, sizeof h->si) && !memcmp(h->xmm, l->xmm, sizeof h->xmm) &&
           !memcmp(h->mem, l->mem, sizeof h->mem);
}

/* a difference in ecx alone (a routine whose device call counts draws:
 * the check's two runs count twice, README.md « 0x1000d440 ») */
static int hle_ecx_only(const hle_machine *h, const hle_machine *l)
{
    hle_machine t = *h;
    t.r[1] = l->r[1];
    return hle_same(&t, l);
}

/* a difference in the flags alone (a routine whose last callee counts its draws with an inc:
 * the check's second run starts from the first run's counts, exe 0x47b610, 2026-11-13; its
 * caller's next instruction rewrites the flags, visibility.md « exe:0x47b610 ») */
static int hle_flags_only(const hle_machine *h, const hle_machine *l)
{
    hle_machine t = *h;
    t.fk = l->fk, t.fa = l->fa, t.fb = l->fb, t.fcf = l->fcf;
    return hle_same(&t, l);
}

/* SR2_HLE_SHOW=<va> (hex): up to 20 more differences of that routine printed */
static int hle_show_more(uint32_t va)
{
    static int init;
    static uint32_t want, left = 20;
    if (!init) {
        const char *e = getenv("SR2_HLE_SHOW");
        want = e ? (uint32_t)strtoul(e, NULL, 16) : 0;
        init = 1;
    }
    if (!want || va != want || !left)
        return 0;
    left--;
    return 1;
}

static void hle_differ(const char *module, uint32_t va, const hle_machine *h, const hle_machine *l)
{
    static const char *rn[8] = {"eax", "ecx", "edx", "ebx", "esp", "esi", "edi", "ebp"};
    fprintf(stderr, "[hle] %s 0x%08x differs (native/lifted):", module, va);
    for (int i = 0; i < 8; i++)
        if (h->r[i] != l->r[i])
            fprintf(stderr, " %s %08x/%08x", rn[i], h->r[i], l->r[i]);
    if (h->fk != l->fk || h->fa != l->fa || h->fb != l->fb || h->fcf != l->fcf)
        fprintf(stderr, " flags %x,%x,%x,%x/%x,%x,%x,%x", h->fk, h->fa, h->fb, h->fcf, l->fk, l->fa, l->fb, l->fcf);
    if (h->mxcsr != l->mxcsr)
        fprintf(stderr, " mxcsr %x/%x", h->mxcsr, l->mxcsr);
    if (h->top != l->top)
        fprintf(stderr, " top %d/%d", h->top, l->top);
    for (int i = 0; i < 8; i++)
        if (memcmp(&h->st[i], &l->st[i], 8) || h->si[i] != l->si[i])
            fprintf(stderr, " st%d", i);
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 4; k++)
            if (h->xmm[i].u32[k] != l->xmm[i].u32[k])
                fprintf(stderr, " xmm%d.%d %08x/%08x", i, k, h->xmm[i].u32[k], l->xmm[i].u32[k]);
    for (int i = 0; i < (int)sizeof h->mem; i += 4)
        if (memcmp(h->mem + i, l->mem + i, 4))
            fprintf(stderr, " [esp%+d]", i - 0x30);
    fprintf(stderr, "\n");
}

/* per-routine counters: one per entry of a module's table, up to the cap
 * (rules.md « Game HLE ») */
#define HLE_CHECK_MAX 500

/* the game ends in _exit, without atexit: the counts print at powers of two
 * and every 2^20 calls, and at each difference */
#define HLE_DISPATCH(name, module)                                                          \
    int name(uint32_t va)                                                                   \
    {                                                                                       \
        static int busy, innative;                                                          \
        static uint64_t n_calls, n_declined, n_bad, n_each[HLE_CHECK_MAX], n_bad_each[HLE_CHECK_MAX], n_ecx_each[HLE_CHECK_MAX], n_flg_each[HLE_CHECK_MAX]; \
        if (busy)                                                                           \
            return 0;                                                                       \
        const hle_entry *e = 0;                                                             \
        unsigned ei = 0;                                                                    \
        for (unsigned i = 0; i < sizeof hle_table / sizeof hle_table[0]; i++)               \
            if (hle_table[i].va == va)                                                      \
                e = &hle_table[i], ei = i;                                                  \
        if (!e)                                                                             \
            return 0;                                                                       \
        ++n_calls;                                                                          \
        n_each[ei % HLE_CHECK_MAX]++;                                                                  \
        if (hle_trace_only(va) || innative)         /* not checked: run natively, counted */ \
            return e->native();                     /* (inside a routine's native run: its  \
                                                       touches join that routine's log) */  \
        const uint32_t sp = g_esp;                                                          \
        hle_machine in, h, l;                                                               \
        hle_save(&in, sp);                                                                  \
        hle_tn = 0, hle_tused = 0, hle_tover = 0;                                           \
        innative = 1;                                                                       \
        const int done = e->native();                                                       \
        innative = 0;                                                                       \
        if (!done) {                                                                        \
            n_declined++;                                                                   \
            hle_load(&in, sp);                                                              \
            return 0;                                                                       \
        }                                                                                   \
        hle_save(&h, sp);                                                                   \
        hle_touch_keep_and_undo();                                                          \
        hle_load(&in, sp);                                                                  \
        busy = 1;                                                                           \
        e->lifted();                                                                        \
        busy = 0;                                                                           \
        hle_save(&l, sp);                                                                   \
        const int same_regs = hle_same(&h, &l);                                             \
        const int same_mem = hle_tover || hle_touch_same(module, va, 0);                    \
        /* the first differences of each routine; and with SR2_HLE_SHOW=<va>, up to 20 more of \
         * that routine that are not in its flags alone */                                  \
        const int flg_only = !same_regs && same_mem && hle_flags_only(&h, &l);              \
        const int show = n_bad_each[ei % HLE_CHECK_MAX] < 3 ||                              \
                         ((!same_regs || !same_mem) && !flg_only && hle_show_more(va));     \
        if (show && !same_mem && !hle_tover)                                                \
            (void)hle_touch_same(module, va, 1);                                            \
        int bad = !same_regs || !same_mem;                                                  \
        if (!same_regs && show)                                                             \
            hle_differ(module, va, &h, &l);                                                 \
        if (bad)                                                                            \
            n_bad++, n_bad_each[ei % HLE_CHECK_MAX]++;                                                 \
        if (bad && same_mem && hle_ecx_only(&h, &l))                                        \
            n_ecx_each[ei % HLE_CHECK_MAX]++;                                                          \
        if (bad && same_mem && hle_flags_only(&h, &l))                                      \
            n_flg_each[ei % HLE_CHECK_MAX]++;                                                          \
        if (bad || !(n_calls & (n_calls - 1)) || !(n_calls & 0xfffff)) {                    \
            fprintf(stderr, "[hle] %s check: %llu calls, %llu declined, %llu differ;", module, \
                    (unsigned long long)n_calls, (unsigned long long)n_declined,            \
                    (unsigned long long)n_bad);                                             \
            for (unsigned i = 0; i < sizeof hle_table / sizeof hle_table[0] && i < HLE_CHECK_MAX; i++) \
            {                                                                               \
                fprintf(stderr, " 0x%08x %llu/%llu", hle_table[i].va, (unsigned long long)n_each[i], \
                        (unsigned long long)n_bad_each[i]);                                 \
                if (n_ecx_each[i])                                                          \
                    fprintf(stderr, " (ecx only %llu)", (unsigned long long)n_ecx_each[i]); \
                if (n_flg_each[i])                                                          \
                    fprintf(stderr, " (flags only %llu)", (unsigned long long)n_flg_each[i]); \
            }                                                                               \
            fprintf(stderr, "\n");                                                          \
        }                                                                                   \
        return 1;                                   /* the lifted code's state is kept */   \
    }
#endif

#endif
