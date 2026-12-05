/* test_dx6.c — the pure parts of src/dx6's rendering semantics
 * (src/dx6/d3d_math.h), without the game: texel expansion as wined3d does
 * it, packing back, and the screen and clip-volume mappings onto OpenGL
 * clip space. */
#include <math.h>
#include <stdio.h>
#include "d3d_math.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int near(float a, float b) { return fabsf(a - b) <= 1e-5f * (1.0f + fabsf(b)); }

int main(void)
{
    /* bit replication: (v << 3) | (v >> 2) for 5 bits, v * 17 for 4, (v << 2) | (v >> 4) for 6 */
    for (uint32_t v = 0; v < 32; v++)
        CHECK(d3d_channel(v << 10, 0x7c00) == ((v << 3) | (v >> 2)), "5-bit %u", v);
    CHECK(d3d_channel(24u << 10, 0x7c00) == 198, "24 of 31 is 198, not round(24 * 255 / 31) = 197");
    for (uint32_t v = 0; v < 16; v++)
        CHECK(d3d_channel(v << 12, 0xf000) == v * 17, "4-bit %u", v);
    for (uint32_t v = 0; v < 64; v++)
        CHECK(d3d_channel(v << 5, 0x7e0) == ((v << 2) | (v >> 4)), "6-bit %u", v);
    CHECK(d3d_channel(0x8000, 0x8000) == 255 && d3d_channel(0, 0x8000) == 0, "1-bit alpha");
    CHECK(d3d_channel(0x12345678, 0) == 255, "no mask: opaque");
    for (uint32_t v = 0; v < 256; v++)
        CHECK(d3d_channel(v << 16, 0xff0000) == v && d3d_pack(v, 0xff0000) == v << 16, "8-bit %u", v);
    for (uint32_t v = 0; v < 32; v++)                   /* packing what was expanded gives it back */
        CHECK(d3d_pack(d3d_channel(v << 10, 0x7c00), 0x7c00) == v << 10, "5-bit round trip %u", v);

    /* pre-transformed: pixel x lands at x + 63/128 of the window (1/128 past
     * the D3D integer centre once GL's half is taken), w = 1/rhw */
    float in[4] = { 100.0f, 50.0f, 0.25f, 0.5f }, o[4];
    d3d_tl_clip(in, 640, 480, o);
    CHECK(near(o[3], 2.0f), "w %g", o[3]);
    CHECK(near((o[0] / o[3] + 1.0f) * 320.0f, 100.0f + 63.0f / 128.0f), "x %g", (o[0] / o[3] + 1.0f) * 320.0f);
    CHECK(near((1.0f - o[1] / o[3]) * 240.0f, 50.0f + 63.0f / 128.0f), "y %g", (1.0f - o[1] / o[3]) * 240.0f);
    CHECK(near(o[2] / o[3], -0.5f), "z %g", o[2] / o[3]);

    /* clip volume: the game's (-1, 0.75, 2, 1.5) on a 640x480 viewport */
    const float clip[4] = { -1.0f, 0.75f, 2.0f, 1.5f };
    float c[4] = { -1.0f * 4, 0.75f * 4, 0.5f * 4, 4.0f };       /* the volume's top left corner, w = 4 */
    d3d_viewport_clip(c, 0, 0, 640, 480, clip, 640, 480, o);
    CHECK(near((o[0] / o[3] + 1.0f) * 320.0f, 0.5f) && near((1.0f - o[1] / o[3]) * 240.0f, 0.5f),
          "corner at %g, %g", (o[0] / o[3] + 1.0f) * 320.0f, (1.0f - o[1] / o[3]) * 240.0f);
    CHECK(near(o[2] / o[3], 0.0f) && near(o[3], 4.0f), "depth 0.5 is GL's 0, w kept");
    float c2[4] = { 0.25f, -0.375f, 0, 1 };                        /* a point inside, w = 1 */
    d3d_viewport_clip(c2, 0, 0, 640, 480, clip, 640, 480, o);
    CHECK(near((o[0] + 1.0f) * 320.0f, 400.5f) && near((1.0f - o[1]) * 240.0f, 360.5f),
          "inside at %g, %g", (o[0] + 1.0f) * 320.0f, (1.0f - o[1]) * 240.0f);
    /* a sub-viewport with its own volume (the attract's car close-ups) */
    const float zoom[4] = { -0.2f, 0.15f, 0.4f, 0.3f };
    float c3[4] = { 0.2f, -0.15f, 0, 1 };                          /* the volume's bottom right */
    d3d_viewport_clip(c3, 100, 50, 200, 150, zoom, 640, 480, o);
    CHECK(near((o[0] + 1.0f) * 320.0f, 300.5f) && near((1.0f - o[1]) * 240.0f, 200.5f),
          "zoomed corner at %g, %g", (o[0] + 1.0f) * 320.0f, (1.0f - o[1]) * 240.0f);

    printf("test_dx6: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
