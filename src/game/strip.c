/* src/game/strip.c — a strip of vertices along a list of nodes (exe 0x425170's nodes), and the
 * turn of a vector about the vertical axis (exe 0x46b880). Kernels of the readable layer
 * (docs/readable-layer.md), included by their shim (src/hle/exe/particles.c).
 * Spec: docs/game/hle/exe/particles.md.
 *
 * Floating point as the target computes it: 0x46b880 in SSE single precision (each product and
 * sum rounded to float); 0x425170's own arithmetic on the x87 (double, rounded to float where it
 * stores). The game's constants and its turn table are read from the guest when called. */
#ifndef SR2_GAME_STRIP_C
#define SR2_GAME_STRIP_C
#include <math.h>
#include "game.h"

/* exe:0x46b880 (out, in, angle): in turned about the vertical axis by the angle's low 16 bits,
 * through the table of float pairs (t0, t1) at `table` + 8 x angle: out.x = z t0 + x t1, out.y =
 * y, out.z = z t1 - x t0, single precision */
static inline vec3f strip_turn(gaddr table, uint32_t angle, vec3f in)
{
    const float *t = GUEST(float, table + 8u * (angle & 0xFFFFu));
    const float t0 = t[0], t1 = t[1];
    vec3f out;
    out.x = (float)((float)(in.z * t0) + (float)(in.x * t1));
    out.y = in.y;
    out.z = (float)((float)(in.z * t1) - (float)(in.x * t0));
    return out;
}

/* the game's constants 0x425170 reads */
typedef struct {
    float low;          /* [0x49533c]: below it (height over the ground) the vertical velocity is damped */
    float damp;         /* [0x4953b0]: by this factor */
    float lift;         /* [0x4b1e70]: the strip's edges' height over the ground */
    float wide;         /* [0x49acec]: the outer half-width's factor (five vertices a node) */
    float mid;          /* [0x49b4f8]: the inner edges' height, a fraction of the node's */
    gaddr table;        /* 0x5ba000: 0x46b880's table */
} strip_consts;

/* one node's work: the node's new height and vertical velocity, its vertices (3 or 5), and the x87 values the
 * shim needs to leave the registers as the target does */
typedef struct {
    int clamped;        /* its height over the ground was above clamp_height: set to it */
    int damped;         /* not clamped, and below `low`: the vertical velocity damped */
    float y, velocity_y; /* the node's height and vertical velocity after it */
    float half;         /* the half-width: min(height over the ground, half_width) */
    vec3f a, b;         /* the half-width turned (b: times `wide`, five vertices only) */
    vec3f v[5];         /* the vertices: the top, [two inner edges], two outer edges */
    int count;          /* 3 or 5 */
} strip_node_out;

/* exe:0x425170's work on one node (registry exe_425170): its height over the ground clamped to
 * clamp_height (its vertical velocity then 0), else that velocity damped below `low`; then the vertices of its slice of the
 * strip: the top at the node (lifted by `lift` unless clamped), and edges at the turned
 * half-width, on the ground plus `lift` (and with five vertices, inner edges at the turned
 * half-width times `wide`, at the fraction `mid` of the node's height). The x87 compares as the
 * target's: an unordered compare takes the « below or equal » branch. */
static inline strip_node_out strip_node_build(const strip_node *n, const strip_consts *k, int five)
{
    strip_node_out o;
    const float x = n->position[0], y0 = n->position[1], z = n->position[2], g = n->ground;
    const double h = (double)y0 - (double)g;
    o.clamped = h > (double)n->clamp_height;
    o.damped = 0;
    o.velocity_y = n->velocity[1];
    float top;
    if (o.clamped) {
        const double t = (double)g + (double)n->clamp_height;
        o.y = top = (float)t;
        o.velocity_y = 0.0f;
    } else {
        o.y = y0;
        if (!(h >= (double)k->low)) {           /* below, or unordered */
            o.damped = 1;
            o.velocity_y = (float)((double)n->velocity[1] * (double)k->damp);
        }
        top = (float)((double)k->lift + (double)y0);
    }
    const double h2 = (double)o.y - (double)g, w = (double)n->half_width;
    o.half = (float)(!(h2 >= w) ? h2 : w);      /* the smaller (unordered: the height) */
    const vec3f half = {o.half, 0.0f, 0.0f};
    o.a = strip_turn(k->table, n->angle, half);
    o.count = five ? 5 : 3;
    int i = 0;
    o.v[i++] = (vec3f){x, top, z};
    if (five) {
        const vec3f wide = {(float)((double)o.half * (double)k->wide), 0.0f, 0.0f};
        o.b = strip_turn(k->table, n->angle, wide);
        const float inner = (float)(((double)o.y - (double)g) * (double)k->mid + (double)g);
        o.v[i++] = (vec3f){(float)((double)x - (double)o.b.x), inner, (float)((double)z - (double)o.b.z)};
        o.v[i++] = (vec3f){(float)((double)o.b.x + (double)x), inner, (float)((double)o.b.z + (double)z)};
    }
    const float edge = (float)((double)k->lift + (double)g);
    o.v[i++] = (vec3f){(float)((double)x - (double)o.a.x), edge, (float)((double)z - (double)o.a.z)};
    o.v[i++] = (vec3f){(float)((double)o.a.x + (double)x), edge, (float)((double)o.a.z + (double)z)};
    return o;
}

#endif
