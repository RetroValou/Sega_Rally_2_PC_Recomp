/* exe/view.c — a view's setup before its draw (0x418f30): the viewport by mode, the camera,
 * the distance threshold the objects and the cars use (times draw_far for the objects since
 * 2026-11-23; the cars keep the game's: theirs is view_far). Spec: docs/game/hle/exe/view.md.
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* a method of the 3D device [0x50b114] (stdcall, the device pushed last at sp - 4); ecx its
 * vtable, eax the device */
static void vw_dev(uint32_t sp, uint32_t slot, uint32_t site)
{
    const uint32_t dev = MEM32(G_MGAMEGL_DEVICE), vt = MEM32(dev);
    g_eax = dev, g_ecx = vt;
    MEM32(sp - 4) = dev;
    call_va(sp - 4, MEM32(vt + slot), site);
}

/* the camera's method (this [esi+0x60]); its vtable in eax (edx: 0) */
static void vw_cam(uint32_t sp, uint32_t self, uint32_t slot, uint32_t site, int in_eax)
{
    const uint32_t cam = MEM32(self + 0x60), vt = MEM32(cam);
    g_ecx = cam;
    if (in_eax)
        g_eax = vt;
    else
        g_edx = vt;
    call_va(sp, MEM32(vt + slot), site);
}

/* exe:0x418f30 (ecx a view), thiscall, plain ret */
static int hle_418f30(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, S = E - 0x34;
    const uint32_t esi0 = g_esi, edi0 = g_edi;
    MEM32(E - 0x30) = esi0, MEM32(E - 0x34) = edi0;
    g_esi = self;
    MEM32(S + 8) = self;
    vw_dev(S, 0x84, 0x00418F43u);
    g_esp = S;
    const uint32_t rb = MEM32(G_RACE_BLOCK), mode = MEM32(rb + 0x38);
    g_ecx = rb, g_eax = mode;
    flags_cmp(mode, 5);
    int cam = 0;                                /* the camera's +0x24 */
    if (mode == 5 && (g_edx = MEM32(0x4E67E4u), g_edi = MEM32(g_edx + 0x28), hle_flags_test(g_edi), !g_edi)) {
        /* split screen: this screen's viewport from the table at 0x4b12f0 */
        g_ecx = MEM32(0x4D6920u);
        g_eax = MEM32(self + 0xE8);
        g_edx = (MEM32(g_eax + g_ecx * 4) << 4) + 0x4B12F0u;
        g_ecx = MEM32(0x50B110u);
        MEM32(S - 4) = 0, MEM32(S - 8) = g_edx;
        flags_add(g_edx - 0x4B12F0u, 0x4B12F0u);
        call_atn(S - 8, 0x0046BFD0u, sub_0046BFD0);
        cam = 1;
    } else if (mode == 4 && (MEM8(rb + 0x44) & 0x20)) {
        /* a replay's view: the rectangle at 0x4d3b00, aligned to 32 and clipped to the screen,
         * moved by the shake at 0x4d3afc */
        const uint32_t ebx0 = g_ebx, ebp0 = g_ebp;
        uint32_t x = MEM32(0x4D3B00u), r = MEM32(0x4D3B08u), b = MEM32(0x4D3B0Cu), y = MEM32(0x4D3B04u);
        MEM32(S + 0x1C) = r, MEM32(S + 0x20) = b;
        MEM32(S + 0x14) = x & 0xFFFFFFE0u;
        MEM32(S - 4) = ebx0, MEM32(S - 8) = ebp0;
        r = (r + 0x1F) & 0xFFFFFFE0u, b = (b + 0x1F) & 0xFFFFFFE0u;
        MEM32(S + 0x18) = y & 0xFFFFFFE0u;
        MEM32(S + 0x1C) = r, MEM32(S + 0x20) = b;
        g_ebp = MEM32(0x50AFDCu);
        uint32_t w = 0x280, h = 0x1E0;
        if (MEM32(g_ebp + 0x50) == 1)
            w = 0x320, h = 0x258;
        if ((int32_t)w < (int32_t)r)
            MEM32(S + 0x1C) = w;
        if ((int32_t)h < (int32_t)b)
            MEM32(S + 0x20) = h;
        g_edx = w, g_ebx = h, g_eax = r, g_ecx = b;
        flags_cmp(h, b);
        /* x and y less the shake's two products, each through __ftol */
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x4D3AFCu));
        g_st[0] *= (double)hle_f32(0x49AE48u);
        g_esi = x, g_edi = y;
        call_atn(S - 8, 0x00488630u, sub_00488630);
        fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x4D3AFCu));
        g_st[0] *= (double)hle_f32(0x49AE44u);
        g_esi -= g_eax;
        flags_cmp(g_esi + g_eax, g_eax);
        MEM32(S + 0xC) = g_esi;
        call_atn(S - 8, 0x00488630u, sub_00488630);
        g_edi -= g_eax;
        flags_cmp(g_edi + g_eax, g_eax);
        g_eax = S + 0xC;
        MEM32(S - 0xC) = S + 0xC;
        MEM32(S - 0x10) = S + 0x14;
        g_ecx = MEM32(0x50B110u);
        MEM32(S + 0x10) = g_edi;
        call_atn(S - 0x10, 0x0046BFD0u, sub_0046BFD0);
        g_esi = MEM32(S + 8);
        vw_cam(g_esp, g_esi, 0x24, 0x0041906Du, 0);
        g_ebp = MEM32(S - 8), g_ebx = MEM32(S - 4);
        g_esp = S;
    } else {
        hle_flags_test(MEM8(rb + 0x44) & 4);
        cam = (MEM8(rb + 0x44) & 4) || mode == 6;
        if (!(MEM8(rb + 0x44) & 4))
            flags_cmp(mode, 6);
    }
    if (cam)
        vw_cam(S, self, 0x24, 0x00419084u, 1);
    /* the threshold: the draw object's zoom (+0x564c) times the constant at 0x49ae40 */
    g_ecx = MEM32(0x50B110u);
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(g_ecx + 0x564C));
    g_edx = MEM32(0x50AFDCu);
    g_st[0] *= (double)hle_f32(0x49AE40u);
    hle_touch(g_edx + 0x88, 4);
    {
        const float game = (float)fp_pop_impl(g_st, &g_fp_top);
        float v = game;
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
        /* draw_far for the course's objects (owner, 2026-11-23: the crowd and the animals appear
         * late at 400 %): this threshold decides when they wake, sleep and draw (exe 0x457c50,
         * 0x457d54, 0x45a2b6, 0x45a47c, the batches 0x455dc2, 0x4562f9, 0x456784, 0x456bc5:
         * docs/game/hle/exe/view.md « draw_far »); stored times draw_far's factor, the cars keep
         * the game's (cardraw.c cd_view_threshold). Changes the game's state when not 100 % (the
         * objects woken farther), as the buckets of draw_far do. */
        vw_scaled = d3d_far_on();
        vw_game_threshold = game;
        if (vw_scaled)
            v = (float)((double)game * (double)d3d_far_factor());
#endif
        hle_put_f32(g_edx + 0x88, v);
    }
    vw_cam(S, self, 0xC, 0x004190AAu, 1);
    g_edx = MEM32(G_RACE_BLOCK);
    MEM32(S - 4) = g_edx, MEM32(S - 8) = S + 0x24;
    g_edx = S + 0x24;
    vw_dev(S - 8, 0xEC, 0x004190C1u);
    MEM32(S - 4) = S + 0x24;
    g_edx = S + 0x24;
    vw_dev(S - 4, 0x1C, 0x004190D4u);
    g_edi = MEM32(S), g_esi = MEM32(S + 4);
    flags_add(S + 8, 0x2C);
    g_esp = E + 4;
    return 1;
}
