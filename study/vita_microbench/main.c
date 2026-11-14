/* vita_microbench — small measurements on the PS Vita, apart from the game (owner, 2026-11-14:
 * « a special build to test the ideas, not a SEGA Rally build »). Each test answers a doubt met
 * while optimising the port (study/arcade-v2-town.md); nothing of the game is in it. The results
 * go to ux0:data/sr2/microbench.txt, one line each, then the app exits. The game's thread runs
 * on core 0 and the render thread on core 1: the tests run on core 0, their second threads on
 * core 1, at the game's clocks (444/222/222/166 MHz). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <arm_neon.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/dmac.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/io/stat.h>
#include <time.h>

static FILE *out;
static volatile uint64_t sink;                  /* results consumed, so nothing is optimised away */

static uint64_t now_us(void) { return sceKernelGetProcessTimeWide(); }
#define LOG(...) do { fprintf(out, __VA_ARGS__); fflush(out); } while (0)

/* ---- copies ---------------------------------------------------------------------------- */
static void copy_neon(uint8_t *d, const uint8_t *s, size_t n, int pf)
{
    size_t o = 0;
    for (; o + 64 <= n; o += 64) {
        if (pf)
            __builtin_prefetch(s + o + pf);
        const uint8x16_t a = vld1q_u8(s + o), b = vld1q_u8(s + o + 16), c = vld1q_u8(s + o + 32), e = vld1q_u8(s + o + 48);
        vst1q_u8(d + o, a), vst1q_u8(d + o + 16, b), vst1q_u8(d + o + 32, c), vst1q_u8(d + o + 48, e);
    }
    for (; o + 8 <= n; o += 8) {
        uint64_t w;
        __builtin_memcpy(&w, s + o, 8);
        __builtin_memcpy(d + o, &w, 8);
    }
    for (; o < n; o++)
        d[o] = s[o];
}

#define BIG (8u << 20)
static uint8_t *src, *dst;

/* ns a copy of n bytes by `way`: 0 memcpy (newlib: sceClibMemcpy), 1 NEON + pld 256, 2 NEON no pld,
 * 3 sceDmacMemcpy; cold: each copy from bytes not touched for 8 MB */
static double copy_ns(int way, size_t n, int cold)
{
    const unsigned reps = (unsigned)((16u << 20) / n);
    size_t so = 0, d0 = 0;
    const uint64_t t0 = now_us();
    for (unsigned i = 0; i < reps; i++) {
        const uint8_t *s = src + (cold ? so : 0);
        uint8_t *d = dst + d0;
        if (way == 0)
            memcpy(d, s, n);
        else if (way == 1)
            copy_neon(d, s, n, 256);
        else if (way == 2)
            copy_neon(d, s, n, 0);
        else
            sceDmacMemcpy(d, s, n);
        if (cold && (so += n + 64) + n > BIG)
            so = 0;
        if ((d0 += 64) + n > (1u << 20))
            d0 = 0;
    }
    return (double)(now_us() - t0) * 1000.0 / reps;
}

static void test_copies(void)
{
    static const size_t sizes[] = { 32, 96, 256, 1024, 4096, 16384, 65536, 262144 };
    LOG("\n# 1. copies, ns a copy (memcpy = sceClibMemcpy; neon = 64 B a loop; dmac = sceDmacMemcpy)\n");
    LOG("#  bytes | memcpy warm | neon+pld warm | neon warm | memcpy cold | neon+pld cold | neon cold | dmac cold\n");
    for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
        const size_t n = sizes[k];
        LOG("%8u | %10.1f | %10.1f | %10.1f | %10.1f | %10.1f | %10.1f | %10.1f\n", (unsigned)n, copy_ns(0, n, 0),
            copy_ns(1, n, 0), copy_ns(2, n, 0), copy_ns(0, n, 1), copy_ns(1, n, 1), copy_ns(2, n, 1),
            n >= 4096 ? copy_ns(3, n, 1) : 0.0);
    }
}

/* ---- comparisons (the frozen copies' check) ---------------------------------------------- */
static int eq_neon(const uint8_t *a, const uint8_t *b, size_t n, int pf)
{
    size_t o = 0;
    for (; o + 64 <= n; o += 64) {
        if (pf)
            __builtin_prefetch(a + o + pf), __builtin_prefetch(b + o + pf);
        uint32x4_t d = veorq_u32(vld1q_u32((const uint32_t *)(a + o)), vld1q_u32((const uint32_t *)(b + o)));
        d = vorrq_u32(d, veorq_u32(vld1q_u32((const uint32_t *)(a + o + 16)), vld1q_u32((const uint32_t *)(b + o + 16))));
        d = vorrq_u32(d, veorq_u32(vld1q_u32((const uint32_t *)(a + o + 32)), vld1q_u32((const uint32_t *)(b + o + 32))));
        d = vorrq_u32(d, veorq_u32(vld1q_u32((const uint32_t *)(a + o + 48)), vld1q_u32((const uint32_t *)(b + o + 48))));
        const uint32x2_t m = vorr_u32(vget_low_u32(d), vget_high_u32(d));
        if (vget_lane_u32(vpmax_u32(m, m), 0))
            return 0;
    }
    return o == n || !memcmp(a + o, b + o, n - o);
}

static double cmp_ns(int way, size_t n, int cold, int pf)
{
    const unsigned reps = (unsigned)((16u << 20) / n);
    size_t so = 0;
    int r = 0;
    const uint64_t t0 = now_us();
    for (unsigned i = 0; i < reps; i++) {
        const uint8_t *a = src + (cold ? so : 0), *b = src + BIG / 2 + (cold ? so : 0);
        r += way == 0 ? !memcmp(a, b, n) : way == 1 ? sceClibMemcmp(a, b, n) == 0 : eq_neon(a, b, n, pf);
        if (cold && (so += n + 64) + n > BIG / 2)
            so = 0;
    }
    sink += (uint64_t)r;
    return (double)(now_us() - t0) * 1000.0 / reps;
}

static void test_compares(void)
{
    static const size_t sizes[] = { 256, 1024, 4096, 16384, 65536 };
    LOG("\n# 2. equal-bytes compares, ns a compare of equal blocks (memcmp = newlib's C; clib = sceClibMemcmp; neon+pld 256)\n");
    LOG("#  bytes | memcmp warm | clib warm | neon warm | memcmp cold | clib cold | neon cold\n");
    for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
        const size_t n = sizes[k];
        LOG("%8u | %10.1f | %10.1f | %10.1f | %10.1f | %10.1f | %10.1f\n", (unsigned)n, cmp_ns(0, n, 0, 256),
            cmp_ns(1, n, 0, 256), cmp_ns(2, n, 0, 256), cmp_ns(0, n, 1, 256), cmp_ns(1, n, 1, 256), cmp_ns(2, n, 1, 256));
    }
    LOG("\n# 3. prefetch distance, NEON compare of 64 KB blocks, cold, ns\n#  pld bytes | ns\n");
    static const int pfs[] = { 0, 64, 128, 256, 512, 1024, 2048 };
    for (size_t k = 0; k < sizeof pfs / sizeof pfs[0]; k++)
        LOG("%8d | %10.1f\n", pfs[k], cmp_ns(2, 65536, 1, pfs[k]));
}

/* ---- hashes (the lit meshes' probation) ---------------------------------------------------- */
static uint64_t hash64(const uint8_t *p, size_t n)       /* the former fz_hash: 64-bit multiplies */
{
    uint64_t h = 0xcbf29ce484222325ull ^ n;
    for (size_t i = 0; i + 8 <= n; i += 8) {
        uint64_t w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    return h;
}
static uint64_t hash_neon(const uint8_t *p, size_t n)    /* the new one: four 32-bit lanes */
{
    uint32x4_t h = vdupq_n_u32(0x811C9DC5u ^ (uint32_t)n);
    const uint32x4_t k = vdupq_n_u32(0x01000193u);
    for (size_t o = 0; o + 16 <= n; o += 16) {
        h = vmulq_u32(veorq_u32(h, vld1q_u32((const uint32_t *)(p + o))), k);
        h = veorq_u32(h, vshrq_n_u32(h, 15));
    }
    return ((uint64_t)(vgetq_lane_u32(h, 0) ^ vgetq_lane_u32(h, 2)) << 32) | (vgetq_lane_u32(h, 1) ^ vgetq_lane_u32(h, 3));
}
static void test_hashes(void)
{
    LOG("\n# 4. hashes of a block, ns (64-bit FNV-like as the former fz_hash, NEON 4 x 32-bit)\n#  bytes | hash64 warm | neon warm | hash64 cold | neon cold\n");
    static const size_t sizes[] = { 256, 1024, 4096, 16384 };
    for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
        const size_t n = sizes[k];
        double r[4];
        for (int way = 0; way < 4; way++) {
            const unsigned reps = (unsigned)((8u << 20) / n);
            size_t so = 0;
            uint64_t acc = 0;
            const uint64_t t0 = now_us();
            for (unsigned i = 0; i < reps; i++) {
                const uint8_t *p = src + (way >= 2 ? so : 0);
                acc += (way & 1) ? hash_neon(p, n) : hash64(p, n);
                if (way >= 2 && (so += n + 64) + n > BIG)
                    so = 0;
            }
            sink += acc;
            r[way] = (double)(now_us() - t0) * 1000.0 / reps;
        }
        LOG("%8u | %10.1f | %10.1f | %10.1f | %10.1f\n", (unsigned)n, r[0], r[1], r[2], r[3]);
    }
}

/* ---- clocks (the bench's laps) --------------------------------------------------------------- */
static void test_clocks(void)
{
    const unsigned n = 200000;
    uint64_t acc = 0, t0;
    LOG("\n# 5. a clock read, ns\n");
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        acc += sceKernelGetProcessTimeWide();
    LOG("sceKernelGetProcessTimeWide | %.1f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        acc += sceKernelGetProcessTimeLow();
    LOG("sceKernelGetProcessTimeLow | %.1f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        acc += sceKernelGetSystemTimeWide();
    LOG("sceKernelGetSystemTimeWide | %.1f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        acc += (uint64_t)ts.tv_nsec;
    }
    LOG("clock_gettime(MONOTONIC) | %.1f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++) {
        SceRtcTick t;
        sceRtcGetCurrentTick(&t);
        acc += t.tick;
    }
    LOG("sceRtcGetCurrentTick | %.1f\n", (double)(now_us() - t0) * 1000.0 / n);
    sink += acc;
}

/* ---- calls (the lifted code's calls into the host) -------------------------------------------- */
typedef uint32_t (*fn_t)(uint32_t);
__attribute__((noinline)) static uint32_t leaf(uint32_t x) { return x * 3u + 1u; }
static fn_t table[64];
__attribute__((noinline)) static fn_t lookup(uint32_t va)         /* a dispatch: a table read by a hash */
{
    return table[(va ^ (va >> 7)) & 63];
}
static volatile uint32_t g_regs[8];             /* registers through memory, as the lift's globals */
__attribute__((noinline)) static void shim(void) /* a shim: arguments from the guest's « stack », result back */
{
    g_regs[0] = leaf(g_regs[1]);
}
static void test_calls(void)
{
    for (int i = 0; i < 64; i++)
        table[i] = leaf;
    const unsigned n = 2000000;
    uint32_t x = 1;
    uint64_t t0;
    LOG("\n# 6. a call, ns (direct; through a pointer; a lookup then the pointer; a shim through memory registers; an import, sceClibMemset of 0 bytes)\n");
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        x = leaf(x);
    LOG("direct | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    fn_t volatile fp = leaf;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        x = fp(x);
    LOG("pointer | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        x = lookup(x)(x);
    LOG("lookup + pointer | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++) {
        g_regs[1] = x;
        shim();
        x = g_regs[0];
    }
    LOG("shim through memory | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        sceClibMemset(dst, (int)x & 1, 0);
    LOG("import (sceClibMemset 0 B) | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    sink += x;
}

/* ---- arithmetic -------------------------------------------------------------------------------- */
static void test_arith(void)
{
    const unsigned n = 4000000;
    volatile uint32_t d32 = 7, a32 = 0x12345678;
    volatile uint64_t d64 = 0x100000001b3ull;
    volatile double dd = 1.0000001, fd = 3.5;
    volatile float ff = 1.0000001f, gf = 3.5f;
    uint64_t acc = 0, t0;
    LOG("\n# 7. arithmetic, ns an operation (dependent chain)\n");
    uint32_t u = a32;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        u = u / d32 + 0x9E3779B9u;
    LOG("uint32 division (__aeabi_uidiv) | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        u = u * 0x01000193u + 1u;
    LOG("uint32 multiply | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    uint64_t v = a32;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        v = v * d64 + 1u;
    LOG("uint64 multiply | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    double x = fd;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        x = x * dd + 0.5;
    LOG("double multiply-add | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    float y = gf;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        y = y * ff + 0.5f;
    LOG("float multiply-add | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    x = fd;
    t0 = now_us();
    for (unsigned i = 0; i < n / 4; i++)
        x = x / dd + 0.5;
    LOG("double division | %.2f\n", (double)(now_us() - t0) * 1000.0 / (n / 4));
    y = gf;
    t0 = now_us();
    for (unsigned i = 0; i < n / 4; i++)
        y = y / ff + 0.5f;
    LOG("float division | %.2f\n", (double)(now_us() - t0) * 1000.0 / (n / 4));
    x = fd;
    t0 = now_us();
    for (unsigned i = 0; i < n / 4; i++)
        x = sqrt(x) + 1.5;
    LOG("double sqrt | %.2f\n", (double)(now_us() - t0) * 1000.0 / (n / 4));
    y = gf;
    t0 = now_us();
    for (unsigned i = 0; i < n / 4; i++)
        y = sqrtf(y) + 1.5f;
    LOG("float sqrt | %.2f\n", (double)(now_us() - t0) * 1000.0 / (n / 4));
    acc += u + v + (uint64_t)x + (uint64_t)y;
    /* unaligned 32-bit loads (guest data), through memcpy as the lift reads them */
    uint32_t s = 0;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++) {
        uint32_t w;
        memcpy(&w, src + ((i * 4u) & 0xFFFF), 4);
        s += w;
    }
    LOG("aligned 32-bit load | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    t0 = now_us();
    for (unsigned i = 0; i < n; i++) {
        uint32_t w;
        memcpy(&w, src + 1 + ((i * 4u) & 0xFFFF), 4);
        s += w;
    }
    LOG("unaligned 32-bit load | %.2f\n", (double)(now_us() - t0) * 1000.0 / n);
    sink += acc + s;
}

/* ---- 32-bit division through the VFP (the Cortex-A9 has no integer divider) --------------------- */
/* a / b for 32-bit unsigned a, b (b not 0): the double quotient rounded to nearest may exceed the
 * true one by its last place when a/b is just under an integer, so it is truncated and corrected
 * once by a multiply. Exact for every 32-bit pair (checked below against __aeabi_uidiv). */
static inline uint32_t udiv_vfp(uint32_t a, uint32_t b)
{
    uint32_t q = (uint32_t)((double)a / (double)b);
    if ((uint64_t)q * b > a)
        q--;
    return q;
}
static inline int32_t sdiv_vfp(int32_t a, int32_t b)   /* x86 idiv's truncation; INT_MIN / -1 left out */
{
    int32_t q = (int32_t)((double)a / (double)b);
    const int64_t p = (int64_t)q * b;
    if (a >= 0 ? p > a : p < a)
        q += (a >= 0) == (b > 0) ? -1 : 1;
    return q;
}
static void test_division(void)
{
    LOG("\n# 10. 32-bit division: __aeabi_uidiv / idivmod against the VFP's double with a correction, ns; and the check\n");
    const unsigned n = 2000000;
    volatile uint32_t vb = 7;
    uint32_t u = 0x12345678u, w = 0x12345678u, bad = 0;
    uint64_t t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        u = u / (vb + (i & 15)) + 0x9E3779B9u;
    const double t_soft = (double)(now_us() - t0) * 1000.0 / n;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        w = udiv_vfp(w, vb + (i & 15)) + 0x9E3779B9u;
    const double t_vfp = (double)(now_us() - t0) * 1000.0 / n;
    LOG("unsigned: __aeabi_uidiv %.2f | vfp %.2f | same chain %s\n", t_soft, t_vfp, u == w ? "yes" : "NO");
    volatile int32_t sb = -7;
    int32_t a = 0x12345678, c = 0x12345678;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        a = a / (sb - (int32_t)(i & 15)) * 3 + 0x1234567;
    const double s_soft = (double)(now_us() - t0) * 1000.0 / n;
    t0 = now_us();
    for (unsigned i = 0; i < n; i++)
        c = sdiv_vfp(c, sb - (int32_t)(i & 15)) * 3 + 0x1234567;
    const double s_vfp = (double)(now_us() - t0) * 1000.0 / n;
    LOG("signed: __aeabi_idiv %.2f | vfp %.2f | same chain %s\n", s_soft, s_vfp, a == c ? "yes" : "NO");
    /* exactness over hard pairs: near-integer quotients, the extremes, random ones */
    uint32_t x = 0x2545F491u;
    unsigned checked = 0;
    for (unsigned i = 0; i < 4000000; i++) {
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        uint32_t b = (i & 3) == 0 ? (x | 1) : (i & 3) == 1 ? (x >> (i % 31)) | 1 : (i & 3) == 2 ? 0xFFFFFFFFu - (i & 255) : (i % 65535) + 1;
        uint32_t aa = (i & 7) == 0 ? 0xFFFFFFFFu - (i & 1023) : (i & 7) == 1 ? b * (x % (0xFFFFFFFFu / b + 1)) - 1 : x * 2654435761u;
        if (udiv_vfp(aa, b) != aa / b)
            bad++;
        const int32_t sa = (int32_t)aa, sbb = (int32_t)b;
        if (sbb != 0 && !(sa == (int32_t)0x80000000 && sbb == -1) && sdiv_vfp(sa, sbb) != sa / sbb)
            bad++;
        checked++;
    }
    LOG("pairs checked %u, wrong %u\n", checked, bad);
}

/* ---- two cores: the shared cache, the hand-over ------------------------------------------------ */
static volatile int stop_noise;
static int noise_kind;
static int noise_thread(SceSize args, void *argp)
{
    (void)args, (void)argp;
    uint8_t *buf = malloc(BIG);
    if (!buf)
        return 0;
    memset(buf, 1, BIG);
    const size_t span = noise_kind == 1 ? BIG : (256u << 10);
    while (!stop_noise) {
        for (size_t o = 0; o + 4096 <= span; o += 4096)
            memcpy(buf + ((o + 4096) % span), buf + o, 4096);
    }
    free(buf);
    return 0;
}

static double core0_work(void)                  /* a pointer walk over 384 KB, as game data: µs */
{
    const size_t n = (384u << 10) / 4;
    uint32_t *a = (uint32_t *)dst, i = 0, acc = 0;
    for (size_t k = 0; k < n; k++)
        a[k] = (uint32_t)((k * 2654435761u) % n);
    const uint64_t t0 = now_us();
    for (unsigned r = 0; r < 4000000; r++)
        i = a[i] ^ (r & 1), acc += i;
    sink += acc;
    return (double)(now_us() - t0);
}

static void test_cores(void)
{
    LOG("\n# 8. core 0's work (a 384 KB pointer walk, 4 M steps) with core 1 idle, streaming 8 MB, streaming 256 KB: µs\n");
    const double alone = core0_work();
    double with[2];
    for (int kind = 1; kind <= 2; kind++) {
        stop_noise = 0, noise_kind = kind;
        SceUID t = sceKernelCreateThread("noise", noise_thread, 0x10000100, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
        sceKernelStartThread(t, 0, NULL);
        sceKernelDelayThread(20000);
        with[kind - 1] = core0_work();
        stop_noise = 1;
        sceKernelWaitThreadEnd(t, NULL, NULL);
        sceKernelDeleteThread(t);
    }
    LOG("alone %.0f | core 1 streaming 8 MB %.0f (%+.1f %%) | core 1 streaming 256 KB %.0f (%+.1f %%)\n", alone, with[0],
        100.0 * (with[0] / alone - 1), with[1], 100.0 * (with[1] / alone - 1));
}

static SceUID sem_a, sem_b;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static volatile int turn, pong_n;
static int pong_sema(SceSize args, void *argp)
{
    (void)args, (void)argp;
    for (int i = 0; i < pong_n; i++) {
        sceKernelWaitSema(sem_a, 1, NULL);
        sceKernelSignalSema(sem_b, 1);
    }
    return 0;
}
static void *pong_cond(void *argp)
{
    (void)argp;
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1);
    for (int i = 0; i < pong_n; i++) {
        pthread_mutex_lock(&mx);
        while (turn != 1)
            pthread_cond_wait(&cv, &mx);
        turn = 0;
        pthread_cond_signal(&cv);
        pthread_mutex_unlock(&mx);
    }
    return NULL;
}
static int pong_spin(SceSize args, void *argp)
{
    (void)args, (void)argp;
    for (int i = 0; i < pong_n; i++) {
        while (__atomic_load_n(&turn, __ATOMIC_ACQUIRE) != 1)
            ;
        __atomic_store_n(&turn, 0, __ATOMIC_RELEASE);
    }
    return 0;
}
static void test_handover(void)
{
    LOG("\n# 9. a round trip core 0 -> core 1 -> core 0, µs (semaphores; pthread condition; a spin on a flag)\n");
    pong_n = 20000;
    sem_a = sceKernelCreateSema("a", 0, 0, 1, NULL), sem_b = sceKernelCreateSema("b", 0, 0, 1, NULL);
    SceUID t = sceKernelCreateThread("pong", pong_sema, 0x10000100, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    sceKernelStartThread(t, 0, NULL);
    uint64_t t0 = now_us();
    for (int i = 0; i < pong_n; i++) {
        sceKernelSignalSema(sem_a, 1);
        sceKernelWaitSema(sem_b, 1, NULL);
    }
    LOG("semaphores | %.2f\n", (double)(now_us() - t0) / pong_n);
    sceKernelWaitThreadEnd(t, NULL, NULL), sceKernelDeleteThread(t);
    turn = 0;
    pthread_t pt;                               /* pthread calls from a pthread (a kernel thread crashed them, run 1) */
    pthread_create(&pt, NULL, pong_cond, NULL);
    t0 = now_us();
    for (int i = 0; i < pong_n; i++) {
        pthread_mutex_lock(&mx);
        turn = 1;
        pthread_cond_signal(&cv);
        while (turn != 0)
            pthread_cond_wait(&cv, &mx);
        pthread_mutex_unlock(&mx);
    }
    LOG("pthread condition | %.2f\n", (double)(now_us() - t0) / pong_n);
    pthread_join(pt, NULL);
    turn = 0;
    t = sceKernelCreateThread("pongs", pong_spin, 0x10000100, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    sceKernelStartThread(t, 0, NULL);
    t0 = now_us();
    for (int i = 0; i < pong_n; i++) {
        __atomic_store_n(&turn, 1, __ATOMIC_RELEASE);
        while (__atomic_load_n(&turn, __ATOMIC_ACQUIRE) != 0)
            ;
    }
    LOG("spin on a flag | %.2f\n", (double)(now_us() - t0) / pong_n);
    sceKernelWaitThreadEnd(t, NULL, NULL), sceKernelDeleteThread(t);
}

int main(void)
{
    sceIoMkdir("ux0:data/sr2", 0777);
    out = fopen("ux0:data/sr2/microbench.txt", "w");
    if (!out)
        sceKernelExitProcess(1);
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_0);
    LOG("# vita_microbench (study/vita_microbench), clocks MHz: arm %d bus %d gpu %d\n", scePowerGetArmClockFrequency(),
        scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());
    src = malloc(BIG), dst = malloc(1u << 20);
    if (!src || !dst) {
        LOG("out of memory\n");
        sceKernelExitProcess(1);
    }
    memset(src, 0x5a, BIG), memset(dst, 0, 1u << 20);
    const uint64_t t0 = now_us();
    test_clocks();
    test_calls();
    test_arith();
    test_division();
    test_copies();
    test_compares();
    test_hashes();
    test_cores();
    test_handover();
    LOG("\n# done in %.1f s (sink %llu)\n", (double)(now_us() - t0) / 1e6, (unsigned long long)(sink & 1));
    fclose(out);
    sceKernelExitProcess(0);
    return 0;
}
