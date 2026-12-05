/* neon_emu.h — the few NEON intrinsics the Game HLE uses, lane by lane in
 * plain C, for the builds without NEON (the PC). The Vita compiles the real
 * ones (arm_neon.h); the PC runs the same code through these, so its traces
 * test the lane order, the masks and the writes of the NEON paths. Each
 * float operation is one IEEE single operation, as NEON's; NEON also flushes
 * denormals to zero, which these do not: the code using them takes a lane
 * only where no denormal can arise (its own guards), so both give the same
 * bits there. */
#ifndef SR2_NEON_EMU_H
#define SR2_NEON_EMU_H
#include <stdint.h>
#include <string.h>

typedef struct { float v[4]; } float32x4_t;
typedef struct { float v[2]; } float32x2_t;
typedef struct { uint32_t v[4]; } uint32x4_t;
typedef struct { uint32_t v[2]; } uint32x2_t;
typedef struct { float32x4_t val[2]; } float32x4x2_t;

#define NE_F2(name, expr)                                                   \
    static inline float32x4_t name(float32x4_t a, float32x4_t b)           \
    {                                                                       \
        float32x4_t r;                                                      \
        for (int i = 0; i < 4; i++) {                                       \
            const float x = a.v[i], y = b.v[i];                             \
            r.v[i] = (expr);                                                \
        }                                                                   \
        return r;                                                           \
    }
NE_F2(vaddq_f32, x + y)
NE_F2(vsubq_f32, x - y)
NE_F2(vmulq_f32, x * y)
#undef NE_F2

#define NE_CMP(name, expr)                                                  \
    static inline uint32x4_t name(float32x4_t a, float32x4_t b)            \
    {                                                                       \
        uint32x4_t r;                                                       \
        for (int i = 0; i < 4; i++) {                                       \
            const float x = a.v[i], y = b.v[i];                             \
            r.v[i] = (expr) ? 0xFFFFFFFFu : 0;                              \
        }                                                                   \
        return r;                                                           \
    }
NE_CMP(vceqq_f32, x == y)
NE_CMP(vcgeq_f32, x >= y)
NE_CMP(vcgtq_f32, x > y)
NE_CMP(vcleq_f32, x <= y)
NE_CMP(vcltq_f32, x < y)
#undef NE_CMP

#define NE_U2(name, expr)                                                   \
    static inline uint32x4_t name(uint32x4_t a, uint32x4_t b)              \
    {                                                                       \
        uint32x4_t r;                                                       \
        for (int i = 0; i < 4; i++) {                                       \
            const uint32_t x = a.v[i], y = b.v[i];                          \
            r.v[i] = (expr);                                                \
        }                                                                   \
        return r;                                                           \
    }
NE_U2(vandq_u32, x & y)
NE_U2(vorrq_u32, x | y)
NE_U2(vbicq_u32, x & ~y)
NE_U2(veorq_u32, x ^ y)
NE_U2(vmulq_u32, x * y)                         /* the low 32 bits of each product, as VMUL.I32 */
NE_U2(vsubq_u32, x - y)
#undef NE_U2
#define vshrq_n_u32(a, n) ({ uint32x4_t r_ = (a); for (int i_ = 0; i_ < 4; i_++) r_.v[i_] >>= (n); r_; })

static inline uint32x4_t vmvnq_u32(uint32x4_t a)
{
    for (int i = 0; i < 4; i++)
        a.v[i] = ~a.v[i];
    return a;
}
static inline uint32x4_t vbslq_u32(uint32x4_t m, uint32x4_t a, uint32x4_t b)
{
    uint32x4_t r;
    for (int i = 0; i < 4; i++)
        r.v[i] = (m.v[i] & a.v[i]) | (~m.v[i] & b.v[i]);
    return r;
}
static inline float32x4_t vmulq_n_f32(float32x4_t a, float s)
{
    for (int i = 0; i < 4; i++)
        a.v[i] = a.v[i] * s;
    return a;
}
static inline float32x4_t vabsq_f32(float32x4_t a)
{
    for (int i = 0; i < 4; i++) {
        uint32_t u;
        memcpy(&u, &a.v[i], 4);
        u &= 0x7FFFFFFFu;
        memcpy(&a.v[i], &u, 4);
    }
    return a;
}
static inline uint32x4_t vreinterpretq_u32_f32(float32x4_t a) { uint32x4_t r; memcpy(r.v, a.v, 16); return r; }
static inline float32x4_t vreinterpretq_f32_u32(uint32x4_t a) { float32x4_t r; memcpy(r.v, a.v, 16); return r; }
static inline float32x4_t vdupq_n_f32(float s) { return (float32x4_t){ { s, s, s, s } }; }
static inline uint32x4_t vdupq_n_u32(uint32_t s) { return (uint32x4_t){ { s, s, s, s } }; }
static inline float32x4_t vld1q_f32(const float *p)
{
    float32x4_t r;
    memcpy(r.v, p, 16);
    return r;
}
static inline uint32x4_t vld1q_u32(const uint32_t *p)
{
    uint32x4_t r;
    memcpy(r.v, p, 16);
    return r;
}
#define vgetq_lane_u32(a, lane) ((a).v[(lane)])
static inline void vst1q_f32(float *p, float32x4_t a) { memcpy(p, a.v, 16); }
static inline void vst1q_u32(uint32_t *p, uint32x4_t a) { memcpy(p, a.v, 16); }
static inline float32x2_t vget_low_f32(float32x4_t a) { return (float32x2_t){ { a.v[0], a.v[1] } }; }
static inline float32x2_t vget_high_f32(float32x4_t a) { return (float32x2_t){ { a.v[2], a.v[3] } }; }
static inline float32x4_t vcombine_f32(float32x2_t a, float32x2_t b) { return (float32x4_t){ { a.v[0], a.v[1], b.v[0], b.v[1] } }; }
static inline uint32x2_t vget_low_u32(uint32x4_t a) { return (uint32x2_t){ { a.v[0], a.v[1] } }; }
static inline uint32x2_t vget_high_u32(uint32x4_t a) { return (uint32x2_t){ { a.v[2], a.v[3] } }; }
static inline uint32x2_t vorr_u32(uint32x2_t a, uint32x2_t b) { return (uint32x2_t){ { a.v[0] | b.v[0], a.v[1] | b.v[1] } }; }
/* the larger of each pair: (max(a0, a1), max(b0, b1)), as VPMAX.U32 */
static inline uint32x2_t vpmax_u32(uint32x2_t a, uint32x2_t b)
{
    return (uint32x2_t){ { a.v[0] > a.v[1] ? a.v[0] : a.v[1], b.v[0] > b.v[1] ? b.v[0] : b.v[1] } };
}
#define vget_lane_u32(a, lane) ((a).v[(lane)])
/* (a0 b0 a2 b2), (a1 b1 a3 b3), as VTRN.32 */
static inline float32x4x2_t vtrnq_f32(float32x4_t a, float32x4_t b)
{
    float32x4x2_t r;
    r.val[0] = (float32x4_t){ { a.v[0], b.v[0], a.v[2], b.v[2] } };
    r.val[1] = (float32x4_t){ { a.v[1], b.v[1], a.v[3], b.v[3] } };
    return r;
}
#endif
