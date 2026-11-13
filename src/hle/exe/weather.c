/* exe/weather.c — the falling particles' step update (exe 0x453d20): two drifting sets that
 * draw the RNG (snow and rain by their shapes 🔶). Part of exe_hle.c, included there: one
 * translation unit per module, never compiled alone. Spec: docs/game/hle/exe/weather.md. */

static inline void wx_push(uint32_t v)
{
    g_esp -= 4;
    MEM32(g_esp) = v;
}

/* rep movsd of 13 dwords, forward: esi and edi past them, ecx 0 */
static inline void wx_movsd13(void)
{
    memmove((void *)ADDR(g_edi), (const void *)ADDR(g_esi), 13 * 4);
    g_esi += 13 * 4, g_edi += 13 * 4, g_ecx = 0;
}

/* exe:0x46b610 inline, its return slot at sp: the generator's step, st0 the float in [0, 1)
 * (fld1, fld, fsubrp: two deep), eax the float's bits, [0x5085dc] them */
static inline double wx_randf(uint32_t sp)
{
    MEM32(sp) = RECOMP_RETADDR;
    const uint32_t seed = MEM32(0x4CDC20u) * 0x41C64E6Du + 0x3039u;
    MEM32(0x4CDC20u) = seed;
    g_eax = (((uint32_t)((int32_t)seed >> 8)) & 0x7F0000u) | 0x3F800000u;
    MEM32(0x5085DCu) = g_eax;
    return (double)hle_f32(0x5085DCu) - 1.0;
}

/* fnstsw ax after fcomp of a with b, as the lift writes it */
static inline uint32_t wx_fnstsw(uint32_t eax, double a, double b)
{
    const int c = FPU_CMP(a, b);
    return (eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
}

/* exe:0x453d20 (ecx this) plain ret. Spec: docs/game/hle/exe/weather.md.
 * 1. For each view (2 when [[0x50b108] + 0x38] is 5, else 1), i from 0: the view's object
 *    (no split [0x4e67e4] 0: [[this + 0x14]]; else 0x411690 of [0x4d6e08] in mode 6, of i
 *    otherwise), its +0x14's 16 bytes to this + 0x38 + 16 i, its +0x30's 13 dwords to the
 *    block this + 0x5c + 0x34 i (the block's copy at +0x68 back over it when its first dword
 *    has 0x80008000), 0x4540c0 (object, i), then the block kept at +0x68 unless bit 0x8000.
 * 2. [this + 0x20]'s max([this + 0x28], [this + 0x2c]) items of 0x20 bytes, between the 3D
 *    device [0x50b114]'s +0x90 and +0x98: velocity x (+0x10) += (2 randf - c) k1, then x *=
 *    damp; z (+0x18) = (2 randf - c) k2 + z damp; position += velocity (0x46b6f0); y (+4)
 *    under the floor (less or unordered): y += the wrap.
 * 3. [this + 0x24]'s max([this + 0x30], [this + 0x34]) items of 0x60 bytes: position +=
 *    velocity (+0x10); y under the floor: y += the wrap, +0x40 and +0x50 = (100000, 100000,
 *    100000, w) with w the dword at [esp + 0x2c], a local the routine never writes.
 * The machine as the lifted code leaves it: the stack words below esp of the last call of each
 * kind, the registers of the last instructions run, the x87 window two deep after section 2
 * (st6, st7 zero) or one after section 3 only (st7), xmm0-2 of the last 0x46b6f0, the flags of
 * the final add esp, 0x20. */
static int hle_453d20(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t S = E - 0x30;                /* esp in the body */
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t self = g_ecx;
    g_edx = MEM32(0x50B108u);
    MEM32(E - 0x24) = ebx0, MEM32(E - 0x28) = ebp0;
    g_eax = self;
    MEM32(E - 0x2C) = esi0;
    g_esi = MEM32(g_edx + 0x38);
    g_ecx = g_esi == 5;
    MEM32(E - 0x30) = edi0;
    g_esp = S;
    MEM32(S + 0x18) = self;
    MEM32(S + 0x10) = 0;
    g_ebp = self + 0x5C;
    g_ecx++;
    MEM32(S + 0x1C) = g_ecx;
    g_ecx = self + 0x38;
    MEM32(S + 0x14) = g_ecx;
    hle_touch(self + 0x38, 0x5C - 0x38 + 2 * 0x34 + 0x68 + 0x34);
    /* 1. the views */
    for (;;) {
        g_ecx = MEM32(0x4E67E4u);
        if (!g_ecx) {
            g_edx = MEM32(g_eax + 0x14);
            g_ebx = MEM32(g_edx);
        } else {
            g_eax = MEM32(0x50B108u);
            if (MEM32(g_eax + 0x38) == 6) {
                g_edx = MEM32(0x4D6E08u);
                wx_push(g_edx);
            } else {
                g_eax = MEM32(S + 0x10);
                wx_push(g_eax);
            }
            call_at(g_esp, sub_00411690);
            g_ebx = g_eax;
        }
        g_edx = MEM32(g_ebx);
        g_ecx = g_ebx;
        call_at(g_esp, icall_must(MEM32(g_edx + 0x14), 0x453d90u));
        g_edx = MEM32(g_eax);
        g_ecx = MEM32(S + 0x14);
        MEM32(g_ecx) = g_edx;
        g_edx = MEM32(g_eax + 4);
        MEM32(g_ecx + 4) = g_edx;
        g_edx = MEM32(g_eax + 8);
        MEM32(g_ecx + 8) = g_edx;
        g_eax = MEM32(g_eax + 0xC);
        MEM32(g_ecx + 0xC) = g_eax;
        g_edx = MEM32(g_ebx);
        g_ecx = g_ebx;
        call_at(g_esp, icall_must(MEM32(g_edx + 0x30), 0x453db1u));
        g_esi = g_eax;
        g_edi = g_ebp;
        wx_movsd13();
        if (MEM32(g_ebp) & 0x80008000u) {
            g_esi = g_ebp + 0x68;
            g_edi = g_ebp;
            wx_movsd13();
        }
        g_eax = MEM32(S + 0x10);
        g_ecx = MEM32(S + 0x18);
        wx_push(g_eax);
        wx_push(g_ebx);
        call_at(g_esp, sub_004540C0);
        g_eax = MEM32(g_ebp);
        if (!(g_eax & 0x8000u)) {
            g_edi = g_ebp + 0x68;
            g_esi = g_ebp;
            wx_movsd13();
        }
        g_esi = MEM32(S + 0x10) + 1;
        g_edx = MEM32(S + 0x14) + 0x10;
        g_eax = MEM32(S + 0x1C) - 1;
        g_ebp += 0x34;
        MEM32(S + 0x10) = g_esi;
        MEM32(S + 0x14) = g_edx;
        MEM32(S + 0x1C) = g_eax;
        if (!g_eax)
            break;
        g_eax = MEM32(S + 0x18);
    }
    int depth = 0;                              /* the x87 window's deepest point, from 0 */
    /* 2. the first set, the device locked around it */
    g_ebx = MEM32(S + 0x18);
    g_eax = MEM32(g_ebx + 0x20);
    if (g_eax) {
        g_eax = MEM32(g_ebx + 0x28);
        g_ebp = MEM32(g_ebx + 0x2C);
        if (!((int32_t)g_eax < (int32_t)g_ebp))
            g_ebp = g_eax;
        if (g_ebp) {
            g_eax = MEM32(0x50B114u);
            g_ecx = MEM32(g_eax);
            wx_push(g_eax);
            call_at(g_esp, icall_must(MEM32(g_ecx + 0x90), 0x453e48u));
            g_edi = MEM32(g_ebx + 0x20);
            g_esi = g_edi + 0x10;
            const float c = hle_f32(0x495314u), k1 = hle_f32(0x49580Cu), k2 = hle_f32(0x49D2B0u);
            const float damp = hle_f32(0x495810u), floor_y = hle_f32(0x49D2ACu), wrap = hle_f32(0x4956F8u);
            hle_touch(0x4CDC20u, 4), hle_touch(0x5085DCu, 4);
            hle_touch(g_edi, g_ebp * 0x20u);
            do {
                double r = wx_randf(S - 4);
                r += r;
                r -= (double)c;
                r *= (double)k1;
                r += (double)hle_f32(g_esi);
                hle_put_f32(g_esi, (float)r);
                hle_put_f32(g_esi, (float)((double)hle_f32(g_esi) * (double)damp));
                double r2 = wx_randf(S - 4);
                r2 += r2;
                wx_push(g_esi);
                wx_push(g_edi);
                wx_push(g_edi);
                r2 -= (double)c;
                r2 *= (double)k2;
                r2 += (double)hle_f32(g_esi + 8) * (double)damp;
                hle_put_f32(g_esi + 8, (float)r2);
                MEM32(g_esp - 4) = RECOMP_RETADDR;
                vec3_at(g_esp - 4, 0);              /* 0x46b6f0 (item, item, its velocity) */
                g_esp += 0xC;
                g_eax = wx_fnstsw(g_eax, (double)hle_f32(g_esi - 0xC), (double)floor_y);
                if (g_eax & 0x100u)
                    hle_put_f32(g_esi - 0xC, (float)((double)hle_f32(g_esi - 0xC) + (double)wrap));
                g_edi += 0x20, g_esi += 0x20;
            } while (--g_ebp);
            depth = 2;
            g_eax = MEM32(0x50B114u);
            g_edx = MEM32(g_eax);
            wx_push(g_eax);
            call_at(g_esp, icall_must(MEM32(g_edx + 0x98), 0x453eceu));
        }
    }
    /* 3. the second set */
    g_esi = MEM32(g_ebx + 0x24);
    if (g_esi) {
        g_eax = MEM32(g_ebx + 0x30);
        g_ebx = MEM32(g_ebx + 0x34);
        if (!((int32_t)g_eax < (int32_t)g_ebx))
            g_ebx = g_eax;
        if (g_ebx) {
            g_edi = MEM32(S + 0x2C);
            const float floor_y = hle_f32(0x49D2ACu), wrap = hle_f32(0x4956F8u);
            hle_touch(g_esi, g_ebx * 0x60u);
            do {
                g_eax = g_esi + 0x10;
                wx_push(g_eax);
                wx_push(g_esi);
                wx_push(g_esi);
                MEM32(g_esp - 4) = RECOMP_RETADDR;
                vec3_at(g_esp - 4, 0);              /* 0x46b6f0 (item, item, its velocity) */
                g_esp += 0xC;
                g_eax = wx_fnstsw(g_eax, (double)hle_f32(g_esi + 4), (double)floor_y);
                if (g_eax & 0x100u) {
                    g_ecx = g_esi + 0x50;
                    hle_put_f32(g_esi + 4, (float)((double)hle_f32(g_esi + 4) + (double)wrap));
                    MEM32(S + 0x20) = 0x47C35000u;
                    g_eax = 0x47C35000u;
                    g_ebp = g_ecx;
                    MEM32(g_ebp) = g_eax;
                    MEM32(S + 0x24) = 0x47C35000u;
                    g_ecx = 0x47C35000u;
                    MEM32(g_ebp + 4) = g_ecx;
                    MEM32(S + 0x28) = 0x47C35000u;
                    g_edx = 0x47C35000u;
                    MEM32(g_ebp + 8) = g_edx;
                    MEM32(g_ebp + 0xC) = g_edi;
                    g_ebp = g_esi + 0x40;
                    MEM32(g_ebp) = g_eax;
                    MEM32(g_ebp + 4) = g_ecx;
                    MEM32(g_ebp + 8) = g_edx;
                    MEM32(g_ebp + 0xC) = g_edi;
                }
                g_esi += 0x60;
            } while (--g_ebx);
            if (!depth)
                depth = 1;
        }
    }
    if (depth)
        hle_x87_clear_from(8 - depth);
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
    g_flag_k = FK_ADD, g_flag_a = E - 0x20, g_flag_b = 0x20, g_flag_cf = (uint32_t)(E < E - 0x20);
    g_esp = E + 4;                              /* add esp, 0x20; ret */
    return 1;
}
