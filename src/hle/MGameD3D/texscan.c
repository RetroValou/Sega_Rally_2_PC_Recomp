/* MGameD3D/texscan.c — sr2-patcher's texture scan in MGameD3D's .sr2 section (origin « patcher »,
 * rules.md « Game HLE »: its code counts as the game's). Spec: docs/game/hle/MGameD3D/texscan.md.
 * Part of MGameD3D_hle.c, included there: one translation unit per module, never compiled alone. */

/* 0x10018f27's widening of a 4-bit channel v to 5 bits: (v >> 3) + 2v; the flags its shr leaves */
static inline uint32_t ts_wide(uint32_t v, uint32_t *fa)
{
    *fa = recomp_flags_pack(v >> 3, (v >> 2) & 1u, 0, 0);
    return (v >> 3) + v * 2;
}

/* MGameD3D:0x10018ed0 (eax a 16-bit pixel, ebx the patcher's object), plain ret: the pixel's three
 * channels, or CF set when it is not taken. [ebx+0x1fd8] = 8 (4444): the alpha nibble not 0xf → CF
 * (edx the alpha nibble); else eax, edx, edi = red, green, blue widened to 5 bits (0x10018f27, three
 * calls: their return slot and pushed edx left below esp), CF clear. Else (1555): bit 15 clear → CF;
 * else eax, edx, edi = the 5-bit red, green, blue, CF clear. The flags as the lifted code leaves
 * them (clc / stc over the last flag-writing instruction's). */
static int hle_18ed0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t p = g_eax;
    if (MEM32(g_ebx + 0x1FD8u) == 8u) {
        const uint32_t a = p >> 12;
        if (a != 0xFu) {                        /* shr edx, 0xc; cmp edx, 0xf; jne; stc */
            g_edx = a;
            g_flag_a = recomp_eflags_setcf(FK_CMP, a, 0xFu, 1, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 1;
            g_esp = sp + 4;
            return 1;
        }
        uint32_t fa;
        const uint32_t r = ts_wide((p >> 8) & 0xFu, &fa), g = ts_wide((p >> 4) & 0xFu, &fa);
        const uint32_t b = ts_wide(p & 0xFu, &fa);  /* the last call's flags */
        MEM32(sp - 4) = RECOMP_RETADDR;         /* the third call's return slot and its push edx (green) */
        MEM32(sp - 8) = g;
        g_eax = r, g_edx = g, g_edi = b;
        g_flag_a = recomp_eflags_setcf(FK_EFLAGS, fa, 0, 0, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 0;
        g_esp = sp + 4;
        return 1;
    }
    if (!(p & 0x8000u)) {                       /* test eax, 0x8000; je; stc */
        g_flag_a = recomp_eflags_setcf(FK_TEST, p, 0x8000u, 1, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 1;
        g_esp = sp + 4;
        return 1;
    }
    g_edx = (p >> 5) & 0x1Fu, g_edi = p & 0x1Fu, g_eax = (p >> 10) & 0x1Fu;
    g_flag_a = recomp_eflags_setcf(FK_TEST, p >> 10, 0x1Fu, 0, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 0;
    g_esp = sp + 4;
    return 1;
}
