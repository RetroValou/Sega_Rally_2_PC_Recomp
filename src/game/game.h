/* src/game/game.h — what every kernel of the readable layer shares: the
 * generated guest structures (types.h) and our own small value types.
 * Hand-written; types.h is not (tools/structs/gen_types.py). */
#ifndef SR2_GAME_H
#define SR2_GAME_H
#include <stdint.h>
#include "types.h"

/* a point or vector as three floats, by value (not a guest structure) */
typedef struct {
    float x, y, z;
} vec3f;

#endif
