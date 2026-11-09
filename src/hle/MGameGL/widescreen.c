/* MGameGL/widescreen.c — sr2-patcher's widescreen projection (0x10003a80; MIT,
 * its .sr2 section).
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* MGameGL:0x10003a80 (a1, out, in), stdcall 0xc: not the game's code but
 * sr2-patcher's widescreen projection (its .sr2 section at BASE + 0x98000 =
 * X, MIT; asm/wide.asm): its entry jumps to the patch, which locates itself
 * (0x1009801e: ebx X, ebp BASE), calls the original projection 0x10003a88
 * (eax in, ecx out: SSE with rcpss, left to its lifted code for the
 * estimate's bits) and keeps out's two words at X+0x718; then the screen's
 * size from the module cached at X+0x7c8 (+0x123fc, +0x12400, fild, as floats
 * at X+0x7cc, X+0x7d0), and when the width is above the float at X+0x7a8
 * (0x10098070: fcomp, sahf, jbe) out is moved to the wider screen with three
 * factors (0x1009808c: s0 = h / [X+0x7ac], s1 = (w - h * [X+0x7b4]) *
 * [X+0x7b8], s2 = (w / [X+0x7a8]) / s0, on the stack): x = (x - cx) * s2 + (cx -
 * s1) / s0, y = (y - cy) * s2 + cy / s0 (cx, cy at BASE + 0x128d0/0x128cc).
 * Then its log (0x100985d0), off: cmp [X+0x702], 0. Declined while the module
 * is not cached (the first call, an import call) or the log is on. Every
 * stack slot as the patch leaves it, the x87 through the runtime's own
 * primitives, eax RECOMP_RETADDR when moved (0x1009808c pops its return
 * address) or as fnstsw leaves it, ecx out, the flags of that cmp.
 * ~110 calls a frame in the 10-year championship's longest course (2026-11-05:
 * ~2 ms a frame on the console with 0x1009808c). */
static int hle_3a80(void)
{
    const uint32_t B = BASE_MGameGL, X = B + 0x98000u, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t h = MEM32(X + 0x7C8u);
    if (!h || MEM32(X + 0x702u))
        return 0;
    const uint32_t a1 = MEM32(sp + 4), out = MEM32(sp + 8), in = MEM32(sp + 0xc);
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp;
    MEM32(sp - 4) = ebx0, MEM32(sp - 8) = ebp0;  /* push ebx; push ebp */
    MEM32(sp - 0xc) = RECOMP_RETADDR;           /* call 0x1009801e; its call 0x10098023 */
    MEM32(sp - 0x10) = X + 0x23u;
    g_ebx = X, g_ebp = B;
    MEM32(sp - 0xc) = in, MEM32(sp - 0x10) = out, MEM32(sp - 0x14) = a1;   /* the three arguments again */
    g_eax = in, g_ecx = out, g_edx = B + 0x3A88u;
    MEM32(sp - 0x18) = RECOMP_RETADDR;          /* call edx: the original projection */
    g_esp = sp - 0x18;
    hle_touch(out, 8);                          /* written by it (out may be the input: the check puts it back) */
    {
        const uint32_t caller = g_cur_func;
        sub_10003A88();
        g_cur_func = caller;
    }
    g_ecx = out;
    hle_touch(X + 0x718u, 8);
    MEM32(X + 0x718u) = MEM32(out), MEM32(X + 0x71Cu) = MEM32(out + 4);
    MEM32(sp - 0xc) = RECOMP_RETADDR, MEM32(sp - 0x10) = RECOMP_RETADDR;   /* call 0x10098070; call 0x10098033 */
    hle_touch(X + 0x7CCu, 8);
    fp_push_impl(g_st, &g_fp_top, (double)(int32_t)MEM32(h + 0x123FCu));
    hle_put_f32(X + 0x7CCu, (float)fp_pop_impl(g_st, &g_fp_top));
    fp_push_impl(g_st, &g_fp_top, (double)(int32_t)MEM32(h + 0x12400u));
    hle_put_f32(X + 0x7D0u, (float)fp_pop_impl(g_st, &g_fp_top));
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7CCu));
    const int c = FPU_CMP(g_st[0], (double)hle_f32(X + 0x7A8u));
    fp_pop_impl(g_st, &g_fp_top);
    g_eax = (h & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
    if (c == 1) {                               /* wider than the original: moved */
        MEM32(sp - 0xc) = RECOMP_RETADDR;       /* call 0x1009808c: pop eax; sub esp, 0xc */
        g_eax = RECOMP_RETADDR;
        const uint32_t f = sp - 0x14;
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7D0u));
        g_st[0] /= (double)hle_f32(X + 0x7ACu);
        hle_put_f32(f, (float)g_st[0]);         /* fst [esp]: s0 */
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7D0u));
        g_st[0] *= (double)hle_f32(X + 0x7B4u);
        g_st[0] = (double)hle_f32(X + 0x7CCu) - g_st[0];
        g_st[0] *= (double)hle_f32(X + 0x7B8u);
        hle_put_f32(f + 4, (float)fp_pop_impl(g_st, &g_fp_top));   /* s1 */
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(X + 0x7CCu));
        g_st[0] /= (double)hle_f32(X + 0x7A8u);
        {
            const double v = fp_pop_impl(g_st, &g_fp_top);   /* fdivrp st(1) */
            g_st[0] = v / g_st[0];
        }
        hle_put_f32(f + 8, (float)fp_pop_impl(g_st, &g_fp_top));   /* s2 */
        for (int k = 0; k < 2; k++) {
            const uint32_t o = out + 4u * (uint32_t)k, cxy = B + (k ? 0x128CCu : 0x128D0u);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(o));
            g_st[0] -= (double)hle_f32(cxy);
            g_st[0] *= (double)hle_f32(f + 8);
            fp_push_impl(g_st, &g_fp_top, (double)hle_f32(cxy));
            if (!k)
                g_st[0] -= (double)hle_f32(f + 4);
            g_st[0] /= (double)hle_f32(f);
            {
                const double v = fp_pop_impl(g_st, &g_fp_top);   /* faddp st(1) */
                g_st[0] += v;
            }
            hle_put_f32(o, (float)fp_pop_impl(g_st, &g_fp_top));
        }
    }
    MEM32(sp - 0xc) = RECOMP_RETADDR;           /* call 0x100985d0: its log off */
    g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = 0, g_flag_cf = 0;
    g_ebp = ebp0, g_ebx = ebx0;                 /* pop ebp; pop ebx; ret 0xc */
    g_esp = sp + 0x10;
    return 1;
}
