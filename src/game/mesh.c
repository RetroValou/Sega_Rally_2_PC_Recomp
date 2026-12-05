/* src/game/mesh.c — the game's writers of a mesh's vertices: texture coordinates set from pairs,
 * one colour or an alpha for every vertex, the colours blended between two sets, the colours
 * capped by a light, the positions blended between two key frames, a three-vertex mesh's corners.
 * Kernels of the readable layer (docs/readable-layer.md), included by their shims
 * (src/hle/exe/writers.c, src/hle/Champagn/writers.c). Spec: docs/game/hle/exe/writers.md,
 * docs/game/hle/Champagn/writers.md. Each writes only the vertex fields its header names; the
 * shims tell src/dx6's freeze what was written (d3d_vertices_written, d3d_vertices_mobile,
 * d3d_fade_hint). */
#ifndef SR2_GAME_MESH_C
#define SR2_GAME_MESH_C
#include <string.h>
#include "game.h"
#include "color.c"

/* exe:0x459610 mesh_uv_set, exe:0x482080 gate_uv_set, Champagn:0x10006f20 podium_quad_uv and
 * the loop of Champagn:0x10004720 (registry exe_459610, exe_482080, Champagn_10006f20,
 * Champagn_10004720): each of the `count` vertices gets the next pair of words (u, v) as its
 * texture coordinates. Copied as 32-bit words (the game moves them through integer registers: a
 * NaN's bits stay). Writes the vertices' +0x18, +0x1c; reads the pairs in order. */
static inline void mesh_set_texture_coordinates(mesh_vertex *v, uint32_t count, const guest_u32 *pairs)
{
    for (uint32_t i = 0; i < count; i++)
        memcpy(&v[i].texture, &pairs[2 * i], sizeof v[i].texture);
}

/* exe:0x480790 sky_colours_480790 and Champagn:0x10004cb0's alpha (registry exe_480790,
 * Champagn_10004cb0): every vertex's diffuse colour set to one packed colour. Writes +0x10. */
static inline void mesh_set_colour(mesh_vertex *v, uint32_t count, uint32_t colour)
{
    for (uint32_t i = 0; i < count; i++)
        v[i].diffuse = colour;
}

/* exe:0x480460 and exe:0x480c60, the sky's and the sea's colours (registry exe_480460,
 * exe_480c60): each vertex's diffuse colour is the blend (exe:0x491670 color_lerp) of the two
 * sets' colours at the same index by t, its alpha byte `alpha` (0xff000000 for 0x480460, from a
 * time for 0x480c60). |t| <= 100 (color_lerp's range; the shims decline the rest). Writes +0x10;
 * reads the sets' +0x10, one vertex at a time in order. */
static inline void mesh_blend_colours(mesh_vertex *out, const mesh_vertex *from, const mesh_vertex *to, uint32_t count,
                                      float t, uint32_t alpha)
{
    for (uint32_t i = 0; i < count; i++)
        out[i].diffuse = color_lerp(from[i].diffuse, to[i].diffuse, t) | alpha;
}

/* exe:0x4579d0 object_light_cap's loop (registry exe_4579d0): each vertex's red, green and blue
 * lowered to the light's (each field on its own, an unsigned compare), alpha 0xff. Writes +0x10. */
static inline void mesh_cap_colours(mesh_vertex *v, uint32_t count, uint32_t light)
{
    const uint32_t cap_red = (light >> 16) & 0xFFu, cap_green = (light >> 8) & 0xFFu, cap_blue = light & 0xFFu;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t c = v[i].diffuse;
        uint32_t red = (c >> 16) & 0xFFu, green = (c >> 8) & 0xFFu, blue = c & 0xFFu;
        if (red > cap_red)
            red = cap_red;
        if (green > cap_green)
            green = cap_green;
        if (blue > cap_blue)
            blue = cap_blue;
        v[i].diffuse = 0xFF000000u | red << 16 | green << 8 | blue;
    }
}

/* exe:0x484a50 morph_blend (registry exe_484a50): each output vertex's position is frame a's plus
 * t times (frame b's minus frame a's). The difference and the product are single precision (subss,
 * mulss); the sum is made on the x87 and stored as a float, which equals the single-precision sum
 * (a sum of two floats rounded through double is rounded once). Writes the outputs' +0, +4, +8;
 * reads the frames' positions. */
static inline void mesh_morph_positions(mesh_vertex *out, const mesh_vertex *a, const mesh_vertex *b, uint32_t count,
                                        float t)
{
    for (uint32_t i = 0; i < count; i++)
        for (int k = 0; k < 3; k++) {
            const float step = (b[i].position[k] - a[i].position[k]) * t;
            out[i].position[k] = (float)((double)step + (double)a[i].position[k]);
        }
}

/* exe:0x414840 tri_mesh_step's vertices (registry exe_414840): a three-vertex mesh sized by w and
 * h, each times one of two factors (`fa`, `fb`: the floats the game keeps at 0x4953ac and
 * 0x4953b0, read by the shim): vertex 0 at (w fa, h fb), vertex 1 at (w fb, h fb), vertex 2 at
 * (w fb, h fa); every vertex's diffuse colour `colour`, its
 * specular `specular`. Each product is a float times a float on the x87, stored as a float: the
 * single-precision product. Writes +0, +4, +0x10, +0x14 of the three vertices; z and the texture
 * coordinates are left. */
static inline void mesh_triangle_corners(mesh_vertex *v, float w, float h, float fa, float fb, uint32_t colour,
                                         uint32_t specular)
{
    v[0].position[0] = (float)((double)w * (double)fa), v[0].position[1] = (float)((double)h * (double)fb);
    v[1].position[0] = (float)((double)w * (double)fb), v[1].position[1] = (float)((double)h * (double)fb);
    v[2].position[0] = (float)((double)w * (double)fb), v[2].position[1] = (float)((double)h * (double)fa);
    for (int i = 0; i < 3; i++)
        v[i].diffuse = colour, v[i].specular = specular;
}

#endif
