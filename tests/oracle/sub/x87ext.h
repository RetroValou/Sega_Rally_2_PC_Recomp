/* x87ext.h — the x87's 80-bit registers <-> double, by the bits (no FP
 * instruction: the FPU may hold someone's state in transit). Shared by the
 * substitution bridge (sub_rt.c) and the level-2 host (tests/emu/l2host.c). */
#ifndef X87EXT_H
#define X87EXT_H
#include <math.h>
#include <stdint.h>
#include <string.h>

/* x87 80-bit <-> double, by the bits (no FP instruction: the FPU is the
 * game's state in transit) */
static inline double ext_to_double(const uint8_t *r)
{
    uint64_t m, bits;
    int e, s;
    memcpy(&m, r, 8);
    e = (r[8] | r[9] << 8) & 0x7fff;
    s = r[9] >> 7;
    if (e == 0 && m == 0)
        bits = 0;
    else if (e == 0x7fff)                       /* inf, nan */
        bits = 0x7ff0000000000000ull | ((m << 1) >> 12) | (m << 1 ? 1ull << 51 : 0);
    else {
        int de = e - 16383 + 1023;
        uint64_t frac = m >> 11, rest = m & 0x7ff;
        if (de <= 0 || de >= 0x7ff)             /* outside double's normal range: not met here */
            return (s ? -1.0 : 1.0) * ldexp((double)(m >> 11), e - 16383 - 52);
        if (rest > 0x400 || (rest == 0x400 && (frac & 1)))  /* round to nearest even */
            frac++;
        bits = ((uint64_t)de << 52) + (frac & 0x000fffffffffffffull) + ((frac >> 53) << 52);
    }
    bits |= (uint64_t)s << 63;
    {
        double d;
        memcpy(&d, &bits, 8);
        return d;
    }
}

/* tag: 0 valid, 1 zero, 2 special */
static inline int double_to_ext(double d, uint8_t *r)
{
    uint64_t bits, m;
    int e, s, x, tag = 0;
    memcpy(&bits, &d, 8);
    s = (int)(bits >> 63);
    e = (int)(bits >> 52) & 0x7ff;
    m = bits & 0x000fffffffffffffull;
    if (e == 0 && m == 0) {
        x = 0; tag = 1;
    } else if (e == 0x7ff) {
        x = 0x7fff; m = 1ull << 63 | m << 11; tag = 2;
    } else if (e == 0) {                        /* denormal double: a normal extended */
        int sh = 0;
        while (!(m & (1ull << 52))) {
            m <<= 1;
            sh++;
        }
        x = 1 - 1023 + 16383 - sh;
        m <<= 11;
    } else {
        x = e - 1023 + 16383;
        m = 1ull << 63 | m << 11;
    }
    memcpy(r, &m, 8);
    r[8] = (uint8_t)x;
    r[9] = (uint8_t)(x >> 8 | s << 7);
    return tag;
}

#endif
