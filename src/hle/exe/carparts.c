/* exe/carparts.c — the small routines under the cars' draws (0x442b30 for the player's class,
 * 0x413e30 for the others): a car's parts with their material and texture (0x44c320),
 * its parts drawn with one alpha (0x443720), and the renderer's two node helpers they call
 * (0x46ce90, 0x46cf70). Spec: docs/game/hle/exe/cardraw.md « The parts ».
 * Part of exe_hle.c, included there after course.c (rf_push, flags_narrow_test8): one
 * translation unit per module, never compiled alone.
 *
 * Each routine is its call sequence: the same calls in the same order, the registers and the
 * stack as the lifted code sets them before each call (so a callee that leaves a register
 * untouched leaves the lifted code's value), esp followed through each callee's own cleanup. */

/* call dword ptr [va] from esp: ret_site the return address, insn_site the call */
static inline void cp_icall(uint32_t va, uint32_t insn_site, uint32_t ret_site)
{
    RECOMP_CALL_SITE(ret_site);
    (void)ret_site;
    call_va(g_esp, va, insn_site);
}

/* call rel32 from esp to va: natively without the lifted entry when va is a native routine
 * (exe_shim.h call_atn) */
static inline __attribute__((always_inline)) void cp_calln(uint32_t va, recomp_func_t fn, uint32_t ret_site)
{
    RECOMP_CALL_SITE(ret_site);
    (void)ret_site;
    call_atn(g_esp, va, fn);
}

/* call rel32 from esp */
static inline void cp_call(recomp_func_t fn, uint32_t ret_site)
{
    RECOMP_CALL_SITE(ret_site);
    (void)ret_site;
    call_at(g_esp, fn);
}

/* « mov eax, [obj]; mov reg, [eax]; push arg; push eax; call [reg + slot] »: a method of a
 * device ([0x50b118] MGameD3D's, [0x50b114] MGameGL's), the vtable in ecx (vreg 1) or edx (2) */
static inline void cp_dev(uint32_t obj_at, uint32_t slot, int vreg, uint32_t arg, uint32_t insn_site, uint32_t ret_site)
{
    g_eax = MEM32(obj_at);
    const uint32_t vt = MEM32(g_eax);
    if (vreg == 1)
        g_ecx = vt;
    else
        g_edx = vt;
    rf_push(arg);
    rf_push(g_eax);
    cp_icall(MEM32(vt + slot), insn_site, ret_site);
}

/* exe:0x46ce90 (ecx the renderer; node, m) thiscall ret 8: 0x46cdd0 (this; node) sets the node's
 * states; then, when m is set and its +8 is -0x7f, the 3D device [this+4]'s +0xe8 (1: alpha blend
 * on). esi saved. */
static int hle_46ce90(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(sp + 4);
    rf_push(g_esi);
    g_esi = g_ecx;
    rf_push(g_eax);
    cp_calln(0x0046CDD0u, sub_0046CDD0, 0x0046CE9Du);
    g_eax = MEM32(g_esp + 0xC);
    hle_flags_test(g_eax);
    if (g_eax) {
        const uint32_t v = MEM32(g_eax + 8);
        flags_cmp(v, 0xFFFFFF81u);
        if (v == 0xFFFFFF81u) {
            g_eax = MEM32(g_esi + 4);
            g_ecx = MEM32(g_eax);
            rf_push(1);
            rf_push(g_eax);
            cp_icall(MEM32(g_ecx + 0xE8), 0x0046CEB3u, 0x0046CEB9u);
        }
    }
    g_esi = rf_pop();
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* exe:0x46cf70 (ecx the renderer; node, m) thiscall ret 8: a node whose material (+0xc, -1: none)
 * has bit 3 in the renderer's material flags (+0x18) is queued (0x46d8f0, this; node: drawn
 * later, sorted); else its states (0x46ce90, this; node, m) and its mesh drawn: MGameGL's device
 * [this]'s +0x64 with the node's +0. esi and edi saved. */
static int hle_46cf70(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    rf_push(g_esi);
    rf_push(g_edi);
    g_edi = MEM32(sp + 4);
    g_eax = MEM32(g_edi + 0xC);
    flags_cmp(g_eax, 0xFFFFFFFFu);
    g_esi = g_ecx;
    int queued = 0;
    if (g_eax != 0xFFFFFFFFu) {
        g_ecx = MEM32(g_esi + 0x18);
        const uint32_t b = MEM8(g_ecx + g_eax * 4);
        flags_narrow_test8(b, 8);
        if (b & 8) {
            rf_push(g_edi);
            g_ecx = g_esi;
            cp_calln(0x0046D8F0u, sub_0046D8F0, 0x0046CF91u);
            queued = 1;
        }
    }
    if (!queued) {
        g_edx = MEM32(g_esp + 0x10);
        rf_push(g_edx);
        rf_push(g_edi);
        g_ecx = g_esi;
        cp_calln(0x0046CE90u, sub_0046CE90, 0x0046CFA3u);
        g_ecx = MEM32(g_edi);
        g_esi = MEM32(g_esi);
        g_eax = MEM32(g_esi);
        rf_push(g_ecx);
        rf_push(g_esi);
        cp_icall(MEM32(g_eax + 0x64), 0x0046CFABu, 0x0046CFAEu);
    }
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* exe:0x44c320 (ecx the car; node, arg) thiscall ret 8: a car's parts with the node's texture
 * (+0xc, MGameD3D's +0xac), no light for the matrix (MGameGL's +0x50, 0), the node's material
 * (+4, MGameGL's +0x54), the parts tree 0x44c3f0 (this; node, arg), then 0x46cec0 (ecx the
 * renderer [0x50b110]: the states back). esi and edi saved. */
static int hle_44c320(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(0x50B118u);
    rf_push(g_esi);
    g_esi = MEM32(sp + 4);
    g_edx = MEM32(g_esi + 0xC);
    rf_push(g_edi);
    rf_push(g_edx);
    g_edi = g_ecx;
    g_ecx = MEM32(g_eax);
    rf_push(g_eax);
    cp_icall(MEM32(g_ecx + 0xAC), 0x0044C334u, 0x0044C33Au);
    cp_dev(0x50B114u, 0x50, 1, 0, 0x0044C344u, 0x0044C347u);
    g_ecx = MEM32(g_esi + 4);
    cp_dev(0x50B114u, 0x54, 2, g_ecx, 0x0044C353u, 0x0044C356u);
    g_edx = MEM32(g_esp + 0x10);
    rf_push(g_edx);
    rf_push(g_esi);
    g_ecx = g_edi;
    cp_calln(0x0044C3F0u, sub_0044C3F0, 0x0044C363u);
    g_ecx = MEM32(0x50B110u);
    cp_calln(0x0046CEC0u, sub_0046CEC0, 0x0044C36Eu);
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* exe:0x443720 (ecx the car; parts, a, b) thiscall ret 0xc: each part of the list (+0x64 the
 * next, the argument slot rewritten with it) drawn with one alpha: its mesh M = [part]'s n
 * vertices (+0x14; +8 the array, 0x20 bytes each, the colour at +0) have their colours kept in a
 * buffer of 4n bytes (operator new 0x4881f0), their alpha byte set to b, M drawn (MGameGL's
 * +0x64), the colours put back, the buffer freed (0x4881fe); the part's child (+0x60) drawn the
 * same (0x443720, this; child, a, b). ebx, ebp, esi, edi saved; this kept at [esp+0x14]. */
static int hle_443720(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_esp = sp - 8;                             /* sub esp, 8 */
    rf_push(g_ebx);
    g_ebx = MEM32(sp + 4);
    hle_flags_test(g_ebx);
    rf_push(g_ebp);
    rf_push(g_esi);
    rf_push(g_edi);
    const uint32_t E = g_esp;                   /* sp - 0x18 */
    MEM32(E + 0x14) = g_ecx;
    if (g_ebx) {
        for (;;) {
            g_esi = MEM32(g_ebx);
            g_eax = MEM32(g_esi + 0x14) << 2;
            rf_push(g_eax);
            cp_calln(0x004881F0u, sub_004881F0, 0x00443745u);
            g_ebp = g_eax;
            g_eax = MEM32(g_esi + 0x14);
            flags_add(g_esp, 4), g_esp += 4;
            g_edi = 0;
            hle_flags_test(g_eax);
            MEM32(E + 0x10) = g_ebp;
            if (g_eax) {
                g_ebx = MEM32(E + 0x24) << 24;
                g_eax = 0;
                g_edx = g_ebp;
                do {                            /* each colour kept, its alpha byte b */
                    g_ecx = MEM32(MEM32(g_esi + 8) + g_eax);
                    hle_touch(g_edx, 4);
                    MEM32(g_edx) = g_ecx;
                    g_ecx = MEM32(g_esi + 8);
                    g_ebp = MEM32(g_ecx + g_eax);
                    g_ecx += g_eax;
                    g_ebp = (g_ebp & 0xFFFFFFu) | g_ebx;
                    hle_touch(g_ecx, 4);
                    MEM32(g_ecx) = g_ebp;
                    g_ecx = MEM32(g_esi + 0x14);
                    g_edi++;
                    g_edx += 4;
                    g_eax += 0x20;
                    flags_cmp(g_edi, g_ecx);
                } while (g_edi < g_ecx);
                g_ebx = MEM32(E + 0x1C);
                g_ebp = MEM32(E + 0x10);
            }
            g_eax = MEM32(0x50B114u);
            g_edx = MEM32(g_eax);
            rf_push(g_esi);
            rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0x64), 0x0044379Bu, 0x0044379Eu);
            g_eax = MEM32(g_esi + 0x14);
            g_edx = 0;
            hle_flags_test(g_eax);
            if (g_eax) {
                g_ecx = 0;
                g_eax = g_ebp;
                do {                            /* the colours put back */
                    g_edi = MEM32(g_esi + 8);
                    g_ebx = MEM32(g_eax);
                    MEM32(g_ecx + g_edi) = g_ebx;
                    g_edi = MEM32(g_esi + 0x14);
                    g_edx++;
                    g_eax += 4;
                    g_ecx += 0x20;
                    flags_cmp(g_edx, g_edi);
                } while (g_edx < g_edi);
                g_ebx = MEM32(E + 0x1C);
            }
            rf_push(g_ebp);
            cp_calln(0x004881FEu, sub_004881FE, 0x004437CBu);
            g_eax = MEM32(g_ebx + 0x60);
            flags_add(g_esp, 4), g_esp += 4;
            hle_flags_test(g_eax);
            if (g_eax) {
                g_ecx = MEM32(g_esp + 0x24);
                g_edx = MEM32(g_esp + 0x20);
                rf_push(g_ecx);
                g_ecx = MEM32(g_esp + 0x18);
                rf_push(g_edx);
                rf_push(g_eax);
                cp_calln(0x00443720u, sub_00443720, 0x004437E9u);
            }
            g_ebx = MEM32(g_ebx + 0x64);
            hle_flags_test(g_ebx);
            if (!g_ebx)
                break;
            MEM32(E + 0x1C) = g_ebx;
        }
    }
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_ebp = rf_pop();
    g_ebx = rf_pop();
    flags_add(g_esp, 8), g_esp += 8;
    g_esp += 4 + 0xC;                           /* ret 0xc */
    return 1;
}

/* ---- the cars' draws: 0x413e30 (the opponents' class) and 0x442b30 (the player's class) ---- */

/* « mov eax, [obj]; mov reg, [eax]; push eax; call [reg + slot] »: a method without argument */
static inline void cp_dev0(uint32_t obj_at, uint32_t slot, int vreg, uint32_t insn_site, uint32_t ret_site)
{
    g_eax = MEM32(obj_at);
    const uint32_t vt = MEM32(g_eax);
    if (vreg == 1)
        g_ecx = vt;
    else
        g_edx = vt;
    rf_push(g_eax);
    cp_icall(MEM32(vt + slot), insn_site, ret_site);
}

/* « fld dword [a]; fmul dword [k]; push r; fstp dword [esp] »: (float)(a × k) pushed */
static inline void cp_push_fmul(uint32_t a, uint32_t k, uint32_t r)
{
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a));
    g_st[0] *= (double)hle_f32(k);
    rf_push(r);
    hle_put_f32(g_esp, (float)fp_pop_impl(g_st, &g_fp_top));
}

/* the colour block both draws open with (frame base B: [B+0x14] the factor, [B+0x18] and [B+0x1c]
 * the race block's +0x10 and +0x14 kept, [B+0x20] a qword for fild): MGameGL's +0x24 gets the
 * colour [rb+0x10] with its red, blue and green bytes each scaled by the car's +0x18c (a float):
 * fild of the masked channel (high word ebp, 0), x87 multiply, stored as float, 0x46b660 (the
 * float to an integer), the result masked back. ebp is 0 here. `player`: 0x442b30's registers
 * (the factor in ecx, the channels masked in eax then ecx), else 0x413e30's (in edx; ecx then
 * edx). */
static void cp_colour(int player, uint32_t self)
{
    const uint32_t rb = g_eax, B = g_esp;
    uint32_t f;
    g_ebx = MEM32(rb + 0x10);
    if (player) {
        g_edx = MEM32(rb + 0x14);
        g_ecx = MEM32(self + 0x18C);
        g_eax = g_ebx & 0xFF0000u;
        hle_flags_test(g_eax);
        MEM32(B + 0x20) = g_eax;
        f = g_ecx;
    } else {
        g_edx = MEM32(self + 0x18C);
        g_eax = MEM32(rb + 0x14);
        g_ecx = g_ebx & 0xFF0000u;
        hle_flags_test(g_ecx);
        MEM32(B + 0x20) = g_ecx;
        f = g_edx;
    }
    MEM32(B + 0x24) = g_ebp;
    int64_t q = (int64_t)MEM64(B + 0x20);
    fp_push_impl(g_st, &g_fp_top, (double)q), g_st_i64[0] = q;
    MEM32(B + 0x14) = f;
    rf_push(g_ecx);                             /* push ecx (the factor, or the red channel) */
    MEM32(g_esp + 0x1C) = g_ebx;
    g_st[0] *= (double)hle_f32(g_esp + 0x18);
    MEM32(g_esp + 0x20) = player ? g_edx : g_eax;
    hle_put_f32(g_esp, (float)fp_pop_impl(g_st, &g_fp_top));
    cp_calln(0x0046B660u, sub_0046B660, player ? 0x00442C43u : 0x00413F2Au);
    if (player) {
        g_ecx = g_ebx & 0xFFu;
        hle_flags_test(g_ecx);
        MEM32(g_esp + 0x24) = g_ecx;
    } else {
        g_edx = g_ebx & 0xFFu;
        hle_flags_test(g_edx);
        MEM32(g_esp + 0x24) = g_edx;
    }
    MEM32(g_esp + 0x28) = g_ebp;
    q = (int64_t)MEM64(g_esp + 0x24);
    fp_push_impl(g_st, &g_fp_top, (double)q), g_st_i64[0] = q;
    g_edi = g_eax & 0xFF0000u;
    hle_flags_test(g_edi);
    g_st[0] *= (double)hle_f32(g_esp + 0x18);
    hle_put_f32(g_esp, (float)fp_pop_impl(g_st, &g_fp_top));
    cp_calln(0x0046B660u, sub_0046B660, player ? 0x00442C6Bu : 0x00413F52u);
    g_ebx &= 0xFF00u;
    MEM32(g_esp + 0x24) = g_ebx;
    MEM32(g_esp + 0x28) = g_ebp;
    q = (int64_t)MEM64(g_esp + 0x24);
    fp_push_impl(g_st, &g_fp_top, (double)q), g_st_i64[0] = q;
    g_eax &= 0xFFu;
    g_edi |= g_eax;
    hle_flags_test(g_edi);
    g_st[0] *= (double)hle_f32(g_esp + 0x18);
    hle_put_f32(g_esp, (float)fp_pop_impl(g_st, &g_fp_top));
    cp_calln(0x0046B660u, sub_0046B660, player ? 0x00442C90u : 0x00413F77u);
    g_eax &= 0xFF00u;
    flags_add(g_esp, 4), g_esp += 4;
    g_edi |= g_eax;
    hle_flags_test(g_edi);
    g_eax = MEM32(0x50B114u);
    if (player) {
        g_edx = MEM32(g_eax);
        rf_push(g_edi), rf_push(g_eax);
        cp_icall(MEM32(g_edx + 0x24), 0x00442CA3u, 0x00442CA6u);
    } else {
        g_ecx = MEM32(g_eax);
        rf_push(g_edi), rf_push(g_eax);
        cp_icall(MEM32(g_ecx + 0x24), 0x00413F8Au, 0x00413F8Du);
    }
}

/* the parts' draws of both: « fld [this+0x244]; fmul [k]; push; fstp »: MGameGL's +0x3c with the
 * car's projection value scaled; vreg the register holding the vtable */
static void cp_proj_scaled(uint32_t self, uint32_t k, int vreg, uint32_t insn_site, uint32_t ret_site)
{
    g_eax = MEM32(0x50B114u);
    const uint32_t vt = MEM32(g_eax);
    if (vreg == 1)
        g_ecx = vt;
    else
        g_edx = vt;
    cp_push_fmul(self + 0x244, k, g_ecx);
    rf_push(g_eax);
    cp_icall(MEM32(vt + 0x3C), insn_site, ret_site);
}

/* exe:0x413e30 (ecx the car; a, b) thiscall ret 8, the opponents' class's draw (vtable +0x8c).
 * Spec: docs/game/hle/exe/cardraw.md « The cars' draws ». */
static int hle_413e30(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(0x50B108u);
    g_esp = sp - 0x18;
    rf_push(g_ebx);
    rf_push(g_esi);
    g_esi = g_ecx;
    const uint32_t self = g_esi;
    flags_narrow_test8(MEM8(g_eax + 0x44), 0x90);
    rf_push(g_edi);
    const uint32_t A = g_esp;                   /* sp - 0x24: args at +0x28, +0x2c */
    if (MEM8(g_eax + 0x44) & 0x90)
        goto out;
    flags_cmp(MEM32(self + 0x174), 2);
    if (MEM32(self + 0x174) == 2)
        goto out;
    g_ecx = MEM32(g_eax + 0x38);
    g_ebx = 1;
    flags_cmp(g_ecx, g_ebx);
    g_edi = 3;
    if (g_ecx == 1) {
        flags_cmp(MEM32(g_eax + 0x54), g_edi);
        if (MEM32(g_eax + 0x54) == 3) {
            g_ecx = self;
            cp_calln(0x0044AF30u, sub_0044AF30, 0x00413E71u);
            hle_flags_test(g_eax);
            if (g_eax)
                goto out;
            g_eax = MEM32(0x50B108u);
        }
    }
    g_ecx = (g_ecx & 0xFFFFFF00u) | MEM8(g_eax + 0x44);
    rf_push(g_ebp);
    const uint32_t B = g_esp;                   /* sp - 0x28: args at +0x2c, +0x30 */
    g_ebp = 0;
    flags_narrow_test8(g_ecx, 4);
    MEM32(B + 0x10) = g_ebp;
    int colour = 1;
    if (g_ecx & 4) {
        flags_cmp(MEM32(g_eax + 0x38), 5);
        MEM32(B + 0x10) = g_ebx;
        if (MEM32(g_eax + 0x38) == 5) {
            flags_cmp(MEM32(self + 0x220), g_edi);
            if ((int32_t)MEM32(self + 0x220) < (int32_t)g_edi) {
                g_eax = MEM32(0x50B118u), g_ecx = MEM32(g_eax);
                rf_push(g_ebp), rf_push(g_eax);
                cp_icall(MEM32(g_ecx + 0xE4), 0x00413EA8u, 0x00413EAEu);
                g_eax = MEM32(0x50B108u);
            }
        }
    } else {
        g_eax = MEM32(self + 0x220);
        flags_cmp(g_eax, 2);
        int fog = g_eax == 2;
        if (!fog) {
            flags_cmp(g_eax, g_ebx);
            fog = g_eax == g_ebx;
        }
        if (fog) {
            g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
            rf_push(0xA), rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0x170), 0x00413EC9u, 0x00413ECFu);
            MEM32(B + 0x10) = g_ebx;
        }
        g_eax = MEM32(0x50B118u), g_ecx = MEM32(g_eax);
        rf_push(g_ebp), rf_push(g_eax);
        cp_icall(MEM32(g_ecx + 0xE4), 0x00413EDCu, 0x00413EE2u);
        flags_cmp(MEM32(B + 0x10), g_ebp);
        if (MEM32(B + 0x10) == g_ebp)
            colour = 0;
        else
            g_eax = MEM32(0x50B108u);
    }
    if (colour)
        cp_colour(0, self);
    /* 0x413f8d: the car's matrix, its body's model by its level, the effects and parts */
    g_eax = MEM32(self + 0x22C);
    g_edx = MEM32(self + 0x228);
    g_edi = self + 0x228;
    hle_touch(self + 0x1E8, 8);
    MEM32(self + 0x1E8) = g_edx;
    MEM32(self + 0x1EC) = g_eax;
    cp_dev0(0x50B114u, 0x90, 1, 0x00413FB3u, 0x00413FB9u);
    g_eax = MEM32(0x50B114u), g_edx = MEM32(g_eax);
    g_ecx = self + 0x128;
    rf_push(g_ecx), rf_push(g_eax);
    cp_icall(MEM32(g_edx + 0xA0), 0x00413FC8u, 0x00413FCEu);
    g_eax = MEM32(0x50B124u), g_edx = MEM32(g_eax);
    rf_push(g_ebp), rf_push(g_eax);
    cp_icall(MEM32(g_edx + 0x18), 0x00413FD7u, 0x00413FDAu);
    g_edx = MEM32(self + 0x244);
    cp_dev(0x50B114u, 0x3C, 1, g_edx, 0x00413FE9u, 0x00413FECu);
    g_ecx = MEM32(self + 0x220);
    g_eax = MEM32(self);
    rf_push(g_ecx), rf_push(g_edi);
    g_ecx = self;
    cp_icall(MEM32(g_eax + 0x68), 0x00413FF8u, 0x00413FFBu);
    cp_dev0(0x50B114u, 0x90, 2, 0x00414003u, 0x00414009u);
    g_ecx = MEM32(self + 0x10);
    g_edx = MEM32(self + 0x220);
    g_eax = MEM32(g_ecx);
    rf_push(g_edx);
    cp_icall(MEM32(g_eax), 0x00414015u, 0x00414017u);
    g_ebx = g_eax;                              /* the body's model */
    g_eax = MEM32(self + 0x218);
    flags_cmp(g_eax, g_ebp);
    if (g_eax) {
        g_ecx = MEM32(self + 0x170);
        g_eax = MEM32(g_eax + 8);
        g_edx = MEM32(0x50B108u);
        g_ecx = (g_ecx * 3) << 4;
        hle_flags_test(g_eax);
        g_ebp = MEM32(g_ecx + g_edx + 0x100);   /* the car's slot */
        if (g_eax) {
            g_edx = MEM32(g_eax), g_ecx = g_eax;
            cp_icall(MEM32(g_edx + 4), 0x0041404Bu, 0x0041404Eu);
            hle_flags_test(g_eax);
            if (g_eax) {
                g_eax = MEM32(B + 0x30), g_ecx = MEM32(B + 0x2C);
                g_edx = MEM32(self + 0x218);
                rf_push(0), rf_push(g_eax), rf_push(g_ecx);
                g_ecx = MEM32(g_edx + 8);
                cp_calln(0x004855F0u, sub_004855F0, 0x0041406Cu);
            }
        }
        g_eax = MEM32(self + 0x218);
        g_ecx = MEM32(g_eax);
        hle_flags_test(g_ecx);
        int live = 0;                           /* the first effect is live */
        if (g_ecx) {
            g_edx = MEM32(g_ecx);
            cp_icall(MEM32(g_edx + 4), 0x0041407Au, 0x0041407Du);
            hle_flags_test(g_eax);
            live = g_eax != 0;
        }
        if (live) {
            g_eax = MEM32(B + 0x30), g_ecx = MEM32(B + 0x2C);
            g_edx = MEM32(self + 0x218);
            rf_push(g_ebp), rf_push(g_eax), rf_push(g_ecx);
            g_ecx = MEM32(g_edx);
            cp_calln(0x004855F0u, sub_004855F0, 0x00414099u);
            g_eax = MEM32(self + 0x218);
            g_ecx = MEM32(g_eax + 0x14);
            hle_flags_test(g_ecx);
            if (g_ecx) {
                cp_proj_scaled(self, 0x495A3Cu, 1, 0x004140BEu, 0x004140C1u);
                g_edx = MEM32(self + 0x218);
                g_eax = MEM32(g_edx + 0x14);
                rf_push(g_edi);
                rf_push(g_eax);
                g_ecx = self;
                cp_calln(0x0044C320u, sub_0044C320, 0x0041411Du);
            }
        } else {
            flags_cmp(g_ebp, 0xF);
            int slot = g_ebp == 0xF;
            if (!slot) {
                flags_cmp(g_ebp, 0x14);
                slot = g_ebp == 0x14;
            }
            if (slot) {
                g_ecx = MEM32(0x50B108u);
                flags_narrow_test8(MEM8(g_ecx + 0x44), 6);
                if (MEM8(g_ecx + 0x44) & 6) {
                    g_edx = MEM32(self + 0x218);
                    g_eax = MEM32(g_edx + 0x24);
                    hle_flags_test(g_eax);
                    if (g_eax) {
                        cp_proj_scaled(self, 0x495A38u, 1, 0x00414108u, 0x0041410Bu);
                        g_edx = MEM32(self + 0x218);
                        g_eax = MEM32(g_edx + 0x24);
                        rf_push(g_edi);
                        rf_push(g_eax);
                        g_ecx = self;
                        cp_calln(0x0044C320u, sub_0044C320, 0x0041411Du);
                    }
                }
            }
        }
        g_ecx = MEM32(self + 0x218);
        g_ecx = MEM32(g_ecx + 0x18);
        hle_flags_test(g_ecx);
        if (g_ecx) {
            g_edx = MEM32(B + 0x30), g_eax = MEM32(B + 0x2C);
            rf_push(g_ebp), rf_push(g_edx), rf_push(g_eax);
            cp_calln(0x004855F0u, sub_004855F0, 0x0041413Au);
        }
        g_ecx = MEM32(self + 0x218);
        g_eax = MEM32(g_ecx + 0x10);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_eax = MEM32(0x50B114u);
            g_edx = MEM32(g_eax);
            cp_push_fmul(self + 0x244, 0x495A34u, g_ecx);
            rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0x3C), 0x0041415Fu, 0x00414162u);
            flags_cmp(g_ebp, 0x14);
            int slot = g_ebp == 0x14;
            if (!slot) {
                flags_cmp(g_ebp, 0xF);
                slot = g_ebp == 0xF;
            }
            if (!slot) {
                g_eax = MEM32(self + 0x218);
                g_ecx = MEM32(g_eax + 0x10);
                rf_push(g_edi), rf_push(g_ecx);
                g_ecx = self;
                cp_calln(0x0044C320u, sub_0044C320, 0x0041417Eu);
            } else {
                g_edx = MEM32(self + 0x218);
                g_eax = MEM32(g_edx + 0x10);
                rf_push(g_edi), rf_push(g_eax);
                g_ecx = self;
                cp_calln(0x0044C380u, sub_0044C380, 0x00414192u);
            }
        }
    }
    /* 0x414192: the body */
    g_edx = MEM32(self + 0x244);
    cp_dev(0x50B114u, 0x3C, 1, g_edx, 0x004141A1u, 0x004141A4u);
    g_eax = MEM32(self);
    rf_push(g_edi), rf_push(g_ebx);
    g_ecx = self;
    cp_icall(MEM32(g_eax + 0x64), 0x004141AAu, 0x004141ADu);
    g_eax = MEM32(self + 0x220);
    flags_cmp(g_eax, 4);
    g_ecx = MEM32(MEM32(self + 0x18) + 0xC);
    g_ebp = rf_pop();                           /* esp back to A */
    if ((int32_t)g_eax >= 4)
        g_eax = 2;
    else {
        hle_flags_test(g_eax);
        if ((int32_t)g_eax < 0)
            g_eax = 2;
    }
    g_eax = MEM32(g_ecx + g_eax * 4 + 0x24);
    hle_flags_test(g_eax);
    if (!g_eax)
        g_eax = MEM32(g_ecx + 0x2C);
    g_eax = MEM32(g_eax + 0x64);
    hle_flags_test(g_eax);
    if (g_eax) {
        flags_cmp(MEM32(g_eax + 0x68), 1);
        if (MEM32(g_eax + 0x68) != 1) {
            g_eax = MEM32(self + 0x218);
            hle_flags_test(g_eax);
            if (g_eax) {
                g_eax = MEM32(g_eax + 4);
                g_edx = MEM32(g_eax), g_ecx = g_eax;
                cp_icall(MEM32(g_edx + 4), 0x004141F1u, 0x004141F4u);
                hle_flags_test(g_eax);
                if (g_eax) {                    /* the shadow: the matrix flag 0x10000, its effect */
                    g_ebx = MEM32(g_edi);
                    g_eax = MEM32(A + 0x2C), g_ecx = MEM32(A + 0x28);
                    g_edx = MEM32(self + 0x218);
                    rf_push(0);
                    g_ebx |= 0x10000u;
                    hle_flags_test(g_ebx);
                    rf_push(g_eax);
                    hle_touch(g_edi, 4);
                    MEM32(g_edi) = g_ebx;
                    rf_push(g_ecx);
                    g_ecx = MEM32(g_edx + 4);
                    cp_calln(0x004855F0u, sub_004855F0, 0x0041421Cu);
                }
            }
        }
    }
    g_eax = MEM32(0x50B108u);
    flags_cmp(MEM32(g_eax + 0x38), 6);
    if (MEM32(g_eax + 0x38) == 6) {
        g_eax = MEM32(A + 0x2C);
        g_edx = MEM32(self);
        rf_push(g_eax);
        g_ecx = self;
        cp_icall(MEM32(g_edx + 0xA4), 0x00414230u, 0x00414236u);
    }
    cp_dev0(0x50B114u, 0x98, 1, 0x0041423Eu, 0x00414244u);
    cp_dev0(0x50B114u, 0x98, 2, 0x0041424Cu, 0x00414252u);
    flags_cmp(MEM32(A + 0xC), 1);
    if (MEM32(A + 0xC) == 1) {
        g_edx = MEM32(A + 0x14);
        cp_dev(0x50B114u, 0x24, 1, g_edx, 0x00414266u, 0x00414269u);
        g_edx = MEM32(g_esp + 0x18);
        cp_dev(0x50B114u, 0x28, 1, g_edx, 0x00414276u, 0x00414279u);
    }
    cp_dev0(0x50B124u, 0x24, 1, 0x00414281u, 0x00414284u);
    g_eax = MEM32(0x50B124u), g_edx = MEM32(g_eax);
    rf_push(1), rf_push(g_eax);
    cp_icall(MEM32(g_edx + 0x18), 0x0041428Eu, 0x00414291u);
    cp_dev(0x50B114u, 0x3C, 1, 0, 0x0041429Bu, 0x0041429Eu);
out:
    g_edi = rf_pop();
    g_esi = rf_pop();
    g_ebx = rf_pop();
    flags_add(g_esp, 0x18), g_esp += 0x18;
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* the parts drawn by slot: 0x44c320 for a car whose slot (ebp) is neither 0x14 nor 0xf, else
 * 0x44c380; the part's address read with the registers the lifted code uses on each path */
static void cp_parts_by_slot(uint32_t self, uint32_t off, uint32_t site_a, uint32_t site_b)
{
    flags_cmp(g_ebp, 0x14);
    int slot = g_ebp == 0x14;
    if (!slot) {
        flags_cmp(g_ebp, 0xF);
        slot = g_ebp == 0xF;
    }
    if (!slot) {
        g_eax = MEM32(self + 0x218);
        g_ecx = MEM32(g_eax + off);
        rf_push(g_edi), rf_push(g_ecx);
        g_ecx = self;
        cp_calln(0x0044C320u, sub_0044C320, site_a);
    } else {
        g_edx = MEM32(self + 0x218);
        g_eax = MEM32(g_edx + off);
        rf_push(g_edi), rf_push(g_eax);
        g_ecx = self;
        cp_calln(0x0044C380u, sub_0044C380, site_b);
    }
}

/* exe:0x442b30 (ecx the car; a, b) thiscall ret 8, the player's class's draw (vtable +0x8c).
 * Spec: docs/game/hle/exe/cardraw.md « The cars' draws ». */
static int hle_442b30(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(0x50B108u);
    g_esp = sp - 0x28;
    rf_push(g_esi);
    g_esi = g_ecx;
    const uint32_t self = g_esi, A = g_esp;     /* sp - 0x2c: args at +0x30, +0x34 */
    flags_narrow_test8(MEM8(g_eax + 0x44), 0x90);
    if (MEM8(g_eax + 0x44) & 0x90)
        goto out_esi;
    flags_cmp(MEM32(g_eax + 0x38), 6);
    if (MEM32(g_eax + 0x38) == 6) {             /* the replay's view: the car's own +0xec first */
        g_eax = MEM32(self);
        g_ecx = self;
        cp_icall(MEM32(g_eax + 0x14), 0x00442B4Fu, 0x00442B52u);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_eax = MEM32(A + 0x34), g_ecx = MEM32(A + 0x30);
            g_edx = MEM32(self);
            rf_push(g_eax), rf_push(g_ecx);
            g_ecx = self;
            cp_icall(MEM32(g_edx + 0xEC), 0x00442B64u, 0x00442B6Au);
        }
        g_eax = MEM32(0x50B108u);
    }
    flags_cmp(MEM32(self + 0x174), 2);
    if (MEM32(self + 0x174) == 2)
        goto out_esi;
    g_ecx = (g_ecx & 0xFFFFFF00u) | MEM8(g_eax + 0x44);
    rf_push(g_ebx);
    rf_push(g_ebp);
    g_ebp = 0;
    flags_narrow_test8(g_ecx, 4);
    rf_push(g_edi);
    const uint32_t E = g_esp;                   /* sp - 0x38: args at +0x3c, +0x40 */
    MEM32(E + 0x10) = g_ebp;
    int colour = 1;
    if (g_ecx & 4) {
        flags_cmp(MEM32(g_eax + 0x38), 5);
        MEM32(E + 0x10) = 1;
        if (MEM32(g_eax + 0x38) == 5) {
            flags_cmp(MEM32(self + 0x220), 3);
            if ((int32_t)MEM32(self + 0x220) < 3) {
                g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
                rf_push(g_ebp), rf_push(g_eax);
                cp_icall(MEM32(g_edx + 0xE4), 0x00442BADu, 0x00442BB3u);
                g_eax = MEM32(0x50B108u);
            }
        }
    } else {
        flags_cmp(MEM32(g_eax + 0x38), 5);
        if (MEM32(g_eax + 0x38) != 5)
            MEM32(E + 0x10) = 1;
        else {
            g_eax = MEM32(self + 0x220);
            flags_cmp(g_eax, 2);
            int fog = g_eax == 2;
            if (!fog) {
                flags_cmp(g_eax, 1);
                fog = g_eax == 1;
            }
            if (fog) {
                g_eax = MEM32(0x50B118u), g_ecx = MEM32(g_eax);
                rf_push(0xA), rf_push(g_eax);
                cp_icall(MEM32(g_ecx + 0x170), 0x00442BDFu, 0x00442BE5u);
                MEM32(E + 0x10) = 1;
            }
            g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
            rf_push(g_ebp), rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0xE4), 0x00442BF6u, 0x00442BFCu);
            flags_cmp(MEM32(E + 0x10), g_ebp);
            if (MEM32(E + 0x10) == g_ebp)
                colour = 0;
            else
                g_eax = MEM32(0x50B108u);
        }
    }
    if (colour)
        cp_colour(1, self);
    /* 0x442ca6: in mode 3, the player's car (+0x170 is 1) under its own light colours */
    g_eax = MEM32(0x50B108u);
    flags_cmp(MEM32(g_eax + 0x38), 3);
    MEM32(E + 0x14) = g_ebp;
    if (MEM32(g_eax + 0x38) == 3) {
        g_edx = MEM32(self + 0x170);
        g_ecx = 1;
        flags_cmp(g_edx, g_ecx);
        if (g_edx == 1) {
            g_edx = MEM32(g_eax + 0x14);
            MEM32(E + 0x14) = g_ecx;
            g_ecx = MEM32(g_eax + 0x10);
            g_eax = MEM32(0x50B114u);
            MEM32(E + 0x1C) = g_edx;
            g_edx = MEM32(0x4B5F04u);
            rf_push(g_edx);
            MEM32(g_esp + 0x1C) = g_ecx;
            g_ecx = MEM32(g_eax);
            rf_push(g_eax);
            cp_icall(MEM32(g_ecx + 0x24), 0x00442CE5u, 0x00442CE8u);
            g_edx = MEM32(0x4B5F08u);
            cp_dev(0x50B114u, 0x28, 1, g_edx, 0x00442CF7u, 0x00442CFAu);
            g_eax = MEM32(0x50B124u), g_ecx = MEM32(g_eax);
            rf_push(g_ebp), rf_push(g_eax);
            cp_icall(MEM32(g_ecx + 0x18), 0x00442D03u, 0x00442D06u);
        }
    }
    /* 0x442d06: the matrix, the body's model by its level */
    g_eax = MEM32(self + 0x22C);
    g_edx = MEM32(self + 0x228);
    g_edi = self + 0x228;
    hle_touch(self + 0x1E8, 8);
    MEM32(self + 0x1E8) = g_edx;
    MEM32(self + 0x1EC) = g_eax;
    cp_dev0(0x50B114u, 0x90, 1, 0x00442D2Cu, 0x00442D32u);
    g_eax = MEM32(0x50B114u), g_edx = MEM32(g_eax);
    g_ecx = self + 0x128;
    rf_push(g_ecx), rf_push(g_eax);
    cp_icall(MEM32(g_edx + 0xA0), 0x00442D41u, 0x00442D47u);
    g_ecx = MEM32(self + 0x244);
    cp_dev(0x50B114u, 0x3C, 2, g_ecx, 0x00442D56u, 0x00442D59u);
    g_eax = MEM32(self + 0x220);
    g_edx = MEM32(self);
    rf_push(g_eax), rf_push(g_edi);
    g_ecx = self;
    cp_icall(MEM32(g_edx + 0x68), 0x00442D65u, 0x00442D68u);
    g_eax = MEM32(0x50B124u), g_ecx = MEM32(g_eax);
    rf_push(g_ebp), rf_push(g_eax);
    cp_icall(MEM32(g_ecx + 0x18), 0x00442D71u, 0x00442D74u);
    cp_dev0(0x50B114u, 0x90, 2, 0x00442D7Cu, 0x00442D82u);
    g_ecx = MEM32(self + 0x10);
    g_edx = MEM32(self + 0x220);
    g_eax = MEM32(g_ecx);
    rf_push(g_edx);
    cp_icall(MEM32(g_eax), 0x00442D8Eu, 0x00442D90u);
    g_ecx = MEM32(0x50B108u);
    g_ebx = g_eax;                              /* the body's model */
    g_eax = (MEM32(self + 0x170) * 3) << 4;
    g_ebp = MEM32(g_eax + g_ecx + 0x100);       /* the car's slot */
    g_eax = MEM32(self + 0x218);
    hle_flags_test(g_eax);
    if (g_eax) {
        g_ecx = MEM32(E + 0x14);
        hle_flags_test(g_ecx);
        if (!g_ecx) {
            g_eax = MEM32(g_eax + 8);
            hle_flags_test(g_eax);
            int live = 0;
            if (g_eax) {
                g_edx = MEM32(g_eax), g_ecx = g_eax;
                cp_icall(MEM32(g_edx + 4), 0x00442DD4u, 0x00442DD7u);
                hle_flags_test(g_eax);
                live = g_eax != 0;
            }
            if (live) {
                g_eax = MEM32(self + 0x218);
                g_ecx = MEM32(g_eax + 0x1C);
                hle_flags_test(g_ecx);
                if (g_ecx) {                    /* the lit parts at the effect's alpha */
                    cp_proj_scaled(self, 0x4956C0u, 1, 0x00442E04u, 0x00442E07u);
                    g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
                    rf_push(0), rf_push(g_eax);
                    cp_icall(MEM32(g_edx + 0x108), 0x00442E11u, 0x00442E17u);
                    g_eax = MEM32(self + 0x218);
                    g_ecx = MEM32(g_eax + 8);
                    g_edx = MEM32(g_ecx);
                    cp_icall(MEM32(g_edx + 4), 0x00442E22u, 0x00442E25u);
                    rf_push(g_eax);
                    g_eax = MEM32(self + 0x218);
                    g_ecx = MEM32(g_eax + 0x1C);
                    rf_push(g_edi), rf_push(g_ecx);
                    g_ecx = self;
                    cp_calln(0x004436B0u, sub_004436B0, 0x00442E38u);
                    g_ecx = MEM32(MEM32(0x50B108u) + 0x30);
                    g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
                    rf_push(g_ecx), rf_push(g_eax);
                    cp_icall(MEM32(g_edx + 0x108), 0x00442E4Au, 0x00442E50u);
                }
                g_edx = MEM32(E + 0x40), g_eax = MEM32(E + 0x3C);
                g_ecx = MEM32(MEM32(self + 0x218) + 8);
                rf_push(0), rf_push(g_edx), rf_push(g_eax);
                cp_calln(0x004855F0u, sub_004855F0, 0x00442E6Au);
            }
            g_edx = MEM32(self + 0x218);
            g_ecx = MEM32(g_edx);
            hle_flags_test(g_ecx);
            live = 0;
            if (g_ecx) {
                g_eax = MEM32(g_ecx);
                cp_icall(MEM32(g_eax + 4), 0x00442E78u, 0x00442E7Bu);
                hle_flags_test(g_eax);
                live = g_eax != 0;
            }
            if (live) {
                g_ecx = MEM32(E + 0x40), g_edx = MEM32(E + 0x3C);
                g_eax = MEM32(self + 0x218);
                rf_push(g_ebp), rf_push(g_ecx);
                g_ecx = MEM32(g_eax);
                rf_push(g_edx);
                cp_calln(0x004855F0u, sub_004855F0, 0x00442E97u);
                g_ecx = MEM32(self + 0x218);
                g_eax = MEM32(g_ecx + 0x14);
                hle_flags_test(g_eax);
                if (g_eax) {
                    cp_dev(0x50B114u, 0x3C, 2, 0xBCA41D16u, 0x00442EB5u, 0x00442EB8u);
                    cp_parts_by_slot(self, 0x14, 0x00442F33u, 0x00442EE1u);
                }
            } else {
                flags_cmp(g_ebp, 0xF);
                int slot = g_ebp == 0xF;
                if (!slot) {
                    flags_cmp(g_ebp, 0x14);
                    slot = g_ebp == 0x14;
                }
                if (slot) {
                    g_ecx = MEM32(0x50B108u);
                    flags_narrow_test8(MEM8(g_ecx + 0x44), 6);
                    if (MEM8(g_ecx + 0x44) & 6) {
                        g_edx = MEM32(self + 0x218);
                        g_eax = MEM32(g_edx + 0x24);
                        hle_flags_test(g_eax);
                        if (g_eax) {
                            cp_proj_scaled(self, 0x495A38u, 1, 0x00442F1Eu, 0x00442F21u);
                            g_edx = MEM32(self + 0x218);
                            g_eax = MEM32(g_edx + 0x24);
                            rf_push(g_edi), rf_push(g_eax);
                            g_ecx = self;
                            cp_calln(0x0044C320u, sub_0044C320, 0x00442F33u);
                        }
                    }
                }
            }
            g_ecx = MEM32(MEM32(self + 0x218) + 0x18);
            hle_flags_test(g_ecx);
            if (g_ecx) {
                g_edx = MEM32(E + 0x40), g_eax = MEM32(E + 0x3C);
                rf_push(g_ebp), rf_push(g_edx), rf_push(g_eax);
                cp_calln(0x004855F0u, sub_004855F0, 0x00442F50u);
            }
        }
        /* 0x442f50 */
        g_ecx = MEM32(self + 0x218);
        g_eax = MEM32(g_ecx + 0x10);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_eax = MEM32(0x50B114u);
            g_edx = MEM32(g_eax);
            cp_push_fmul(self + 0x244, 0x495A34u, g_ecx);
            rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0x3C), 0x00442F75u, 0x00442F78u);
            cp_parts_by_slot(self, 0x10, 0x00442F94u, 0x00442FA8u);
        }
    }
    /* 0x442fa8: the body's sphere through the view, the lights chosen for it */
    g_eax = MEM32(0x50B114u);
    g_ecx = MEM32(g_eax);
    g_edx = g_ebx + 0x10;
    rf_push(g_edx);
    g_edx = g_esp + 0x2C;
    rf_push(g_edx), rf_push(g_eax);
    cp_icall(MEM32(g_ecx + 0xE8), 0x00442FB9u, 0x00442FBFu);
    g_eax = MEM32(g_ebx + 0x1C);
    MEM32(g_esp + 0x34) = g_eax;
    g_eax = MEM32(0x50B124u), g_ecx = MEM32(g_eax);
    g_edx = g_esp + 0x28;
    rf_push(g_edx), rf_push(g_eax);
    cp_icall(MEM32(g_ecx + 0x20), 0x00442FD3u, 0x00442FD6u);
    flags_cmp(MEM32(g_esp + 0x14), 1);
    if (MEM32(g_esp + 0x14) == 1) {
        g_eax = MEM32(0x50B124u), g_ecx = MEM32(g_eax);
        rf_push(0), rf_push(g_eax);
        cp_icall(MEM32(g_ecx + 0x18), 0x00442FE7u, 0x00442FEAu);
    }
    g_ecx = MEM32(self + 0x244);
    cp_dev(0x50B114u, 0x3C, 2, g_ecx, 0x00442FF9u, 0x00442FFCu);
    /* the body, its level raised by 2 for the draw when the car has +0x194 and a level of 2+ */
    g_ebp = MEM32(self + 0x220);
    flags_cmp(g_ebp, 2);
    int raised = 0;
    if ((int32_t)g_ebp >= 2) {
        g_eax = MEM32(self + 0x194);
        hle_flags_test(g_eax);
        raised = g_eax != 0;
    }
    if (raised) {
        g_eax = MEM32(self);
        rf_push(g_edi);
        g_edx = g_ebp + 2;
        rf_push(g_ebx);
        g_ecx = self;
        hle_touch(self + 0x220, 4);
        MEM32(self + 0x220) = g_edx;
        cp_icall(MEM32(g_eax + 0x64), 0x00443020u, 0x00443023u);
        MEM32(self + 0x220) = g_ebp;
    } else {
        g_edx = MEM32(self);
        rf_push(g_edi), rf_push(g_ebx);
        g_ecx = self;
        cp_icall(MEM32(g_edx + 0x64), 0x00443031u, 0x00443034u);
    }
    /* 0x443034: the shadow (the model's next mesh, unless whole), with the effect's lit parts */
    g_eax = MEM32(self + 0x220);
    flags_cmp(g_eax, 4);
    g_ecx = MEM32(MEM32(self + 0x18) + 0xC);
    if ((int32_t)g_eax >= 4)
        g_eax = 2;
    else {
        hle_flags_test(g_eax);
        if ((int32_t)g_eax < 0)
            g_eax = 2;
    }
    g_eax = MEM32(g_ecx + g_eax * 4 + 0x24);
    hle_flags_test(g_eax);
    if (!g_eax)
        g_eax = MEM32(g_ecx + 0x2C);
    g_eax = MEM32(g_eax + 0x64);
    hle_flags_test(g_eax);
    g_ebx = 1;
    int shadow = 0;
    if (g_eax) {
        flags_cmp(MEM32(g_eax + 0x68), g_ebx);
        if (MEM32(g_eax + 0x68) != 1) {
            g_eax = MEM32(self + 0x218);
            hle_flags_test(g_eax);
            if (g_eax) {
                g_eax = MEM32(g_eax + 4);
                g_edx = MEM32(g_eax), g_ecx = g_eax;
                cp_icall(MEM32(g_edx + 4), 0x00443087u, 0x0044308Au);
                hle_flags_test(g_eax);
                shadow = g_eax != 0;
            }
        }
    }
    if (shadow) {
        g_eax = MEM32(self + 0x218);
        g_ecx = MEM32(g_eax + 0x20);
        hle_flags_test(g_ecx);
        if (g_ecx) {
            cp_proj_scaled(self, 0x49B464u, 1, 0x004430B7u, 0x004430BAu);
            g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
            rf_push(0), rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0x108), 0x004430C4u, 0x004430CAu);
            g_eax = MEM32(self + 0x218);
            g_ecx = MEM32(g_eax + 4);
            g_edx = MEM32(g_ecx);
            cp_icall(MEM32(g_edx + 4), 0x004430D5u, 0x004430D8u);
            rf_push(g_eax);
            g_eax = MEM32(self + 0x218);
            g_ecx = MEM32(g_eax + 0x20);
            rf_push(g_edi), rf_push(g_ecx);
            g_ecx = self;
            cp_calln(0x004436B0u, sub_004436B0, 0x004430EBu);
            g_ecx = MEM32(MEM32(0x50B108u) + 0x30);
            g_eax = MEM32(0x50B118u), g_edx = MEM32(g_eax);
            rf_push(g_ecx), rf_push(g_eax);
            cp_icall(MEM32(g_edx + 0x108), 0x004430FDu, 0x00443103u);
        }
        g_eax = MEM32(g_edi);
        g_edx = MEM32(g_esp + 0x40);
        g_ecx = MEM32(self + 0x218);
        g_eax |= 0x10000u;
        hle_flags_test(g_eax);
        rf_push(0);
        hle_touch(g_edi, 4);
        MEM32(g_edi) = g_eax;
        g_eax = MEM32(g_esp + 0x40);
        g_ecx = MEM32(g_ecx + 4);
        rf_push(g_edx), rf_push(g_eax);
        cp_calln(0x004855F0u, sub_004855F0, 0x00443126u);
    }
    /* 0x443126: the matrices popped, the colours and lights put back */
    cp_dev0(0x50B114u, 0x98, 2, 0x0044312Eu, 0x00443134u);
    cp_dev0(0x50B114u, 0x98, 1, 0x0044313Cu, 0x00443142u);
    flags_cmp(MEM32(E + 0x10), g_ebx);
    int back = MEM32(E + 0x10) == g_ebx;
    if (!back) {
        flags_cmp(MEM32(E + 0x14), g_ebx);
        back = MEM32(E + 0x14) == g_ebx;
    }
    if (back) {
        g_ecx = MEM32(E + 0x18);
        cp_dev(0x50B114u, 0x24, 2, g_ecx, 0x0044315Bu, 0x0044315Eu);
        g_ecx = MEM32(g_esp + 0x1C);
        cp_dev(0x50B114u, 0x28, 2, g_ecx, 0x0044316Bu, 0x0044316Eu);
    }
    cp_dev0(0x50B124u, 0x24, 2, 0x00443176u, 0x00443179u);
    g_eax = MEM32(0x50B124u), g_ecx = MEM32(g_eax);
    rf_push(g_ebx), rf_push(g_eax);
    cp_icall(MEM32(g_ecx + 0x18), 0x00443182u, 0x00443185u);
    cp_dev(0x50B114u, 0x3C, 2, 0, 0x0044318Fu, 0x00443192u);
    g_edi = rf_pop();
    g_ebp = rf_pop();
    g_ebx = rf_pop();
out_esi:
    g_esi = rf_pop();
    flags_add(g_esp, 0x28), g_esp += 0x28;
    g_esp += 4 + 8;                             /* ret 8 */
    return 1;
}

/* ---- the cars' effects (0x4855f0, then 0x4856a0 and 0x485920 under it) ---- */

/* exe:0x4855f0 (ecx the effect; a, b, c) thiscall ret 0xc: the effect's +0x4c = c; with a model
 * (+0x28): its direction +0x50 = (0, 0, 1) turned by +0x44 and +0x40 (0x46b880, 0x46b820), then by
 * -b[1] and -b[0] (the camera's angles); MGameGL's +0x90 (push), the effect's tree 0x4856a0 (this;
 * a, b, +0x28, +0x2c, &n) with a counter n = 1 in the frame, MGameGL's +0x98 (pop). edi, ebx, esi
 * saved; frame 0x10 bytes. */
static int hle_4855f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_eax = MEM32(sp + 0xC);
    g_esp = sp - 0x10;
    rf_push(g_edi);
    g_edi = g_ecx;
    hle_touch(g_edi + 0x4C, 4);
    MEM32(g_edi + 0x4C) = g_eax;
    g_eax = MEM32(g_edi + 0x28);
    hle_flags_test(g_eax);
    if (g_eax) {
        g_ecx = MEM32(g_edi + 0x44);
        rf_push(g_ebx);
        rf_push(g_esi);
        g_esi = g_edi + 0x50;
        rf_push(g_ecx), rf_push(g_esi), rf_push(g_esi);
        hle_touch(g_edi + 0x50, 12);
        MEM32(g_edi + 0x54) = 0;
        MEM32(g_esi) = 0;
        MEM32(g_edi + 0x58) = 0x3F800000u;
        cp_calln(0x0046B880u, sub_0046B880, 0x0048562Cu);
        g_edx = MEM32(g_edi + 0x40);
        rf_push(g_edx), rf_push(g_esi), rf_push(g_esi);
        cp_calln(0x0046B820u, sub_0046B820, 0x00485637u);
        g_ebx = MEM32(g_esp + 0x3C);
        g_eax = 0u - MEM32(g_ebx + 4);
        rf_push(g_eax), rf_push(g_esi), rf_push(g_esi);
        cp_calln(0x0046B880u, sub_0046B880, 0x00485648u);
        g_ecx = 0u - MEM32(g_ebx);
        rf_push(g_ecx), rf_push(g_esi), rf_push(g_esi);
        cp_calln(0x0046B820u, sub_0046B820, 0x00485654u);
        g_eax = MEM32(0x50B114u);
        g_edx = MEM32(g_eax);
        flags_add(g_esp, 0x30), g_esp += 0x30;
        rf_push(g_eax);
        cp_icall(MEM32(g_edx + 0x90), 0x0048565Fu, 0x00485665u);
        g_ecx = MEM32(g_edi + 0x2C);
        g_edx = MEM32(g_edi + 0x28);
        g_eax = g_esp + 0xC;
        rf_push(g_eax);
        g_eax = MEM32(g_esp + 0x24);
        rf_push(g_ecx), rf_push(g_edx), rf_push(g_ebx), rf_push(g_eax);
        g_ecx = g_edi;
        MEM32(g_esp + 0x20) = 1;
        cp_calln(0x004856A0u, sub_004856A0, 0x00485687u);
        cp_dev0(0x50B114u, 0x98, 1, 0x0048568Fu, 0x00485695u);
        g_esi = rf_pop();
        g_ebx = rf_pop();
    }
    g_edi = rf_pop();
    flags_add(g_esp, 0x10), g_esp += 0x10;
    g_esp += 4 + 0xC;                           /* ret 0xc */
    return 1;
}

/* « fld dword [src]; fstp dword [dst] » */
static inline void cp_fmove(uint32_t src, uint32_t dst)
{
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(src));
    hle_put_f32(dst, (float)fp_pop_impl(g_st, &g_fp_top));
}

/* exe:0x4856a0 (ecx the effect E; a, b, node, other, &n) thiscall ret 0x14, frame 0x58 and four
 * registers. Spec: docs/game/hle/exe/cardraw.md « The effects ». */
static int hle_4856a0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_esp = sp - 0x58;
    rf_push(g_esi);
    rf_push(g_edi);
    const uint32_t F = g_esp;                   /* sp - 0x60 */
    g_edi = MEM32(F + 0x6C);
    hle_flags_test(g_edi);
    g_esi = g_ecx;
    MEM32(F + 0x10) = 0, MEM32(F + 0x14) = 0, MEM32(F + 0x18) = 0;
    if (g_edi) {
        rf_push(g_ebx);
        rf_push(g_ebp);
        const uint32_t G = g_esp;               /* sp - 0x68: a +0x6c, b +0x70, node +0x74, other +0x78, &n +0x7c */
        do {
            g_ebp = MEM32(G + 0x6C);
            g_eax = g_ebp;
            g_ecx = MEM32(g_eax);
            g_edx = MEM32(g_eax + 4);
            MEM32(G + 0x38) = g_ecx;
            g_ecx = MEM32(g_eax + 8);
            MEM32(G + 0x3C) = g_edx;
            g_edx = MEM32(g_eax + 0xC);
            g_eax = G + 0x38;
            rf_push(g_eax);
            MEM32(g_esp + 0x44) = g_ecx;
            g_ebx = g_esi + 0x30;
            g_ecx = g_esp + 0x3C;
            rf_push(g_ebx), rf_push(g_ecx);
            MEM32(g_esp + 0x50) = g_edx;
            cp_calln(0x0046B730u, sub_0046B730, 0x00485701u);
            cp_fmove(g_esp + 0x44, g_esp + 0x54);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x48));
            g_edx = g_esp + 0x54;
            hle_put_f32(g_esp + 0x58, (float)fp_pop_impl(g_st, &g_fp_top));
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x4C));
            rf_push(g_edx);
            hle_put_f32(g_esp + 0x60, (float)fp_pop_impl(g_st, &g_fp_top));
            cp_calln(0x0046B770u, sub_0046B770, 0x00485723u);
            g_eax = MEM32(g_esp + 0x58), g_ecx = MEM32(g_esp + 0x5C), g_edx = MEM32(g_esp + 0x60);
            MEM32(g_esp + 0x28) = g_eax;
            g_eax = MEM32(g_esp + 0x64);
            MEM32(g_esp + 0x34) = g_eax;
            g_eax = MEM32(0x4D03E0u);
            flags_add(g_esp, 0x10), g_esp += 0x10;
            hle_flags_test(g_eax);
            MEM32(g_esp + 0x1C) = g_ecx;
            MEM32(g_esp + 0x20) = g_edx;
            if (g_eax) {                        /* v turned by the camera's angles */
                g_ecx = MEM32(g_esp + 0x70);
                g_edx = 0u - MEM32(g_ecx + 4);
                rf_push(g_edx);
                g_eax = g_esp + 0x1C;
                rf_push(g_eax);
                g_ecx = g_esp + 0x20;
                rf_push(g_ecx);
                cp_calln(0x0046B880u, sub_0046B880, 0x00485768u);
                g_edx = MEM32(g_esp + 0x7C);
                g_eax = 0u - MEM32(g_edx);
                rf_push(g_eax);
                g_ecx = g_esp + 0x28;
                rf_push(g_ecx);
                g_edx = g_esp + 0x2C;
                rf_push(g_edx);
                cp_calln(0x0046B820u, sub_0046B820, 0x00485780u);
                flags_add(g_esp, 0x18), g_esp += 0x18;
            }
            cp_dev0(0x50B114u, 0x90, 1, 0x0048578Bu, 0x00485791u);
            g_eax = g_esi + 0x50;
            rf_push(g_eax);
            g_edx = g_esp + 0x1C;
            rf_push(g_edx);
            cp_calln(0x0046B670u, sub_0046B670, 0x0048579Fu);
            hle_put_f32(g_esp + 0x7C, (float)fp_pop_impl(g_st, &g_fp_top));
            g_eax = MEM32(g_esi + 0x24);
            flags_add(g_esp, 8), g_esp += 8;
            flags_cmp(g_eax, 1);
            int twice = g_eax == 1;
            if (!twice) {
                flags_cmp(g_eax, 4);
                twice = g_eax == 4;
            }
            if (twice) {
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x74));
                g_st[0] *= (double)hle_f32(0x4952DCu);
                hle_put_f32(g_esp + 0x74, (float)fp_pop_impl(g_st, &g_fp_top));
            }
            g_eax = MEM32(g_ebp), g_ecx = MEM32(g_ebp + 4), g_edx = MEM32(g_ebp + 8);
            MEM32(g_esp + 0x2C) = g_ecx;
            g_ecx = g_esp + 0x28;
            rf_push(g_ecx);
            MEM32(g_esp + 0x34) = g_edx;
            MEM32(g_esp + 0x2C) = g_eax;
            g_eax = MEM32(g_ebp + 0xC);
            g_edx = g_esp + 0x2C;
            rf_push(g_ebx), rf_push(g_edx);
            MEM32(g_esp + 0x40) = g_eax;
            cp_calln(0x0046B730u, sub_0046B730, 0x004857EDu);
            g_ecx = MEM32(g_esp + 0x38), g_eax = MEM32(g_esp + 0x34), g_edx = MEM32(g_esp + 0x3C);
            MEM32(g_esp + 0x68) = g_ecx;
            MEM32(g_esp + 0x64) = g_eax;
            g_eax = MEM32(g_esp + 0x40);
            g_ecx = g_esp + 0x64;
            rf_push(g_ecx);
            MEM32(g_esp + 0x70) = g_edx;
            MEM32(g_esp + 0x74) = g_eax;
            cp_calln(0x0046B7A0u, sub_0046B7A0, 0x00485817u);
            hle_put_f32(g_esp + 0x20, (float)fp_pop_impl(g_st, &g_fp_top));
            g_edx = MEM32(0x50B110u);
            g_eax = MEM32(g_edx + 0x564Cu);
            g_ecx = g_eax;
            rf_push(g_ecx);
            MEM32(g_esp + 0x28) = g_eax;
            cp_calln(0x0046B5A0u, sub_0046B5A0, 0x00485833u);
            g_st[0] *= (double)hle_f32(g_esp + 0x24);
            flags_add(g_esp, 0x14), g_esp += 0x14;
            hle_put_f32(g_esp + 0x10, (float)fp_pop_impl(g_st, &g_fp_top));
            {                                   /* fld d; fcomp 0.0; fnstsw ax; test ah, 1 */
                const double d = (double)hle_f32(g_esp + 0x74);
                fp_push_impl(g_st, &g_fp_top, d);
                fp_pop_impl(g_st, &g_fp_top);
                g_eax = fnstsw_ax(g_eax, d, (double)hle_f32(0x4952F4u));
            }
            flags_narrow_test8(g_eax >> 8, 1);
            if ((g_eax >> 8) & 1) {             /* facing: the sprites */
                g_ecx = MEM32(g_edi + 0x28);
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_esp + 0x74));
                g_eax = MEM32(0x50B114u);
                g_st[0] *= (double)hle_f32(0x4952DCu);
                g_edx = MEM32(g_eax);
                rf_push(g_ecx);
                g_ecx = MEM32(g_edi + 0x24);
                hle_put_f32(g_esp + 0x78, (float)fp_pop_impl(g_st, &g_fp_top));
                rf_push(g_ecx);
                g_ecx = MEM32(g_edi + 0x20);
                rf_push(g_ecx), rf_push(g_eax);
                cp_icall(MEM32(g_edx + 0xA8), 0x00485871u, 0x00485877u);
                g_eax = MEM32(g_esp + 0x7C);
                g_ecx = MEM32(g_esi + 0x24);
                g_edx = MEM32(g_esi + 0x48);
                g_ebx = MEM32(g_esp + 0x74);
                g_ebp = MEM32(g_esp + 0x10);
                rf_push(g_eax), rf_push(g_ecx), rf_push(g_edi), rf_push(g_ebx);
                g_edx = 0u - g_edx;
                rf_push(g_ebp);
                g_ecx = g_esi;
                hle_touch(g_esi + 0x18, 4);
                MEM32(g_esi + 0x18) = g_edx;
                cp_calln(0x00485920u, sub_00485920, 0x0048589Au);
                g_eax = MEM32(g_esi + 0x24);
                hle_flags_test(g_eax);
                if (!g_eax) {
                    g_edx = MEM32(g_esp + 0x7C);
                    g_eax = MEM32(g_esp + 0x78);
                    rf_push(g_edx), rf_push(2), rf_push(g_eax), rf_push(g_ebx), rf_push(g_ebp);
                    g_ecx = g_esi;
                    cp_calln(0x00485920u, sub_00485920, 0x004858B6u);
                }
            }
            g_ecx = MEM32(g_edi + 0x60);
            hle_flags_test(g_ecx);
            g_ebx = MEM32(g_esp + 0x78);
            if (g_ecx) {                        /* the child, with the other list's */
                hle_flags_test(g_ebx);
                g_eax = g_ebx ? MEM32(g_ebx + 0x60) : 0;
                g_edx = MEM32(g_esp + 0x7C);
                rf_push(g_edx), rf_push(g_eax);
                g_eax = MEM32(g_esp + 0x78);
                rf_push(g_ecx);
                g_ecx = MEM32(g_esp + 0x78);
                rf_push(g_eax), rf_push(g_ecx);
                g_ecx = g_esi;
                cp_calln(0x004856A0u, sub_004856A0, 0x004858E4u);
            }
            cp_dev0(0x50B114u, 0x98, 2, 0x004858ECu, 0x004858F2u);
            hle_flags_test(g_ebx);
            g_edi = MEM32(g_edi + 0x64);
            MEM32(g_esp + 0x78) = g_ebx ? MEM32(g_ebx + 0x64) : g_ebx;
            if (g_ebx)
                g_eax = MEM32(g_ebx + 0x64);
            hle_flags_test(g_edi);
        } while (g_edi);
        g_ebp = rf_pop();
        g_ebx = rf_pop();
    }
    g_edi = rf_pop();
    g_esi = rf_pop();
    flags_add(g_esp, 0x58), g_esp += 0x58;
    g_esp += 4 + 0x14;                          /* ret 0x14 */
    return 1;
}

/* exe:0x485920 (ecx the effect E; r, d, node, kind, &n) thiscall ret 0x14: a node's sprite
 * (docs/game/hle/exe/cardraw.md « The effects »). kind 0: nothing. Else the node's model
 * ([node]: its vertices [model], count +0xc) is made from the node's template (+0x70, 16 bytes
 * a vertex):
 *  - kind 2 (the corners): first the four edges of the quad named by the model's +4 (four
 *    indices) measured, the shortest kept in a frame slot (0x46b580's square root: xmm0 lane 0
 *    and [0x5085c4]; nothing reads the result but those slots), the table value at 0x888 kept
 *    once in [0x553544] (0x46b510, guarded by bit 0 of [0x553540]); the size s = r × [0x4d03e4]
 *    raised to [0x4d03ec] then × d lowered to [0x4d03f0]; the fade f = 2 (d − [0x4953b0]), or
 *    (d − [0x49acec]) × [0x49acd0] in the race block's modes 0, 4, 5, raised to [0x4952f4];
 *    d = f × [0x4d03f4]; each vertex x, y × s, z copied; the colour slot from E+0x4c's table;
 *  - other kinds: d = 2 (d − [0x4953b0]), 0 below [0x4952f4]; each vertex x × [0x4956c0], y, z
 *    copied; kind 4: d × [0x4d03fc]; the colour slot 0.
 * Then the sprite [E+8]: E+0x20 = the colour [0x553548 + 4 slot]; its rectangle from the model's
 * vertices 0 and 3 and the table at 0x4d0284 (0x20 bytes for E+0x24); its colour = (__ftol(the
 * effect's +4 method () as an integer × d × [0x4958e8] × [0x4956bc]) << 24) | 0xffffff, +0xc = 1;
 * the zero point through the 3D device's +0xe8 (MGameGL 0x1000fa80); 0x46d560 (the renderer; the
 * sprite, E+0xc, the point's depth). 0x46b580, 0x46b510 and __ftol inline. Every x87 push and pop
 * as the lifted code makes them (the window as it leaves it), each operation in double as the
 * lifted x87 code; the frame slots, the stack below esp, registers and flags as it leaves them.
 * NEON: no lanes for double precision on ARMv7; the vertex loops are 1 to 4 vertices. */
/* the x87 work in locals (2026-11-20: through the window's slots it cost as much as the lifted
 * code, run84): each value the double the x87 holds, every compare on it; the window as the
 * lifted pushes and pops leave it is set once at the end (hle_x87_clear_from: a sequence of
 * pushes and pops reaching depth m leaves st(8-m)..st7 zero, the rest as they were) */
static float fx_sqrt_at(uint32_t ret)           /* 0x46b580 (f): its return slot at ret, f above it */
{
    const float v = sqrtf(hle_f32(ret + 4));    /* sqrtss: correctly rounded, as sqrtf */
    memcpy(&g_xmm[0].u32[0], &v, 4);
    hle_touch(0x5085C4u, 4);
    hle_put_f32(0x5085C4u, v);                  /* movss [0x5085c4]; fld [0x5085c4] */
    return v;
}

static int hle_485920(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t kind = MEM32(sp + 0x10), E = g_ecx;
    if (!kind) {                                /* sub esp, 0x2c; push esi; ... pop esi; add esp, 0x2c */
        MEM32(sp - 0x30) = g_esi;
        g_eax = 0;
        flags_add(sp - 0x2c, 0x2c);
        g_esp = sp + 0x18;
        return 1;
    }
    const uint32_t vfn = MEM32(MEM32(E) + 4);
    if (!icall_fn4(vfn) && !SR2_HLE_LIST(vfn))
        return 0;                               /* before anything is written */
    const uint32_t B = sp - 0x3c;               /* esp in the body */
    MEM32(B + 0xc) = g_esi, MEM32(B + 8) = g_ebx, MEM32(B + 4) = g_ebp, MEM32(B) = g_edi;
    const uint32_t node = MEM32(B + 0x48);
    uint32_t idx, ebx, ebp = g_ebp;
    int depth;                                  /* the x87 depth the lifted code reaches */
    if (kind != 2) {
        depth = 1;
        double t = (double)hle_f32(B + 0x44) - (double)hle_f32(0x4953B0u);
        t += t;
        hle_put_f32(B + 0x44, (float)t);        /* fst; fcomp [0x4952f4] */
        if (!(t >= (double)hle_f32(0x4952F4u)))
            MEM32(B + 0x44) = 0;
        const double k = (double)hle_f32(0x4956C0u);
        uint32_t src = MEM32(node + 0x70);
        ebx = 0;
        if ((int32_t)MEM32(MEM32(node) + 0xc) > 0) {
            uint32_t off = 0;
            src += 8;
            do {
                const double v = (double)hle_f32(src - 8) * k;
                ebx++, src += 0x10, off += 0x20;
                const uint32_t dst = MEM32(MEM32(node));
                hle_touch(dst + off - 0x20, 12);
                hle_put_f32(dst + off - 0x20, (float)v);
                ebp = MEM32(src - 0x14);
                MEM32(dst + off - 0x1c) = ebp;
                ebp = MEM32(src - 0x10);
                MEM32(MEM32(MEM32(node)) + off - 0x18) = ebp;
            } while ((int32_t)ebx < (int32_t)MEM32(MEM32(node) + 0xc));
        }
        if (MEM32(B + 0x4c) == 4)
            hle_put_f32(B + 0x44, (float)((double)hle_f32(0x4D03FCu) * (double)hle_f32(B + 0x44)));
        idx = 0;                                /* xor eax, eax */
    } else {
        depth = 5;                              /* the edges' dz, dy, dx and two products */
        const uint32_t model = MEM32(node), tbl = MEM32(model + 4), src = MEM32(node + 0x70);
        ebp = src;
        MEM32(B + 0x10) = 0x501502F9u;          /* the shortest so far: 1e10 */
        MEM32(B + 0x14) = tbl, MEM32(B + 0x4c) = tbl;
        for (ebx = 1;; ) {
            const uint32_t cur = MEM32(B + 0x4c);
            const uint32_t pa = src + (MEM32(cur) << 4), pb = src + (MEM32(MEM32(B + 0x14) + 4u * (ebx & 3)) << 4);
            const double dx = (double)hle_f32(pa) - (double)hle_f32(pb);
            const double dy = (double)hle_f32(pa + 4) - (double)hle_f32(pb + 4);
            const double dz = (double)hle_f32(pa + 8) - (double)hle_f32(pb + 8);
            const double s2 = dz * dz + dy * dy + dx * dx;   /* (dz² + dy²) + dx², as the faddp's */
            hle_put_f32(B + 0x48, (float)s2);
            MEM32(B - 4) = MEM32(B + 0x48), MEM32(B - 8) = RECOMP_RETADDR;
            const double len = (double)fx_sqrt_at(B - 8);
            if (!(len > (double)hle_f32(B + 0x10))) {   /* fcomp: below, equal or unordered */
                MEM32(B - 4) = MEM32(B + 0x48), MEM32(B - 8) = RECOMP_RETADDR;
                hle_put_f32(B + 0x10, fx_sqrt_at(B - 8));
            }
            MEM32(B + 0x4c) = cur + 4;
            ebx++;
            if ((int32_t)(ebx - 1) >= 4)
                break;
        }
        const uint8_t once = MEM8(0x553540u);
        if (!(once & 1)) {
            hle_touch(0x553540u, 8);
            MEM8(0x553540u) = (uint8_t)(once | 1);
            MEM32(B - 4) = 0x888u, MEM32(B - 8) = RECOMP_RETADDR;
            hle_put_f32(0x553544u, hle_f32(0x5BA004u + 8u * 0x888u));   /* 0x46b510 (0x888); fstp */
        }
        double size = (double)hle_f32(0x4D03E4u) * (double)hle_f32(B + 0x40);
        if ((double)hle_f32(0x4D03ECu) > size)  /* fcomp st(1): neither below nor equal nor unordered */
            size = (double)hle_f32(0x4D03ECu);
        size *= (double)hle_f32(B + 0x44);
        if (!((double)hle_f32(0x4D03F0u) >= size))   /* C0: below or unordered */
            size = (double)hle_f32(0x4D03F0u);
        double fade = (double)hle_f32(B + 0x44) - (double)hle_f32(0x4953B0u);
        fade += fade;
        const uint32_t mode = MEM32(MEM32(0x50B108u) + 0x54);
        if (mode == 0 || mode == 4 || mode == 5)
            fade = ((double)hle_f32(B + 0x44) - (double)hle_f32(0x49ACECu)) * (double)hle_f32(0x49ACD0u);
        if (!(fade >= (double)hle_f32(0x4952F4u)))   /* fcom: C0 */
            fade = (double)hle_f32(0x4952F4u);
        hle_put_f32(B + 0x44, (float)((double)hle_f32(0x4D03F4u) * fade));
        ebx = 0;
        if ((int32_t)MEM32(MEM32(node) + 0xc) > 0) {
            uint32_t a = src + 8, off = 0;
            do {
                const double vx = (double)hle_f32(a - 8) * size;
                ebx++, a += 0x10;
                uint32_t dst = MEM32(MEM32(node));
                hle_touch(dst + off, 12);
                hle_put_f32(dst + off, (float)vx);
                const double vy = (double)hle_f32(a - 0x14) * size;
                off += 0x20;
                dst = MEM32(MEM32(node));
                hle_put_f32(dst + off - 0x1c, (float)vy);
                ebp = MEM32(a - 0x10);
                MEM32(MEM32(MEM32(node)) + off - 0x18) = ebp;
            } while ((int32_t)ebx < (int32_t)MEM32(MEM32(node) + 0xc));
        }
        idx = MEM32(0x4D0368u + 4u * MEM32(E + 0x4c));
    }
    /* the sprite */
    const uint32_t model = MEM32(node), k = MEM32(E + 0x24) << 5;
    hle_touch(E + 0x20, 4);
    MEM32(E + 0x20) = MEM32(0x553548u + 4u * idx);
    {
        const uint32_t P = MEM32(E + 8), S = MEM32(P), dst = MEM32(model);
        hle_touch(S, 0x20);
        MEM32(S) = MEM32(dst), MEM32(S + 4) = MEM32(dst + 4);
        MEM32(S + 8) = MEM32(0x4D0284u + k), MEM32(S + 0xc) = MEM32(0x4D0288u + k);
        MEM32(S + 0x10) = MEM32(dst + 0x60), MEM32(S + 0x14) = MEM32(dst + 0x64);
        MEM32(S + 0x18) = MEM32(0x4D029Cu + k), MEM32(S + 0x1c) = MEM32(0x4D02A0u + k);
        g_eax = MEM32(0x4D02A0u + k);
    }
    g_ecx = E, g_edx = MEM32(E), g_esi = E, g_edi = model, g_ebx = ebx, g_ebp = ebp;
    hle_flags_test(0);                          /* (the flags the method starts from: not read) */
    hle_x87_clear_from(8 - depth);              /* the window as the pushes and pops so far leave it */
    RECOMP_CALL_SITE(0x00485C12u);
    method_at(B, vfn);                          /* the effect's +4: its level */
    MEM32(B + 0x14) = g_eax, MEM32(B + 0x18) = 0;
    {
        const int64_t q = (int64_t)(uint64_t)g_eax;   /* fild qword: the level, high word 0 */
        fp_push_impl(g_st, &g_fp_top, (double)q), g_st_i64[0] = q;
    }
    g_st[0] *= (double)hle_f32(B + 0x44);
    g_st[0] *= (double)hle_f32(0x4958E8u);
    g_st[0] *= (double)hle_f32(0x4956BCu);
    MEM32(B - 4) = RECOMP_RETADDR;
    ftol_at(B - 4);                             /* __ftol: eax, edx, its frame and flags */
    {
        const uint32_t P = MEM32(E + 8);
        hle_touch(P + 4, 12);
        MEM32(P + 4) = (g_eax << 24) | 0xFFFFFFu;
        MEM32(P + 0xc) = 1;
    }
    const uint32_t dev = MEM32(0x50B114u);
    MEM32(B - 4) = B + 0x1c, MEM32(B - 8) = B + 0x2c;
    MEM32(B + 0x1c) = 0, MEM32(B + 0x20) = 0, MEM32(B + 0x24) = 0, MEM32(B + 0x28) = 0;
    MEM32(B - 0xc) = dev;
    g_eax = dev, g_ecx = MEM32(dev), g_edx = B + 0x2c;
    RECOMP_CALL_SITE(0x00485C87u);
    method_at(B - 0xc, MEM32(g_ecx + 0xE8));   /* the zero point through the matrix */
    {
        const uint32_t P = MEM32(E + 8);
        g_eax = MEM32(B + 0x34), g_edx = P;
        MEM32(B - 4) = g_eax, MEM32(B - 8) = E + 0xc, MEM32(B - 0xc) = P;
        g_ecx = MEM32(0x50B110u);
        RECOMP_CALL_SITE(0x00485C9Fu);
        call_atn(B - 0xc, 0x0046D560u, sub_0046D560);
    }
    g_edi = MEM32(B), g_ebp = MEM32(B + 4), g_ebx = MEM32(B + 8), g_esi = MEM32(B + 0xc);
    flags_add(B + 0x10, 0x2c);
    g_esp = sp + 0x18;
    return 1;
}
