/* exe/particles.c — a strip of vertices along a list of nodes (0x425170).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */
#include "../../game/strip.c"   /* the kernels (readable layer) */

#define S_FLD(v) fp_push_impl(g_st, &g_fp_top, (double)(v))
#define S_POP() fp_pop_impl(g_st, &g_fp_top)

/* exe:0x46b880 (out, in, angle) as its lifted code leaves the machine, its return slot at sp:
 * eax out, edx and ecx the table's pair, xmm0-4 (the lanes above 0 zero), the 12 bytes at out */
static void turn_at(uint32_t sp)
{
    const uint32_t out = MEM32(sp + 4), in = MEM32(sp + 8), ang = MEM32(sp + 0xC) & 0xFFFFu;
    const uint32_t t0a = 0x5BA000u + 8u * ang, t1a = t0a + 4u;
    const float x = hle_f32(in), y = hle_f32(in + 4), z = hle_f32(in + 8), t0 = hle_f32(t0a), t1 = hle_f32(t1a);
    const vec3f r = strip_turn(0x5BA000u, ang, (vec3f){x, y, z});   /* the kernel */
    xmm_t x0, x1, x2, x3, x4;
    memset(&x0, 0, sizeof x0), x1 = x0, x2 = x0, x3 = x0, x4 = x0;
    x0.f32[0] = r.x, x1.f32[0] = y, x2.f32[0] = r.z;
    x3.f32[0] = (float)(x * t1), x4.f32[0] = (float)(x * t0);
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2, g_xmm[3] = x3, g_xmm[4] = x4;
    hle_touch(out, 12);
    hle_put_f32(out, r.x), hle_put_f32(out + 4, r.y), hle_put_f32(out + 8, r.z);
    g_eax = out, g_edx = t0a, g_ecx = t1a;
    g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 0xC), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
}

/* the x87 work of one node, replayed for the last one drawn (each node's pushes and pops reach the
 * same three slots below the top, so the last one's leave them as the target does): the node's
 * inputs as they were before it, its kernel's results */
typedef struct {
    float x, y0, z, g, lim, w, f20, half;
    int five;
} strip_x87;

static void strip_replay(const strip_x87 *r, const strip_consts *k, const strip_node_out *o)
{
    S_FLD(r->y0);
    g_st[0] -= (double)r->g;                    /* h */
    if (o->clamped) {
        S_POP();                                /* fstp st(0) */
        S_FLD(r->g);
        g_st[0] += (double)r->lim;
        S_POP();                                /* fst [edi + 4]; fstp [esi + 0x10] */
    } else {
        S_POP();                                /* fcomp [0x49533c] */
        if (o->damped) {
            S_FLD(r->f20);
            g_st[0] *= (double)k->damp;
            S_POP();
        }
        S_FLD(k->lift);
        g_st[0] += (double)r->y0;
        S_POP();
    }
    S_FLD(o->y);
    g_st[0] -= (double)r->g;                    /* h2 */
    S_FLD(r->w);
    S_FLD(g_st[1]);                             /* fld st(1) */
    S_POP(), S_POP();                           /* fcompp */
    {
        const double h2 = g_st[0], w = (double)r->w;
        if (!(h2 < w || h2 != h2 || w != w)) {  /* C0 clear: the half-width is w */
            S_POP();                            /* fstp st(0); fld [esi + 0x40] */
            S_FLD(r->w);
        }
    }
    S_POP();                                    /* fstp [esp + 0x18] */
    if (r->five) {
        S_FLD(r->half);
        g_st[0] *= (double)k->wide;
        S_POP();
        const double ys[2] = {(double)o->y, (double)o->y};
        S_FLD(r->x), g_st[0] -= (double)o->b.x, S_POP();
        S_FLD(ys[0]), g_st[0] -= (double)r->g, g_st[0] *= (double)k->mid, g_st[0] += (double)r->g, S_POP();
        S_FLD(r->z), g_st[0] -= (double)o->b.z, S_POP();
        S_FLD(o->b.x), g_st[0] += (double)r->x, S_POP();
        S_FLD(ys[1]), g_st[0] -= (double)r->g, g_st[0] *= (double)k->mid, g_st[0] += (double)r->g, S_POP();
        S_FLD(o->b.z), g_st[0] += (double)r->z, S_POP();
    }
    S_FLD(r->x), g_st[0] -= (double)o->a.x, S_POP();
    S_FLD(k->lift), g_st[0] += (double)r->g, S_POP();
    S_FLD(r->z), g_st[0] -= (double)o->a.z, S_POP();
    S_FLD(o->a.x), g_st[0] += (double)r->x, S_POP();
    S_FLD(k->lift), g_st[0] += (double)r->g, S_POP();
    S_FLD(o->a.z), g_st[0] += (double)r->z, S_POP();
}

/* exe:0x425170 (ecx this, first node) thiscall ret 4: a strip of vertices along the list of
 * nodes from the argument (by +8, at most 40, while their +0x50 is 1), each node through the
 * 3D device's +0xe8 (the current matrix) and +0xf8 (its visibility, the sphere's radius the w
 * the transform leaves: the target's); a node not visible ends the strip unless [0x4d6498] is
 * set. Each node drawn: its height clamped or its f_20 damped, and 3 or 5 ([0x4b1dd0]) vertices
 * at [this + 0x20] (src/game/strip.c strip_node_build). Then, more than two nodes' vertices
 * made, one more slice extrapolated from the last two at the next node's x and ground; the index
 * and vertex counts at [[this + 0x2c] + 0x10] and + 0xc. Every stack slot, register, xmm, flag and
 * x87 slot as the lifted code leaves them: the device's methods natively (dev_call), 0x46b880
 * inline, the nodes' x87 arithmetic by the kernel with the last node's pushes and pops replayed. */
static int hle_425170(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t E = sp - 0x58;               /* esp after sub esp, 0x48 and the four pushes */
    MEM32(sp - 0x4C) = ebx0, MEM32(sp - 0x50) = ebp0, MEM32(sp - 0x54) = esi0, MEM32(sp - 0x58) = edi0;
    const strip_consts k = {hle_f32(0x49533Cu), hle_f32(0x4953B0u), hle_f32(0x4B1E70u), hle_f32(0x49ACECu),
                            hle_f32(0x49B4F8u), 0x5BA000u};
    uint32_t esi = MEM32(sp + 4), edi = MEM32(self + 0x20), ebp = 0, ebx = 0, eax = MEM32(self + 0x24), ecx, edx;
    MEM32(E + 0x14) = self;
    ecx = MEM32(esi + 0x48);
    hle_touch(eax, 4);
    MEM32(eax) = ecx;
    edx = MEM32(0x4B1DD0u);
    MEM32(E + 0x38) = 0, MEM32(E + 0x3C) = 0, MEM32(E + 0x40) = 0, MEM32(E + 0x44) = 0x3F000000u;
    strip_x87 last = {0};                      /* set with `drawn` */
    strip_node_out last_o = {0};
    int drawn = 0;
    for (;;) {
        if (MEM32(esi + 0x50) != 1)
            goto end;
        MEM32(E + 0x48) = MEM32(esi + 0xC), MEM32(E + 0x4C) = MEM32(esi + 0x10), MEM32(E + 0x50) = MEM32(esi + 0x14);
        {                                       /* the device's +0xe8 (&L38, &L48) and +0xf8 (&L38) */
            const uint32_t dev = MEM32(0x50B114u), vt = MEM32(dev);
            g_ebx = ebx, g_ebp = ebp, g_esi = esi, g_edi = edi;
            MEM32(E - 4) = E + 0x48, MEM32(E - 8) = E + 0x38, MEM32(E - 0xC) = dev;
            g_eax = dev, g_edx = vt, g_ecx = E + 0x38, g_esp = E - 0xC;
            dev_call(MEM32(vt + 0xE8), 0x004251D9u);
            const uint32_t dev2 = MEM32(0x50B114u), vt2 = MEM32(dev2);
            MEM32(E - 4) = E + 0x38, MEM32(E - 8) = dev2;
            g_eax = dev2, g_edx = vt2, g_ecx = E + 0x38, g_esp = E - 8;
            g_ebx = ebx, g_ebp = ebp, g_esi = esi, g_edi = edi;
            dev_call(MEM32(vt2 + 0xF8), 0x004251ECu);
#ifndef SR2_GAME_HLE_CHECK
            {                                   /* `f8_force` (a diagnostic, 0 by default): every node « visible »
                                                   (analysis/exe/visibility_logic.md, the control) */
                static int f8 = -1;
                if (f8 < 0)
                    f8 = hal_option("f8_force", 0) != 0;
                if (f8)
                    g_eax = 1, hle_flags_test(1);
            }
#endif
        }
        if (!g_eax) {
            g_eax = MEM32(0x4D6498u);
            hle_flags_test(g_eax);
            if (!g_eax) {
                edx = MEM32(0x4B1DD0u);
                goto end;
            }
        }
        const strip_node *n = GUEST(strip_node, esi);
        const int five = MEM32(0x4B1DD0u) == 5;
        strip_x87 r = {n->position[0], n->position[1], n->position[2], n->ground, n->clamp_height, n->half_width,
                       n->f_20, 0.0f, five};
        const strip_node_out o = strip_node_build(n, &k, five);   /* the kernel */
        r.half = o.half;
        hle_touch(edi, 12);
        MEM32(edi) = MEM32(esi + 0xC);          /* the top: x, its height, z */
        hle_put_f32(edi + 4, o.v[0].y);
        if (o.clamped) {
            hle_touch(esi + 0x10, 4), hle_touch(esi + 0x20, 4);
            MEM32(esi + 0x20) = 0;
            hle_put_f32(esi + 0x10, o.y);
        } else if (o.damped) {
            hle_touch(esi + 0x20, 4);
            hle_put_f32(esi + 0x20, o.f_20);
        }
        MEM32(edi + 8) = MEM32(esi + 0x14);
        /* the frame's slots, as the target leaves them before 0x46b880 */
        const uint32_t l24 = MEM32(E + 0x24);
        hle_put_f32(E + 0x18, o.half);
        MEM32(E + 0x1C) = 0, MEM32(E + 0x20) = 0;
        MEM32(E + 0x28) = MEM32(E + 0x18), MEM32(E + 0x2C) = 0, MEM32(E + 0x30) = 0, MEM32(E + 0x34) = l24;
        edi += 0x20;
        MEM32(E - 4) = MEM32(esi + 0x34), MEM32(E - 8) = E + 0x18, MEM32(E - 0xC) = E + 0x18, MEM32(E - 0x10) = RECOMP_RETADDR;
        turn_at(E - 0x10);                      /* the half-width turned: L18..L20 = o.a */
        if (five) {
            hle_put_f32(E + 0x28, (float)((double)o.half * (double)k.wide));
            MEM32(E - 4) = MEM32(esi + 0x34), MEM32(E - 8) = E + 0x28, MEM32(E - 0xC) = E + 0x28, MEM32(E - 0x10) = RECOMP_RETADDR;
            turn_at(E - 0x10);                  /* L28..L30 = o.b */
            hle_touch(edi, 0x40);
            for (int v = 1; v <= 2; v++) {
                hle_put_f32(edi + 0x20u * (uint32_t)(v - 1), o.v[v].x);
                hle_put_f32(edi + 0x20u * (uint32_t)(v - 1) + 4, o.v[v].y);
                hle_put_f32(edi + 0x20u * (uint32_t)(v - 1) + 8, o.v[v].z);
            }
            edi += 0x40;
        }
        hle_touch(edi, 0x40);
        for (int v = 0; v < 2; v++) {
            const vec3f *p = &o.v[o.count - 2 + v];
            hle_put_f32(edi + 0x20u * (uint32_t)v, p->x), hle_put_f32(edi + 0x20u * (uint32_t)v + 4, p->y);
            hle_put_f32(edi + 0x20u * (uint32_t)v + 8, p->z);
        }
        edi += 0x40;
        last = r, last_o = o, drawn = 1;
        edx = MEM32(0x4B1DD0u);
        esi = MEM32(esi + 8);
        ebp += edx;
        ebx++;
        if ((int32_t)ebx >= 0x28)
            goto end;
    }
end:
    if (drawn)
        strip_replay(&last, &k, &last_o);       /* the x87 slots as the last node's work leaves them */
    eax = edx + edx;
    if (ebp > eax) {                            /* one more slice, extrapolated from the last two */
        eax = edx << 5;
        ecx = edi - eax;
        const uint32_t prev = ecx - eax;
        MEM32(E + 0x5C) = MEM32(esi + 0xC);
        MEM32(E + 0x10) = MEM32(esi + 0x2C);
        if (!MEM32(0x4D6498u)) {
            S_FLD(hle_f32(prev + 8));
            g_st[0] -= (double)hle_f32(ecx + 8);
            g_st[0] = (double)hle_f32(ecx + 8) - g_st[0];
        } else {
            S_FLD(hle_f32(ecx + 8));
            g_st[0] -= (double)hle_f32(prev + 8);
            g_st[0] += (double)hle_f32(prev + 8);
        }
        ecx = 0;
        if ((int32_t)edx > 0) {
            hle_touch(edi, 32u * edx);
            for (uint32_t a = edi + 8; (int32_t)ecx < (int32_t)edx; ecx++, a += 0x20) {
                MEM32(a - 8) = MEM32(E + 0x5C);
                MEM32(a - 4) = MEM32(E + 0x10);
                hle_put_f32(a, (float)g_st[0]);
                edx = MEM32(0x4B1DD0u);
            }
            eax = edi + 8 + 0x20u * ecx;
        }
        ebp += edx;
        S_POP();
        if (edx == 3)                           /* the index count: three vertices a node, or five */
            eax = ebp * 4 - 0xC;
        else
            eax = ((uint32_t)(((uint64_t)(ebp - 5) * 0xCCCCCCCDu) >> 34) * 3u) << 3;
    } else
        eax = 0;
    {                                           /* the counts; pop edi, esi, ebp, ebx; add esp, 0x48; ret 4 */
        const uint32_t list = MEM32(MEM32(E + 0x14) + 0x2C);
        hle_touch(list + 0xC, 8);
        MEM32(list + 0x10) = eax;
        MEM32(list + 0xC) = ebp;
        g_eax = eax, g_ecx = list, g_edx = list;
        g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
        g_flag_k = FK_ADD, g_flag_a = E + 0x10, g_flag_b = 0x48, g_flag_cf = (uint32_t)(E + 0x10 + 0x48u < E + 0x10);
        g_esp = sp + 8;
    }
    return 1;
}
#undef S_FLD
#undef S_POP

/* exe:0x424e90 (ecx this) plain ret: the particles' step update. Spec:
 * docs/game/hle/exe/particles.md. this+0x440 holds 20 block pointers; a block holds 40 nodes of
 * 0x54 bytes from its +0x1c (the strip's nodes, 0x425170). A live node (+0x50 == 1): its position
 * +0xc moved by its velocity +0x1c (exe 0x46b6f0, SSE), its height +0x10 shaken by the RNG
 * (0x46b610: (randf - c) * k), its velocity damped and its fall +0x4c added (two sets of
 * factors by the race's flag [[0x50b108] + 0x44] & 0x80), the fall scaled, its size +0x38 less
 * +0x3c kept above a floor, its colour's alpha +0x48 from the size (0x424b80: __ftol), its life
 * +0x30 counted down: below 0, or its height under its ground +0x2c (or unordered), it dies
 * (+0x50 = 0). A block with no live node is let go (its pointer 0). Everything inline, the
 * machine as the lifted code leaves it: the last live node's frames below esp (the callees'
 * pushes and return slots, __ftol's frame), xmm0-2 of its 0x46b6f0, ecx/edx of its 0x424b80,
 * the x87 window two deep (st6, st7 zero), eax 0 and the flags of the final `add esp, 8`. */
static int hle_424e90(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t S = E - 0x18;                /* esp in the body: 8 bytes of locals, 4 registers */
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(E - 0xC) = ebx0, MEM32(E - 0x10) = ebp0, MEM32(E - 0x14) = esi0, MEM32(E - 0x18) = edi0;
    const float rnd_c = hle_f32(0x4953B0u), rnd_k = hle_f32(0x495684u);
    const float damp_a = hle_f32(0x4953B0u), damp_bx = hle_f32(0x49B4B4u), damp_bz = hle_f32(0x495680u);
    const float fall_k = hle_f32(0x4B1E5Cu), size_min = hle_f32(0x49B4B0u);
    double alpha_k;
    memcpy(&alpha_k, (const void *)ADDR(0x49B4A8u), 8);
    int deep = 0, rng_touched = 0;
    uint32_t slot = g_ecx + 0x440u;
    for (uint32_t n = 20; n; n--, slot += 4) {
        MEM32(E - 4) = n;                       /* the slots' count at [esp + 0x14] */
        const uint32_t blk = MEM32(slot);
        if (!blk)
            continue;
        int live = 0;
        uint32_t p = blk + 0x1Cu;               /* esi: the node's +0x1c */
        for (uint32_t m = 40; m; m--, p += 0x54u) {
            if (MEM32(p + 0x34) != 1)
                continue;
            if (!live)
                hle_touch(blk, 0x1Cu + 40u * 0x54u + 0x38u);
            live = 1;
            /* 0x46b6f0 (position, position, velocity): its arguments and return slot */
            MEM32(S - 4) = p, MEM32(S - 8) = p - 0x10u, MEM32(S - 0xC) = p - 0x10u;
            MEM32(S - 0x10) = RECOMP_RETADDR;
            vec3_at(S - 0x10, 0);
            /* 0x46b610: the generator's step, a float in [1, 2) less one */
            if (!rng_touched) {
                hle_touch(0x4CDC20u, 4), hle_touch(0x5085DCu, 4);
                rng_touched = 1;
            }
            MEM32(S - 4) = RECOMP_RETADDR;
            const uint32_t seed = MEM32(0x4CDC20u) * 0x41C64E6Du + 0x3039u;
            MEM32(0x4CDC20u) = seed;
            const uint32_t bits = (((uint32_t)((int32_t)seed >> 8)) & 0x7F0000u) | 0x3F800000u;
            MEM32(0x5085DCu) = bits;
            double r = (double)hle_f32(0x5085DCu) - 1.0;
            r -= (double)rnd_c;
            r *= (double)rnd_k;
            r += (double)hle_f32(p - 0xC);
            hle_put_f32(p - 0xC, (float)r);
            /* the velocity damped, the fall added */
            const uint32_t race = MEM32(0x50B108u);
            if (MEM8(race + 0x44) & 0x80) {
                hle_put_f32(p + 4, (float)((double)hle_f32(p + 4) - (double)hle_f32(p + 0x30)));
                hle_put_f32(p, (float)((double)hle_f32(p) * (double)damp_a));
                hle_put_f32(p + 8, (float)((double)hle_f32(p + 8) * (double)damp_a));
            } else {
                hle_put_f32(p, (float)((double)hle_f32(p) * (double)damp_bx));
                hle_put_f32(p + 4, (float)((double)hle_f32(p + 4) - (double)hle_f32(p + 0x30)));
                hle_put_f32(p + 8, (float)((double)hle_f32(p + 8) * (double)damp_bz));
            }
            hle_put_f32(p + 0x30, (float)((double)fall_k * (double)hle_f32(p + 0x30)));
            /* the size shrunk, kept above its floor (less, equal or unordered: the floor) */
            const float sz = (float)((double)hle_f32(p + 0x1C) - (double)hle_f32(p + 0x20));
            hle_put_f32(E - 8, sz);
            hle_put_f32(p + 0x1C, sz);
            const int c = FPU_CMP((double)sz, (double)size_min);
            const float kept = (c == 2 || c <= 0) ? size_min : sz;
            hle_put_f32(E - 8, kept);
            hle_put_f32(p + 0x1C, kept);
            /* 0x424b80 (size, colour): the alpha from the size through __ftol, the colour's rgb kept */
            const uint32_t col = MEM32(p + 0x2C);
            MEM32(S - 4) = col, MEM32(S - 8) = MEM32(E - 8), MEM32(S - 0xC) = RECOMP_RETADDR;
            fp_push_impl(g_st, &g_fp_top, (double)kept);
            g_st[0] *= alpha_k;
            MEM32(S - 0x10) = RECOMP_RETADDR;
            g_ebp = m;                          /* __ftol pushes ebp: the nodes' count */
            ftol_at(S - 0x10);
            g_ecx = col & 0x00FFFFFFu;
            g_eax = (g_eax << 24) | g_ecx;
            MEM32(p + 0x2C) = g_eax;
            /* the life counted down; dead below 0 or under the ground */
            const uint32_t life = MEM32(p + 0x14) - 1u;
            MEM32(p + 0x14) = life;
            int dead = (int32_t)life < 0;
            if (!dead) {
                const int cg = FPU_CMP((double)hle_f32(p - 0xC), (double)hle_f32(p + 0x10));
                dead = cg == 2 || cg < 0;
            }
            if (dead)
                MEM32(p + 0x34) = 0;
            deep = 1;
        }
        if (!live) {
            hle_touch(slot, 4);
            MEM32(slot) = 0;
        }
    }
    MEM32(E - 4) = 0;
    if (deep)
        hle_x87_clear_from(6);                  /* 0x46b610's two pushes */
    g_eax = 0;
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_edi = edi0;
    g_flag_k = FK_ADD, g_flag_a = E - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(E - 8 + 8 < E - 8);
    g_esp = E + 4;                              /* ret */
    return 1;
}
