/* com/surface.c — IDirectDrawSurface4 and IDirectDrawClipper.
 * Part of dx6.c, included there in its place (one translation unit: dx6.c's
 * static state and ENTRY tables are shared); never compiled alone. */

/* ---- IDirectDrawSurface4 (the game also holds it as IDirectDrawSurface:
 * the methods it calls have the same slots and arguments) ---- */
static void surf_QueryInterface(void)                    /* (this, iid, &out) */
{
    static const uint32_t tex[] = { 0x93281502u, 0x2cdcd9e0u, 0 };            /* IDirect3DTexture2, Texture */
    static const uint32_t own[] = { 0x6c14db81u, 0x57805885u, 0xda044e00u, 0x0b2b8630u, 0 };    /* Surface 1-4 */
    uint32_t s = A32(0), iid = A32(1);
    if (iid && MEM32(iid) && iid_in(iid, tex)) {
        if (!MEM32(s + S_TEX)) {
            uint32_t t = new_obj(vt_tex, K_TEX);
            MEM32(t + T_SURF) = s;
            MEM32(s + S_TEX) = t;
        }
        qi_answer(s, iid, A32(2), MEM32(s + S_TEX), "Surface4");
        return;
    }
    qi_answer(s, iid, A32(2), iid_in(iid, own) ? s : 0, "Surface4");
}
static void surf_AddAttachedSurface(void)
{
    dxrec_line("#%d.AddAttachedSurface #%d -> %08x", ID(A32(0)), ID(A32(1)), DD_OK);
    MEM32(A32(0) + S_BACK) = A32(1);
    RET(DD_OK, 2);
}
DX_STUB(surf, AddOverlayDirtyRect, 2)

static void fill(uint32_t s, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t color)
{
    uint32_t bpp = MEM32(s + S_BPP), pitch = MEM32(s + S_PITCH);
    uint8_t *mem = (uint8_t *)hle_ptr(MEM32(s + S_MEM));
    if (!mem || x2 <= x1 || y2 <= y1)
        return;
    /* the first row pixel by pixel, the others copies of it (the same bytes) */
    uint8_t *first = mem + (uint32_t)y1 * pitch + (uint32_t)x1 * bpp;
    size_t row = (size_t)(x2 - x1) * bpp;
    for (int32_t x = x1; x < x2; x++)
        memcpy(first + (uint32_t)(x - x1) * bpp, &color, bpp);
    for (int32_t y = y1 + 1; y < y2; y++)
        memcpy(mem + (uint32_t)y * pitch + (uint32_t)x1 * bpp, first, row);
}

static void clamp_rect(uint32_t s, uint32_t r, int32_t *x1, int32_t *y1, int32_t *x2, int32_t *y2)
{
    int32_t w = (int32_t)MEM32(s + S_W), h = (int32_t)MEM32(s + S_H);
    if (r) {
        *x1 = (int32_t)MEM32(r), *y1 = (int32_t)MEM32(r + 4), *x2 = (int32_t)MEM32(r + 8), *y2 = (int32_t)MEM32(r + 12);
    } else
        *x1 = 0, *y1 = 0, *x2 = w, *y2 = h;
    *x1 = *x1 < 0 ? 0 : *x1 > w ? w : *x1;
    *x2 = *x2 < 0 ? 0 : *x2 > w ? w : *x2;
    *y1 = *y1 < 0 ? 0 : *y1 > h ? h : *y1;
    *y2 = *y2 < 0 ? 0 : *y2 > h ? h : *y2;
}

/* a stretched copy between surfaces of one format (the patcher's
 * widescreen title: 852x480 of the composed picture to the 1280x720 back
 * buffer). Linear filtering as Wine's ddraw asks of wined3d, per byte for
 * 32-bit pixels (each channel a byte); the nearest pixel otherwise. */
static void stretch(uint32_t d, int32_t x1, int32_t y1, int32_t w, int32_t h,
                    uint32_t s, int32_t sx1, int32_t sy1, int32_t sw, int32_t sh)
{
    uint32_t bpp = MEM32(d + S_BPP), dp = MEM32(d + S_PITCH), sp = MEM32(s + S_PITCH);
    uint8_t *dm = (uint8_t *)hle_ptr(MEM32(d + S_MEM));
    const uint8_t *sm = (const uint8_t *)hle_ptr(MEM32(s + S_MEM));
    if (!dm || !sm || w <= 0 || h <= 0 || sw <= 0 || sh <= 0)
        return;
    /* each column's source pixels and weight, once a call: the same integer
     * arithmetic, out of the pixel loop (a 64-bit division per pixel is a
     * library call on 32-bit ARM: the Vita's title) */
    static uint32_t *col;
    static int32_t ncol;
    if (w > ncol) {
        uint32_t *c = (uint32_t *)realloc(col, (size_t)w * 3 * sizeof *c);
        if (!c)
            return;
        col = c, ncol = w;
    }
    for (int32_t x = 0; x < w; x++) {
        int32_t fx = (int32_t)(((int64_t)(2 * x + 1) * sw * 256) / (2 * w)) - 128;
        if (fx < 0)
            fx = 0;
        int32_t xa = fx >> 8, xb = xa + 1 < sw ? xa + 1 : xa, wx = fx & 255;
        col[3 * x] = (uint32_t)(sx1 + xa) * bpp;
        col[3 * x + 1] = (uint32_t)(sx1 + xb) * bpp;
        col[3 * x + 2] = (uint32_t)wx;
    }
    for (int32_t y = 0; y < h; y++) {
        uint8_t *o = dm + (uint32_t)(y1 + y) * dp + (uint32_t)x1 * bpp;
        /* the source position of the pixel's centre, in 1/256ths */
        int32_t fy = (int32_t)(((int64_t)(2 * y + 1) * sh * 256) / (2 * h)) - 128;
        if (fy < 0)
            fy = 0;
        int32_t ya = fy >> 8, yb = ya + 1 < sh ? ya + 1 : ya, wy = fy & 255;
        const uint8_t *ra = sm + (uint32_t)(sy1 + ya) * sp, *rb = sm + (uint32_t)(sy1 + yb) * sp;
        const uint32_t *c = col;
        for (int32_t x = 0; x < w; x++, o += bpp, c += 3) {
            int32_t wx = (int32_t)c[2];
            if (bpp != 4) {
                memcpy(o, ra + (wx < 128 ? c[0] : c[1]), bpp);
                continue;
            }
            const uint8_t *p00 = ra + c[0], *p01 = ra + c[1], *p10 = rb + c[0], *p11 = rb + c[1];
            for (int k = 0; k < 4; k++) {
                int32_t top = p00[k] * (256 - wx) + p01[k] * wx, bot = p10[k] * (256 - wx) + p11[k] * wx;
                o[k] = (uint8_t)((top * (256 - wy) + bot * wy + 32768) >> 16);
            }
        }
    }
}

static void surf_Blt(void)                               /* (this, dst rect, src, src rect, flags, fx) */
{
    uint32_t d = A32(0), dr = A32(1), s = A32(2), sr = A32(3), flags = A32(4), fx = A32(5);
    if (dxrec_on())
        dxrec_line("#%d.Blt dst=%d,%d,%d,%d src=#%d %d,%d,%d,%d flags=%x fill=%x -> %08x", ID(d),
                   dr ? (int)MEM32(dr) : -1, dr ? (int)MEM32(dr + 4) : -1, dr ? (int)MEM32(dr + 8) : -1,
                   dr ? (int)MEM32(dr + 12) : -1, ID(s), sr ? (int)MEM32(sr) : -1, sr ? (int)MEM32(sr + 4) : -1,
                   sr ? (int)MEM32(sr + 8) : -1, sr ? (int)MEM32(sr + 12) : -1, flags,
                   fx && (flags & 0x400) ? MEM32(fx + 0x50) : 0, DD_OK);
    if (MEM32(d + S_CAPS) & DDSCAPS_PRIMARYSURFACE) {   /* windowed present: the back buffer to the window */
        d3d_present();
        RET(DD_OK, 6);
    }
    int32_t x1, y1, x2, y2;
    clamp_rect(d, dr, &x1, &y1, &x2, &y2);
    WORK_ADD(WK_BLT_PIXELS, x2 > x1 && y2 > y1 ? (uint32_t)(x2 - x1) * (uint32_t)(y2 - y1) : 0);
    if (flags & 0x400) {                                 /* DDBLT_COLORFILL */
        fill(d, x1, y1, x2, y2, fx ? MEM32(fx + 0x50) : 0);
        d3d_surface_written(d);
    } else if (s && MEM32(s + S_BPP) == MEM32(d + S_BPP) && s != d &&
               ((x2 - x1 != (int32_t)(sr ? MEM32(sr + 8) - MEM32(sr) : MEM32(s + S_W))) ||
                (y2 - y1 != (int32_t)(sr ? MEM32(sr + 12) - MEM32(sr + 4) : MEM32(s + S_H))))) {
        int32_t sx1, sy1, sx2, sy2;
        clamp_rect(s, sr, &sx1, &sy1, &sx2, &sy2);
        seen("Surface4::Blt with a stretch");
        stretch(d, x1, y1, x2 - x1, y2 - y1, s, sx1, sy1, sx2 - sx1, sy2 - sy1);
        d3d_surface_written(d);
    } else if (s && MEM32(s + S_BPP) == MEM32(d + S_BPP)) {   /* a copy, no stretch */
        int32_t sx1, sy1, sx2, sy2;
        clamp_rect(s, sr, &sx1, &sy1, &sx2, &sy2);
        uint32_t bpp = MEM32(d + S_BPP);
        int32_t w = x2 - x1 < sx2 - sx1 ? x2 - x1 : sx2 - sx1, h = y2 - y1 < sy2 - sy1 ? y2 - y1 : sy2 - sy1;
        if ((x2 - x1 != sx2 - sx1) || (y2 - y1 != sy2 - sy1))
            seen("Surface4::Blt with a stretch within one surface: copied unstretched");
        /* within one surface, rows go from the end when the source is above
         * (each row's memmove handles its own overlap) */
        int up = s == d && sy1 < y1;
        for (int32_t k = 0; k < h; k++) {
            int32_t y = up ? h - 1 - k : k;
            memmove((uint8_t *)hle_ptr(MEM32(d + S_MEM)) + (uint32_t)(y1 + y) * MEM32(d + S_PITCH) + (uint32_t)x1 * bpp,
                    (uint8_t *)hle_ptr(MEM32(s + S_MEM)) + (uint32_t)(sy1 + y) * MEM32(s + S_PITCH) + (uint32_t)sx1 * bpp,
                    (uint32_t)w * bpp);
        }
        d3d_surface_written(d);
    } else
        seen("Surface4::Blt between formats: not done");
    RET(DD_OK, 6);
}
DX_STUB(surf, BltBatch, 4)
static void surf_BltFast(void)                           /* (this, x, y, src, src rect, flags) */
{
    uint32_t sr = A32(4);
    seen("Surface4::BltFast: not done");
    dxrec_line("#%d.BltFast %u,%u src=#%d %d,%d,%d,%d flags=%x -> %08x", ID(A32(0)), A32(1), A32(2), ID(A32(3)),
               sr ? (int)MEM32(sr) : -1, sr ? (int)MEM32(sr + 4) : -1, sr ? (int)MEM32(sr + 8) : -1,
               sr ? (int)MEM32(sr + 12) : -1, A32(5), DD_OK);
    RET(DD_OK, 6);
}
DX_STUB(surf, DeleteAttachedSurface, 3)
DX_STUB(surf, EnumAttachedSurfaces, 3)
DX_STUB(surf, EnumOverlayZOrders, 4)
static void surf_Flip(void)
{
    dxrec_line("#%d.Flip #%d %x -> %08x", ID(A32(0)), ID(A32(1)), A32(2), DD_OK);
    d3d_present();
    RET(DD_OK, 3);
}
static void surf_GetAttachedSurface(void)                /* (this, caps, &out) */
{
    uint32_t s = A32(0), b = MEM32(s + S_BACK);
    seen("Surface4::GetAttachedSurface");
    dxrec_line("#%d.GetAttachedSurface %x -> %08x #%d", ID(s), A32(1) ? MEM32(A32(1)) : 0, b ? DD_OK : DDERR_NOTFOUND, ID(b));
    if (!b || !A32(2))
        RET(b ? DDERR_INVALIDPARAMS : DDERR_NOTFOUND, 3);
    MEM32(b + 4)++;
    MEM32(A32(2)) = b;
    RET(DD_OK, 3);
}
DX_STUB(surf, GetBltStatus, 2)
static void surf_GetCaps(void) { seen("Surface4::GetCaps"); memset(APTR(1), 0, 16); MEM32(A32(1)) = MEM32(A32(0) + S_CAPS); RET(DD_OK, 2); }
DX_STUB(surf, GetClipper, 2)
static void surf_GetColorKey(void)                       /* (this, flags, key) */
{
    uint32_t s = A32(0);
    if (!MEM32(s + S_CK))
        RET(0x887600BEu, 3);                            /* DDERR_NOCOLORKEY */
    MEM32(A32(2)) = MEM32(s + S_CK_LO);
    MEM32(A32(2) + 4) = MEM32(s + S_CK_HI);
    RET(DD_OK, 3);
}
DX_STUB(surf, GetDC, 2)
DX_STUB(surf, GetFlipStatus, 2)
DX_STUB(surf, GetOverlayPosition, 3)
DX_STUB(surf, GetPalette, 2)
static void surf_GetPixelFormat(void)
{
    seen("Surface4::GetPixelFormat");
    uint32_t mark = hle_scratch_mark(), d = hle_scratch(0x7c);
    surface_desc(A32(0), d);
    memcpy(APTR(1), hle_ptr(d + 0x48), 32);
    hle_scratch_release(mark);
    RET(DD_OK, 2);
}
static void surf_GetSurfaceDesc(void) { seen("Surface4::GetSurfaceDesc"); surface_desc(A32(0), A32(1)); RET(DD_OK, 2); }
DX_STUB(surf, Initialize, 3)
DX_STUB(surf, IsLost, 1)

/* a lock of the whole surface hashes its pixels at Unlock, as ddrec does */
static void surf_Lock(void)                              /* (this, rect, &desc, flags, event) */
{
    uint32_t s = A32(0), r = A32(1), d = A32(2);
    surface_desc(s, d);
    MEM32(d + 4) |= 0x800;                              /* DDSD_LPSURFACE */
    MEM32(d + 0x24) = MEM32(s + S_MEM) + (r ? MEM32(r + 4) * MEM32(s + S_PITCH) + MEM32(r) * MEM32(s + S_BPP) : 0);
    if (!r)
        for (int i = 0; i < 64; i++)
            if (!locked[i]) {
                locked[i] = s;
                break;
            }
    d3d_surface_locked(s);
    dxrec_line("#%d.Lock %s flags=%x -> %08x %ux%u bpp=%u", ID(s), r ? "rect" : "all", A32(3), DD_OK, MEM32(s + S_W),
               MEM32(s + S_H), MEM32(s + S_BPP) * 8);
    RET(DD_OK, 5);
}
DX_STUB(surf, ReleaseDC, 2)
DX_STUB(surf, Restore, 1)
static void surf_SetClipper(void)
{
    dxrec_line("#%d.SetClipper #%d -> %08x", ID(A32(0)), ID(A32(1)), DD_OK);
    RET(DD_OK, 2);
}
static void surf_SetColorKey(void)                       /* (this, flags, key) */
{
    uint32_t s = A32(0), f = A32(1), k = A32(2);
    dxrec_line("#%d.SetColorKey %x %x,%x -> %08x", ID(s), f, k ? MEM32(k) : 0, k ? MEM32(k + 4) : 0, DD_OK);
    if (f & 8) {                                        /* DDCKEY_SRCBLT */
        MEM32(s + S_CK) = k != 0;
        MEM32(s + S_CK_LO) = k ? MEM32(k) : 0;
        MEM32(s + S_CK_HI) = k ? MEM32(k + 4) : 0;
        d3d_surface_written(s);
    } else
        seen("Surface4::SetColorKey other than source blit: ignored");
    RET(DD_OK, 3);
}
DX_STUB(surf, SetOverlayPosition, 3)
DX_STUB(surf, SetPalette, 2)
static void surf_Unlock(void)
{
    uint32_t s = A32(0);
    int whole = 0;
    for (int i = 0; i < 64; i++)
        if (locked[i] == s) {
            locked[i] = 0;
            whole = 1;
            break;
        }
    if (whole && dxrec_on()) {
        uint64_t h = 0;
        uint32_t row = MEM32(s + S_W) * MEM32(s + S_BPP);
        for (uint32_t y = 0; y < MEM32(s + S_H); y++)
            h = dxrec_fnv((uint8_t *)hle_ptr(MEM32(s + S_MEM)) + y * MEM32(s + S_PITCH), row, h);
        dxrec_line("#%d.Unlock pixels=%016llx -> %08x", ID(s), (unsigned long long)h, DD_OK);
    } else
        dxrec_line("#%d.Unlock -> %08x", ID(s), DD_OK);
    d3d_surface_written(s);
    RET(DD_OK, 2);
}
DX_STUB(surf, UpdateOverlay, 6)
DX_STUB(surf, UpdateOverlayDisplay, 2)
DX_STUB(surf, UpdateOverlayZOrder, 3)
DX_STUB(surf, GetDDInterface, 2)
DX_STUB(surf, PageLock, 2)
DX_STUB(surf, PageUnlock, 2)
DX_STUB(surf, SetSurfaceDesc, 3)
DX_STUB(surf, SetPrivateData, 5)
DX_STUB(surf, GetPrivateData, 4)
DX_STUB(surf, FreePrivateData, 2)
DX_STUB(surf, GetUniquenessValue, 2)
DX_STUB(surf, ChangeUniquenessValue, 1)

static const win32hle_shim surf_methods[] = {
    ENTRY(surf, QueryInterface), { "Surface4::AddRef", com_AddRef }, { "Surface4::Release", com_Release },
    ENTRY(surf, AddAttachedSurface), ENTRY(surf, AddOverlayDirtyRect), ENTRY(surf, Blt), ENTRY(surf, BltBatch),
    ENTRY(surf, BltFast), ENTRY(surf, DeleteAttachedSurface), ENTRY(surf, EnumAttachedSurfaces),
    ENTRY(surf, EnumOverlayZOrders), ENTRY(surf, Flip), ENTRY(surf, GetAttachedSurface), ENTRY(surf, GetBltStatus),
    ENTRY(surf, GetCaps), ENTRY(surf, GetClipper), ENTRY(surf, GetColorKey), ENTRY(surf, GetDC),
    ENTRY(surf, GetFlipStatus), ENTRY(surf, GetOverlayPosition), ENTRY(surf, GetPalette), ENTRY(surf, GetPixelFormat),
    ENTRY(surf, GetSurfaceDesc), ENTRY(surf, Initialize), ENTRY(surf, IsLost), ENTRY(surf, Lock), ENTRY(surf, ReleaseDC),
    ENTRY(surf, Restore), ENTRY(surf, SetClipper), ENTRY(surf, SetColorKey), ENTRY(surf, SetOverlayPosition),
    ENTRY(surf, SetPalette), ENTRY(surf, Unlock), ENTRY(surf, UpdateOverlay), ENTRY(surf, UpdateOverlayDisplay),
    ENTRY(surf, UpdateOverlayZOrder), ENTRY(surf, GetDDInterface), ENTRY(surf, PageLock), ENTRY(surf, PageUnlock),
    ENTRY(surf, SetSurfaceDesc), ENTRY(surf, SetPrivateData), ENTRY(surf, GetPrivateData), ENTRY(surf, FreePrivateData),
    ENTRY(surf, GetUniquenessValue), ENTRY(surf, ChangeUniquenessValue), { NULL, NULL },
};

static uint32_t new_surface(uint32_t w, uint32_t h, uint32_t bpp, uint32_t caps, const uint32_t masks[4])
{
    uint32_t s = new_obj(vt_surf, K_SURF);
    MEM32(s + S_W) = w;
    MEM32(s + S_H) = h;
    MEM32(s + S_BPP) = bpp;
    MEM32(s + S_PITCH) = w * bpp;
    MEM32(s + S_CAPS) = caps;
    for (int i = 0; i < 4; i++)
        MEM32(s + S_RMASK + 4u * (uint32_t)i) = masks[i];
    MEM32(s + S_MEM) = hle_va(hle_alloc(w * h * bpp + 16));
    return s;
}

/* ---- IDirectDrawClipper ---- */
QI(clip, "Clipper", 0x6c14db85u)
DX_STUB(clip, GetClipList, 4)
DX_STUB(clip, GetHWnd, 2)
DX_STUB(clip, Initialize, 3)
DX_STUB(clip, IsClipListChanged, 2)
DX_STUB(clip, SetClipList, 3)
DX_STUB(clip, SetHWnd, 3)
static const win32hle_shim clip_methods[] = {
    ENTRY(clip, QueryInterface), { "Clipper::AddRef", com_AddRef }, { "Clipper::Release", com_Release },
    ENTRY(clip, GetClipList), ENTRY(clip, GetHWnd), ENTRY(clip, Initialize), ENTRY(clip, IsClipListChanged),
    ENTRY(clip, SetClipList), ENTRY(clip, SetHWnd), { NULL, NULL },
};

