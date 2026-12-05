/* exe/collide.c — a point against the edges of a list of outlines (0x477600,
 * with 0x4770b0 and 0x479bd0 inlined). Spec: docs/game/hle/exe/collide.md.
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* exe:0x4770b0 (rec, item, p, r), cdecl, at its return slot E: a point p
 * (x at +0, z at +8) with a radius r (+4; r's +0 and +8 a direction) against
 * one outline: item's centre (+0, +4), its radius (+8), its points (count
 * +0x10, array +0x14 of (x, z) pairs). Outside the reach (the squared sum of
 * the radii below the squared distance, or unordered): st0 = 0.0 (the float
 * at 0x4952f4). Else each edge i whose crossing with the line through p
 * along r lies within the edge and the ray ([0, 1] both, the float at
 * 0x495314 its 1): the distance of p to the edge's line along the edge's
 * normal, |.|; above rec's +0x1c: rec's +0x1c = it, +0x20 and +0x28 the
 * normal. st0 = rec's +0x1c. The x87 arithmetic in `double`, as the lifted
 * code's, stored to float where it stores. Leaves the registers, flags,
 * frames (its own, its arguments' slots, 0x479bd0's) as the lifted code;
 * returns st0's value, the caller pushes it (both paths go five deep, so the
 * caller's st(3)..st(7) are zero: hle_x87_clear_from(3)). */
static double edges_at(uint32_t E)
{
    const uint32_t rec = MEM32(E + 4), item = MEM32(E + 8), p = MEM32(E + 0xc), r = MEM32(E + 0x10);
    const uint32_t ebx0 = g_ebx, edi0 = g_edi;
    MEM32(E - 0xc) = ebx0, MEM32(E - 0x10) = edi0;     /* sub esp, 8; push ebx; push edi */
    const double c0 = hle_f(0x4952F4u), c1 = hle_f(0x495314u);
    const double a = hle_f(p) - hle_f(item), b = hle_f(p + 8) - hle_f(item + 4);
    const double c = hle_f(item + 8) + hle_f(r + 4);
    const double d2 = b * b + a * a, cc = c * c;
    flags_add(E - 8, 8);                        /* add esp, 8 before either ret */
    if (!(cc >= d2)) {                          /* fcompp; test ah, 1: C0 */
        g_eax = fnstsw_ax(g_eax, cc, d2);
        g_ecx = r;
        g_esp = E + 4;
        return c0;
    }
    const uint32_t ebp0 = g_ebp, esi0 = g_esi, rx = MEM32(r), rz = MEM32(r + 8);
    MEM32(E - 0x14) = ebp0, MEM32(E - 8) = rx, MEM32(E - 0x18) = esi0, MEM32(E + 0x10) = rz;
    const double frx = hle_f(r), frz = hle_f(r + 8);
    uint32_t eax = MEM32(item + 0x10), ecx = rz, edx = g_edx;
    for (int32_t i = 0; i < (int32_t)eax; i++, eax = MEM32(item + 0x10)) {
        const uint32_t P = MEM32(item + 0x14) + 8u * (uint32_t)i;
        ecx = P + 4;
        hle_put_f32(E + 8, (float)(hle_f(P + 8) - hle_f(P)));
        hle_put_f32(E + 0xc, (float)(hle_f(P + 0xc) - hle_f(P + 4)));
        const double dx = hle_f(E + 8), dz = hle_f(E + 0xc);
        const double px = hle_f(p) - hle_f(P), pz = hle_f(p + 8) - hle_f(P + 4);
        const double det = dx * frz - dz * frx;
        if (det == c0 || det != det)            /* fcom; test ah, 0x40: C3 (equal or unordered) */
            continue;
        const double inv = c1 / det;
        hle_put_f32(E + 4, (float)((px * frz - pz * frx) * inv));
        hle_put_f32(E - 4, (float)((px * dz - pz * dx) * inv));
        const double t1 = hle_f(E + 4), t2 = hle_f(E - 4);
        if (!(t1 >= c0) || t1 > c1 || !(t2 >= c0) || t2 > c1)
            continue;                           /* C0 (below or unordered) / neither C0 nor C3 (above) */
        MEM32(E - 0x1c) = ecx;                  /* push ecx, then fstp [esp] */
        hle_put_f32(E - 0x1c, (float)(dz * dz + dx * dx));
        MEM32(E - 0x20) = RECOMP_RETADDR;       /* call 0x479bd0: push ebp; fld [ebp+8]; fsqrt; ret 4 */
        MEM32(E - 0x24) = rec;
        const double il = c1 / sqrt(hle_f(E - 0x1c));
        edx = MEM32(item + 0x14);
        const uint32_t A = edx + 8u * (uint32_t)i;
        hle_put_f32(E + 0xc, (float)(il * dz));
        hle_put_f32(E + 8, (float)-(il * dx));
        double d = (hle_f(A + 4) - hle_f(p + 8)) * hle_f(E + 8) + (hle_f(A) - hle_f(p)) * hle_f(E + 0xc);
        if (!(d >= c0))                         /* fcom; test ah, 1: C0, then fchs */
            d = -d;
        if (d > hle_f(rec + 0x1c)) {            /* fcom; test ah, 0x41: neither below, equal nor unordered */
            const uint32_t nx = MEM32(E + 0xc), nz = MEM32(E + 8);
            hle_touch(rec + 0x1c, 16);
            hle_put_f32(rec + 0x1c, (float)d);
            MEM32(rec + 0x20) = nx, MEM32(rec + 0x28) = nz;
            ecx = nz;
        }
    }
    g_eax = eax, g_ecx = ecx, g_edx = edx;
    g_esp = E + 4;                              /* pop esi, ebp, edi, ebx; add esp, 8; ret */
    return hle_f(rec + 0x1c);
}

/* exe:0x477600 (out, rec, list, p, r), cdecl: for each outline of the list
 * (0x18 bytes each, while its +0x10 is not zero) 0x4770b0(rec, item, p, r);
 * a result above out's +0x1c: out's +0x20, +0x28 and +0x1c = rec's, +0x24 =
 * 0, out's +0 = 0x8000. eax 0, the flags of its last `test`. */
static int hle_477600(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t ebx0 = g_ebx, out = MEM32(E + 4), rec = MEM32(E + 8), p = MEM32(E + 0x10), r = MEM32(E + 0x14);
    uint32_t item = MEM32(E + 0xc);
    MEM32(E - 4) = ebx0;                        /* push ebx */
    if (!MEM32(item + 0x10)) {
        g_eax = 0;
        hle_flags_test(0);
        g_esp = E + 4;
        return 1;
    }
    const uint32_t ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi, S = E - 0x10;
    MEM32(E - 8) = ebp0, MEM32(E - 0xc) = esi0, MEM32(E - 0x10) = edi0;
    uint32_t next;
    do {
        MEM32(S - 4) = r, MEM32(S - 8) = p, MEM32(S - 0xc) = item, MEM32(S - 0x10) = rec;
        MEM32(S - 0x14) = RECOMP_RETADDR;
        g_eax = p, g_ebx = item, g_ebp = r, g_esi = out, g_edi = rec;
        const double v = edges_at(S - 0x14);
        const double best = hle_f(out + 0x1c);
        g_eax = fnstsw_ax(g_eax, v, best);     /* fcomp [esi+0x1c]; add esp, 0x10; fnstsw ax */
        if (v > best) {                         /* test ah, 0x41 */
            hle_touch(out, 4);
            hle_touch(out + 0x1c, 16);
            g_ecx = MEM32(rec + 0x20);
            MEM32(out + 0x20) = g_ecx;
            MEM32(out + 0x24) = 0;
            g_edx = MEM32(rec + 0x28);
            MEM32(out + 0x28) = g_edx;
            MEM32(out + 0x1c) = MEM32(rec + 0x1c);
            MEM32(out) = 0x8000u;
        }
        next = MEM32(item + 0x28);
        item += 0x18;
    } while (next);
    hle_x87_clear_from(3);                      /* each call went five deep and its result was popped */
    g_eax = 0;
    hle_flags_test(0);
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_esp = E + 4;
    return 1;
}
