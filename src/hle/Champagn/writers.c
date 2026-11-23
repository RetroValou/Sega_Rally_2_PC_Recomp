/* Champagn/writers.c — the podium scene's writers of model vertices as C (owner, 2026-11-23:
 * rewritten for the code's reading): each shim tells src/dx6's freeze what it is about to write
 * (fast builds, SR2_FREEZE_SCENERY), runs the kernel (src/game/mesh.c) and leaves the registers,
 * flags, stack slots and x87 window as the lifted code does; the device's methods and the module's
 * other functions called as the lifted code calls them. Spec: docs/game/hle/Champagn/writers.md.
 * Addresses are the DLL's preferred ones; its globals are read at the module's base + their RVA.
 * Part of Champagn_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */
#include "../../game/mesh.c"   /* the kernels (readable layer) */

static inline int cw_overlap(uint32_t a, uint32_t an, uint32_t b, uint32_t bn)
{
    return a < b + bn && b < a + an;
}

/* a method of the podium's device [B+0xa7c18] at slot `off`, its arguments below s (the device the
 * lowest); eax the device and ecx or edx its vtable, as each call site loads them */
static void cw_dev(uint32_t s, uint32_t off)
{
    const uint32_t D = MEM32(BASE_Champagn + 0xA7C18u);
    ch_method(s, MEM32(MEM32(D) + off));
}

/* Champagn:0x10006f20 (verts, n), cdecl: the 4 vertices at verts get the texture coordinates of
 * the 32-byte entry n of the table at B+0x1c8f0 (mesh_set_texture_coordinates). push esi / pop esi;
 * eax past the entry, ecx past the last vertex's +0x1c, edx 0 (dec: the carry of the last add
 * ecx). Declines a table entry overlapping the vertices. */
static int hle_10006f20(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t v = MEM32(sp + 4), pairs = (MEM32(sp + 8) << 5) + BASE_Champagn + 0x1C8F0u;
    if (cw_overlap(pairs, 32, v, 4 * 32))
        return 0;
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(v, 4u * 32u);
#endif
    MEM32(sp - 4) = g_esi;
    hle_touch(v, 4 * 32);
    mesh_set_texture_coordinates(GUEST_W(mesh_vertex, v), 4, GUEST(guest_u32, pairs));
    const uint32_t last = v + 0x1C + 0x60;
    g_eax = pairs + 32, g_ecx = last + 0x20, g_edx = 0;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = (uint32_t)(last + 0x20u < last);
    g_esp = sp + 4;
    return 1;
}

/* Champagn:0x10004720 (no arguments): when the holder h = [B+0xa69bc] is set: 0x10006910 and
 * 0x10007650 (thiscall [B+0xa7c14]; its result), the device's +0x54 ([h+4]), the renderer
 * [B+0xa7c14]'s +0xf688 = 1 and its [+8]'s +0x18 (1); then four times (i = 0..3): 0x1000e3d0
 * (thiscall the key-framed object [B+0xa69b8]; the time [B+0xa34d8 + 4i]), the mesh [h]'s 16
 * vertices the texture coordinates of the pairs [B+0xa6968 + 4i] (mesh_set_texture_coordinates),
 * the device's +0x90 (push), +0xa8 (the point B+0xa6978 + 0x10 i plus the offset B+0xa7780, each
 * an x87 sum stored as a float), +0x50 (0), 0x10009760 (thiscall [B+0xa7c14]; the mesh) and +0x98
 * (pop); then +0xf688 = 0 and [+8]'s +0x18 (0). Every step of the podium (the freeze told: never
 * frozen). ebx, ebp, esi, edi pushed and popped (ebp the last pair's v word in between); eax, ecx,
 * edx and the flags as the last method leaves them; one x87 slot used. Declines pairs overlapping
 * the vertices. */
static int hle_10004720(void)
{
    const uint32_t B = BASE_Champagn, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t h = MEM32(B + 0xA69BCu);
    g_eax = h;
    if (!h) {
        hle_flags_test(0);
        g_esp = sp + 4;
        return 1;
    }
    const uint32_t mesh = MEM32(h), v = MEM32(mesh);
    for (uint32_t i = 0; i < 4; i++)
        if (cw_overlap(MEM32(B + 0xA6968u + 4 * i), 16 * 8, v, 16 * 32) || cw_overlap(mesh, 4, v, 16 * 32))
            return 0;
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(v, 16u * 32u);
    {
        const uint32_t k = MEM32(B + 0xA69B8u);
        if (k)
            d3d_vertices_mobile(MEM32(k + 0x10), MEM32(k) * 32u);
    }
#endif
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_ebp, MEM32(sp - 0xC) = g_esi, MEM32(sp - 0x10) = g_edi;
    const uint32_t E = sp - 0x10;
    ch_call(E, sub_10006910);
    g_esp = E;
    g_ecx = MEM32(B + 0xA7C14u);
    MEM32(E - 4) = g_eax;
    ch_call(E - 4, sub_10007650);               /* thiscall, ret 4 */
    uint32_t D = MEM32(B + 0xA7C18u);
    g_edx = MEM32(MEM32(B + 0xA69BCu) + 4), g_eax = D, g_ecx = MEM32(D);
    MEM32(E - 4) = g_edx, MEM32(E - 8) = D;
    cw_dev(E - 8, 0x54);
    {
        const uint32_t r = MEM32(B + 0xA7C14u);
        hle_touch(r + 0xF688u, 4);
        MEM32(r + 0xF688u) = 1;
        const uint32_t o = MEM32(r + 8);
        g_eax = o, g_ecx = MEM32(o);
        MEM32(E - 4) = 1, MEM32(E - 8) = o;
        ch_method(E - 8, MEM32(g_ecx + 0x18));
    }
    const uint32_t ebx = MEM32(MEM32(B + 0xA69BCu));
    g_edx = MEM32(B + 0xA69BCu), g_ebx = ebx, g_edi = 0;
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t esi = B + 0xA697Cu + 0x10u * i;
        g_esi = esi, g_edi = 4 * i;
        g_eax = MEM32(B + 0xA34D8u + 4 * i), g_ecx = MEM32(B + 0xA69B8u);
        MEM32(E - 4) = g_eax;
        ch_call(E - 4, sub_1000E3D0);           /* thiscall, ret 4 */
        const uint32_t vv = MEM32(ebx), pairs = MEM32(B + 0xA6968u + 4 * i);
        hle_touch(vv, 16 * 32);
        mesh_set_texture_coordinates(GUEST_W(mesh_vertex, vv), 16, GUEST(guest_u32, pairs));
        g_ebp = MEM32(pairs + 0x7C);
        D = MEM32(B + 0xA7C18u);
        g_eax = D, g_ecx = MEM32(D), g_edx = 0;
        MEM32(E - 4) = D;
        cw_dev(E - 4, 0x90);
        D = MEM32(B + 0xA7C18u);
        const uint32_t vt = MEM32(D);
        hle_put_f32(E - 4, (float)((double)hle_f32(B + 0xA7788u) + (double)hle_f32(esi + 4)));
        hle_put_f32(E - 8, (float)((double)hle_f32(B + 0xA7784u) + (double)hle_f32(esi)));
        hle_put_f32(E - 0xC, (float)((double)hle_f32(B + 0xA7780u) + (double)hle_f32(esi - 4)));
        MEM32(E - 0x10) = D;
        g_eax = D, g_edx = vt;
        cw_dev(E - 0x10, 0xA8);
        D = MEM32(B + 0xA7C18u);
        g_eax = D, g_ecx = MEM32(D);
        MEM32(E - 4) = 0, MEM32(E - 8) = D;
        cw_dev(E - 8, 0x50);
        g_ecx = MEM32(B + 0xA7C14u);
        MEM32(E - 4) = ebx;
        ch_call(E - 4, sub_10009760);           /* thiscall, ret 4 */
        D = MEM32(B + 0xA7C18u);
        g_eax = D, g_edx = MEM32(D);
        MEM32(E - 4) = D;
        cw_dev(E - 4, 0x98);
        g_ebx = ebx, g_esi = esi + 0x10, g_edi = 4 * i + 4;
    }
    hle_x87_clear_from(7);
    {
        const uint32_t r = MEM32(B + 0xA7C14u);
        hle_touch(r + 0xF688u, 4);
        MEM32(r + 0xF688u) = 0;
        const uint32_t o = MEM32(r + 8);
        g_eax = o, g_ecx = MEM32(o);
        MEM32(E - 4) = 0, MEM32(E - 8) = o;
        ch_method(E - 8, MEM32(g_ecx + 0x18));
    }
    g_edi = MEM32(E), g_esi = MEM32(E + 4), g_ebp = MEM32(E + 8), g_ebx = MEM32(E + 0xC);
    g_esp = sp + 4;
    return 1;
}

/* Champagn:0x10004cb0 (item, b), cdecl: one drop of the spray drawn: the device's +0x94 (push) and
 * +0x88 (item + 0xc: a translation); the scale s = [item+0x4c] times the float at B+0x1c8ac,
 * doubled unless the race block [B+0xa7c0c]'s +0x38 is 1, 0.7 when below the float at B+0x1c8a8
 * (x87 compare: unordered too), kept in the item's argument slot; +0xb8 (s three times);
 * 0x100071b0 (the angle of the item's [[item+4]] +0x14, +0x18), +0xcc (its negation), +0xdc
 * ([item+0x50]); the shared quad m = [[B+0xa69c0]]: its state word [[m+8]] = -1, the alpha a =
 * 0x10007270(s times the float at B+0x1c8a4) clamped to 0..255, every vertex's colour a << 24 |
 * 0xffffff (mesh_set_colour; the freeze told as a fade: the mesh stays frozen); then +0x3c (b),
 * 0x10009760 (thiscall [B+0xa7c14]; m), +0x3c (0), +0x98 (pop). The frame: 0x10 bytes, esi; eax,
 * ecx, edx as the last method leaves them; the flags of add esp, 0x10; one x87 slot used. Declines
 * a quad of no vertex (2^32 turns) or whose words are among its vertices. */
static int hle_10004cb0(void)
{
    const uint32_t B = BASE_Champagn, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    {
        const uint32_t m = MEM32(MEM32(B + 0xA69C0u)), n = MEM32(m + 0xC), v = MEM32(m);
        if (!n || n > 0x100000u || cw_overlap(m, 0x10, v, n * 32u) || cw_overlap(MEM32(m + 8), 4, v, n * 32u) ||
            cw_overlap(MEM32(m + 8), 4, m, 0x10))
            return 0;
    }
    const uint32_t item = MEM32(sp + 4), E = sp - 0x14;
    MEM32(E) = g_esi;                           /* sub esp, 0x10; push esi */
    uint32_t D = MEM32(B + 0xA7C18u);
    g_eax = D, g_ecx = MEM32(D);
    MEM32(E - 4) = D;
    cw_dev(E - 4, 0x94);
    g_esi = item;
    D = MEM32(B + 0xA7C18u);
    g_eax = D, g_edx = MEM32(D), g_ecx = item + 0xC;
    MEM32(E - 4) = item + 0xC, MEM32(E - 8) = D;
    cw_dev(E - 8, 0x88);
    /* the scale: fld, fmul, fst; fadd st0, st0 and fst unless the mode is 1; fcomp */
    double s = (double)hle_f32(item + 0x4C) * (double)hle_f32(B + 0x1C8ACu);
    const uint32_t rb = MEM32(B + 0xA7C0Cu);
    g_edx = rb;
    hle_put_f32(sp + 4, (float)s);
    if (MEM32(rb + 0x38) != 1) {
        s = s + s;
        hle_put_f32(sp + 4, (float)s);
    }
    {
        const double lim = (double)hle_f32(B + 0x1C8A8u);
        if (!(s >= lim))                        /* C0: below, or unordered */
            MEM32(sp + 4) = 0x3F333333u;
    }
    const uint32_t sb = MEM32(sp + 4);
    D = MEM32(B + 0xA7C18u);
    g_eax = sb, g_ecx = D, g_edx = MEM32(D);
    MEM32(E - 4) = sb, MEM32(E - 8) = sb, MEM32(E - 0xC) = sb, MEM32(E - 0x10) = D;
    cw_dev(E - 0x10, 0xB8);
    {
        const uint32_t o = MEM32(MEM32(item + 4));
        const uint32_t a = MEM32(o + 0x14), b = MEM32(o + 0x18);
        g_eax = b, g_ecx = a, g_edx = b;
        MEM32(E - 4) = b, MEM32(E - 8) = a;
        MEM32(sp - 0xC) = a, MEM32(sp - 8) = b;
        ch_call(E - 8, sub_100071B0);
        g_esp = E;
        D = MEM32(B + 0xA7C18u);
        const uint32_t ang = g_eax;
        g_ecx = D, g_edx = MEM32(D);
        g_eax = (uint32_t)-(int32_t)ang;
        g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = ang, g_flag_cf = ang != 0;   /* neg eax */
        MEM32(E - 4) = g_eax, MEM32(E - 8) = D;
        cw_dev(E - 8, 0xCC);
    }
    D = MEM32(B + 0xA7C18u);
    g_edx = MEM32(item + 0x50), g_eax = D, g_ecx = MEM32(D);
    MEM32(E - 4) = g_edx, MEM32(E - 8) = D;
    cw_dev(E - 8, 0xDC);
    const uint32_t m = MEM32(MEM32(B + 0xA69C0u)), state = MEM32(m + 8);
    g_esi = m;
    hle_put_f32(E - 4, (float)((double)hle_f32(sp + 4) * (double)hle_f32(B + 0x1C8A4u)));
    hle_touch(state, 4);
    MEM32(state) = 0xFFFFFFFFu;
    g_ecx = state;
    ch_call(E - 4, sub_10007270);
    g_esp = E;
    int32_t a = (int32_t)g_eax;
    if (a < 0) {
        a = 0;
        hle_flags_test(0);
    } else {
        flags_cmp_i((uint32_t)a, 0xFF);
        if (a > 0xFF)
            a = 0xFF;
    }
    hle_x87_clear_from(7);
    const uint32_t v = MEM32(m), n = MEM32(m + 0xC), colour = (uint32_t)a << 24 | 0xFFFFFFu;
#ifdef SR2_FREEZE_SCENERY
    d3d_fade_hint(v, n);
#endif
    hle_touch(v, n * 32u);
    mesh_set_colour(GUEST_W(mesh_vertex, v), n, colour);
    D = MEM32(B + 0xA7C18u);
    g_ecx = MEM32(sp + 8), g_eax = D, g_edx = MEM32(D);
    MEM32(E - 4) = g_ecx, MEM32(E - 8) = D;
    cw_dev(E - 8, 0x3C);
    g_ecx = MEM32(B + 0xA7C14u);
    MEM32(E - 4) = m;
    ch_call(E - 4, sub_10009760);               /* thiscall, ret 4 */
    D = MEM32(B + 0xA7C18u);
    g_eax = D, g_edx = MEM32(D);
    MEM32(E - 4) = 0, MEM32(E - 8) = D;
    cw_dev(E - 8, 0x3C);
    D = MEM32(B + 0xA7C18u);
    g_eax = D, g_ecx = MEM32(D);
    MEM32(E - 4) = D;
    cw_dev(E - 4, 0x98);
    g_esi = MEM32(E);
    g_flag_k = FK_ADD, g_flag_a = sp - 0x10, g_flag_b = 0x10, g_flag_cf = (uint32_t)(sp < sp - 0x10);   /* add esp, 0x10 */
    g_esp = sp + 4;
    return 1;
}
