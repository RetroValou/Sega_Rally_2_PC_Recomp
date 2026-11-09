/* test_color.c — the colour kernels of the readable layer (src/game/color.c)
 * against the C library: a product rounded by lrintf in the default rounding
 * mode (to nearest, ties to even) is what cvtss2si gives the target. Random
 * colours and t in [-100, 100], the ties (products ending in .5) and the
 * edges of t; the quick form against the exact one. No game data (rules.md #27). */
#include <fenv.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#define GUEST_PTR(a) ((void *)(uintptr_t)(a))
#include "color.c"

static uint32_t reference(uint32_t from, uint32_t to, float t)
{
    uint32_t out = 0;
    const uint32_t mask[3] = { 0xFF0000u, 0xFF00u, 0xFFu };
    for (int k = 0; k < 3; k++) {
        const int32_t d = (int32_t)((to & mask[k]) - (from & mask[k]));
        const float p = (float)d * t;
        out |= ((from & mask[k]) + (uint32_t)(int32_t)lrintf(p)) & mask[k];
    }
    return out;
}

static uint64_t state = 0x9e3779b97f4a7c15ull;
static uint32_t next(void)
{
    state ^= state << 13, state ^= state >> 7, state ^= state << 17;
    return (uint32_t)(state >> 16);
}

int main(void)
{
    fesetround(FE_TONEAREST);
    uint64_t cases = 0, bad = 0;
    const float edges[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, -0.5f, 100.0f, -100.0f, 1.0f / 3.0f, 0.25f, 0.75f, 1e-30f };
    for (int i = 0; i < 4000000; i++) {
        const uint32_t a = next(), b = next();
        float t;
        if (i % 4 == 0)
            t = edges[next() % (sizeof edges / sizeof *edges)];
        else if (i % 4 == 1)                    /* ties: t = n / 2^k, products with a .5 */
            t = (float)((int32_t)(next() % 401) - 200) / (float)(1u << (next() % 9));
        else
            t = ((float)next() / 4294967296.0f * 200.0f - 100.0f) * ((i & 8) ? 1.0f : 0.01f);
        if (fabsf(t) > 100.0f)
            continue;
        const uint32_t r = reference(a, b, t);
        cases++;
        if (color_lerp(a, b, t) != r || color_lerp_quick(a, b, t) != r) {
            if (bad++ < 5)
                printf("differ: %08x %08x t=%a ref %08x exact %08x quick %08x\n", a, b, (double)t, r, color_lerp(a, b, t),
                       color_lerp_quick(a, b, t));
        }
    }
    mesh_vertex from[3] = { { .diffuse = 0x00102030u }, { .diffuse = 0xffffffffu }, { .diffuse = 0 } };
    mesh_vertex to[3] = { { .diffuse = 0x00ffffffu }, { .diffuse = 0 }, { .diffuse = 0x00808080u } };
    mesh_vertex out[3] = { { .specular = 7 }, { .specular = 7 }, { .specular = 7 } };
    mesh_color_fade(out, from, to, 3, 0.5f);
    for (int k = 0; k < 3; k++)
        if (out[k].diffuse != (reference(from[k].diffuse, to[k].diffuse, 0.5f) | 0xFF000000u) || out[k].specular != 7)
            bad++, printf("mesh_color_fade: vertex %d\n", k);
    printf("color kernels: %llu cases, %llu differ\n", (unsigned long long)cases, (unsigned long long)bad);
    return bad != 0;
}
