/* MGameD3D_hle.c — MGameD3D's draw path run natively (game_hle.h; rules.md
 * « Game HLE »; README.md). Linked into the module's own object. Written from
 * what the code computes, observed in our analysis; no instruction of the
 * game or of the patcher is copied here, only addresses and offsets. */
#include "hle_common.h"


/* MGameD3D:0x10005170, the indexed draw (126 a race frame), as sr2-patcher
 * left it: a jump into its .sr2 hook (resolution.asm's draw path), which
 * takes the module's bases (ebx = BASE+0x17040, ebp = BASE), flushes a
 * pending overlay ([ebx+0x1634]), draws its debug text ([ebx+0x142d] and
 * [ebx+0x1448]) unless [ebx+0x1f9c], rescales 2D vertices (the vertex format
 * [BASE+0x1121c] 0x1c4), then returns into the original code at BASE+0x517a
 * (the third argument's 0x60000000 bits pick it) with eax the fifth argument
 * and ecx [BASE+0x12764]. There: [BASE+0x12764] += the fifth argument, the
 * Direct3D device [BASE+0x12564]'s +0x74 (DrawIndexedPrimitive: device, 4,
 * the format, arguments 2-5, the flags [BASE+0x11220]), its result into
 * [BASE+0x11fc4], the draw counter [BASE+0x12d64] + 1. ret 0x14.
 * Run here when there is no overlay, no debug text and no 2D rescale: the
 * 3D draws; anything else declined (the lifted hook). The frame's slots are
 * the original code's pushes (the hook's own are all written over by them). */
static int hle_5170(void)
{
    const uint32_t B = BASE_MGameD3D, E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t hb = B + 0x17040u;             /* the hook's ebx */
    if (MEM32(hb + 0x1634) != 0)
        return 0;                               /* an overlay to flush */
    if (MEM32(hb + 0x1f9c) == 0) {
        if (MEM32(hb + 0x142d) != 0 && MEM32(hb + 0x1448) != 0)
            return 0;                           /* debug text */
        if (MEM32(B + 0x1121Cu) == 0x1c4u)
            return 0;                           /* 2D: rescaled by the hook */
    }
    /* the device's method is a host function (src/dx6): its lookup names it
     * to win32hle's shim_entry through a global, so it is looked up at each
     * call, right before it (a kept pointer would call the last one looked up) */
    const uint32_t dev = MEM32(B + 0x12564u), va = MEM32(MEM32(dev) + 0x74);
    if (!va)
        return 0;
    const uint32_t a2 = MEM32(E + 8), a3 = MEM32(E + 0xc), a4 = MEM32(E + 0x10), a5 = MEM32(E + 0x14);
    const uint32_t esi0 = g_esi, flags = MEM32(B + 0x11220u), fvf = MEM32(B + 0x1121Cu);
    const uint32_t acc = MEM32(B + 0x12764u) + a5;
    /* BASE+0x517a's pushes: esi, the flags, a5, a4, a3, a2, the format, 4, the device */
    MEM32(E - 4) = esi0, MEM32(E - 8) = flags, MEM32(E - 0xc) = a5, MEM32(E - 0x10) = a4;
    MEM32(E - 0x14) = a3, MEM32(E - 0x18) = a2, MEM32(E - 0x1c) = fvf, MEM32(E - 0x20) = 4, MEM32(E - 0x24) = dev;
    hle_touch(B + 0x12764u, 4);
    MEM32(B + 0x12764u) = acc;
    MEM32(E - 0x28) = RECOMP_RETADDR;
    g_esi = flags, g_eax = fvf, g_ecx = dev, g_edx = MEM32(dev), g_esp = E - 0x28;
    g_flag_k = FK_ADD, g_flag_a = acc - a5, g_flag_b = a5, g_flag_cf = (uint32_t)(acc < a5);   /* add ecx, eax */
    recomp_func_t fn;
    RECOMP_RESOLVE(va, fn);
    if (!fn) {
        fprintf(stderr, "[hle] MGameD3D 0x10005170: the device's +0x74 not found\n");
        abort();                                /* the lifted code's icall would fail here as well */
    }
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
    const uint32_t n = MEM32(B + 0x12D64u);
    hle_touch(B + 0x11FC4u, 4);
    hle_touch(B + 0x12D64u, 4);
    MEM32(B + 0x11FC4u) = g_eax;
    MEM32(B + 0x12D64u) = n + 1;
    g_ecx = n + 1;
    g_flag_k = FK_INC, g_flag_a = n, g_flag_b = 1;     /* inc ecx: CF as the call left it */
    g_esi = esi0;                               /* pop esi; ret 0x14 */
    g_esp = E + 0x18;
    return 1;
}

static const hle_entry hle_table[] = {
    {0x10005170u, hle_5170, sub_10005170},
};

HLE_DISPATCH(sr2_hle_MGameD3D, "MGameD3D")
