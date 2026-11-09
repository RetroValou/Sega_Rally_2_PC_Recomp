/* exe/bg.c — sr2-patcher's bgrow in the exe (0x63b030) by the native .bg
 * picture: not a Game HLE routine (D14, gfx_native.h).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

#ifdef SR2_NATIVE_BG
/* exe:0x63b030, sr2-patcher's bgrow (MIT; its asm/README.md « bgrow.asm »),
 * called for each row of a .bg picture (loading, game over, the course
 * cards) by the copy loop at 0x415271: eax a row's bytes, ebx the source
 * row, edx the locked row; the lock's description at 0x4e6878 (its surface
 * at +0x24), the loop's object at [esp+0x1c] (its picture at +4: width +4,
 * height +8). Native (gfx_native.h): the first row hands the whole picture
 * to src/dx6, the others do nothing; nothing is written to the lock. The
 * registers the loop keeps (eax, ebx, edx) as they came; the rest is scratch
 * there (the patcher's notes), the flags too (the loop reloads before its
 * test). */
static int bg_63b030(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR || !GFX_NATIVE_ON("native_bg"))
        return 0;
    if (g_edx == MEM32(0x004E689Cu)) {
        const uint32_t pic = MEM32(MEM32(sp + 0x1c) + 4);
        d3d_native_bg(g_ebx, g_eax >> 1, MEM32(pic + 8), g_eax, 0);
    }
    g_esp = sp + 4;
    return 1;
}
#endif
