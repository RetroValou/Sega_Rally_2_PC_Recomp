/* src/game/game.h — what every kernel of the readable layer shares: the
 * generated guest structures (types.h) and our own small value types.
 * Hand-written; types.h is not (tools/structs/gen_types.py). */
#ifndef SR2_GAME_H
#define SR2_GAME_H
#include <stdint.h>
#include "types.h"

/* a guest address followed by a kernel, as a typed read-only pointer; the
 * including side defines GUEST_PTR (src/hle/hle_helpers.h) */
#define GUEST(T, a) ((const T *)GUEST_PTR(a))
/* the same, writable: for a kernel that writes guest memory (its header says what) */
#define GUEST_W(T, a) ((T *)GUEST_PTR(a))

/* a 16-bit word of guest memory (may alias, as types.h's structs) */
typedef uint16_t SR2_GUEST guest_u16;
/* a 32-bit word of guest memory (a guest pointer slot, the random generator's state) */
typedef uint32_t SR2_GUEST guest_u32;

/* a point or vector as three floats, by value (not a guest structure) */
typedef struct {
    float x, y, z;
} vec3f;

#endif
