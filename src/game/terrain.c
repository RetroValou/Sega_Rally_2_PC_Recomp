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

/* the three edge tests of a triangle against a point on the x/z plane: inside
 * or on an edge (and unordered compares count as inside, as in the target) */
static inline int triangle_holds_xz(const ground_vertex *A, const ground_vertex *B, const ground_vertex *C,
                                    double px, double pz)
{
    const double ax = A->x, az = A->z, bx = B->x, bz = B->z, cx = C->x, cz = C->z;
    if ((bz - az) * (ax - px) > (bx - ax) * (az - pz))
        return 0;
    if (!((ax - px) * (cz - az) >= (az - pz) * (cx - ax)))
        return 0;
    if (!((bz - pz) * (cx - bx) >= (bx - px) * (cz - bz)))
        return 0;
    return 1;
}

/* a triangle's three corners */
static inline void triangle_corners_of(const ground_triangle *T, gaddr *a, gaddr *b, gaddr *c)
{
    const guest_u16 *corner = GUEST(guest_u16, T->corner_indices);
    *a = T->vertex_base + corner[0] * (uint32_t)sizeof(ground_vertex);
    *b = T->vertex_base + corner[1] * (uint32_t)sizeof(ground_vertex);
    *c = T->vertex_base + corner[2] * (uint32_t)sizeof(ground_vertex);
}

typedef struct {
    gaddr hit;          /* the triangle holding the point, 0 when none */
    int inside;         /* the point is within the node's circle */
    uint32_t count;     /* the node's triangles */
    uint32_t tested;    /* triangles tested */
    gaddr a, b, c;      /* the last tested triangle's corners (the target keeps them) */
} triangle_search;

/* exe:0x478390 ground_find_triangle (registry exe_478390): the node's first
 * triangle holding P on the x/z plane, when P is within the node's circle */
static inline triangle_search ground_find_triangle(const ground_node *N, const point3 *P)
{
    triangle_search r = {0};
    const double px = P->x, pz = P->z;
    const double dx = (double)N->centre_x - px, dz = (double)N->centre_z - pz, radius = N->radius;
    const double d2 = dz * dz + dx * dx, r2 = radius * radius;
    if (r2 < d2 || r2 != r2 || d2 != d2)            /* outside, or unordered */
        return r;
    r.inside = 1;
    r.count = N->triangle_count;
    gaddr t = N->triangles;
    for (uint32_t n = r.count; n; n--, t += sizeof(ground_triangle)) {
        triangle_corners_of(GUEST(ground_triangle, t), &r.a, &r.b, &r.c);
        r.tested++;
        if (triangle_holds_xz(GUEST(ground_vertex, r.a), GUEST(ground_vertex, r.b), GUEST(ground_vertex, r.c), px, pz)) {
            r.hit = t;
            break;
        }
    }
    return r;
}

static inline int triangle_holds_point(gaddr t, double px, double pz)
{
    gaddr a, b, c;
    triangle_corners_of(GUEST(ground_triangle, t), &a, &b, &c);
    return triangle_holds_xz(GUEST(ground_vertex, a), GUEST(ground_vertex, b), GUEST(ground_vertex, c), px, pz);
}

/* the neighbour through which the segment from F along (dx, dz) leaves the
 * triangle: the edges A->C, C->B, B->A in that order, the first one the
 * segment crosses going out with a parameter in [lo, hi] and a neighbour */
static inline gaddr triangle_exit(const ground_triangle *T, const point3 *F, double dx, double dz, double lo, double hi)
{
    gaddr corner[3];
    triangle_corners_of(T, &corner[0], &corner[1], &corner[2]);
    const gaddr neighbour[3] = { T->neighbour_edge_0_2, T->neighbour_edge_2_1, T->neighbour_edge_1_0 };
    const int from_corner[3] = { 0, 2, 1 }, to_corner[3] = { 2, 1, 0 };
    for (int e = 0; e < 3; e++) {
        const ground_vertex *P = GUEST(ground_vertex, corner[from_corner[e]]);
        const ground_vertex *Q = GUEST(ground_vertex, corner[to_corner[e]]);
        const double den = ((double)P->x - Q->x) * dz - ((double)P->z - Q->z) * dx;
        if (!(den > lo))                        /* not going out (or unordered) */
            continue;
        const double t = (((double)Q->z - F->z) * dx - ((double)Q->x - F->x) * dz) / den;
        if (!(t < lo || t != t || lo != lo) && !(t > hi) && neighbour[e])
            return neighbour[e];
    }
    return 0;
}

typedef struct {
    gaddr hit;              /* the triangle holding `to`, 0 when the walk ends without it */
    int started;            /* the start triangle holds `from` (else no walk) */
    float seg_dx, seg_dz;   /* to - from on x and z, as floats: the target keeps them */
    uint32_t steps;         /* triangles examined, at most 16 */
    gaddr last;             /* the triangle examined last */
} triangle_walk;

/* exe:0x4785a0 ground_walk_triangle (registry exe_4785a0): from the start
 * triangle, when it holds `from`, at most 16 triangles toward `to`, each left
 * through the edge the segment crosses; `lo` and `hi` are the game's floats
 * (0x4952f4, 0x495314) bounding the crossing's parameter */
static inline triangle_walk ground_walk_triangle(gaddr start, const point3 *to, const point3 *from, float lo, float hi)
{
    triangle_walk r = {0};
    if (!triangle_holds_point(start, from->x, from->z))
        return r;
    r.started = 1;
    r.seg_dx = (float)((double)to->x - from->x);
    r.seg_dz = (float)((double)to->z - from->z);
    gaddr t = start;
    for (r.steps = 1;; r.steps++) {
        r.last = t;
        if (triangle_holds_point(t, to->x, to->z)) {
            r.hit = t;
            return r;
        }
        const gaddr next = triangle_exit(GUEST(ground_triangle, t), from, r.seg_dx, r.seg_dz, lo, hi);
        if (next)
            t = next;
        if (r.steps == 16)
            return r;
    }
}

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
