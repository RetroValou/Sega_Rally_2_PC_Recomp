/* hle_common.h — what every module's HLE file shares (game_hle.h, README.md):
 * the machine helpers, and the dispatcher HLE_DISPATCH(name) over the file's
 * table `hle_table`, which in a check build (SR2_GAME_HLE_CHECK) runs each
 * call natively, puts the machine back, runs the lifted code and compares
 * registers, flags, the x87 window, the xmm registers, MXCSR and the frames'
 * memory; the lifted result is kept, `[hle] <module> check: ...` in the log.
 * Included once, by the module's HLE file (static functions). */
#ifndef SR2_HLE_COMMON_H
#define SR2_HLE_COMMON_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"
#include "recomp_funcs.h"
#include "game_hle.h"

typedef struct {
    uint32_t va;
    int (*native)(void);                        /* 1: done, the machine as the lifted code leaves it; 0: declined */
    void (*lifted)(void);
} hle_entry;

static inline float hle_f32(uint32_t a)        /* a guest float */
{
    float f;
    memcpy(&f, (const void *)ADDR(a), 4);
    return f;
}

static inline double hle_f(uint32_t a)         /* a guest float as fld dword loads it */
{
    return (double)hle_f32(a);
}

static inline void hle_put_f32(uint32_t a, float f)
{
    memcpy((void *)ADDR(a), &f, 4);
}

/* an x87 pop of the lifted code zeroes the slot that becomes st(7): a routine
 * that went `depth` deep and came back balanced left st(8 - depth)..st(7) zero */
static inline void hle_x87_clear_from(int first)
{
    for (int i = first; i < 8; i++)
        g_st[i] = 0.0, g_st_i64[i] = 0;
}

static inline void hle_flags_test(uint32_t v)   /* test r, r / or / and / xor: the result */
{
    g_flag_k = FK_TEST, g_flag_a = v, g_flag_b = v, g_flag_cf = 0;
}

/* cvtss2si as sse_cvt_i32(v, 0): with MXCSR at round-to-nearest (its default)
 * the rounding without libm's nearbyint (a call on ARM): adding and taking
 * back 1.5 x 2^52 rounds a |v| < 2^51 to an integer in the host's mode, which
 * nearbyint also uses (nearest-even); larger, NaN or out of range fall to the
 * same range test. Needs -ffp-contract=off and no fast-math (rules.md). */
static inline int32_t hle_cvt_i32(double v)
{
    if ((g_mxcsr >> 13) & 3)
        return sse_cvt_i32(v, 0);
    if (v > -2251799813685248.0 && v < 2251799813685248.0) {
        volatile double big = 6755399441055744.0;    /* not folded away */
        v = (v + big) - big;
    }
    if (!(v > -2147483649.0 && v < 2147483648.0))
        return (int32_t)0x80000000u;
    return (int32_t)v;
}

#ifndef SR2_GAME_HLE_CHECK
/* a routine names the memory it writes outside the stack before writing it
 * (the check puts it back and compares it); nothing in a normal build */
#define hle_touch(a, n) ((void)0)
#define HLE_DISPATCH(name, module)                                              \
    int name(uint32_t va)                                                       \
    {                                                                           \
        for (unsigned i = 0; i < sizeof hle_table / sizeof hle_table[0]; i++)   \
            if (hle_table[i].va == va)                                          \
                return hle_table[i].native();                                   \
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
#define HLE_TOUCH_MAX 512
#define HLE_TOUCH_BYTES 65536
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

/* the game ends in _exit, without atexit: the counts print at powers of two
 * and every 2^20 calls, and at each difference */
#define HLE_DISPATCH(name, module)                                                          \
    int name(uint32_t va)                                                                   \
    {                                                                                       \
        static int busy;                                                                    \
        static uint64_t n_calls, n_declined, n_bad, n_each[32], n_bad_each[32], n_ecx_each[32];          \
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
        n_each[ei & 31]++;                                                                  \
        const uint32_t sp = g_esp;                                                          \
        hle_machine in, h, l;                                                               \
        hle_save(&in, sp);                                                                  \
        hle_tn = 0, hle_tused = 0, hle_tover = 0;                                           \
        if (!e->native()) {                                                                 \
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
        const int show = n_bad_each[ei & 31] < 3;   /* the first differences of each routine */ \
        const int same_mem = hle_tover || hle_touch_same(module, va, same_regs && show);    \
        int bad = !same_regs || !same_mem;                                                  \
        if (!same_regs && show)                                                             \
            hle_differ(module, va, &h, &l);                                                 \
        if (bad)                                                                            \
            n_bad++, n_bad_each[ei & 31]++;                                                 \
        if (bad && same_mem && hle_ecx_only(&h, &l))                                        \
            n_ecx_each[ei & 31]++;                                                          \
        if (bad || !(n_calls & (n_calls - 1)) || !(n_calls & 0xfffff)) {                    \
            fprintf(stderr, "[hle] %s check: %llu calls, %llu declined, %llu differ;", module, \
                    (unsigned long long)n_calls, (unsigned long long)n_declined,            \
                    (unsigned long long)n_bad);                                             \
            for (unsigned i = 0; i < sizeof hle_table / sizeof hle_table[0] && i < 32; i++) \
                fprintf(stderr, n_ecx_each[i] ? " 0x%08x %llu/%llu (ecx only %llu)" : " 0x%08x %llu/%llu", \
                        hle_table[i].va, (unsigned long long)n_each[i],                     \
                        (unsigned long long)n_bad_each[i], (unsigned long long)n_ecx_each[i]); \
            fprintf(stderr, "\n");                                                          \
        }                                                                                   \
        return 1;                                   /* the lifted code's state is kept */   \
    }
#endif
#endif
