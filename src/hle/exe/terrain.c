/* exe/terrain.c — the ground under a point: the node's triangle under a point
 * (0x478390), the walk from triangle to triangle (0x4785a0), the triangle's
 * normal and the height over it (0x477700).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

#include "../../game/terrain.c"  /* the kernels (readable layer) */

/* exe:0x478390 (node, point) -> the node's first triangle holding the point
 * on the x/z plane, or 0. First 0x478350 (node, point): the point within the node's
 * circle (centre +0x40/+0x48, radius +0x4c). Then the node's triangles (count
 * +0x3c, array +0x38 of 32-byte entries: a vertex base, a pointer to three
 * 16-bit indices of 32-byte vertices, x at +0, z at +8), three edge tests
 * each. Its frame: ebp-0x10 the triangles left, -0xc the last verdict, -8/-4
 * and the first argument's slot the last triangle's three vertices. */
static int hle_478390(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)            /* a return address of the guest: the lifted code */
        return 0;
    const uint32_t node = MEM32(sp + 4), p = MEM32(sp + 8), fp = sp - 4;
    MEM32(fp) = g_ebp;                          /* push ebp; sub esp, 0x10; push ebx, esi, edi */
    MEM32(fp - 0x14) = g_ebx;
    MEM32(fp - 0x18) = g_esi;
    MEM32(fp - 0x1c) = g_edi;
    MEM32(fp - 0x20) = p;                       /* 0x478350's arguments and return address */
    MEM32(fp - 0x24) = node;
    MEM32(fp - 0x28) = RECOMP_RETADDR;
    RECOMP_CALL_SITE(0x004783A6u);

    const triangle_search r = ground_find_triangle(GP(ground_node, node), GP(point3, p));
    hle_x87_clear_from(3);                      /* 0x478350 goes five deep */
    uint32_t ecx = p, edx = g_edx;
    if (r.inside) {
        if (r.count) {                          /* the last triangle's slots, as the loop leaves them */
            edx = p, ecx = r.c;
            MEM32(fp - 8) = r.a, MEM32(fp - 4) = r.b, MEM32(fp + 8) = r.c;
            MEM32(fp - 0xc) = r.hit != 0;
        }
        MEM32(fp - 0x10) = r.hit ? r.count - (r.tested - 1) : 0;   /* the triangles left */
    }
    hle_flags_test(r.hit != 0);
    g_eax = r.hit, g_ecx = ecx, g_edx = edx;    /* ebx, esi, edi, ebp popped back unchanged */
    g_esp = sp + 4;
    return 1;
}

/* exe:0x477700 (out, triangle, point): the triangle's unit normal and the
 * point's height over its plane. The triangle (three vertex pointers A, B, C,
 * x/y/z floats) gives n = (B - A) x (A - C) with two of A - C's components
 * rounded to float in its frame; n stored at out+0xc..0x14, normalised by
 * 0x479bd0 (sqrt of the float |n|²) as 1.0/|n| (the float at 0x495314), turned
 * upwards when its y is below 0x4952f4's float and set to (0, 1, 0) when its y
 * is above 1.0; out+8 = ((A - P).z n.z + (A - P).x n.x) / n.y + (A - P).y.
 * ret 0xc. The x87 code goes six deep: st(2)..st(7) zeroed. */
static int hle_477700(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t out = MEM32(sp + 4), tri = MEM32(sp + 8), pt = MEM32(sp + 0xc);
    const triangle_corners *T = GP(triangle_corners, tri);
    const uint32_t a = T->a, b = T->b, c = T->c;
    /* the kernel reads every input first; the lifted code reads the corners and
     * the point after writing its frame and the normal: decline when they overlap */
    for (int i = 0; i < 4; i++) {
        const uint32_t q = i == 0 ? a : i == 1 ? b : i == 2 ? c : pt;
        if (!(q + 12 <= sp - 0x24 || q >= sp) || !(q + 12 <= out + 8 || q >= out + 0x18))
            return 0;
    }
    const triangle_normal r = ground_triangle_normal(GP(point3, a), GP(point3, b), GP(point3, c), GP(point3, pt),
                                                     hle_f32(0x495314u), hle_f32(0x4952F4u));
    MEM32(sp - 0x14) = g_esi;                   /* sub esp, 0x10; push esi, edi, ecx */
    MEM32(sp - 0x18) = g_edi;
    hle_put_f32(sp - 0x10, r.ac_x);
    hle_put_f32(sp - 0xc, r.ac_y);
    hle_put_f32(sp - 0x1c, r.length2);          /* the pushed slot: 0x479bd0's argument */
    MEM32(sp - 0x20) = RECOMP_RETADDR;          /* call 0x479bd0: push ebp, ret 4 */
    MEM32(sp - 0x24) = g_ebp;
    hle_touch(out + 8, 16);
    hle_put_f32(out + 8, r.height);
    hle_put_f32(out + 0xc, r.normal.x);
    hle_put_f32(out + 0x10, r.normal.y);
    hle_put_f32(out + 0x14, r.normal.z);
    hle_x87_clear_from(2);
    g_eax = pt, g_ecx = c;                      /* esi, edi popped back; ebp restored by 0x479bd0 */
    g_flag_k = FK_ADD, g_flag_a = sp - 0x10, g_flag_b = 0x10, g_flag_cf = (uint32_t)((sp - 0x10 + 0x10) < (sp - 0x10));
    g_esp = sp + 0x10;
    return 1;
}

/* the three edge tests of a triangle (A, B, C) against a point, as 0x478390
 * and 0x4785a0 both do them: 1 inside (or on an edge) */
static inline uint32_t tri_holds(uint32_t a, uint32_t b, uint32_t c, double px, double pz)
{
    const double ax = hle_f(a), az = hle_f(a + 8), bx = hle_f(b), bz = hle_f(b + 8), cx = hle_f(c), cz = hle_f(c + 8);
    if ((bz - az) * (ax - px) > (bx - ax) * (az - pz))
        return 0;
    if (!((ax - px) * (cz - az) >= (az - pz) * (cx - ax)))
        return 0;
    if (!((bz - pz) * (cx - bx) >= (bx - px) * (cz - bz)))
        return 0;
    return 1;
}

/* exe:0x4785a0 (object, to, from) -> the triangle holding `to`, found by
 * walking from the object's current triangle (+0x30; none, or +4 zero: 0) if
 * it holds `from`: at most 16 triangles, each left by the edge (0-2, 2-1,
 * 1-0, neighbours at +0x10, +0xc, +0x8) the segment from -> to crosses with a
 * parameter in [0x4952f4's float, 1.0]; 0 when the walk ends without it.
 * Plain ret. Its frame: ebp-0x18 the triangles left, -0x14/-0x10 the
 * segment's dz/dx as floats, -0xc/-8/-4 and the first argument's slot the
 * vertices, verdicts and the edges left, as the lifted code leaves them. */
static int hle_4785a0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t fp = sp - 4, obj = MEM32(sp + 4), to = MEM32(sp + 8), from = MEM32(sp + 0xc);
    MEM32(fp) = g_ebp;                          /* push ebp; sub esp, 0x18; push ebx, esi, edi */
    MEM32(fp - 0x1c) = g_ebx;
    MEM32(fp - 0x20) = g_esi;
    MEM32(fp - 0x24) = g_edi;
    uint32_t ecx = g_ecx, edx = g_edx, eax;
    if (!MEM32(obj + 4))
        goto none;
    ecx = MEM32(obj + 0x30);
    if (!ecx)
        goto none;
    hle_x87_clear_from(3);                      /* the edge tests go five deep */
    const triangle_walk r = ground_walk_triangle(ecx, GP(point3, to), GP(point3, from),
                                                 hle_f32(0x4952F4u), hle_f32(0x495314u));
    if (!r.started) {                           /* the start triangle does not hold `from` */
        gaddr a, b, c;
        triangle_corners_of(GP(ground_triangle, ecx), &a, &b, &c);
        MEM32(fp - 8) = a, MEM32(fp - 4) = b, MEM32(fp + 8) = c;
        MEM32(fp - 0xc) = 0;
        ecx = c, edx = from;
        goto none;
    }
    hle_put_f32(fp - 0x10, r.seg_dx);
    hle_put_f32(fp - 0x14, r.seg_dz);
    if (r.hit) {                                /* the slots of the iteration that found it */
        gaddr a, b, c;
        triangle_corners_of(GP(ground_triangle, r.hit), &a, &b, &c);
        MEM32(fp - 8) = a, MEM32(fp - 0xc) = b, MEM32(fp + 8) = c;
        MEM32(fp - 4) = 1;
        MEM32(fp - 0x18) = 0x10 - (r.steps - 1);
        g_eax = r.hit, g_ecx = c, g_edx = to;
        hle_flags_test(1);                      /* test eax, eax */
        g_esp = sp + 4;
        return 1;
    }
    /* none in 16 triangles: the last one examined again, by the lifted loop's own
     * steps, which leave its slots and registers (it does not hold `to` either) */
    const double dx = r.seg_dx, dz = r.seg_dz, k0 = hle_f(0x4952F4), k1 = hle_f(0x495314);
    uint32_t tri = r.last;
    MEM32(fp - 0x18) = 1;
    for (;;) {
        const uint32_t idx = MEM32(tri + 4), base = MEM32(tri);
        const uint32_t a = ((uint32_t)MEM16(idx) << 5) + base, b = ((uint32_t)MEM16(idx + 2) << 5) + base,
                       c = ((uint32_t)MEM16(idx + 4) << 5) + base;
        MEM32(fp - 8) = a, MEM32(fp - 0xc) = b, MEM32(fp + 8) = c;
        ecx = c, edx = to;
        const uint32_t in = tri_holds(a, b, c, hle_f(to), hle_f(to + 8));
        MEM32(fp - 4) = in;
        if (in) {
            g_eax = tri, g_ecx = ecx, g_edx = edx;
            hle_flags_test(1);                  /* test eax, eax */
            g_esp = sp + 4;
            return 1;
        }
        /* the edges: prev -> cur, cur from the index pointer going down */
        uint32_t nb = tri + 0x10, ip = idx + 4, next = 0;
        uint32_t prev = ((uint32_t)MEM16(idx) << 5) + base;
        MEM32(fp + 8) = 3;
        for (;;) {
            const uint32_t cur = ((uint32_t)MEM16(ip) << 5) + base;
            ecx = cur;
            eax = prev;
            const double den = (hle_f(prev) - hle_f(cur)) * dz - (hle_f(prev + 8) - hle_f(cur + 8)) * dx;
            if (den > k0) {                     /* fcom; test ah, 0x41; jne: on below, equal or unordered */
                eax = from;
                const double num = (hle_f(cur + 8) - hle_f(from + 8)) * dx - (hle_f(cur) - hle_f(from)) * dz;
                const double t = num / den;
                if (!(t < k0 || t != t || k0 != k0) && !(t > k1) && MEM32(nb)) {
                    next = MEM32(nb);
                    break;
                }
            }
            eax = cur;                          /* 0x4787f6 */
            ecx = MEM32(fp + 8) - 1;
            nb -= 4, ip -= 2;
            MEM32(fp + 8) = ecx;
            prev = cur;
            if (!ecx)
                break;
        }
        edx = ip;
        if (next)
            tri = next;
        const uint32_t n = MEM32(fp - 0x18) - 1;
        MEM32(fp - 0x18) = n;
        if (!n)
            goto none;
    }
none:
    (void)eax;
    g_eax = 0, g_ecx = ecx, g_edx = edx;
    hle_flags_test(0);                          /* xor eax, eax */
    g_esp = sp + 4;
    return 1;
}

/* a call of 0x478390 (node, point) from a routine of this file, its esp `s`
 * before the two pushes: the routine straight away (it declines only without
 * a guest return address), else the lifted function; then add esp, 8 */
static void call_find(uint32_t s, uint32_t node, uint32_t pt)
{
    MEM32(s - 4) = pt, MEM32(s - 8) = node;
    MEM32(s - 0xc) = RECOMP_RETADDR;
    g_esp = s - 0xc;
    if (!hle_478390())
        call_atn(s - 8, 0x00478390u, sub_00478390);
    g_esp = s;
}

/* exe:0x4784b0 (ecx the ground, slot, point), thiscall ret 8: the triangle
 * under the point, by 0x478390 on the node in *slot, else on that node's
 * neighbours (count +0xc, list +0x10), else on the ground's nodes ([this+0x18]
 * of 0x60 bytes from [this+0x20]) by groups: a node with bit 0 of +0x14 ends
 * a group and holds its circle (centre +0x18/+0x20, radius +0x24), whose
 * nodes are tested when the point is within it (or the compare unordered).
 * The node found goes into *slot. The x87 code, the frames, the call slots
 * and the registers as the lifted code leaves them; the point's argument slot
 * is the groups' counter, as in the target. */
static int hle_4784b0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t slot = MEM32(sp + 4), pt = MEM32(sp + 8), self = g_ecx, s = sp - 0x10;
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_ebp;           /* push ebx, ebp, esi, edi */
    MEM32(sp - 0xc) = g_esi, MEM32(sp - 0x10) = g_edi;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    uint32_t eax = MEM32(slot), ecx = self, edx = g_edx, ebx = pt, ebp = ebp0, esi = slot, edi = self;
#define FIND(n) do { g_eax = eax, g_ecx = ecx, g_edx = edx, g_ebx = ebx, g_ebp = ebp, g_esi = esi, g_edi = edi; \
                     call_find(s, (n), pt); eax = g_eax, ecx = g_ecx, edx = g_edx; } while (0)
    if (eax) {
        FIND(eax);                              /* the node in *slot */
        if (eax)
            goto done;
        eax = MEM32(esi);
        ebp = MEM32(eax + 0xc);
        if (ebp) {                              /* its neighbours */
            esi = MEM32(eax + 0x10);
            eax = MEM32(esi);
            FIND(eax);
            while (!eax) {
                esi += 4;
                if (!--ebp)
                    goto groups;
                ecx = MEM32(esi);
                FIND(ecx);
            }
            edx = MEM32(esi), ecx = slot;
            hle_touch(slot, 4);
            MEM32(slot) = edx;
            goto done;
        }
    }
groups:
    edx = MEM32(self + 0x18), esi = MEM32(self + 0x20);
    MEM32(sp + 8) = edx;                        /* the point's slot: the nodes left */
    ebp = 0, edi = esi;
    for (;;) {
        const uint8_t flags = MEM8(edi + 0x14);
        eax = (eax & 0xFFFFFF00u) | flags;
        ebp++;
        if (flags & 1) {                        /* a group's last node: its circle */
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(edi + 0x18));
            MEM32(s - 4) = ecx;                 /* push ecx */
            g_st[0] -= hle_f(ebx);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(edi + 0x20));
            g_st[0] -= hle_f(ebx + 8);
            fp_push_impl(g_st, &g_fp_top, g_st[0]);
            g_st[0] *= g_st[1];
            fp_push_impl(g_st, &g_fp_top, g_st[2]);
            g_st[0] *= g_st[3];
            { const double v = fp_pop_impl(g_st, &g_fp_top); g_st[0] += v; }
            { const float v = (float)fp_pop_impl(g_st, &g_fp_top); hle_put_f32(s - 4, v); }
            fp_pop_impl(g_st, &g_fp_top);
            fp_pop_impl(g_st, &g_fp_top);
            MEM32(s - 8) = RECOMP_RETADDR;      /* call 0x479bd0: push ebp, fld, fsqrt, pop ebp, ret 4 */
            MEM32(s - 0xc) = ebp;
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(s - 4));
            g_st[0] = sqrt(g_st[0]);
            const int c = FPU_CMP(g_st[0], (double)hle_f32(edi + 0x24));   /* fcomp [edi+0x24] */
            fp_pop_impl(g_st, &g_fp_top);
            eax = (eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
            if (c == 2 || c < 0) {              /* within the circle (or unordered): its nodes */
                for (;;) {
                    FIND(esi);
                    if (eax) {
                        ecx = slot;
                        hle_touch(slot, 4);
                        MEM32(slot) = esi;
                        goto done;
                    }
                    esi += 0x60;
                    if (!--ebp)
                        break;
                }
            }
            ebp = 0, edi += 0x60, esi = edi;
        } else
            edi += 0x60;
        const uint32_t left = MEM32(sp + 8) - 1;
        MEM32(sp + 8) = left;
        if (!left)
            break;
    }
    eax = 0;
done:
#undef FIND
    hle_flags_test(eax);                        /* test eax, eax (xor eax, eax when none) */
    g_eax = eax, g_ecx = ecx, g_edx = edx;
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_esp = sp + 0xc;                           /* ret 8 */
    return 1;
}

/* exe:0x477830 (ecx the ground, out, triangle, point), thiscall ret 0xc: the
 * ground's answer for a triangle. out+0x30 = the triangle; its three corners
 * (base + index << 5) in the frame, given to 0x477700 (out, corners, point:
 * the normal and the height, its routine straight away); out+0 keeps its
 * bits 0xff808000 and takes the triangle's +0x18; then, with [this+0x22ec]
 * zero, [0x4cf30c] set, a node at out+4 and that node's +0x50 set, 0x4778e0
 * (out, corners, point), lifted. Frame, call slots, registers and the flags of
 * the final add esp, 0xc as the lifted code leaves them. */
static int hle_477830(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t out = MEM32(sp + 4), tri = MEM32(sp + 8), pt = MEM32(sp + 0xc), self = g_ecx;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 0x10) = ebx0, MEM32(sp - 0x14) = ebp0;     /* sub esp, 0xc; push ebx, ebp, esi, edi */
    MEM32(sp - 0x18) = esi0, MEM32(sp - 0x1c) = edi0;
    hle_touch(out + 0x30, 4);
    MEM32(out + 0x30) = tri;
    gaddr a, b, c;
    triangle_corners_of(GP(ground_triangle, tri), &a, &b, &c);
    const uint32_t corners = sp - 0xc;
    MEM32(sp - 0x20) = pt;                      /* push ebp */
    MEM32(sp - 0xc) = a, MEM32(sp - 8) = b, MEM32(sp - 4) = c;
    MEM32(sp - 0x24) = corners, MEM32(sp - 0x28) = out;   /* push eax, push esi */
    MEM32(sp - 0x2c) = RECOMP_RETADDR;          /* call 0x477700 */
    g_eax = corners, g_ecx = self, g_edx = c, g_ebx = self, g_ebp = pt, g_esi = out, g_edi = tri;
    g_esp = sp - 0x2c;
    if (!hle_477700())
        call_atn(sp - 0x28, 0x00477700u, sub_00477700);
    g_esp = sp - 0x1c;                          /* ret 0xc */
    uint32_t eax, ecx = g_ecx, edx = g_edx;
    hle_touch(out, 4);
    eax = MEM32(out) & 0xFF808000u;
    ecx = MEM32(tri + 0x18) | eax;
    MEM32(out) = ecx;
    eax = MEM32(self + 0x22EC);
    if (!eax) {
        eax = MEM32(0x4CF30Cu);
        if (eax) {
            eax = MEM32(out + 4);
            if (eax) {
                ecx = MEM32(eax + 0x50);
                if (ecx) {                      /* push ebp, the corners, out; call 0x4778e0; add esp, 0xc */
                    MEM32(sp - 0x20) = pt, MEM32(sp - 0x24) = corners, MEM32(sp - 0x28) = out;
                    g_eax = eax, g_ecx = ecx, g_edx = corners, g_ebx = self, g_ebp = pt, g_esi = out, g_edi = tri;
                    call_atn(sp - 0x28, 0x004778E0u, sub_004778E0);
                    eax = g_eax, ecx = g_ecx, edx = g_edx;
                }
            }
        }
    }
    g_eax = eax, g_ecx = ecx, g_edx = edx;
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    flags_add(sp - 0xc, 0xc);                   /* add esp, 0xc */
    g_esp = sp + 0x10;                          /* ret 0xc */
    return 1;
}

/* fld dword [a]; fcomp dword [b]; fnstsw ax: the compare's code into ax's
 * C0/C2/C3 bits, the x87 push and pop as the lifted code makes them */
static inline uint32_t fcomp_sw(uint32_t eax, uint32_t a, uint32_t b)
{
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a));
    const int c = FPU_CMP(g_st[0], (double)hle_f32(b));
    fp_pop_impl(g_st, &g_fp_top);
    return (eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
}

/* exe:0x479040 (ecx the ground, out, to, from), thiscall ret 0xc: what lies
 * under `to` coming from `from`, into out (0x34 bytes: +0 flags, +4 the node,
 * +8 the height, +0x1c, +0x30 the triangle). out+0, +8, +0x1c zeroed;
 * 0x479170 (out, to, from), lifted; the triangle by the walk 0x4785a0 (out,
 * to, from), else by 0x4784b0 (&out+4, to). A triangle: with bit 31 of its
 * +0x18 and [this+0x22e8] zero, out copied, 0x478de0 (out, triangle, to,
 * from) lifted, and the copy put back unless out+0x1c went below the copy's;
 * without that bit and out+0x1c equal to the float at 0x4952f4, 0x477830
 * (out, triangle, to). None: with out+0x1c equal to that float, 0x478b60 (out,
 * to, from) lifted and out+0 = 0x8000. Returns 1 when out+8 is above that
 * float, else 0. The walk, 0x4784b0 and 0x477830 are this file's routines,
 * called straight away; frames, call slots, the x87 pushes and pops, the
 * registers and the flags of the final add esp, 0x38 as the lifted code. */
static int hle_479040(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t out = MEM32(sp + 4), to = MEM32(sp + 8), from = MEM32(sp + 0xc), self = g_ecx;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t s = sp - 0x48;               /* esp after sub esp, 0x38 and the four pushes */
    MEM32(sp - 0x3c) = ebx0, MEM32(sp - 0x40) = ebp0, MEM32(sp - 0x44) = esi0, MEM32(sp - 0x48) = edi0;
    const uint32_t zero = 0x4952F4u;            /* the float compared with */
    hle_touch(out, 0x34);
#define REGS(a_, c_, d_, si_, di_) (g_eax = (a_), g_ecx = (c_), g_edx = (d_), g_ebx = out, g_ebp = to, g_esi = (si_), g_edi = (di_))
    MEM32(s - 4) = from, MEM32(s - 8) = to, MEM32(s - 0xc) = out;   /* push edi, ebp, ebx */
    MEM32(sp - 0x38) = self;
    MEM32(out) = 0, MEM32(out + 8) = 0, MEM32(out + 0x1c) = 0;
    REGS(0, self, g_edx, self, from);
    call_atn(s - 0xc, 0x00479170u, sub_00479170);             /* plain ret: esp back to s - 0xc */
    MEM32(s - 0x10) = from, MEM32(s - 0x14) = to, MEM32(s - 0x18) = out;
    MEM32(s - 0x1c) = RECOMP_RETADDR;
    REGS(g_eax, g_ecx, g_edx, self, from);
    g_esp = s - 0x1c;
    if (!hle_4785a0())
        call_atn(s - 0x18, 0x004785A0u, sub_004785A0);
    uint32_t eax = g_eax, ecx = g_ecx, edx = eax;   /* mov edx, eax; add esp, 0x18 */
    if (!edx) {
        MEM32(s - 4) = to, MEM32(s - 8) = out + 4;  /* push ebp; lea eax, [ebx+4]; push eax */
        MEM32(s - 0xc) = RECOMP_RETADDR;
        REGS(out + 4, self, edx, self, from);
        g_esp = s - 0xc;
        if (!hle_4784b0())
            call_atn(s - 8, 0x004784B0u, sub_004784B0);
        eax = g_eax, ecx = g_ecx, edx = eax;
    }
    if (!edx) {                                 /* no triangle */
        eax = fcomp_sw(eax, out + 0x1c, zero);
        if (eax & 0x4000u) {                    /* test ah, 0x40: equal (or unordered) */
            MEM32(s - 4) = from, MEM32(s - 8) = to, MEM32(s - 0xc) = out;
            REGS(eax, self, edx, self, from);
            call_atn(s - 0xc, 0x00478B60u, sub_00478B60);     /* ret 0xc */
            eax = g_eax, ecx = g_ecx, edx = g_edx;
            MEM32(out) = 0x8000;
        }
    } else if (MEM32(edx + 0x18) & 0x80000000u) {
        eax = MEM32(self + 0x22E8);
        if (!eax) {
            const uint32_t copy = s + 0x14;     /* rep movsd: 13 words of out into the frame */
            memcpy((void *)ADDR(copy), (const void *)ADDR(out), 0x34);
            MEM32(s - 4) = from, MEM32(s - 8) = to, MEM32(s - 0xc) = edx, MEM32(s - 0x10) = out;
            REGS(eax, self, edx, out + 0x34, copy + 0x34);
            call_atn(s - 0x10, 0x00478DE0u, sub_00478DE0);    /* ret 0x10 */
            eax = g_eax, ecx = g_ecx, edx = g_edx;
            eax = fcomp_sw(eax, out + 0x1c, copy + 0x1c);
            if (eax & 0x0100u) {                /* test ah, 1: below (or unordered): the copy back */
                memcpy((void *)ADDR(out), (const void *)ADDR(copy), 0x34);
                ecx = 0;
            }
        }
    } else {
        eax = fcomp_sw(eax, out + 0x1c, zero);
        if (eax & 0x4000u) {
            MEM32(s - 4) = to, MEM32(s - 8) = edx, MEM32(s - 0xc) = out;
            MEM32(s - 0x10) = RECOMP_RETADDR;
            REGS(eax, self, edx, self, from);
            g_esp = s - 0x10;
            if (!hle_477830())
                call_atn(s - 0xc, 0x00477830u, sub_00477830);
            eax = g_eax, ecx = g_ecx, edx = g_edx;
        }
    }
#undef REGS
    eax = fcomp_sw(eax, out + 8, zero);
    g_eax = (eax & 0x4100u) ? 0 : 1;            /* test ah, 0x41: not above */
    g_ecx = ecx, g_edx = edx;
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    flags_add(sp - 0x38, 0x38);                 /* add esp, 0x38 */
    g_esp = sp + 0x10;                          /* ret 0xc */
    return 1;
}
