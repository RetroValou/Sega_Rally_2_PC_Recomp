/* src/game/terrain.c — the ground under a point. Kernels of the readable layer
 * (docs/readable-layer.md), included by their shims (src/hle/exe/terrain.c).
 * Spec: docs/game/hle/exe/terrain.md.
 *
 * Floating point as the target computes it: double for the x87's 53 bits,
 * rounded to float where the target stores (rules.md « Floating point »). */
#ifndef SR2_GAME_TERRAIN_C
#define SR2_GAME_TERRAIN_C
#include <math.h>
#include "game.h"

typedef struct {
    vec3f normal;       /* unit, turned upwards */
    float height;       /* the point's height over the triangle's plane, along y */
    float ac_x, ac_y;   /* (A - C).x, (A - C).y as floats: the target keeps them,
                           and the normal is made from these rounded values */
    float length2;      /* |n|^2 as a float, before the normal is scaled */
} triangle_normal;

/* exe:0x477700 ground_triangle_normal (registry exe_477700): the normal
 * n = (B - A) x (A - C), scaled to `unit` / |n| and turned so that its y is
 * not below `up_min`; a y above `unit` gives (0, 1, 0). Then P's height over
 * the plane through A. `unit` and `up_min` are the game's floats (0x495314,
 * 0x4952f4), read by the shim. */
static inline triangle_normal ground_triangle_normal(const point3 *A, const point3 *B, const point3 *C,
                                                     const point3 *P, float unit, float up_min)
{
    triangle_normal r;
    const double u0 = (double)B->x - A->x, u1 = (double)B->y - A->y, u2 = (double)B->z - A->z;
    r.ac_x = (float)((double)A->x - C->x);
    r.ac_y = (float)((double)A->y - C->y);
    const double w2 = (double)A->z - C->z;
    float nx = (float)(u2 * r.ac_y - u1 * w2);
    float ny = (float)(w2 * u0 - u2 * r.ac_x);
    float nz = (float)(u1 * r.ac_x - r.ac_y * u0);
    r.length2 = (float)(((double)nz * nz + (double)ny * ny) + (double)nx * nx);

    const double scale = unit / sqrt((double)r.length2);
    nx = (float)(scale * nx);
    ny = (float)(scale * ny);
    nz = (float)(scale * nz);
    if ((double)ny < up_min || ny != ny || up_min != up_min)   /* below, or unordered */
        nx = -nx, ny = -ny, nz = -nz;
    if ((double)ny > unit)
        nx = 0.0f, ny = 1.0f, nz = 0.0f;
    r.normal.x = nx, r.normal.y = ny, r.normal.z = nz;

    /* the sums in the target's order */
    const double h = (((double)A->z - P->z) * nz + ((double)A->x - P->x) * nx) / ny;
    r.height = (float)(h + ((double)A->y - P->y));
    return r;
}

#endif
