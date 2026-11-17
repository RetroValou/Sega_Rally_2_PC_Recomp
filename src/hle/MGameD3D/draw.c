/* MGameD3D/draw.c — sr2-patcher's indexed-draw hook (0x10005170; MIT, its .sr2 section),
 * the world matrix's setter (0x10005dd0).
 * Part of MGameD3D_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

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
    if (MEM32(dev) == dx6_device_vtable() && !dx6_recording()) {
        /* src/dx6's own device: its DrawIndexedPrimitive (dx6 dev_DrawIndexedPrimitive:
         * d3d_draw of type 4, the format and arguments 2-5) without the import's lookup
         * and shim; DD_OK, its 8 arguments and the return popped (stdcall) */
        d3d_draw(4u, fvf, a2, a3, a4, a5);
        g_eax = 0;
        g_esp += 4u + 8u * 4u;
    } else {
        recomp_func_t fn;
        RECOMP_RESOLVE(va, fn);
        if (!fn) {
            fprintf(stderr, "[hle] MGameD3D 0x10005170: the device's +0x74 not found\n");
            abort();                            /* the lifted code's icall would fail here as well */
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
    g_esi = esi0;                               /* pop esi; ret 0x14 */
    g_esp = E + 0x18;
    return 1;
}

/* MGameD3D:0x10005dd0 (this, m) ret 8: the world matrix set. m null: the
 * identity's 64 bytes at [BASE+0x11260] instead. Then the Direct3D device
 * [BASE+0x12564]'s +0x64 (SetTransform: device, 1 WORLD, m), eax its
 * result. ecx the device, edx its vtable, the flags of `test` on the
 * argument m (the call leaves them). When the device is src/dx6's own (and
 * no ddraw record runs) its method is called straight away: dx6
 * dev_SetTransform with m not null is d3d_transform(1, m), DD_OK; else the
 * method through its import, as the lifted code. */
static int hle_5dd0(void)
{
    const uint32_t B = BASE_MGameD3D, E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t arg = MEM32(E + 8), m = arg ? arg : B + 0x11260u;
    const uint32_t dev = MEM32(B + 0x12564u), vt = MEM32(dev);
    const int own = vt == dx6_device_vtable() && !dx6_recording();
    recomp_func_t fn = NULL;
    if (!own) {
        RECOMP_RESOLVE(MEM32(vt + 0x64), fn);
        if (!fn)
            return 0;                           /* the lifted code's icall fails the same way */
    }
    MEM32(E - 4) = m, MEM32(E - 8) = 1, MEM32(E - 0xc) = dev, MEM32(E - 0x10) = RECOMP_RETADDR;
    g_eax = m, g_ecx = dev, g_edx = vt;
    g_flag_k = FK_TEST, g_flag_a = arg, g_flag_b = arg, g_flag_cf = 0;
    if (own) {
        float f[16];
        memcpy(f, (const void *)ADDR(m), sizeof f);
        d3d_transform(1u, f);
        g_eax = 0;
    } else {
        g_esp = E - 0x10;
        const uint32_t caller = g_cur_func;
        fn();
        g_cur_func = caller;
    }
    g_esp = E + 0xc;                            /* the method's stdcall pops, then ret 8 */
    return 1;
}

/* MGameD3D:0x10005030 (this, verts, n) ret 0xc, the strip draw, as sr2-patcher left it: a jump
 * into its .sr2 hook (the same one as 0x10005170's: an overlay to flush, debug text, 2D rescaled:
 * then declined here), which returns into the original code at BASE+0x503a with eax n and ecx
 * [BASE+0x12764]. There: [BASE+0x12764] = ecx + 3n - 6, the Direct3D device's +0x70
 * (DrawPrimitive: device, 5 the strip, the format [BASE+0x1121c], verts, n, the flags
 * [BASE+0x11220]), its result into [BASE+0x11fc4], the draw counter [BASE+0x12d64] + 1. esi
 * saved and restored. When the device is src/dx6's own, its DrawPrimitive (d3d_draw of type 5,
 * no indices) straight away, DD_OK, its 6 arguments popped. */
static int hle_5030(void)
{
    const uint32_t B = BASE_MGameD3D, E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t hb = B + 0x17040u;
    if (MEM32(hb + 0x1634) != 0)
        return 0;
    if (MEM32(hb + 0x1f9c) == 0) {
        if (MEM32(hb + 0x142d) != 0 && MEM32(hb + 0x1448) != 0)
            return 0;
        if (MEM32(B + 0x1121Cu) == 0x1c4u)
            return 0;
    }
    const uint32_t dev = MEM32(B + 0x12564u), va = MEM32(MEM32(dev) + 0x70);
    if (!va)
        return 0;
    const uint32_t verts = MEM32(E + 8), n = MEM32(E + 0xC);
    const uint32_t esi0 = g_esi, flags = MEM32(B + 0x11220u), fvf = MEM32(B + 0x1121Cu);
    const uint32_t acc = MEM32(B + 0x12764u) + 3u * n - 6u;
    /* BASE+0x503a's pushes: esi, the flags, n, verts, the format, 5, the device */
    MEM32(E - 4) = esi0, MEM32(E - 8) = flags, MEM32(E - 0xc) = n, MEM32(E - 0x10) = verts;
    MEM32(E - 0x14) = fvf, MEM32(E - 0x18) = 5, MEM32(E - 0x1c) = dev;
    hle_touch(B + 0x12764u, 4);
    MEM32(B + 0x12764u) = acc;
    MEM32(E - 0x20) = RECOMP_RETADDR;
    g_esi = flags, g_eax = fvf, g_ecx = dev, g_edx = MEM32(dev), g_esp = E - 0x20;
    g_flag_k = FK_ADD, g_flag_a = B, g_flag_b = 0x503A, g_flag_cf = (uint32_t)(B + 0x503Au < B);   /* the hook's add ebp, 0x503a */
    if (MEM32(dev) == dx6_device_vtable() && !dx6_recording()) {
        d3d_draw(5u, fvf, verts, n, 0, 0);
        g_eax = 0;
        g_esp += 4u + 6u * 4u;
    } else {
        recomp_func_t fn;
        RECOMP_RESOLVE(va, fn);
        if (!fn) {
            fprintf(stderr, "[hle] MGameD3D 0x10005030: the device's +0x70 not found\n");
            abort();
        }
        const uint32_t caller = g_cur_func;
        fn();
        g_cur_func = caller;
    }
    const uint32_t c = MEM32(B + 0x12D64u);
    hle_touch(B + 0x11FC4u, 4);
    hle_touch(B + 0x12D64u, 4);
    MEM32(B + 0x11FC4u) = g_eax;
    MEM32(B + 0x12D64u) = c + 1;
    g_ecx = c + 1;
    g_flag_k = FK_INC, g_flag_a = c, g_flag_b = 1;     /* inc ecx: CF as the call left it */
    g_esi = esi0;                               /* pop esi; ret 0xc */
    g_esp = E + 0x10;
    return 1;
}
