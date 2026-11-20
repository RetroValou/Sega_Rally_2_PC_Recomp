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
