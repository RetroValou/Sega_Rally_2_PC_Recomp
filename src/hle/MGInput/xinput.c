/* MGInput/xinput.c — sr2-patcher's XInput query (0x100056c0, the patcher's code in the module).
 * Part of MGInput_hle.c, included there: one translation unit per module, never compiled
 * alone (src/hle/README.md « Files »). Spec: docs/game/hle/MGInput/xinput.md. */

/* MGInput:0x100056c0 (obj, code, value out, range out), stdcall ret 0x10: sr2-patcher's hook
 * in front of the game's control query. It answers itself only for an XInput control (code
 * 0x300-0x37f: pad (code - 0x300) >> 6, control the low six bits, bit 5 dropped when the
 * patch's flag [B+0x1164] is clear, B = BASE + 0x18000) that gives a pressed button (0x80, range
 * 0x80) or a stick value strictly below 10 000 (range 10 000); every other case goes on to the
 * game's own query (the patch jumps there with the carry clear): declined here, before
 * anything is written, so the lifted code runs it all. The pad's cached state is at
 * B + 0x1178 + 16 pad (XINPUT_STATE's buttons at +4, the sticks' words as the table at
 * B + 0x10e9 places them, each with its sign flag at B + 0x10ea), its dead zone at
 * B + 0x2674 + 4 pad (×32767 / 10000). Then the value at out (if not null), the range at range
 * out (if not null); eax 0, ecx the value out, edx the range, ebx esi edi restored; the frame
 * as the lifted calls leave it (the three pushes, the calls' return slots, the axis path's
 * push of the stick's value); the flags of xor eax, eax. */
static int hle_56c0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t B = BASE_MGInput + 0x18000u;
    const uint32_t c = MEM32(sp + 8) - 0x300u;
    if (c >= 0x80u)
        return 0;                               /* not an XInput control: the game's query */
    const uint32_t pad = c >> 6;
    uint32_t ctl = c & 0x3Fu;
    if (ctl != 0x3Fu && ctl != 0x3Eu && ctl != 0x3Du && (ctl & 0x20u)) {
        ctl &= ~0x20u;
        if (MEM32(B + 0x1164u))
            return 0;
    }
    const uint32_t st = B + pad * 16u + 0x1178u;
    uint32_t value, range, pushed = 0, axis = 0;
    if (ctl == 0x3Fu || ctl == 0x3Eu || ctl == 0x3Du)
        return 0;
    if (ctl < 0x10u) {                          /* a button: pressed, else the game's query */
        if (!((MEM16(st + 4) >> ctl) & 1u))
            return 0;
        value = 0x80u, range = 0x80u;
    } else if (ctl - 0x12u < 8u) {              /* a stick's half-axis */
        const uint32_t k = ctl - 0x12u;
        uint32_t v = (uint32_t)(int32_t)(int16_t)MEM16(st + MEM8(B + k * 2u + 0x10E9u));
        if (!MEM8(B + k * 2u + 0x10EAu))
            v = 0u - v;
        if ((int32_t)v <= 0)
            return 0;
        const uint32_t t = (uint32_t)((int32_t)MEM32(B + pad * 4u + 0x2674u) * 0x7FFF) / 10000u;
        if (!((int32_t)v > (int32_t)t))
            return 0;
        const uint32_t den = 0x7FFFu - t;
        if (!den)
            return 0;                           /* the CPU would fault: the lifted code's own guard */
        value = (uint32_t)((int32_t)(v - t) * 10000) / den;
        if (value >= 10000u)
            return 0;                           /* 10 000 or more: the game's query */
        range = 10000u, pushed = v, axis = 1;
    } else
        return 0;                               /* the triggers and the rest: the game's query */
    /* answered here: the frame as the lifted code leaves it */
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi, MEM32(sp - 0xC) = g_edi;
    MEM32(sp - 0x10) = RECOMP_RETADDR;          /* call 0x1001801e, then call 0x10018d9f */
    MEM32(sp - 0x14) = RECOMP_RETADDR;          /* 0x1001801e's get-EIP push, then call 0x10018e19 */
    if (axis)
        MEM32(sp - 0x18) = pushed;              /* push eax: the stick's value */
    const uint32_t vout = MEM32(sp + 0xC), rout = MEM32(sp + 0x10);
    if (rout)
        hle_touch(rout, 4), MEM32(rout) = range;
    if (vout)
        hle_touch(vout, 4), MEM32(vout) = value;
    g_eax = 0, g_ecx = vout, g_edx = range;
    g_flag_k = FK_TEST, g_flag_a = 0, g_flag_b = 0, g_flag_cf = 0;
    g_esp = sp + 0x14;
    return 1;
}
