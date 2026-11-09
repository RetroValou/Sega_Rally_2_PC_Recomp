/* src/game/color.c — packed colours blended, a mesh's colours faded between two
 * sets. Kernels of the readable layer (docs/readable-layer.md), included by
 * their shims (src/hle/exe/fade.c). Spec: docs/game/hle/exe/fade.md.
 *
 * A packed colour is 0xAARRGGBB; the blend works on the red, green and blue
 * fields in place (red as 0xRR0000, not shifted down). The target computes in
 * SSE single precision: each field's difference converted to float (exact,
 * below 2^24), times t in float, the product rounded to an integer to nearest,
 * ties to even (cvtss2si under the default rounding mode, the only one the
 * game runs with; the shims check it). */
#ifndef SR2_GAME_COLOR_C
#define SR2_GAME_COLOR_C
#include <math.h>
#include "game.h"

/* a float rounded to the nearest integer, ties to even, for |v| < 2^31: the
 * truncation, then the fraction (exact in float there) decides */
static inline int32_t round_nearest_even(float v)
{
    const int32_t whole = (int32_t)v;
    const float fraction = v - (float)whole;
    if (fraction > 0.5f || (fraction == 0.5f && (whole & 1)))
        return whole + 1;
    if (fraction < -0.5f || (fraction == -0.5f && (whole & 1)))
        return whole - 1;
    return whole;
}

/* each field's step of a blend: the float product (difference x t) and that
 * product rounded */
typedef struct {
    float product[3];   /* red, green, blue */
    int32_t step[3];
} color_steps;

/* exe:0x491670 color_lerp's products, any t: each field's difference (to's
 * minus from's, a signed integer) converted to float, times t */
static inline color_steps color_lerp_products(uint32_t from, uint32_t to, float t)
{
    const int32_t red = (int32_t)((to & 0xFF0000u) - (from & 0xFF0000u));
    const int32_t green = (int32_t)((to & 0xFF00u) - (from & 0xFF00u));
    const int32_t blue = (int32_t)((to & 0xFFu) - (from & 0xFFu));
    color_steps s = { { (float)red * t, (float)green * t, (float)blue * t }, { 0, 0, 0 } };
    return s;
}

/* exe:0x491670 color_lerp's arithmetic (registry exe_491670), the products
 * rounded: for |t| up to 100 (a product's magnitude then stays below
 * 0xff0000 x 100 < 2^31); a larger t is its shim's to round */
static inline color_steps color_lerp_steps(uint32_t from, uint32_t to, float t)
{
    color_steps s = color_lerp_products(from, to, t);
    for (int k = 0; k < 3; k++)
        s.step[k] = round_nearest_even(s.product[k]);
    return s;
}

/* the blended colour from its steps: each field moved by its step, the
 * carries out of a field dropped by its mask; the alpha byte left 0 */
static inline uint32_t color_from_steps(uint32_t from, const color_steps *s)
{
    return (((from & 0xFF0000u) + (uint32_t)s->step[0]) & 0xFF0000u) |
           (((from & 0xFF00u) + (uint32_t)s->step[1]) & 0xFF00u) |
           (((from & 0xFFu) + (uint32_t)s->step[2]) & 0xFFu);
}

/* exe:0x491670 color_lerp, |t| <= 100 */
static inline uint32_t color_lerp(uint32_t from, uint32_t to, float t)
{
    const color_steps s = color_lerp_steps(from, to, t);
    return color_from_steps(from, &s);
}

/* the same colour, |t| <= 100, without a branch per field: a product (a
 * float, |p| < 2^31) rounded to nearest even by the addition and the
 * subtraction of 1.5 x 2^52 in double, exact there. Equal to color_lerp on
 * 400 M random cases and the edges (2026-11-06). */
static inline int32_t round_nearest_even_by_double(double v)
{
    return (int32_t)((v + 6755399441055744.0) - 6755399441055744.0);
}
static inline uint32_t color_lerp_quick(uint32_t from, uint32_t to, float t)
{
    const int32_t red = (int32_t)((to & 0xFF0000u) - (from & 0xFF0000u));
    const int32_t green = (int32_t)((to & 0xFF00u) - (from & 0xFF00u));
    const int32_t blue = (int32_t)((to & 0xFFu) - (from & 0xFFu));
    const color_steps s = { { 0, 0, 0 },
                            { round_nearest_even_by_double((double)((float)red * t)),
                              round_nearest_even_by_double((double)((float)green * t)),
                              round_nearest_even_by_double((double)((float)blue * t)) } };
    return color_from_steps(from, &s);
}

/* exe:0x4810b0 object_color_fade's loop (registry exe_4810b0): each vertex's
 * diffuse colour becomes the blend of the two sets' colours at the same index,
 * opaque (alpha 0xff). The sets are vertex arrays of the mesh's layout; they
 * are read and written in order, one vertex at a time. |t| <= 100. */
static inline void mesh_color_fade(mesh_vertex *out, const mesh_vertex *from, const mesh_vertex *to, uint32_t count,
                                   float t)
{
    for (uint32_t i = 0; i < count; i++) {
        __builtin_prefetch(&from[i + 4]);       /* three streams, 32 bytes apart each: fetched ahead */
        __builtin_prefetch(&to[i + 4]);
        __builtin_prefetch(&out[i + 4], 1);
        out[i].diffuse = color_lerp_quick(from[i].diffuse, to[i].diffuse, t) | 0xFF000000u;
    }
}

#endif
