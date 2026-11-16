/* fastmem.c — memcpy, memmove and memcmp for every function of the build, linked with
 * -Wl,--wrap (Makefile; owner, 2026-11-14; platform/vita/performance-facts.md §1):
 * - memcpy and memmove under 64 bytes copied here: newlib's are a jump to sceClibMemcpy /
 *   sceClibMemmove, whose call costs more than such a copy (32 B: 238 ns against 126); from 64
 *   bytes on, theirs (the system's is faster than a NEON copy from ~512 B);
 * - memcmp under 64 bytes compared here, a word at a time then the differing byte (most calls
 *   are small: a 64-byte matrix per draw, the uniform cache, the draw merge; 1 766 calls a frame in
 *   champ10_1, run61), from 64 bytes on through sceClibMemcmp: newlib's is generic C, 1.3-1.7×
 *   slower warm.
 * The same bytes and the same result's sign, by construction. options.txt `fastmem=0` sends
 * every call to newlib's (sr2_fastmem, set in main.c). This file's own loops must not be turned
 * into memcpy calls by the compiler (they would come back here): -fno-tree-loop-distribute-patterns. */
#include <stddef.h>
#include <stdint.h>
#include <psp2/kernel/clib.h>
#ifdef SR2_WORK
#include "work.h"
#define COUNT(k) (sr2_work[(k)]++)
#else
#define COUNT(k) ((void)0)
#endif

int sr2_fastmem = 1;

void *__real_memcpy(void *d, const void *s, size_t n);
void *__real_memmove(void *d, const void *s, size_t n);
int __real_memcmp(const void *a, const void *b, size_t n);

#define SMALL 64

__attribute__((optimize("no-tree-loop-distribute-patterns")))
static inline void fwd(uint8_t *d, const uint8_t *s, size_t n)
{
    for (; n >= 8; n -= 8, d += 8, s += 8) {
        uint64_t w;
        __builtin_memcpy(&w, s, 8);             /* a fixed size: inlined as loads and stores */
        __builtin_memcpy(d, &w, 8);
    }
    for (; n; n--)
        *d++ = *s++;
}

__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *__wrap_memcpy(void *d, const void *s, size_t n)
{
    if (n <= SMALL && sr2_fastmem) {
        COUNT(WK_MEM_SMALL);
        fwd((uint8_t *)d, (const uint8_t *)s, n);
        return d;
    }
    COUNT(WK_MEM_BIG);
    return __real_memcpy(d, s, n);
}

__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *__wrap_memmove(void *d, const void *s, size_t n)
{
    if (n <= SMALL && sr2_fastmem) {
        COUNT(WK_MEM_SMALL);
        uint8_t *dd = (uint8_t *)d;
        const uint8_t *ss = (const uint8_t *)s;
        if (dd <= ss || dd >= ss + n)           /* no overlap that a forward copy would spoil */
            fwd(dd, ss, n);
        else
            while (n--)
                dd[n] = ss[n];
        return d;
    }
    COUNT(WK_MEM_BIG);
    return __real_memmove(d, s, n);
}

/* memcmp's answer for n <= SMALL: the first differing byte's difference as unsigned chars (the
 * sign memcmp gives), else 0; the equal words are skipped four bytes at a time */
__attribute__((optimize("no-tree-loop-distribute-patterns")))
static inline int small_cmp(const uint8_t *a, const uint8_t *b, size_t n)
{
    for (; n >= 4; n -= 4, a += 4, b += 4) {
        uint32_t x, y;
        __builtin_memcpy(&x, a, 4);
        __builtin_memcpy(&y, b, 4);
        if (x != y)
            break;                              /* the byte loop finds which */
    }
    for (; n; n--, a++, b++)
        if (*a != *b)
            return (int)*a - (int)*b;
    return 0;
}

int __wrap_memcmp(const void *a, const void *b, size_t n)
{
    COUNT(WK_MEMCMP);
    if (!sr2_fastmem)
        return __real_memcmp(a, b, n);
    if (n <= SMALL)
        return small_cmp((const uint8_t *)a, (const uint8_t *)b, n);
    return sceClibMemcmp(a, b, n);
}
