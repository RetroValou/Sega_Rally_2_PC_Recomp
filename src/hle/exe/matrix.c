/* exe/matrix.c — the matrix at [0x54de20]: a point through it (0x479990), the
 * rotations about one axis (0x4797b0, 0x479850, 0x4798f0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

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
    const uint32_t m = MEM32(0x54DE20u), ox = MEM32(sp + 0x10), oy = MEM32(sp + 0x14), oz = MEM32(sp + 0x18);
    MEM32(sp - 4) = g_ebp;                      /* push ebp; push ebx */
    MEM32(sp - 8) = g_ebx;
    const double x = hle_f(sp + 4), y = hle_f(sp + 8), z = hle_f(sp + 0xc);
    const double X = (z * hle_f(m + 8) + y * hle_f(m + 4)) + (x * hle_f(m) + hle_f(m + 0x24));
    const double Y = (z * hle_f(m + 0x14) + y * hle_f(m + 0x10)) + (x * hle_f(m + 0xc) + hle_f(m + 0x28));
    const double Z = (x * hle_f(m + 0x18) + hle_f(m + 0x2c)) + (z * hle_f(m + 0x20) + y * hle_f(m + 0x1c));
    hle_touch(ox, 4), hle_touch(oy, 4), hle_touch(oz, 4);
    hle_put_f32(ox, (float)X);
    hle_put_f32(oy, (float)Y);
    hle_put_f32(oz, (float)Z);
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
static int rot_at(uint32_t ca, uint32_t cb, int add_first)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t arg = MEM32(sp + 4), neg = 0u - arg;
    MEM32(sp - 4) = g_ebp;                      /* push ebp; sub esp, 8 */
    MEM32(sp + 4) = neg;
    const double ang = (double)(int16_t)(uint16_t)neg * hle_f(0x4CF3B4u);
    const float cf = (float)cos(ang), sf = (float)sin(ang);
    hle_put_f32(sp - 0xc, cf);
    hle_put_f32(sp - 8, sf);
    const double c = cf, s = sf;
    const uint32_t m = MEM32(0x54DE20u);
    for (uint32_t r = 0; r < 3; r++) {
        const uint32_t pa = m + 0xc * r + ca, pb = m + 0xc * r + cb;
        const double a = hle_f(pa), b = hle_f(pb);
        hle_touch(pa, 4), hle_touch(pb, 4);
        const double p1 = a * c, p2 = b * s, p3 = a * s, p4 = b * c;
        if (add_first) {
            hle_put_f32(pa, (float)(p1 + p2));
            hle_put_f32(pb, (float)(p4 - p3));
        } else {
            hle_put_f32(pa, (float)(p1 - p2));
            hle_put_f32(pb, (float)(p4 + p3));
        }
    }
    hle_x87_clear_from(4);
    g_eax = m;
    g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = arg, g_flag_cf = arg != 0;   /* neg eax */
    g_esp = sp + 4;
    return 1;
}

static int hle_4797b0(void) { return rot_at(4, 8, 0); }
static int hle_479850(void) { return rot_at(0, 8, 1); }
static int hle_4798f0(void) { return rot_at(0, 4, 0); }
