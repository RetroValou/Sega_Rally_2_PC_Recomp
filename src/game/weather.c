/* src/game/weather.c — the falling particles' two sets (exe 0x453d20, registry exe_453d20; snow
 * and rain by their shapes 🔶). Kernels of the readable layer (docs/readable-layer.md), included
 * by their shim (src/hle/exe/weather.c), which keeps the routine's first part (each view's camera,
 * lifted calls) and the 3D device's calls around the first set. Spec: docs/game/hle/exe/weather.md.
 *
 * Floating point as the target computes it: the position in single precision (SSE, 0x46b6f0),
 * the velocity in double rounded to float at each store (x87). */
#ifndef SR2_GAME_WEATHER_C
#define SR2_GAME_WEATHER_C
#include "game.h"
#include "random.c"

/* the game's constants the two sets read (the shim fetches them from the guest) */
typedef struct {
    float drift_bias;   /* [0x495314]: taken from twice the random float */
    float drift_x;      /* [0x49580c]: the x drift's scale */
    float drift_z;      /* [0x49d2b0]: the z drift's scale */
    float damp;         /* [0x495810]: x and z damping */
    float floor_y;      /* [0x49d2ac]: under it an item is raised */
    float raise;        /* [0x4956f8]: by this much */
} weather_consts;

/* what the last item of a set left, for the shim */
typedef struct {
    gaddr item;             /* the last item (0: the set was empty) */
    uint32_t random_bits;   /* drifting set: its second draw's float bits ([0x5085dc]) */
    int compare;            /* its height against the floor, as FPU_CMP: -1, 0, 1, 2 unordered */
    int any_raised;         /* falling set: an item was raised (the target's locals then hold 100000.0) */
    float moved[3];         /* the last item's position just after the move, before a raise (0x46b6f0's result) */
} weather_last;

/* an item under the floor (or unordered) is raised; returns the compare for the shim */
static inline int weather_raise(float *y, const weather_consts *k)
{
    const int c = *y < k->floor_y ? -1 : *y > k->floor_y ? 1 : *y == k->floor_y ? 0 : 2;
    if (c < 0 || c == 2)
        *y = (float)((double)*y + (double)k->raise);
    return c;
}

/* exe:0x453d20's first set: each item's x velocity drifts by (2 r - bias) × drift_x and is
 * damped; z = (2 r' - bias) × drift_z + z × damp; the position moves; under the floor it is raised.
 * Two draws an item, x's then z's. */
static inline weather_last weather_drift(drift_particle *items, uint32_t count, const weather_consts *k,
                                         guest_u32 *random_state, gaddr first)
{
    weather_last last = {0};
    for (uint32_t i = 0; i < count; i++) {
        drift_particle *p = &items[i];
        double r = random_float(random_state, &last.random_bits);
        r += r;
        r -= (double)k->drift_bias;
        r *= (double)k->drift_x;
        r += (double)p->velocity[0];
        p->velocity[0] = (float)r;
        p->velocity[0] = (float)((double)p->velocity[0] * (double)k->damp);
        double r2 = random_float(random_state, &last.random_bits);
        r2 += r2;
        r2 -= (double)k->drift_bias;
        r2 *= (double)k->drift_z;
        r2 += (double)p->velocity[2] * (double)k->damp;   /* faddp: the drift plus the damped z */
        p->velocity[2] = (float)r2;
        for (int j = 0; j < 3; j++)                        /* moved: single precision, as addss */
            last.moved[j] = p->position[j] = p->position[j] + p->velocity[j];
        last.compare = weather_raise(&p->position[1], k);
        last.item = first + i * (gaddr)sizeof(drift_particle);
    }
    return last;
}

/* exe:0x453d20's second set: each item moves; under the floor it is raised and its f_40 and f_50
 * set to (100000.0, 100000.0, 100000.0, w) */
static inline weather_last weather_fall(falling_particle *items, uint32_t count, const weather_consts *k,
                                        uint32_t w, gaddr first)
{
    weather_last last = {0};
    const uint32_t far = 0x47C35000u;                      /* 100000.0f */
    for (uint32_t i = 0; i < count; i++) {
        falling_particle *p = &items[i];
        for (int j = 0; j < 3; j++)
            last.moved[j] = p->position[j] = p->position[j] + p->velocity[j];
        last.compare = weather_raise(&p->position[1], k);
        if (last.compare < 0 || last.compare == 2) {
            last.any_raised = 1;
            const uint32_t v[4] = {far, far, far, w};
            for (int j = 0; j < 4; j++)
                p->f_50[j] = v[j], p->f_40[j] = v[j];
        }
        last.item = first + i * (gaddr)sizeof(falling_particle);
    }
    return last;
}

#endif
