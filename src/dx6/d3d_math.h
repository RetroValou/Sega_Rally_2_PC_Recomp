/* d3d_math.h — the pure parts of d3d.c's semantics, with no guest memory,
 * so tests/unit/test_dx6.c checks them without the game: texel formats,
 * and Direct3D's screen and clip-volume mappings onto OpenGL clip space. */
#ifndef SR2_D3D_MATH_H
#define SR2_D3D_MATH_H
#include <stdint.h>

/* Direct3D samples pixels at integer coordinates, OpenGL at halves. For
 * pre-transformed vertices wined3d (ddraw asks it for integer pixel
 * centres) maps x to 2x/W + (63/64 - W)/W, then divides by rhw: the samples
 * fall 1/128 of a pixel past the integer, never on a texel boundary of a
 * 1:1 tile. Done here with its operations in its order (RECORDS
 * pixel-identical, MODE SELECT's gap halved; the publisher logo's grew: an open
 * question, study/questions.md, 2026-10-31). */
#define D3D_TL_CENTRE (63.0f / 64.0f)
/* untransformed vertices: the half pixel that matched the oracle best (the
 * race shot of probe: 514 pixels differ; 63/128 and 65/128 in x and y,
 * every combination, 36 679 to 37 169; 2026-10-31) */
#define D3D_HALF 0.5f

/* a channel to 8 bits by bit replication ((v << 3) | (v >> 2) for 5 bits), as
 * wined3d expands 1555, 4444 and 565 textures for the oracle; v * 255 / max
 * rounded differs by one on some values (24 of 31: 198, not 197). No mask:
 * opaque. */
static inline uint32_t d3d_channel(uint32_t px, uint32_t mask)
{
    if (!mask)
        return 255;
    uint32_t shift = (uint32_t)__builtin_ctz(mask), bits = (uint32_t)__builtin_popcount(mask);
    uint32_t v = (px & mask) >> shift, r = 0;
    if (bits >= 8)
        return v >> (bits - 8);
    for (int at = 8 - (int)bits; at > -(int)bits; at -= (int)bits)
        r |= at >= 0 ? v << at : v >> -at;
    return r & 255;
}

/* an 8-bit channel into a mask's bits, rounded */
static inline uint32_t d3d_pack(uint32_t v, uint32_t mask)
{
    if (!mask)
        return 0;
    uint32_t shift = (uint32_t)__builtin_ctz(mask), max = mask >> shift;
    return ((v * max + 127) / 255) << shift;
}

/* a pre-transformed vertex (screen pixels x, y, depth z, 1/w) of a W x H
 * target to GL clip space (y up) */
static inline void d3d_tl_clip(const float in[4], float W, float H, float out[4])
{
    float xs = 2.0f / W, xo = (D3D_TL_CENTRE - W) / W;
    float ys = 2.0f / -H, yo = (D3D_TL_CENTRE - H) / -H;
    volatile float c[3];                            /* each product and sum rounded to float, no fused multiply-add */
    c[0] = in[0] * xs;
    c[0] = c[0] + xo;
    c[1] = in[1] * ys;
    c[1] = c[1] + yo;
    c[2] = in[2] * 2.0f;
    c[2] = c[2] - 1.0f;
    if (in[3] != 0) {
        out[0] = c[0] / in[3];
        out[1] = c[1] / in[3];
        out[2] = c[2] / in[3];
        out[3] = 1.0f / in[3];
    } else {
        out[0] = c[0], out[1] = c[1], out[2] = c[2], out[3] = 1.0f;
    }
}

/* Direct3D clip coordinates c (after world x view x projection) to GL clip
 * space: the viewport's clip volume [cx, cx + cw] x [cy - ch, cy] onto its
 * rectangle (vx, vy, vw, vh; target pixels, y down), linear in c, z from
 * 0..w to -w..w (the depth range does min z / max z) */
static inline void d3d_viewport_clip(const float c[4], float vx, float vy, float vw, float vh, const float clip[4],
                                     float W, float H, float out[4])
{
    float sx = 2.0f / W, sy = 2.0f / H, px = vx + D3D_HALF, py = vy + D3D_HALF;
    out[0] = (px * sx - 1.0f) * c[3] + (c[0] - clip[0] * c[3]) / clip[2] * vw * sx;
    out[1] = (1.0f - py * sy) * c[3] - (clip[1] * c[3] - c[1]) / clip[3] * vh * sy;
    out[2] = 2.0f * c[2] - c[3];
    out[3] = c[3];
}

#endif
