/* MGameD3D/wide2d.c — the quad draw 0x10005120 with sr2-patcher's 2D scaling in front of it
 * (wide2d, its .sr2 section: origin « patcher », rules.md « Game HLE »).
 * Spec: docs/game/hle/MGameD3D/wide2d.md. Written from that spec; no instruction of the patcher
 * or of the game is copied, only addresses, offsets and the values the spec names.
 * Part of MGameD3D_hle.c, included there: one translation unit per module, never compiled alone. */

/* the patcher's object (its ebx) and what it keeps there (wide2d.md « The object ») */
#define W2D_OBJ      0x17040u
#define W2D_TRACE    0x142Du                    /* the trace flag, and lines left to report */
#define W2D_LEFT     0x1448u
#define W2D_BGPEND   0x1634u                    /* a .bg picture waiting to be stretched in */
#define W2D_HUD      0x1F38u                    /* the frame's race-HUD flag */
#define W2D_BAR      0x1F4Cu                    /* the scaling in force: the bar, the scale */
#define W2D_SC       0x1F50u
#define W2D_EDGES    0x1F54u                    /* the span bits of the draw in hand */
#define W2D_BX0      0x1F80u                    /* the quad's extent and width */
#define W2D_INBAR    0x1F9Cu
#define W2D_SIZES    0x2288u                    /* this frame's widths: 16 of 24 bytes, and their count */
#define W2D_NSIZES   0x2408u
#define W2D_COPY     0x2590u                    /* the scaled copy the draw takes */

/* x <, > against a float: the outcomes fcomp / sahf give a jae or a jbe (unordered as below) */
static inline int w2d_below(double a, double b)     /* CF: below or unordered */
{
    const int c = FPU_CMP(a, b);
    return c == -1 || c == 2;
}
static inline int w2d_above(double a, double b)     /* neither CF nor ZF */
{
    return FPU_CMP(a, b) == 1;
}

/* the quad's extent (wide2d.md « tally ») into the object, then its width into this frame's
 * table: the entry within a pixel of it counted, its extent widened; a new entry while the table
 * has room. The stack words its calls leave below the caller's frame are written by the shim. */
static void w2d_tally(uint32_t ob, uint32_t v)
{
    uint32_t x0 = MEM32(v), x1 = x0, y0 = MEM32(v + 4), y1 = y0;
    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t a = v + 32u * i, x = MEM32(a), y = MEM32(a + 4);
        float fx, fy, f;
        memcpy(&fx, &x, 4), memcpy(&fy, &y, 4);
        memcpy(&f, &x0, 4);
        if (w2d_below(fx, f)) x0 = x;
        memcpy(&f, &x1, 4);
        if (w2d_above(fx, f)) x1 = x;
        memcpy(&f, &y0, 4);
        if (w2d_below(fy, f)) y0 = y;
        memcpy(&f, &y1, 4);
        if (w2d_above(fy, f)) y1 = y;
    }
    hle_touch(ob + W2D_BX0, 20);
    MEM32(ob + W2D_BX0) = x0, MEM32(ob + W2D_BX0 + 4) = x1;
    MEM32(ob + W2D_BX0 + 8) = y0, MEM32(ob + W2D_BX0 + 12) = y1;
    const float bw = (float)((double)hle_f32(ob + W2D_BX0 + 4) - (double)hle_f32(ob + W2D_BX0));
    hle_put_f32(ob + W2D_BX0 + 16, bw);
    const uint32_t n = MEM32(ob + W2D_NSIZES);
    uint32_t e = ob + W2D_SIZES, k = 0;
    for (; k < n; k++, e += 24u) {
        const double d = fabs((double)bw - (double)hle_f32(e));
        if (w2d_below(d, 1.0))
            break;
    }
    if (k == n) {
        if (n >= 16u)
            return;                             /* full: not counted */
        hle_touch(e, 24);
        hle_touch(ob + W2D_NSIZES, 4);
        hle_put_f32(e, bw);
        MEM32(e + 4) = 0;
        MEM32(e + 8) = x0, MEM32(e + 12) = x1, MEM32(e + 16) = y0, MEM32(e + 20) = y1;
        MEM32(ob + W2D_NSIZES) = n + 1;
    } else {
        hle_touch(e + 4, 20);
    }
    MEM32(e + 4) += 1;
    if (w2d_below(hle_f32(ob + W2D_BX0), hle_f32(e + 8))) MEM32(e + 8) = x0;
    if (w2d_above(hle_f32(ob + W2D_BX0 + 4), hle_f32(e + 12))) MEM32(e + 12) = x1;
    if (w2d_below(hle_f32(ob + W2D_BX0 + 8), hle_f32(e + 16))) MEM32(e + 16) = y0;
    if (w2d_above(hle_f32(ob + W2D_BX0 + 12), hle_f32(e + 20))) MEM32(e + 20) = y1;
}

/* MGameD3D:0x10005120 (this, verts) ret 8: the quad draw (wide2d.md). Natively: the draws at
 * 640x480 or not in the 2D format (the original draw alone), and at any other size the quads
 * scaled centred (no vertex at an edge, the race HUD flag clear) or stretched across (vertices at
 * both edges). Declined (the lifted code): a .bg picture pending, the trace on, the bar's own
 * draw, a quad at one edge only (extend), a centred one in a HUD frame (anchor). */
static int hle_5120(void)
{
    const uint32_t B = BASE_MGameD3D, E = g_esp, ob = B + W2D_OBJ;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    if (MEM32(ob + W2D_INBAR) || MEM32(ob + W2D_BGPEND))
        return 0;
    if (MEM32(ob + W2D_TRACE) && MEM32(ob + W2D_LEFT))
        return 0;
    const uint32_t dev = MEM32(B + 0x12564u), va = MEM32(MEM32(dev) + 0x70);
    if (!va)
        return 0;
    const uint32_t fvf = MEM32(B + 0x1121Cu), W = MEM32(B + 0x123FCu), H = MEM32(B + 0x12400u);
    const int scale = fvf == 0x1c4u && !(W == 640u && H == 480u);
    uint32_t verts = MEM32(E + 8);
    const uint32_t esi0 = g_esi, edi0 = g_edi;
    if (scale) {
        int lo = 0, hi = 0;
        for (uint32_t i = 0; i < 4; i++) {
            const double x = hle_f(verts + 32u * i);
            lo |= w2d_below(x, 0.5);
            hi |= !w2d_below(x, 639.0);
        }
        if (lo != hi)
            return 0;                           /* at one edge: extend's */
        if (!lo && MEM32(ob + W2D_HUD))
            return 0;                           /* anchor's */
        w2d_tally(ob, verts);
        const uint32_t c = ob + W2D_COPY;
        hle_touch(c, 128);
        memmove((void *)ADDR(c), (const void *)ADDR(verts), 128);
        const double s = (double)(int32_t)H / 480.0;
        const double bar = ((double)(int32_t)W - s * 640.0) * 0.5;
        hle_touch(ob + W2D_BAR, 8);
        hle_put_f32(ob + W2D_BAR, (float)bar);
        hle_put_f32(ob + W2D_SC, (float)s);
        if (lo) {                               /* across the width: x * W / 640, y * scale */
            const double xs = (double)(int32_t)W / 640.0;
            for (uint32_t i = 0; i < 4; i++) {
                const uint32_t a = c + 32u * i;
                hle_put_f32(a, (float)(hle_f(a) * xs));
                hle_put_f32(a + 4, (float)(hle_f(a + 4) * s));
            }
        } else {                                /* centred: x * scale + the bar, y * scale */
            hle_touch(ob + W2D_EDGES, 4);
            MEM32(ob + W2D_EDGES) = 4;
            for (uint32_t i = 0; i < 4; i++) {
                const uint32_t a = c + 32u * i;
                hle_put_f32(a, (float)(hle_f(a) * s + bar));
                hle_put_f32(a + 4, (float)(hle_f(a + 4) * s));
            }
        }
        /* the stack words tally's calls leave: its edi, find's return and its ecx, bbox's ecx */
        MEM32(E - 0x20) = edi0, MEM32(E - 0x24) = RECOMP_RETADDR;
        MEM32(E - 0x28) = 4, MEM32(E - 0x2c) = 4;
        /* the x87 went three deep and came back */
        for (int k = 0; k < 3; k++)
            fp_push_impl(g_st, &g_fp_top, 0.0);
        for (int k = 0; k < 3; k++)
            (void)fp_pop_impl(g_st, &g_fp_top);
        verts = c;
        MEM32(E + 8) = c;                       /* the draw takes the copy */
    }
    /* the original draw at BASE+0x5126: [BASE+0x12764] += 6, the device's +0x70 (DrawPrimitive:
     * device, 5 the strip, the format, verts, 4, the flags [BASE+0x11220]), its result into
     * [BASE+0x11fc4], the draw counter [BASE+0x12d64] + 1, ret 8 */
    const uint32_t flags = MEM32(B + 0x11220u), acc0 = MEM32(B + 0x12764u), acc = acc0 + 6u;
    MEM32(E - 4) = flags, MEM32(E - 8) = 4, MEM32(E - 0xc) = verts;
    MEM32(E - 0x10) = fvf, MEM32(E - 0x14) = 5, MEM32(E - 0x18) = dev;
    MEM32(E - 0x1c) = RECOMP_RETADDR;
    hle_touch(B + 0x12764u, 4);
    MEM32(B + 0x12764u) = acc;
    g_esi = esi0, g_edi = edi0;
    g_eax = dev, g_ecx = MEM32(dev), g_edx = fvf, g_esp = E - 0x1c;
    g_flag_k = FK_ADD, g_flag_a = acc0, g_flag_b = 6, g_flag_cf = (uint32_t)(acc < acc0);
    if (MEM32(dev) == dx6_device_vtable() && !dx6_recording()) {
        d3d_draw(5u, fvf, verts, 4, 0, 0);
        g_eax = 0;
        g_esp += 4u + 6u * 4u;
    } else {
        recomp_func_t fn;
        RECOMP_RESOLVE(va, fn);
        if (!fn) {
            fprintf(stderr, "[hle] MGameD3D 0x10005120: the device's +0x70 not found\n");
            abort();
        }
        const uint32_t caller = g_cur_func;
        fn();
        g_cur_func = caller;
    }
    const uint32_t n = MEM32(B + 0x12D64u);
    hle_touch(B + 0x11FC4u, 4);
    hle_touch(B + 0x12D64u, 4);
    MEM32(B + 0x11FC4u) = g_eax;
    MEM32(B + 0x12D64u) = n + 1;
    g_ecx = n + 1;
    g_flag_k = FK_INC, g_flag_a = n, g_flag_b = 1;     /* inc ecx: CF as the call left it */
    g_esp = E + 0xc;                            /* ret 8 */
    return 1;
}
