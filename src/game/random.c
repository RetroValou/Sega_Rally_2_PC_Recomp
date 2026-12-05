/* src/game/random.c — the game's random generator (exe 0x46b5f0, 0x46b610): one linear
 * congruential generator, its state a guest word ([0x4cdc20], symbols.toml), never reseeded,
 * shared by the logic and the effects (rules.md « The random generator is part of the state »).
 * A kernel that draws takes the state's address from its shim and draws in the target's order.
 * Spec: docs/game/hle/exe/particles.md (0x46b610), docs/game/runtime.md. */
#ifndef SR2_GAME_RANDOM_C
#define SR2_GAME_RANDOM_C
#include <string.h>
#include "game.h"

/* the generator's step: state × 0x41c64e6d + 0x3039 (32 bits) */
static inline uint32_t random_next(guest_u32 *state)
{
    *state = *state * 0x41C64E6Du + 0x3039u;
    return *state;
}

/* exe:0x46b610, a float in [0, 1): 7 bits of the new state (its arithmetic shift by 8, masked
 * by 0x7f0000) as the mantissa of a float of [1, 2), less 1 (in double, as the x87's fsubrp).
 * `bits` gets that float's bits: the target leaves them at [0x5085dc]. */
static inline double random_float(guest_u32 *state, uint32_t *bits)
{
    const uint32_t s = random_next(state);
    const uint32_t b = (((uint32_t)((int32_t)s >> 8)) & 0x7F0000u) | 0x3F800000u;
    float f;
    memcpy(&f, &b, 4);
    *bits = b;
    return (double)f - 1.0;
}

#endif
