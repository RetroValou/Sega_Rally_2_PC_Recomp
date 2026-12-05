/* com/ddraw.c — IDirectDraw4 (also what DirectDrawCreate's IDirectDraw answers).
 * Part of dx6.c, included there in its place (one translation unit: dx6.c's
 * static state and ENTRY tables are shared); never compiled alone. */

/* ---- IDirectDraw4 (also what DirectDrawCreate's IDirectDraw answers:
 * the game asks it for IDirectDraw4 and IDirect3D3 at once) ---- */
static void dd_QueryInterface(void)                      /* (this, iid, &out) */
{
    uint32_t iid = A32(1);
    dxrec_line("#%d.QueryInterface {%08x} -> %08x", ID(A32(0)), iid ? MEM32(iid) : 0, DD_OK);
    if (guid_is(iid, 0xbb223240u)) {                     /* IID_IDirect3D3 */
        seen("DirectDraw4::QueryInterface(IDirect3D3)");
        MEM32(A32(2)) = new_obj(vt_d3d, K_D3D);
        RET(DD_OK, 3);
    }
    fprintf(stderr, "[dx6] DirectDraw::QueryInterface {%08x} -> IDirectDraw4\n", iid ? (unsigned)MEM32(iid) : 0u);
    MEM32(A32(0) + 4)++;
    MEM32(A32(2)) = A32(0);
    RET(DD_OK, 3);
}
DX_STUB(dd, Compact, 1)
static void dd_CreateClipper(void)
{
    MEM32(A32(2)) = new_obj(vt_clip, K_CLIP);
    dxrec_line("#%d.CreateClipper %x -> %08x #%d", ID(A32(0)), A32(1), DD_OK, ID(MEM32(A32(2))));
    RET(DD_OK, 4);
}
DX_STUB(dd, CreatePalette, 5)
static void dd_CreateSurface(void)                       /* (this, desc2, &surface, outer) */
{
    static const uint32_t XRGB[4] = { 0xff0000, 0xff00, 0xff, 0 };
    uint32_t d = A32(1), flags = MEM32(d + 4), caps = MEM32(d + 0x68);
    uint32_t w = flags & 4 ? MEM32(d + 12) : SCREEN_W, h = flags & 2 ? MEM32(d + 8) : SCREEN_H;
    uint32_t bpp = SCREEN_BPP, masks[4];
    memcpy(masks, XRGB, sizeof masks);
    if (flags & 0x1000) {                                /* DDSD_PIXELFORMAT */
        bpp = MEM32(d + 0x48 + 12) / 8;
        for (int i = 0; i < 4; i++)
            masks[i] = MEM32(d + 0x48 + 16 + 4u * (uint32_t)i);
        if (!(MEM32(d + 0x48 + 4) & 1))                 /* no DDPF_ALPHAPIXELS */
            masks[3] = 0;
        if (bpp != 2 && bpp != 4) {
            fprintf(stderr, "[dx6] CreateSurface: %u bits per pixel, made 32\n", bpp * 8);
            bpp = 4;
        }
    }
    uint32_t s = new_surface(w, h, bpp, caps, masks);
    if (flags & 0x10000) {                               /* DDSD_CKSRCBLT */
        MEM32(s + S_CK) = 1;
        MEM32(s + S_CK_LO) = MEM32(d + 0x40);
        MEM32(s + S_CK_HI) = MEM32(d + 0x44);
    }
    if ((flags & 0x20) && MEM32(d + 20)) {               /* DDSD_BACKBUFFERCOUNT: a flipping chain */
        uint32_t b = new_surface(w, h, bpp, 0x4 | (caps & 0x2000), masks);   /* DDSCAPS_BACKBUFFER | 3DDEVICE */
        MEM32(s + S_BACK) = b;
    }
    MEM32(A32(2)) = s;
    if (dxrec_on())
        dxrec_line("#%d.CreateSurface size=%u flags=%x caps=%x,%x %ux%u bpp=%u pf=%x,%x,%x,%x,%x,%x back=%u -> %08x #%d",
                   ID(A32(0)), MEM32(d), flags, caps, MEM32(d) >= 0x7c ? MEM32(d + 0x6c) : 0, MEM32(d + 12), MEM32(d + 8),
                   MEM32(d + 0x48 + 12), MEM32(d + 0x48 + 4), MEM32(d + 0x48 + 8), MEM32(d + 0x48 + 16),
                   MEM32(d + 0x48 + 20), MEM32(d + 0x48 + 24), MEM32(d + 0x48 + 28), MEM32(d + 20), DD_OK, ID(s));
    RET(DD_OK, 4);
}
DX_STUB(dd, DuplicateSurface, 3)
static void dd_EnumDisplayModes(void)                    /* (this, flags, desc2, ctx, cb(desc2*, ctx)) */
{
    static const uint32_t m[][3] = { { 640, 480, 2 }, { 800, 600, 2 }, { 640, 480, 4 }, { 800, 600, 4 } };
    static const uint32_t M565[4] = { 0xf800, 0x7e0, 0x1f, 0 }, XRGB[4] = { 0xff0000, 0xff00, 0xff, 0 };
    seen("DirectDraw4::EnumDisplayModes");
    for (int i = 0; i < 4; i++) {
        uint32_t mark = hle_scratch_mark(), s = hle_scratch(OBJ_SIZE), d = hle_scratch(0x7c);
        MEM32(s + S_W) = m[i][0];
        MEM32(s + S_H) = m[i][1];
        MEM32(s + S_BPP) = m[i][2];
        MEM32(s + S_PITCH) = m[i][0] * m[i][2];
        for (int k = 0; k < 4; k++)
            MEM32(s + S_RMASK + 4u * (uint32_t)k) = m[i][2] == 2 ? M565[k] : XRGB[k];
        surface_desc(s, d);
        uint32_t a[2] = { d, A32(3) };
        uint32_t go = hle_call_guest(A32(4), 2, a);
        hle_scratch_release(mark);
        if (!go)
            break;
    }
    RET(DD_OK, 5);
}
DX_STUB(dd, EnumSurfaces, 5)
DX_STUB(dd, FlipToGDISurface, 1)
static void dd_GetCaps(void)                             /* (this, driver caps, HEL caps): DDCAPS, sized by the caller */
{
    seen("DirectDraw4::GetCaps");
    for (int k = 1; k <= 2; k++)
        if (A32(k)) {
            uint32_t c = A32(k), n = MEM32(c);
            memset((uint8_t *)hle_ptr(c) + 4, 0, n > 4 && n < 0x400 ? n - 4 : 0);
            MEM32(c + 4) = 0x00000001u | 0x00000040u | 0x00002000u;   /* 3D, BLT, ZBLTS */
            MEM32(c + 0x3c) = 32u << 20;                /* dwVidMemTotal */
            MEM32(c + 0x40) = 32u << 20;                /* dwVidMemFree */
        }
    RET(DD_OK, 3);
}
static void dd_GetDisplayMode(void)
{
    static const uint32_t XRGB[4] = { 0xff0000, 0xff00, 0xff, 0 };
    seen("DirectDraw4::GetDisplayMode");
    uint32_t mark = hle_scratch_mark(), s = hle_scratch(OBJ_SIZE);
    MEM32(s + S_W) = SCREEN_W;
    MEM32(s + S_H) = SCREEN_H;
    MEM32(s + S_BPP) = SCREEN_BPP;
    MEM32(s + S_PITCH) = SCREEN_W * SCREEN_BPP;
    for (int k = 0; k < 4; k++)
        MEM32(s + S_RMASK + 4u * (uint32_t)k) = XRGB[k];
    surface_desc(s, A32(1));
    hle_scratch_release(mark);
    RET(DD_OK, 2);
}
DX_STUB(dd, GetFourCCCodes, 3)
DX_STUB(dd, GetGDISurface, 2)
DX_STUB(dd, GetMonitorFrequency, 2)
DX_STUB(dd, GetScanLine, 2)
DX_STUB(dd, GetVerticalBlankStatus, 2)
DX_STUB(dd, Initialize, 2)
DX_STUB(dd, RestoreDisplayMode, 1)
static void dd_SetCooperativeLevel(void)
{
    dxrec_line("#%d.SetCooperativeLevel %x -> %08x", ID(A32(0)), A32(2), DD_OK);
    RET(DD_OK, 3);
}
static void dd_SetDisplayMode(void)
{
    dxrec_line("#%d.SetDisplayMode %ux%ux%u -> %08x", ID(A32(0)), A32(1), A32(2), A32(3), DD_OK);
    RET(DD_OK, 6);
}
DX_STUB(dd, WaitForVerticalBlank, 3)
static void dd_GetAvailableVidMem(void)                  /* (this, caps, &total, &free) */
{
    seen("DirectDraw4::GetAvailableVidMem");
    if (A32(2))
        MEM32(A32(2)) = 32u << 20;
    if (A32(3))
        MEM32(A32(3)) = 32u << 20;
    RET(DD_OK, 4);
}
DX_STUB(dd, GetSurfaceFromDC, 3)
DX_STUB(dd, RestoreAllSurfaces, 1)
DX_STUB(dd, TestCooperativeLevel, 1)
DX_STUB(dd, GetDeviceIdentifier, 3)
static const win32hle_shim dd_methods[] = {
    ENTRY(dd, QueryInterface), { "DirectDraw4::AddRef", com_AddRef }, { "DirectDraw4::Release", com_Release },
    ENTRY(dd, Compact), ENTRY(dd, CreateClipper), ENTRY(dd, CreatePalette), ENTRY(dd, CreateSurface),
    ENTRY(dd, DuplicateSurface), ENTRY(dd, EnumDisplayModes), ENTRY(dd, EnumSurfaces), ENTRY(dd, FlipToGDISurface),
    ENTRY(dd, GetCaps), ENTRY(dd, GetDisplayMode), ENTRY(dd, GetFourCCCodes), ENTRY(dd, GetGDISurface),
    ENTRY(dd, GetMonitorFrequency), ENTRY(dd, GetScanLine), ENTRY(dd, GetVerticalBlankStatus), ENTRY(dd, Initialize),
    ENTRY(dd, RestoreDisplayMode), ENTRY(dd, SetCooperativeLevel), ENTRY(dd, SetDisplayMode),
    ENTRY(dd, WaitForVerticalBlank), ENTRY(dd, GetAvailableVidMem), ENTRY(dd, GetSurfaceFromDC),
    ENTRY(dd, RestoreAllSurfaces), ENTRY(dd, TestCooperativeLevel), ENTRY(dd, GetDeviceIdentifier), { NULL, NULL },
};

