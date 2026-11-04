/* Title_hle.c — Title.dll's hot routine as C (rules.md « Game HLE », README.md).
 * Linked into the Title module's object, with its addresses (0x1000xxxx).
 *
 * The routine is not the game's: it is sr2-patcher's (MIT) `.bg` row copy, in
 * Title.dll's `.sr2` section since the patcher replaced the title screen's row
 * loop with it; what it computes is in the patcher's own notes (asm/README.md,
 * « bgrow.asm »). The C below is written from that description and the lift. */
#include "hle_common.h"
#include "gfx_native.h"

/* a 565 pixel as XRGB8888, each field's high bits repeated into its low ones */
static inline uint32_t px565(uint32_t p)
{
    const uint32_t r = (p >> 11) & 0x1f, g = (p >> 5) & 0x3f, b = p & 0x1f;
    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

/* Title:0x10131000 (the title picture's row copy): eax a row's bytes, ebx the
 * source row (565), edx the locked surface's row; the lock's description at
 * esp+0x1c, the rows left at esp+0x14. When the surface is the picture's width
 * it copies the row (16 bits) or expands each pixel (32 bits, the call to
 * 0x10131622 per pixel: ~300 000 calls a frame); ebx advances by the row.
 * Another width (the composite of the side bars) is declined: the lifted code
 * composes. The 32-bit path leaves on the stack what its pushes and its last
 * call left: eax, ebx, edx, the call's return slot, ebp (the rows left). */
static int hle_10131000(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
#ifdef SR2_NATIVE_BG
    /* native (gfx_native.h), whatever the sizes: the first row (edx at the
     * lock's surface, the description's +0x24; the rows left at esp+0x14 are
     * the height then) hands the picture to src/dx6, every row advances ebx
     * by the row as the routine does; nothing written to the lock */
    if (GFX_NATIVE_ON("native_bg")) {
        if (g_edx == MEM32(sp + 0x1c + 0x24))
            d3d_native_bg(g_ebx, g_eax >> 1, MEM32(sp + 0x14), g_eax, 1);
        g_ebx += g_eax;
        g_esp = sp + 4;
        return 1;
    }
#endif
    const uint32_t eax = g_eax, ebx = g_ebx, edx = g_edx, desc = sp + 0x1c, n = eax >> 1;
    if (MEM32(desc + 0xc) != n)
        return 0;
    const uint32_t rows = MEM32(sp + 0x14);
    const int wide = MEM32(desc + 0x54) == 32;
    hle_touch(edx, wide ? 4 * n : eax);
    if (wide) {
        MEM32(sp - 4) = eax;                    /* push eax, ebx, edx */
        MEM32(sp - 8) = ebx;
        MEM32(sp - 0xc) = edx;
        if (n) {
            const uint8_t *s = (const uint8_t *)ADDR(ebx);
            uint8_t *d = (uint8_t *)ADDR(edx);
            for (uint32_t i = 0; i < n; i++) {
                uint16_t p;
                memcpy(&p, s + 2 * i, 2);
                const uint32_t v = px565(p);
                memcpy(d + 4 * i, &v, 4);
            }
            MEM32(sp - 0x10) = RECOMP_RETADDR;  /* the last call's return slot */
            MEM32(sp - 0x14) = rows;            /* its push ebp */
            g_esi = ebx + 2 * n, g_edi = edx + 4 * n;
        } else
            g_esi = desc;
    } else {
        memmove((void *)ADDR(edx), (const void *)ADDR(ebx), eax);     /* rep movsd, rep movsb: forward */
        g_esi = ebx + eax, g_edi = edx + eax;
    }
    g_ecx = 0;
    g_ebp = wide ? rows : eax;                  /* mov ebp, [esp + 0x14]; or mov ebp, ecx (the bytes) */
    g_ebx = ebx + eax;
    g_flag_k = FK_ADD, g_flag_a = ebx, g_flag_b = eax, g_flag_cf = (uint32_t)(ebx + eax < ebx);   /* add ebx, eax */
    g_esp = sp + 4;
    return 1;
}

static const hle_entry hle_table[] = {
    {0x10131000u, hle_10131000, sub_10131000},
};

HLE_DISPATCH(sr2_hle_Title, "Title")
