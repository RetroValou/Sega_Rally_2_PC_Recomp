/* exe/writers.c — the game's writers of model vertices as C (owner, 2026-11-23: rewritten for the
 * code's reading, before the scenery's short-circuit): each shim tells src/dx6's freeze what it is
 * about to write (fast builds, SR2_FREEZE_SCENERY), runs the kernel (src/game/mesh.c), and leaves
 * the registers, flags, stack slots and x87 window as the lifted code does. Spec:
 * docs/game/hle/exe/writers.md. Part of exe_hle.c, included there: one translation unit per
 * module, never compiled alone (src/hle/README.md « Files »). */
#include "../../game/mesh.c"   /* the kernels (readable layer) */

/* do [a, a + an) and [b, b + bn) share a byte? */
static inline int wr_overlap(uint32_t a, uint32_t an, uint32_t b, uint32_t bn)
{
    return a < b + bn && b < a + an;
}

/* MXCSR's rounding the default one (the colour blend's kernel and the morph's single precision) */
static inline int wr_mxcsr_default(void)
{
    return !((g_mxcsr >> 13) & 3);
}

/* exe:0x459610 (mesh, pairs), cdecl: the mesh's [mesh+0xc] vertices (at [mesh]) get the pairs'
 * words as their texture coordinates (mesh_set_texture_coordinates). push esi / pop esi; eax the
 * pairs' end, ecx the last vertex's +0x1c plus 0x20, edx 0 (dec: the carry of the last add ecx).
 * Declines a mesh of no vertex (the lifted loop would run 2^32 times) and pairs overlapping the
 * vertices or the mesh's two words. */
static int hle_459610(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t m = MEM32(sp + 4), pairs = MEM32(sp + 8), v = MEM32(m), n = MEM32(m + 0xC);
    if (!n || n > 0x100000u || wr_overlap(pairs, n * 8u, v, n * 32u) || wr_overlap(m, 0x10, v, n * 32u))
        return 0;
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(v, n * 32u);
#endif
    MEM32(sp - 4) = g_esi;                      /* push esi */
    hle_touch(v, n * 32u);
    mesh_set_texture_coordinates(GUEST_W(mesh_vertex, v), n, GUEST(guest_u32, pairs));
    const uint32_t last = v + 0x1C + 0x20u * (n - 1);
    g_eax = pairs + 8u * n, g_ecx = last + 0x20u, g_edx = 0;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = (uint32_t)(last + 0x20u < last);
    g_esp = sp + 4;                             /* pop esi; ret */
    return 1;
}

/* exe:0x482080 (state), thiscall ret 4: the gate's mesh m = [[this+0xc0]]; when its type (+0x18)
 * is 0xa, its [m+0xc] vertices get the texture coordinates of the pairs [[this+0xe4] + 4 state]
 * (mesh_set_texture_coordinates). The freeze is told first (its vertices taken as new). push esi
 * (and ebx, edi on the loop's path) popped back; eax m; on the loop's path ecx the pairs' end,
 * edx 0x20 n, the flags of cmp n, n; else the flags of the type's or the count's test. Declines
 * pairs or the mesh's words overlapping the vertices (the loop reads them again each time). */
static int hle_482080(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, m = MEM32(MEM32(self + 0xC0u)), type = MEM32(m + 0x18);
    uint32_t pairs = 0, n = 0, v = 0;
    if (type == 0xA) {
        pairs = MEM32(MEM32(self + 0xE4u) + 4u * MEM32(sp + 4));
        n = MEM32(m + 0xC), v = MEM32(m);
        if (n && (n > 0x100000u || wr_overlap(pairs, n * 8u, v, n * 32u) || wr_overlap(m, 0x1C, v, n * 32u)))
            return 0;
    }
    MEM32(sp - 4) = g_esi;                      /* push esi */
    g_eax = m;
    if (type != 0xA) {
        flags_cmp(type, 0xA);
        g_esp = sp + 8;                         /* pop esi; ret 4 */
        return 1;
    }
    g_edx = n, g_ecx = pairs;
    if (!n) {
        hle_flags_test(0);
        g_esp = sp + 8;
        return 1;
    }
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_written(v, n * 32u);
#endif
    MEM32(sp - 8) = g_ebx, MEM32(sp - 0xC) = g_edi;   /* push ebx, edi */
    hle_touch(v, n * 32u);
    mesh_set_texture_coordinates(GUEST_W(mesh_vertex, v), n, GUEST(guest_u32, pairs));
    g_ecx = pairs + 8u * n, g_edx = 0x20u * n;
    flags_cmp(n, n);
    g_esp = sp + 8;
    return 1;
}

/* exe:0x480790 (mesh, colour), ret 8: every one of the mesh's [mesh+0xc] vertices gets the colour
 * (mesh_set_colour; the freeze told as a fade: the mesh stays frozen, its colours sent). eax the
 * last vertex's +0x10 plus 0x20, ecx 0, edx the colour (dec: the carry of the last add eax).
 * Declines a mesh of no vertex (2^32 turns) and one whose two words are among its vertices. */
static int hle_480790(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t m = MEM32(sp + 4), colour = MEM32(sp + 8), v = MEM32(m), n = MEM32(m + 0xC);
    if (!n || n > 0x100000u || wr_overlap(m, 0x10, v, n * 32u))
        return 0;
#ifdef SR2_FREEZE_SCENERY
    d3d_fade_hint(v, n);
#endif
    hle_touch(v, n * 32u);
    mesh_set_colour(GUEST_W(mesh_vertex, v), n, colour);
    const uint32_t last = v + 0x10 + 0x20u * (n - 1);
    g_eax = last + 0x20u, g_ecx = 0, g_edx = colour;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = (uint32_t)(last + 0x20u < last);
    g_esp = sp + 0xC;
    return 1;
}

/* the colour blend's last call as the lifted loop makes it (exe:0x491670 through fade.c's
 * cblend_at): its three arguments below S, its return slot, its pushes, its registers and xmm
 * lanes; ebx, esi, edi as the loop holds them at that call */
static void wr_last_blend(uint32_t S, uint32_t from, uint32_t to, uint32_t t_bits, uint32_t ebx, uint32_t esi,
                          uint32_t edi)
{
    MEM32(S - 4) = t_bits, MEM32(S - 8) = to, MEM32(S - 0xC) = from;
    MEM32(S - 0x10) = RECOMP_RETADDR;
    const uint32_t b0 = g_ebx, s0 = g_esi, d0 = g_edi;
    g_ebx = ebx, g_esi = esi, g_edi = edi;
    cblend_at(S - 0x10);
    g_ebx = b0, g_esi = s0, g_edi = d0;
}

/* exe:0x480460 (mesh, t), thiscall ret 8: the sky's or the sea's colours: each of the mesh's
 * vertices the blend by t of the object's two sets ([this+0x2c], [this+0x30], at the mesh's place
 * in [this+0x18]), opaque (mesh_blend_colours). ebx, ebp, esi, edi pushed and popped; eax, ecx,
 * edx, xmm0-2 as the last blend leaves them, eax with the alpha; dec's flags. Declines no vertex,
 * |t| above 100 or a rounding mode not MXCSR's default (the kernel's range), a mesh whose words are
 * among its vertices. */
static int hle_480460(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, m = MEM32(sp + 4), tb = MEM32(sp + 8), v = MEM32(m), n = MEM32(m + 0xC);
    const float t = hle_f32(sp + 8);
    if (!n || n > 0x100000u || !(fabsf(t) <= 100.0f) || !wr_mxcsr_default() || wr_overlap(m, 0x10, v, n * 32u))
        return 0;
    const uint32_t rebase = v - MEM32(self + 0x18), from = MEM32(self + 0x2C) + rebase, to = MEM32(self + 0x30) + rebase;
#ifdef SR2_FREEZE_SCENERY
    d3d_fade_hint(v, n);
#endif
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_ebp, MEM32(sp - 0xC) = g_esi, MEM32(sp - 0x10) = g_edi;
    const uint32_t k = n - 1;                   /* the last vertex: its blend made as the lifted call */
    const uint32_t last_from = MEM32(from + 0x10 + 0x20u * k), last_to = MEM32(to + 0x10 + 0x20u * k);
    hle_touch(v, n * 32u);
    mesh_blend_colours(GUEST_W(mesh_vertex, v), GUEST(mesh_vertex, from), GUEST(mesh_vertex, to), n, t, 0xFF000000u);
    const uint32_t ebx = v + 0x10 + 0x20u * k;
    wr_last_blend(sp - 0x10, last_from, last_to, tb, ebx, from + 0x10 + 0x20u * k, to + 0x10 + 0x20u * k);
    g_eax |= 0xFF000000u;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = (uint32_t)(ebx + 0x20u < ebx);
    g_esp = sp + 0xC;                           /* pops; ret 8 */
    return 1;
}

/* exe:0x480c60 (mesh, timer, t), thiscall ret 0xc: as 0x480460 but the alpha from a time: a =
 * cvtss2si((float)((timer+0x74 - timer+0x70) as an integer, times t, plus timer+0x70) on the x87),
 * each colour the blend | a << 24. ecx pushed first and popped last: it ends as timer+0x70; the
 * mesh's argument slot holds the count, then 0; the timer's slot the difference; the float below
 * the frame. Declines as 0x480460. */
static int hle_480c60(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, m = MEM32(sp + 4), timer = MEM32(sp + 8), tb = MEM32(sp + 0xC);
    const uint32_t v = MEM32(m), n = MEM32(m + 0xC);
    const float t = hle_f32(sp + 0xC);
    if (!n || n > 0x100000u || !(fabsf(t) <= 100.0f) || !wr_mxcsr_default() || wr_overlap(m, 0x10, v, n * 32u))
        return 0;
    const uint32_t rebase = v - MEM32(self + 0x18), from = MEM32(self + 0x2C) + rebase, to = MEM32(self + 0x30) + rebase;
    const uint32_t start = MEM32(timer + 0x70), diff = MEM32(timer + 0x74) - start;
#ifdef SR2_FREEZE_SCENERY
    d3d_fade_hint(v, n);
#endif
    MEM32(sp - 4) = g_ecx, MEM32(sp - 8) = g_ebx, MEM32(sp - 0xC) = g_ebp, MEM32(sp - 0x10) = g_esi;
    MEM32(sp - 0x14) = g_edi;
    MEM32(sp + 4) = n;                          /* the count over the mesh's slot */
    MEM32(sp + 8) = diff;
    MEM32(sp - 4) = start;                      /* over the pushed ecx */
    /* fild, fmul (the float t), fiadd, fstp: each x87 operation rounded to 53 bits */
    const double x = (double)(int32_t)diff * (double)t;
    const float when = (float)(x + (double)(int32_t)start);
    hle_put_f32(sp - 0x18, when);               /* push ecx; fstp [esp] */
    MEM32(sp - 0x1C) = RECOMP_RETADDR;          /* call 0x46b660 */
    const uint32_t alpha = (uint32_t)hle_cvt_i32((double)when) << 24;
    const uint32_t k = n - 1;
    const uint32_t last_from = MEM32(from + 0x10 + 0x20u * k), last_to = MEM32(to + 0x10 + 0x20u * k);
    hle_touch(v, n * 32u);
    mesh_blend_colours(GUEST_W(mesh_vertex, v), GUEST(mesh_vertex, from), GUEST(mesh_vertex, to), n, t, alpha);
    const uint32_t ebp = v + 0x10 + 0x20u * k;
    wr_last_blend(sp - 0x14, last_from, last_to, tb, alpha, from + 0x10 + 0x20u * k, to + 0x10 + 0x20u * k);
    MEM32(sp + 4) = 0;                          /* the counter's last store */
    g_eax = 0;
    hle_x87_clear_from(7);
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = (uint32_t)(ebp + 0x20u < ebp);
    g_ecx = start;                              /* pop ecx */
    g_esp = sp + 0x10;                          /* ret 0xc */
    return 1;
}

/* exe:0x4579d0 (an object), thiscall: 0x483930 (this), 0x482690 (thiscall this + 0xf0; this +
 * 0x30, [this + 0xec]); the holder h = [this+0x28] (its +0xc set to -1 when 0) and its mesh [h]:
 * every vertex's colour capped by the race block [0x50b108]'s +0x10 light (mesh_cap_colours). The
 * freeze is told when the light differs from the last one this mesh met. The frame: 0x14 bytes,
 * esi, edi (and ebx in the loop) pushed and popped; the light kept at [esp+0x18] and its red and
 * green bytes at +0xa, +0xb, the last vertex's red, green and blue bytes at +0x14, +0x18, +0x10
 * (after the push of ebx); eax the count, ecx past the last colour, edx the last blue; the flags
 * of add esp, 0x14. Declines a holder or a mesh whose words are among its vertices. */
static int hle_4579d0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    {                                           /* the mesh read now only to decline: the calls first */
        const uint32_t h = MEM32(self + 0x28), m = MEM32(h), v = MEM32(m), n = MEM32(m + 0xC);
        if (n > 0x100000u || (n && (wr_overlap(m, 0x10, v, n * 32u) || wr_overlap(h, 0x10, v, n * 32u))))
            return 0;
    }
    const uint32_t F = sp - 0x1C;               /* sub esp, 0x14; push esi, edi */
    MEM32(sp - 0x18) = g_esi, MEM32(sp - 0x1C) = g_edi;
    g_esi = self;
    RECOMP_CALL_SITE(0x004579DCu);
    call_atn(F, 0x00483930u, sub_00483930);
    g_eax = MEM32(self + 0xEC);
    MEM32(F - 4) = g_eax, MEM32(F - 8) = self + 0x30;
    g_ecx = self + 0xF0;
    RECOMP_CALL_SITE(0x004579F2u);
    call_atn(F - 8, 0x00482690u, sub_00482690);
    const uint32_t h = MEM32(self + 0x28), m = MEM32(h), cnt0 = MEM32(h + 0xC);
    if (!cnt0) {
        hle_touch(h + 0xC, 4);
        MEM32(h + 0xC) = 0xFFFFFFFFu;
    }
    const uint32_t light = MEM32(MEM32(0x50B108u) + 0x10);
    MEM32(F + 0x18) = light;
    MEM8(F + 0xA) = (uint8_t)(light >> 16), MEM8(F + 0xB) = (uint8_t)(light >> 8);
    const uint32_t v = MEM32(m), n = MEM32(m + 0xC);
    g_edx = MEM32(0x50B108u);
    g_edi = m, g_eax = v, g_ecx = n, g_esi = 0;
    if (!n) {
        g_ecx = 0, g_eax = v;
        g_esi = MEM32(F + 4), g_edi = MEM32(F);  /* pop edi, esi */
        flags_add(sp - 0x14, 0x14);
        g_esp = sp + 4;
        return 1;
    }
#ifdef SR2_FREEZE_SCENERY
    {
        static struct { uint32_t v, cap; } seen[1024];
        const uint32_t cap = light & 0xFFFFFFu, s = (v * 2654435761u) >> 22;
        if (seen[s].v != v || seen[s].cap != cap) {
            seen[s].v = v, seen[s].cap = cap;
            d3d_fade_hint(v, n);
        }
    }
#endif
    MEM32(F - 4) = g_ebx;                       /* push ebx: the loop's frame is F - 4 */
    const uint32_t L = F - 4, last = MEM32(v + 0x10 + 0x20u * (n - 1));
    hle_touch(v, n * 32u);
    mesh_cap_colours(GUEST_W(mesh_vertex, v), n, light);
    {                                           /* the last vertex's bytes in the frame, as its turn left them */
        uint32_t red = (last >> 16) & 0xFFu, green = (last >> 8) & 0xFFu, blue = last & 0xFFu;
        if (red > ((light >> 16) & 0xFFu))
            red = (light >> 16) & 0xFFu;
        if (green > ((light >> 8) & 0xFFu))
            green = (light >> 8) & 0xFFu;
        if (blue > (light & 0xFFu))
            blue = light & 0xFFu;
        MEM8(L + 0x10) = (uint8_t)blue, MEM8(L + 0x14) = (uint8_t)red, MEM8(L + 0x18) = (uint8_t)green;
        g_edx = blue;
    }
    g_eax = n, g_ecx = v + 0x10 + 0x20u * n;
    g_ebx = MEM32(L);                           /* pop ebx */
    g_edi = MEM32(F), g_esi = MEM32(F + 4);
    flags_add(sp - 0x14, 0x14);
    g_esp = sp + 4;
    return 1;
}

/* exe:0x484a50 (a, b, t), thiscall ret 0xc: a key-framed mesh (this: +0 its vertex count, +0xc
 * its frames' table, +0x10 its output vertices): each output position frame a's plus t (frame b's
 * minus frame a's) (mesh_morph_positions), every step (the freeze told: never frozen). The frame:
 * 0x10 bytes (the difference vector at its bottom), ebx, ebp, esi, edi; the a argument's slot
 * the loop's counter. Per vertex the lifted code calls 0x46b730 (L = b - a) and 0x46b7e0 (L =
 * L t): their arguments and return slots stay below the frame, xmm0-2 the last product's lanes
 * (upper lanes zero), eax and ecx the count, edx L; one x87 slot used. The flags of add esp,
 * 0x10. Declines a rounding mode not MXCSR's default and an output overlapping a frame but on
 * it. */
static int hle_484a50(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, table = MEM32(self + 0xC), ia = MEM32(sp + 4), ib = MEM32(sp + 8);
    const uint32_t A = MEM32(table + 4u * ia), Bf = MEM32(table + 4u * ib), out = MEM32(self + 0x10);
    const int32_t count = (int32_t)MEM32(self);
    const uint32_t tb = MEM32(sp + 0xC);
    const float t = hle_f32(sp + 0xC);
    if (count > 0) {
        const uint32_t bytes = (uint32_t)count * 32u;
        if (count > 0x100000 || !wr_mxcsr_default() || wr_overlap(self, 0x14, out, bytes) ||
            (out != A && wr_overlap(out, bytes, A, bytes)) || (out != Bf && wr_overlap(out, bytes, Bf, bytes)))
            return 0;
    }
    MEM32(sp - 0x14) = g_ebx, MEM32(sp - 0x18) = g_ebp, MEM32(sp - 0x1C) = g_esi, MEM32(sp - 0x20) = g_edi;
    MEM32(sp + 4) = 0;
    if (count <= 0) {
        g_eax = table, g_ecx = ia, g_edx = ib;
        flags_add(sp - 0x10, 0x10);
        g_esp = sp + 0x10;
        return 1;
    }
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(out, (uint32_t)count * 32u);
#endif
    const uint32_t n = (uint32_t)count, k = n - 1, E = sp - 0x20, L = sp - 0x10;
    const mesh_vertex *a = GUEST(mesh_vertex, A), *b = GUEST(mesh_vertex, Bf);
    float step[3];                              /* the last vertex's L, read before the outputs are written */
    for (int c = 0; c < 3; c++)
        step[c] = (b[k].position[c] - a[k].position[c]) * t;
    hle_touch(out, n * 32u);
    mesh_morph_positions(GUEST_W(mesh_vertex, out), a, b, n, t);
    memcpy((void *)ADDR(L), step, 12);
    MEM32(E - 4) = A + 0x20u * k, MEM32(E - 8) = Bf + 0x20u * k, MEM32(E - 0xC) = L;
    MEM32(E - 0x10) = tb, MEM32(E - 0x14) = L, MEM32(E - 0x18) = L, MEM32(E - 0x1C) = RECOMP_RETADDR;
    for (int c = 0; c < 3; c++) {
        memcpy(&g_xmm[c].u32[0], &step[c], 4);
        g_xmm[c].u32[1] = g_xmm[c].u32[2] = g_xmm[c].u32[3] = 0;
    }
    MEM32(sp + 4) = n;
    hle_x87_clear_from(7);
    g_eax = n, g_ecx = n, g_edx = L;
    flags_add(sp - 0x10, 0x10);
    g_esp = sp + 0x10;
    return 1;
}

/* a method of the 3D device [0x50b114] at slot `off`, its arguments already below sp (the lowest
 * one, the device, at sp) */
static void wr_dev(uint32_t sp, uint32_t off, uint32_t site)
{
    call_va(sp, MEM32(MEM32(MEM32(0x50B114u)) + off), site);
}

/* exe:0x414840 (holder), thiscall ret 4: the mesh m = [holder]: its state word [[m+8]] = the
 * colour [this+0x7c]; its three vertices' x, y, colours and speculars (mesh_triangle_corners: w
 * [this+0x64], h [this+0x68], the factors at 0x4953ac and 0x4953b0, the specular [0x4d3a50]);
 * then the device's +0x90 (push), +0xa8 (this+0x1c..0x24), +0xdc ([this+0x60]), +0xd4
 * ([this+0x5c]), +0xcc ([this+0x58]), +0xb8 ([0x4aa490] three times), +0x100 (holder + 0x10,
 * [0x4aa494]: the sphere test), 0x46d050 (thiscall [0x50b110]; m) when it passes, +0x98 (pop).
 * Every step (the freeze told: never frozen). ebx, esi, edi pushed and popped; eax, ecx, edx and
 * the flags as the last method leaves them; one x87 slot used. Declines a state word or vertices
 * over the mesh's words. */
static int hle_414840(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, holder = MEM32(sp + 4), m = MEM32(holder), v = MEM32(m), state = MEM32(m + 8);
    if (wr_overlap(state, 4, m, 0xC) || wr_overlap(v, 3 * 32, m, 0xC) || wr_overlap(v, 3 * 32, self + 0x58, 0x28))
        return 0;
#ifdef SR2_FREEZE_SCENERY
    d3d_vertices_mobile(v, 3u * 32u);
#endif
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi, MEM32(sp - 0xC) = g_edi;
    const uint32_t E = sp - 0xC;
    g_ebx = holder, g_esi = self, g_edi = m;
    const uint32_t colour = MEM32(self + 0x7C);
    hle_touch(state, 4);
    MEM32(state) = colour;
    const uint32_t specular = MEM32(0x4D3A50u);
    hle_touch(v, 3 * 32);
    mesh_triangle_corners(GUEST_W(mesh_vertex, v), hle_f32(self + 0x64), hle_f32(self + 0x68), hle_f32(0x4953ACu),
                          hle_f32(0x4953B0u), colour, specular);
    hle_x87_clear_from(7);
    uint32_t D = MEM32(0x50B114u);
    g_eax = D, g_edx = MEM32(D), g_ecx = specular;
    MEM32(E - 4) = D;
    wr_dev(E - 4, 0x90, 0x004148E6u);
    D = MEM32(0x50B114u);
    MEM32(E - 4) = MEM32(self + 0x24), MEM32(E - 8) = MEM32(self + 0x20), MEM32(E - 0xC) = MEM32(self + 0x1C);
    MEM32(E - 0x10) = D;
    g_eax = D, g_ecx = MEM32(D), g_edx = MEM32(self + 0x1C);
    wr_dev(E - 0x10, 0xA8, 0x00414900u);
    static const uint8_t one_arg[3] = { 0x60, 0x5C, 0x58 };   /* +0xdc, +0xd4, +0xcc with this word */
    static const uint16_t one_off[3] = { 0xDC, 0xD4, 0xCC };
    static const uint32_t one_site[3] = { 0x00414912u, 0x00414924u, 0x00414936u };
    for (int i = 0; i < 3; i++) {
        D = MEM32(0x50B114u);
        MEM32(E - 4) = MEM32(self + one_arg[i]), MEM32(E - 8) = D;
        g_eax = D, g_ecx = MEM32(D), g_edx = MEM32(self + one_arg[i]);
        wr_dev(E - 8, one_off[i], one_site[i]);
    }
    {
        const uint32_t s = MEM32(0x4AA490u);
        D = MEM32(0x50B114u);
        MEM32(E - 4) = s, MEM32(E - 8) = s, MEM32(E - 0xC) = s, MEM32(E - 0x10) = D;
        g_eax = s, g_ecx = D, g_edx = MEM32(D);
        wr_dev(E - 0x10, 0xB8, 0x0041494Du);
    }
    {
        const uint32_t r = MEM32(0x4AA494u);
        D = MEM32(0x50B114u);
        flags_add(holder, 0x10);
        g_ebx = holder + 0x10;
        MEM32(E - 4) = r, MEM32(E - 8) = holder + 0x10, MEM32(E - 0xC) = D;
        g_eax = D, g_ecx = MEM32(D), g_edx = r;
        wr_dev(E - 0xC, 0x100, 0x00414966u);
    }
    hle_flags_test(g_eax);
    if (g_eax) {
        g_ecx = MEM32(0x50B110u);
        MEM32(E - 4) = m;
        RECOMP_CALL_SITE(0x0041497Cu);
        call_atn(E - 4, 0x0046D050u, sub_0046D050);
    }
    D = MEM32(0x50B114u);
    MEM32(E - 4) = D;
    g_eax = D, g_ecx = MEM32(D);
    wr_dev(E - 4, 0x98, 0x00414984u);
    g_edi = MEM32(E), g_esi = MEM32(E + 4), g_ebx = MEM32(E + 8);
    g_esp = sp + 8;
    return 1;
}
