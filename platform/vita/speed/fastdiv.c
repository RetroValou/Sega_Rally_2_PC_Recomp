/* fastdiv.c — the 32-bit integer divisions of every function of the build (the lifted game's x86
 * div and idiv, src/, vitaGL's callers through us) through the VFP's double instead of libgcc's
 * __aeabi_uidiv / __aeabi_idiv (owner, 2026-11-14; platform/vita/docs/performance-facts.md: the
 * Cortex-A9 has no integer divider, a division ~320 ns; this one ~115). Linked with
 * -Wl,--wrap=__aeabi_uidiv,... (Makefile), so no caller changes.
 *
 * Exact for every pair: a and b are exact in a double (53-bit mantissa); the rounded quotient is
 * at least the true one's integer part (rounding is monotonic and that integer is representable)
 * and exceeds the true quotient by less than one, so its truncation is the true one or one more,
 * which one multiply finds. study/vita_microbench run 2: 4 000 000 hard pairs (near-integer
 * quotients, the extremes, random), 0 wrong, signed and unsigned. A zero divisor and INT_MIN / -1
 * (where the conversion would overflow) go to libgcc's own, as before. options.txt `fastdiv=0`
 * sends every division there (sr2_fastdiv, set in main.c). */
#include <stdint.h>
#ifdef SR2_WORK
#include "work.h"
#endif

int sr2_fastdiv = 1;                    /* before main reads options.txt: on (it is exact) */

unsigned __real___aeabi_uidiv(unsigned a, unsigned b);
int __real___aeabi_idiv(int a, int b);
uint64_t __real___aeabi_uidivmod(unsigned a, unsigned b);
uint64_t __real___aeabi_idivmod(int a, int b);

static inline uint32_t udiv(uint32_t a, uint32_t b)
{
    uint32_t q = (uint32_t)((double)a / (double)b);
    if ((uint64_t)q * b > a)
        q--;
    return q;
}

static inline int32_t sdiv(int32_t a, int32_t b)        /* truncated toward zero, as C and x86's idiv */
{
    int32_t q = (int32_t)((double)a / (double)b);
    const int64_t p = (int64_t)q * b;
    if (a >= 0 ? p > a : p < a)
        q += (a >= 0) == (b > 0) ? -1 : 1;
    return q;
}

#ifdef SR2_WORK
#define COUNT() (sr2_work[WK_DIVS]++)
#else
#define COUNT() ((void)0)
#endif

unsigned __wrap___aeabi_uidiv(unsigned a, unsigned b)
{
    COUNT();
    if (!sr2_fastdiv || !b)
        return __real___aeabi_uidiv(a, b);
    return udiv(a, b);
}

int __wrap___aeabi_idiv(int a, int b)
{
    COUNT();
    if (!sr2_fastdiv || !b || b == -1)
        return __real___aeabi_idiv(a, b);
    return sdiv(a, b);
}

/* the quotient in r0, the remainder in r1: a 64-bit return, low then high (the AAPCS) */
uint64_t __wrap___aeabi_uidivmod(unsigned a, unsigned b)
{
    COUNT();
    if (!sr2_fastdiv || !b)
        return __real___aeabi_uidivmod(a, b);
    const uint32_t q = udiv(a, b);
    return (uint64_t)q | (uint64_t)(a - q * b) << 32;
}

uint64_t __wrap___aeabi_idivmod(int a, int b)
{
    COUNT();
    if (!sr2_fastdiv || !b || b == -1)
        return __real___aeabi_idivmod(a, b);
    const int32_t q = sdiv(a, b);
    return (uint64_t)(uint32_t)q | (uint64_t)(uint32_t)(a - q * b) << 32;
}
