/* src/game/particles.c — the particles' step (exe 0x424e90, registry exe_424e90, name
 * particles_update). Kernel of the readable layer (docs/readable-layer.md), included by its shim
 * (src/hle/exe/particles.c). Spec: docs/game/hle/exe/particles.md « exe:0x424e90 ».
 *
 * The particles are strip nodes (types.h strip_node, 0x54 bytes), 40 to a block; the owner keeps
 * 20 block pointers. Writes: the live nodes' position, height (position[1]), velocity, fall, size,
 * f_48, life and state; a block pointer set to 0 when its block had no live node; the generator's
 * state (one draw per live node). Floating point as the target computes it: the position in
 * single precision (SSE), the rest in double rounded to float at each store (x87). */
#ifndef SR2_GAME_PARTICLES_C
#define SR2_GAME_PARTICLES_C
#include "game.h"
#include "random.c"

#define PARTICLE_BLOCKS 20
#define PARTICLES_PER_BLOCK 40

/* the game's constants the step reads (the shim fetches them from the guest) */
typedef struct {
    float shake_bias;   /* [0x4953b0]: taken from the random float before scaling */
    float shake_scale;  /* [0x495684]: the height's random shake's scale */
    float damp_race;    /* [0x4953b0]: x and z damping when the race's flag 0x80 is set */
    float damp_x;       /* [0x49b4b4]: x damping otherwise */
    float damp_z;       /* [0x495680]: z damping otherwise */
    float fall_scale;   /* [0x4b1e5c]: the fall's growth per step */
    float size_floor;   /* [0x49b4b0]: the size is kept above it */
    double alpha_scale; /* [0x49b4a8] (a double): size to f_48's top byte */
} particle_consts;

/* what the last live node left, for the shim (the machine state the target leaves) */
typedef struct {
    int any;                /* a live node was seen */
    gaddr node;             /* the last one */
    uint32_t left;          /* the nodes of its block from it to the end (40 for the first) */
    uint32_t colour_old;    /* its f_48 before the step */
    uint32_t random_bits;   /* its draw's float bits ([0x5085dc]) */
    float size;             /* its size after the step ([esp + 0x10] in the target) */
    int64_t alpha;          /* the size's __ftol (its low 32 bits go to f_48's top byte) */
    uint32_t colour_low;    /* f_48's low 24 bits kept */
    float moved[3];         /* its position just after the move, before the height's shake (0x46b6f0's result) */
} particles_last;

/* one live node's step; returns 1 when the node's life ends */
static inline int particle_step(strip_node *n, const particle_consts *k, int race_flag,
                                guest_u32 *random_state, particles_last *last)
{
    for (int i = 0; i < 3; i++)                         /* moved: single precision, as addss */
        last->moved[i] = n->position[i] = n->position[i] + n->velocity[i];
    double h = random_float(random_state, &last->random_bits);
    h -= (double)k->shake_bias;
    h *= (double)k->shake_scale;
    h += (double)n->position[1];
    n->position[1] = (float)h;                          /* the height shaken */
    if (race_flag) {
        n->velocity[1] = (float)((double)n->velocity[1] - (double)n->fall);
        n->velocity[0] = (float)((double)n->velocity[0] * (double)k->damp_race);
        n->velocity[2] = (float)((double)n->velocity[2] * (double)k->damp_race);
    } else {
        n->velocity[0] = (float)((double)n->velocity[0] * (double)k->damp_x);
        n->velocity[1] = (float)((double)n->velocity[1] - (double)n->fall);
        n->velocity[2] = (float)((double)n->velocity[2] * (double)k->damp_z);
    }
    n->fall = (float)((double)k->fall_scale * (double)n->fall);
    float size = (float)((double)n->size - (double)n->shrink);
    if (!(size > k->size_floor))                        /* less, equal or unordered: the floor */
        size = k->size_floor;
    n->size = size;
    /* f_48's top byte: __ftol (toward zero, 64 bits) of size × alpha_scale; size is never NaN here */
    const double a = (double)size * k->alpha_scale;
    const int64_t alpha = (a > -9.2e18 && a < 9.2e18) ? (int64_t)a : INT64_MIN;
    last->colour_old = n->f_48;
    last->colour_low = n->f_48 & 0x00FFFFFFu;
    n->f_48 = ((uint32_t)(uint64_t)alpha << 24) | last->colour_low;
    last->size = size;
    last->alpha = alpha;
    n->life = (int32_t)((uint32_t)n->life - 1u);       /* dec: wraps, as the target's */
    return n->life < 0 || !(n->position[1] >= n->ground);     /* under the ground, or unordered */
}

/* exe:0x424e90: every live node of the 20 blocks stepped; a block with no live node let go */
static inline particles_last particles_update(guest_u32 *blocks, const particle_consts *k, int race_flag,
                                              guest_u32 *random_state)
{
    particles_last last = {0};
    for (int b = 0; b < PARTICLE_BLOCKS; b++) {
        if (!blocks[b])
            continue;
        int live = 0;
        for (int i = 0; i < PARTICLES_PER_BLOCK; i++) {
            const gaddr a = blocks[b] + (gaddr)i * (gaddr)sizeof(strip_node);
            strip_node *n = GUEST_W(strip_node, a);
            if (n->state != 1)
                continue;
            live = 1;
            last.any = 1;
            last.node = a;
            last.left = PARTICLES_PER_BLOCK - (uint32_t)i;
            if (particle_step(n, k, race_flag, random_state, &last))
                n->state = 0;
        }
        if (!live)
            blocks[b] = 0;
    }
    return last;
}

#endif
