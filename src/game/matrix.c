/* src/game/matrix.c — the current matrix: a point through it, its rotations
 * about one axis. Kernels of the readable layer (docs/readable-layer.md):
 * plain C over src/game/types.h, no guest register, flag, stack or x87 state.
 * Called only by their shims (src/hle/exe/matrix.c), which include this file:
 * one translation unit per module. Spec: docs/game/hle/exe/matrix.md.
 *
 * Floating point as the target computes it: the products and sums in double
 * (the x87's 53-bit precision, rules.md « Floating point »), in the target's
 * grouping, each result rounded to float once, when it is stored. */
#ifndef SR2_GAME_MATRIX_C
#define SR2_GAME_MATRIX_C
#include <math.h>
#include "game.h"

/* exe:0x479990 matrix_transform_point (registry exe_479990): the point
 * (x, y, z) through the matrix, then the translation. The sums are grouped as
 * the target groups them; another grouping changes the last bit. */
static inline vec3f matrix_transform_point(const affine_matrix *M, float x, float y, float z)
{
    const double X = x, Y = y, Z = z;
    vec3f out;
    out.x = (float)((Z * M->m[0][2] + Y * M->m[0][1]) + (X * M->m[0][0] + M->translation[0]));
    out.y = (float)((Z * M->m[1][2] + Y * M->m[1][1]) + (X * M->m[1][0] + M->translation[1]));
    out.z = (float)((X * M->m[2][0] + M->translation[2]) + (Z * M->m[2][2] + Y * M->m[2][1]));
    return out;
}

/* the cosine and sine of an angle in the game's 16-bit units (a full turn is
 * 65 536 when `unit` is 2 pi / 65 536; the unit is read from the game), each
 * rounded to float: what the three rotations below turn by */
static inline void angle_cos_sin(int16_t angle, float unit, float *c, float *s)
{
    const double a = (double)angle * unit;
    *c = (float)cos(a);
    *s = (float)sin(a);
}

/* each row's columns (i, j) turned by (c, s): i' = i c - j s, j' = j c + i s */
static inline void matrix_turn_columns(affine_matrix *M, int i, int j, float c, float s)
{
    for (int r = 0; r < 3; r++) {
        const double a = M->m[r][i], b = M->m[r][j];
        const double ac = a * c, bs = b * s, as = a * s, bc = b * c;
        M->m[r][i] = (float)(ac - bs);
        M->m[r][j] = (float)(bc + as);
    }
}

/* exe:0x4797b0 matrix_rotate_x (registry exe_4797b0): columns y and z turned */
static inline void matrix_rotate_x(affine_matrix *M, float c, float s)
{
    matrix_turn_columns(M, 1, 2, c, s);
}

/* exe:0x479850 matrix_rotate_y (registry exe_479850): columns x and z turned
 * the other way: x' = x c + z s, z' = z c - x s */
static inline void matrix_rotate_y(affine_matrix *M, float c, float s)
{
    for (int r = 0; r < 3; r++) {
        const double a = M->m[r][0], b = M->m[r][2];
        const double ac = a * c, bs = b * s, as = a * s, bc = b * c;
        M->m[r][0] = (float)(ac + bs);
        M->m[r][2] = (float)(bc - as);
    }
}

/* exe:0x4798f0 matrix_rotate_z (registry exe_4798f0): columns x and y turned */
static inline void matrix_rotate_z(affine_matrix *M, float c, float s)
{
    matrix_turn_columns(M, 0, 1, c, s);
}

#endif
