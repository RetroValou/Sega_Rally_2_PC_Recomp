/* exe/matrix.c — the matrix at [0x54de20]: a point through it (0x479990), the
 * rotations about one axis (0x4797b0, 0x479850, 0x4798f0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

#include "../../game/matrix.c"   /* the kernels (readable layer) */

/* exe:0x479990 (x, y, z, &ox, &oy, &oz): the point through the matrix at
 * [0x54de20] (nine floats by rows of three, then the translation at +0x24),
 * each output a float; the x87 sums in the lifted code's grouping:
 * ox = (z m2 + y m1) + (x m0 + t0), oy = (z m5 + y m4) + (x m3 + t1),
 * oz = (x m6 + t2) + (z m8 + y m7). No flag written. 55 calls a step. Plain
 * ret. The x87 code goes five deep: st(3)..st(7) zeroed. */
static int hle_479990(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t m = MEM32(G_CURRENT_MATRIX), ox = MEM32(sp + 0x10), oy = MEM32(sp + 0x14), oz = MEM32(sp + 0x18);
    MEM32(sp - 4) = g_ebp;                      /* push ebp; push ebx */
    MEM32(sp - 8) = g_ebx;
    const vec3f o = matrix_transform_point(GP(affine_matrix, m), hle_f32(sp + 4), hle_f32(sp + 8), hle_f32(sp + 0xc));
    hle_touch(ox, 4), hle_touch(oy, 4), hle_touch(oz, 4);
    hle_put_f32(ox, o.x);
    hle_put_f32(oy, o.y);
    hle_put_f32(oz, o.z);
    hle_x87_clear_from(3);
    g_eax = ox, g_ecx = oz, g_edx = m;          /* ebx, ebp popped back */
    g_esp = sp + 4;
    return 1;
}

/* exe:0x4797b0, 0x479850, 0x4798f0 (angle): the matrix at [0x54de20] (three
 * rows of three floats) turned about one axis by -angle (the low 16 bits of
 * the negated argument, an integer, times the float at 0x4cf3b4): cos and sin
 * in double (fsincos as the lift does it: libm), stored as floats in the frame
 * and used so; each row's pair of columns (a, b) replaced by
 *   0x4797b0 (b..c: +4/+8), 0x4798f0 (+0/+4): a cos - b sin, b cos + a sin
 *   0x479850 (+0/+8):                       a cos + b sin, b cos - a sin.
 * The argument's slot keeps the negated value; flags are neg's; 14 calls a
 * step each. Plain ret. Four deep: st(4)..st(7) zeroed. */
static int rot_at(uint32_t ca, uint32_t cb, void (*turn)(affine_matrix *, float, float))
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t arg = MEM32(sp + 4), neg = 0u - arg;
    MEM32(sp - 4) = g_ebp;                      /* push ebp; sub esp, 8 */
    MEM32(sp + 4) = neg;
    float cf, sf;
    angle_cos_sin((int16_t)(uint16_t)neg, hle_f32(0x4CF3B4u), &cf, &sf);
    hle_put_f32(sp - 0xc, cf);                  /* the frame keeps them as floats */
    hle_put_f32(sp - 8, sf);
    const uint32_t m = MEM32(G_CURRENT_MATRIX);
    for (uint32_t r = 0; r < 3; r++)          /* the columns it writes, for the check */
        hle_touch(m + 0xc * r + ca, 4), hle_touch(m + 0xc * r + cb, 4);
    (void)ca, (void)cb;
    turn(GP(affine_matrix, m), cf, sf);
    hle_x87_clear_from(4);
    g_eax = m;
    g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = arg, g_flag_cf = arg != 0;   /* neg eax */
    g_esp = sp + 4;
    return 1;
}

static int hle_4797b0(void) { return rot_at(4, 8, matrix_rotate_x); }
static int hle_479850(void) { return rot_at(0, 8, matrix_rotate_y); }
static int hle_4798f0(void) { return rot_at(0, 4, matrix_rotate_z); }
