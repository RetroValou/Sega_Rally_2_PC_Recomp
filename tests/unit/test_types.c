/* test_types.c — src/game/types.h compiles and its layout holds: the
 * generated _Static_asserts (offsetof of every field, sizeof where known)
 * are checked by compiling this file, on the host and in CI (rules.md #27). */
#include <stdio.h>
#include "types.h"

int main(void)
{
    printf("types.h: ground_triangle %zu bytes, ground_vertex %zu bytes\n", sizeof(ground_triangle), sizeof(ground_vertex));
    return sizeof(gaddr) == 4 ? 0 : 1;
}
