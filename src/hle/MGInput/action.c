/* MGInput/action.c — an action's state read from the device's bindings (0x100078b0).
 * Part of MGInput_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). Spec: docs/game/hle/MGInput/action.md. */

static inline uint32_t act_abs(uint32_t v)       /* cdq; xor; sub: |v|, 0x80000000 kept */
{
    const uint32_t s = (int32_t)v < 0 ? 0xFFFFFFFFu : 0;
    return (v ^ s) - s;
}

/* MGInput:0x100078b0 (this, action, out, mode), stdcall ret 0x10. Invalid (E_INVALIDARG
 * 0x80070057): action negative or not below [this+0x12c], out null, or out's size field
 * [out] not 0x14. Else out's three values (+8, +0xc, +0x10) zeroed, then the bindings
 * (the circular list at [this+0x124], each node's object at +8) whose action [obj+0x10c]
 * is this one give them, as out's mask [out+4] asks (bit 0 +0x120, bit 1 +0x124, bit 2
 * +0x128): mode bit 0 set, the binding whose +0x120 is the largest in magnitude (a
 * strictly larger one replaces it); clear, the first binding that leaves an asked
 * value nonzero, which ends the walk. eax 0 (S_OK); ecx out, edx as each path leaves
 * it, the rest restored; the pushes in the frame; the flags of xor eax, eax (of the
 * failing test when invalid). */
static int hle_78b0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = MEM32(sp + 4), action = MEM32(sp + 8), out = MEM32(sp + 0xC);
    MEM32(sp - 4) = g_esi, MEM32(sp - 8) = g_edi;           /* push esi; push edi */
    /* the invalid cases: the flags of the test that failed, eax E_INVALIDARG */
    int bad = 0;
    if ((int32_t)action < 0) {
        g_flag_k = FK_TEST, g_flag_a = action, g_flag_b = action, g_flag_cf = 0;
        bad = 1;
    } else {
        const uint32_t cnt = MEM32(self + 0x12C);
        g_flag_k = FK_CMP, g_flag_a = action, g_flag_b = cnt, g_flag_cf = action < cnt;
        if (action >= cnt)
            bad = 1;
        else {
            g_ecx = out;
            g_flag_k = FK_TEST, g_flag_a = out, g_flag_b = out, g_flag_cf = 0;
            if (!out)
                bad = 1;
            else {
                const uint32_t size = MEM32(out);
                g_flag_k = FK_CMP, g_flag_a = size, g_flag_b = 0x14u, g_flag_cf = size < 0x14u;
                if (size != 0x14u)
                    bad = 1;
            }
        }
    }
    if (bad) {
        g_eax = 0x80070057u;                                 /* esi, edi popped: unchanged */
        g_esp = sp + 0x14;
        return 1;
    }
    hle_touch(out + 8, 12);
    MEM32(out + 8) = 0, MEM32(out + 0xC) = 0, MEM32(out + 0x10) = 0;
    const uint32_t mode = MEM8(sp + 0x10);
    MEM32(sp - 0xC) = g_ebx, MEM32(sp - 0x10) = g_ebp;      /* push ebx; push ebp */
    const uint32_t head = MEM32(self + 0x124);
    uint32_t node = MEM32(head), edx = g_edx;
    if (node != head) {
        if (mode & 1) {                                      /* the largest magnitude */
            do {
                const uint32_t obj = MEM32(node + 8);
                if (obj && MEM32(obj + 0x10C) == action) {
                    const uint32_t v = MEM32(obj + 0x120), best = MEM32(out + 8);
                    if ((int32_t)act_abs(v) > (int32_t)act_abs(best)) {
                        const uint32_t ask = MEM32(out + 4);
                        if (ask & 1)
                            MEM32(out + 8) = v;
                        if (ask & 2)
                            MEM32(out + 0xC) = MEM32(obj + 0x124);
                        if (ask & 4)
                            MEM32(out + 0x10) = MEM32(obj + 0x128);
                    }
                }
                edx = self;                                  /* mov edx, [esp + 0x14] */
                node = MEM32(node);
            } while (node != MEM32(self + 0x124));
        } else {                                             /* the first that answers */
            do {
                const uint32_t obj = MEM32(node + 8);
                edx = obj;
                if (obj && MEM32(obj + 0x10C) == action) {
                    const uint32_t ask = MEM32(out + 4);
                    if (ask & 1)
                        MEM32(out + 8) = MEM32(obj + 0x120);
                    if (ask & 2)
                        MEM32(out + 0xC) = MEM32(obj + 0x124);
                    if (ask & 4)
                        edx = MEM32(obj + 0x128), MEM32(out + 0x10) = edx;
                    if (ask & 1) {
                        edx = MEM32(out + 8);
                        if (edx)
                            break;
                    }
                    if (ask & 2) {
                        edx = MEM32(out + 0xC);
                        if (edx)
                            break;
                    }
                    if ((ask & 4) && MEM32(out + 0x10))
                        break;
                }
                node = MEM32(node);
            } while (node != MEM32(self + 0x124));
        }
    }
    g_ecx = out, g_edx = edx, g_eax = 0;                     /* xor eax, eax; the pushed four popped */
    g_flag_k = FK_TEST, g_flag_a = 0, g_flag_b = 0, g_flag_cf = 0;
    g_esp = sp + 0x14;
    return 1;
}
