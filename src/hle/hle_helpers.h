/* hle_helpers.h — guest-machine helpers the shims share: guest floats, the
 * x87 window after balanced pops, flags of a test, cvtss2si without libm.
 * Included by hle_common.h (static functions). */
#ifndef SR2_HLE_HELPERS_H
#define SR2_HLE_HELPERS_H
#include <string.h>
#include "recomp_types.h"
#include "recomp_funcs.h"

/* The guest memory's base, read once per function. ADDR(va) is va + g_mem_base; a guest store
 * goes through a type that aliases everything, so in native code the global was loaded again
 * after every store (46 to 189 loads in the large routines' code on the Vita, 2026-11-18,
 * platform/vita/docs/performance-facts.md §4h); the lift keeps it in a local (PCR-42's
 * RECOMP_LOCAL_MEMBASE). Read here by a one-instruction asm that declares no memory input: the
 * compiler takes it for a value no store changes, keeps it in a register and drops the repeated
 * reads. True of g_mem_base: set before any guest code runs, never changed (recomp_types.h).
 * (A const function in its place, tried first: called again on every branch, 6 calls where
 * 0x46b670 had 3 loads; the Vita's object, 2026-11-18.) */
#if !defined(RECOMP_FLAT_MEMORY) && !defined(RECOMP_MEM_BASE) && \
    ((defined(__arm__) && !defined(__aarch64__)) || defined(__x86_64__))
static inline __attribute__((always_inline)) uintptr_t hle_mem_base(void)
{
    uintptr_t v;
#if defined(__arm__)
    __asm__("ldr %0, [%1]" : "=r"(v) : "r"(&g_mem_base));
#else
    __asm__("movq (%1), %0" : "=r"(v) : "r"(&g_mem_base));
#endif
    return v;
}
#undef ADDR
#define ADDR(va) ((uintptr_t)(uint32_t)(va) + hle_mem_base())
#endif

/* NEON's single-precision lanes give the scalar VFP's bits when the VFP runs as NEON always does:
 * flush-to-zero and default NaN (FPSCR bits 24, 25) with round-to-nearest (bits 22-23 zero): RunFast,
 * the fast builds' default (platform/vita/system/cores.c; options.txt ieee_fp=1 clears it). Read once, on the
 * game's thread, which sets its FPSCR before any guest code runs. On the PC the NEON intrinsics are
 * src/hle/neon_emu.h's IEEE lanes, the scalar code's bits: always 1. On AArch64 (the Nintendo Switch)
 * the vector lanes follow the same FPCR as the scalar code (no flush of their own): always 1 too. */
static inline int hle_neon_exact(void)
{
#if defined(__ARM_NEON) && !defined(__aarch64__)
    static int ok = -1;
    if (__builtin_expect(ok < 0, 0)) {
        unsigned v;
        __asm__ volatile("vmrs %0, fpscr" : "=r"(v));
        ok = ((v >> 22) & 0xFu) == 0xCu;        /* DN 1, FZ 1, RMode 00 */
    }
    return ok;
#else
    return 1;
#endif
}

/* a guest structure of src/game/types.h at a guest address, for a kernel
 * (docs/readable-layer.md §2): never stored in guest memory */
#define GP(T, a) ((T *)(void *)ADDR(a))
#define GUEST_PTR(a) ((void *)ADDR(a))      /* what src/game/game.h's GUEST() reads through */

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

#endif
