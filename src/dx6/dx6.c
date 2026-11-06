/* dx6.c — DirectDraw 4 / Direct3D 3 (DirectX 6) as the game calls them:
 * the COM objects. MGameD3D, the only module importing DDRAW, calls
 * DirectDrawCreate and DirectDrawEnumerateA; everything else is COM objects
 * reached from them (the 90 methods measured under Wine:
 * docs/game/musashi.md § DirectX).
 *
 * Objects live in guest memory (win32hle's hle_com_new, layout in dx6.h);
 * their vtables hold the methods in the SDK's order with their exact
 * argument counts (stdcall: the callee pops them, a wrong count shifts the
 * guest's stack). Surfaces own a guest buffer, so Lock hands the game real
 * memory. What is drawn is decided in d3d.c; the calls are recorded in
 * ddrec's format by dxrec.c when a run asks (run.py --ddrec). Each method
 * that only answers logs its first call.
 *
 * The display is what the oracle's is (rules.md #17): a 640x480 desktop of
 * 24 bits under Xvfb, a 32-bit XRGB surface for DirectDraw, windowed (the
 * patcher's `windowed`); the game's windowed path then works in 32 bits
 * (`anydepth`, `bgrow`). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "hal.h"
#include "dx6.h"
#include "work.h"

#define DD_OK 0u
#define E_NOINTERFACE 0x80004002u
#define DDERR_INVALIDPARAMS 0x80070057u
#define DDERR_NOTFOUND 0x887600FFu
#define DDERR_UNSUPPORTED 0x80004001u
#define D3DENUMRET_OK 1u

static void seen(const char *what)
{
    static const char *logged[512];
    for (int i = 0; i < 512; i++) {
        if (logged[i] == what)
            return;
        if (!logged[i]) {
            logged[i] = what;
            fprintf(stderr, "[dx6] %s\n", what);
            return;
        }
    }
}

/* a method that only logs and succeeds: n = arguments with `this` */
#define DX_STUB(I, M, n) static void I##_##M(void) { seen(#I "::" #M); RET(DD_OK, n); }
#define ENTRY(I, M) { #I "::" #M, I##_##M }

static uint32_t vt_dd4, vt_surf, vt_clip, vt_d3d, vt_dev, vt_vp, vt_light, vt_mat, vt_tex;
static uint32_t next_handle = 1, next_id = 1;

static const char *const KIND_NAME[] = { "?", "DD4", "Surf4", "Clip", "D3D3", "Dev3", "VP3", "Light", "Mat3", "Tex2" };

static uint32_t new_obj(uint32_t vt, uint32_t kind)
{
    uint32_t o = hle_com_new(vt, OBJ_SIZE);
    memset((uint8_t *)hle_ptr(o) + 8, 0, OBJ_SIZE - 8);
    MEM32(o + O_KIND) = kind;
    MEM32(o + O_ID) = next_id++;
    dxrec_line("new #%u %s", MEM32(o + O_ID), KIND_NAME[kind]);
    return o;
}

static int ID(uint32_t o)
{
    return o ? (int)MEM32(o + O_ID) : 0;
}

static int guid_is(uint32_t g, uint32_t first)
{
    return g && MEM32(g) == first;
}

/* the count an interface uses: a surface's IDirect3DTexture2 shares its
 * surface's, as in ddraw (Wine's and Microsoft's): the game reads Release's
 * result (MGameD3D frees its texture slots on it; with a count of its own
 * every texture slot after the first menu's moved by one, 2026-10-31) */
static uint32_t counted(uint32_t o)
{
    return MEM32(o + O_KIND) == K_TEX && MEM32(o + T_SURF) ? MEM32(o + T_SURF) : o;
}

/* QueryInterface: the interfaces of one object answer as itself (the first
 * dwords of their IIDs, ddraw.h / d3d.h); anything else is E_NOINTERFACE
 * with a null out, as ddraw does, and is logged once per IID */
static int iid_in(uint32_t iid, const uint32_t *firsts)
{
    if (!iid || MEM32(iid) == 0)                        /* IID_IUnknown */
        return 1;
    for (; *firsts; firsts++)
        if (MEM32(iid) == *firsts)
            return 1;
    return 0;
}

static void qi_answer(uint32_t self, uint32_t iid, uint32_t out, uint32_t obj, const char *kind)
{
    dxrec_line("#%d.QueryInterface {%08x} -> %08x", ID(self), iid ? MEM32(iid) : 0, obj ? DD_OK : E_NOINTERFACE);
    if (!obj) {
        static uint32_t told[32];
        for (int i = 0; i < 32; i++) {
            if (told[i] == (iid ? MEM32(iid) : 0))
                break;
            if (!told[i]) {
                told[i] = iid ? MEM32(iid) : 0;
                fprintf(stderr, "[dx6] %s::QueryInterface {%08x}: E_NOINTERFACE\n", kind, told[i]);
                break;
            }
        }
    } else
        MEM32(counted(obj) + 4)++;
    if (out)
        MEM32(out) = obj;
    RET(obj ? DD_OK : E_NOINTERFACE, 3);
}

#define QI(I, NAME, ...) static void I##_QueryInterface(void) \
    { static const uint32_t own[] = { __VA_ARGS__, 0 }; \
      qi_answer(A32(0), A32(1), A32(2), iid_in(A32(1), own) ? A32(0) : 0, NAME); }

static uint32_t locked[64];                 /* surfaces locked whole (surf_Lock, surf_Unlock) */

/* ---- IUnknown, shared ---- */
static void com_AddRef(void) { RET(++MEM32(counted(A32(0)) + 4), 1); }
/* the last Release of a surface frees it, its pixels and its texture
 * interface, as ddraw does (each screen makes its textures again) */
static void com_Release(void)
{
    uint32_t o = A32(0), c = counted(o), n = MEM32(c + 4) ? --MEM32(c + 4) : 0;
    dxrec_line("#%d.Release -> %u", ID(o), n);
    if (!n && MEM32(c + O_KIND) == K_SURF) {
        d3d_surface_gone(c);
        for (int i = 0; i < 64; i++)
            if (locked[i] == c)
                locked[i] = 0;
        hle_free(hle_ptr(MEM32(c + S_MEM)));
        if (MEM32(c + S_TEX)) {
            MEM32(MEM32(c + S_TEX) + O_KIND) = 0;
            hle_com_free(MEM32(c + S_TEX));
        }
        MEM32(c + O_KIND) = 0;
        hle_com_free(c);
    }
    RET(n, 1);
}

/* ---- pixel formats (DDPIXELFORMAT, 32 bytes) ---- */
static void pixfmt(uint32_t pf, uint32_t bits, uint32_t r, uint32_t g, uint32_t b, uint32_t a)
{
    memset(hle_ptr(pf), 0, 32);
    MEM32(pf) = 32;
    MEM32(pf + 4) = 0x40 | (a ? 1 : 0);                 /* DDPF_RGB | DDPF_ALPHAPIXELS */
    MEM32(pf + 12) = bits;
    MEM32(pf + 16) = r;
    MEM32(pf + 20) = g;
    MEM32(pf + 24) = b;
    MEM32(pf + 28) = a;
}

/* the display: 640x480 XRGB 8888, the oracle's desktop */
#define SCREEN_W 640u
#define SCREEN_H 480u
#define SCREEN_BPP 4u

static void surface_desc(uint32_t s, uint32_t d)          /* DDSURFACEDESC2, 0x7c bytes */
{
    memset(hle_ptr(d), 0, 0x7c);
    MEM32(d) = 0x7c;
    MEM32(d + 4) = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000;      /* CAPS HEIGHT WIDTH PITCH PIXELFORMAT */
    MEM32(d + 8) = MEM32(s + S_H);
    MEM32(d + 12) = MEM32(s + S_W);
    MEM32(d + 16) = MEM32(s + S_PITCH);
    pixfmt(d + 0x48, MEM32(s + S_BPP) * 8, MEM32(s + S_RMASK), MEM32(s + S_RMASK + 4), MEM32(s + S_RMASK + 8),
           MEM32(s + S_RMASK + 12));
    if (MEM32(s + S_CK)) {
        MEM32(d + 4) |= 0x10000;                        /* DDSD_CKSRCBLT */
        MEM32(d + 0x40) = MEM32(s + S_CK_LO);
        MEM32(d + 0x44) = MEM32(s + S_CK_HI);
    }
    MEM32(d + 0x68) = MEM32(s + S_CAPS);
}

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
     * library call on 32-bit ARM: the Vita's title, 2026-11-03) */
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

/* ---- IDirect3DTexture2, IDirect3DLight, IDirect3DMaterial3 ---- */
static void tex_QueryInterface(void)                    /* itself, or its surface's interfaces */
{
    static const uint32_t own[] = { 0x93281502u, 0x2cdcd9e0u, 0 };            /* Texture2, Texture */
    static const uint32_t surf[] = { 0x6c14db81u, 0x57805885u, 0xda044e00u, 0x0b2b8630u, 0 };   /* Surface 1-4 */
    uint32_t t = A32(0), iid = A32(1);
    if (iid && MEM32(iid) && iid_in(iid, surf))
        qi_answer(t, iid, A32(2), MEM32(t + T_SURF), "Texture2");
    else
        qi_answer(t, iid, A32(2), iid_in(iid, own) ? t : 0, "Texture2");
}
static void tex_GetHandle(void)                          /* (this, device, &handle) */
{
    uint32_t t = A32(0), s = MEM32(t + T_SURF);
    seen("Texture2::GetHandle");
    if (!MEM32(s + S_HANDLE)) {
        MEM32(s + S_HANDLE) = next_handle++;
        d3d_texture_handle(MEM32(s + S_HANDLE), s);
    }
    MEM32(A32(2)) = MEM32(s + S_HANDLE);
    RET(DD_OK, 3);
}
DX_STUB(tex, PaletteChanged, 3)
static void tex_Load(void)                               /* (this, source texture): copy its pixels */
{
    uint32_t d = MEM32(A32(0) + T_SURF), s = A32(1) ? MEM32(A32(1) + T_SURF) : 0;
    dxrec_line("#%d.Load #%d -> %08x", ID(A32(0)), ID(A32(1)), DD_OK);
    if (s && MEM32(s + S_W) == MEM32(d + S_W) && MEM32(s + S_H) == MEM32(d + S_H) && MEM32(s + S_BPP) == MEM32(d + S_BPP)) {
        memcpy(hle_ptr(MEM32(d + S_MEM)), hle_ptr(MEM32(s + S_MEM)), MEM32(s + S_H) * MEM32(s + S_PITCH));
        MEM32(d + S_CK) = MEM32(s + S_CK);
        MEM32(d + S_CK_LO) = MEM32(s + S_CK_LO);
        MEM32(d + S_CK_HI) = MEM32(s + S_CK_HI);
        d3d_surface_written(d);
    } else
        seen("Texture2::Load between different surfaces: not done");
    RET(DD_OK, 2);
}
static const win32hle_shim tex_methods[] = {
    ENTRY(tex, QueryInterface), { "Texture2::AddRef", com_AddRef }, { "Texture2::Release", com_Release },
    ENTRY(tex, GetHandle), ENTRY(tex, PaletteChanged), ENTRY(tex, Load), { NULL, NULL },
};

static void dwords(char *buf, size_t len, uint32_t p, uint32_t n)
{
    size_t at = 0;
    buf[0] = 0;
    for (uint32_t i = 0; i < n && at + 10 < len; i++)
        at += (size_t)snprintf(buf + at, len - at, "%s%08x", i ? "," : "", MEM32(p + 4 * i));
}

QI(light, "Light", 0x4417c142u)
DX_STUB(light, Initialize, 2)
static void light_SetLight(void)                         /* (this, D3DLIGHT2*): kept for d3d.c's lighting */
{
    uint32_t l = A32(1);
    if (dxrec_on()) {
        char buf[400];
        dwords(buf, sizeof buf, l, l ? MEM32(l) / 4 : 0);
        dxrec_line("#%d.SetLight %s -> %08x", ID(A32(0)), buf, DD_OK);
    }
    if (l && MEM32(l) >= 0x50)
        d3d_light(A32(0), (const uint32_t *)hle_ptr(l));
    RET(DD_OK, 2);
}
DX_STUB(light, GetLight, 2)
static const win32hle_shim light_methods[] = {
    ENTRY(light, QueryInterface), { "Light::AddRef", com_AddRef }, { "Light::Release", com_Release },
    ENTRY(light, Initialize), ENTRY(light, SetLight), ENTRY(light, GetLight), { NULL, NULL },
};
QI(mat, "Material3", 0xca9c46f4u, 0x93281503u, 0x4417c144u)
static void mat_SetMaterial(void)                        /* (this, D3DMATERIAL*): kept for d3d.c's lighting */
{
    uint32_t m = A32(1);
    if (dxrec_on()) {
        char buf[400];
        dwords(buf, sizeof buf, m, m ? MEM32(m) / 4 : 0);
        dxrec_line("#%d.SetMaterial %s -> %08x", ID(A32(0)), buf, DD_OK);
    }
    if (m && MEM32(m) >= 0x50)
        d3d_material(A32(0), (const uint32_t *)hle_ptr(m));
    RET(DD_OK, 2);
}
DX_STUB(mat, GetMaterial, 2)
static void mat_GetHandle(void)
{
    seen("Material3::GetHandle");
    if (!MEM32(A32(0) + M_HANDLE)) {
        MEM32(A32(0) + M_HANDLE) = next_handle++;
        d3d_material_handle(MEM32(A32(0) + M_HANDLE), A32(0));
    }
    if (A32(2))
        MEM32(A32(2)) = MEM32(A32(0) + M_HANDLE);
    RET(DD_OK, 3);
}
static const win32hle_shim mat_methods[] = {
    ENTRY(mat, QueryInterface), { "Material3::AddRef", com_AddRef }, { "Material3::Release", com_Release },
    ENTRY(mat, SetMaterial), ENTRY(mat, GetMaterial), ENTRY(mat, GetHandle), { NULL, NULL },
};

/* ---- IDirect3DViewport3 ---- */
QI(vp, "Viewport3", 0xb0ab3b61u, 0x93281500u, 0x4417c146u)
DX_STUB(vp, Initialize, 2)
DX_STUB(vp, GetViewport, 2)
DX_STUB(vp, SetViewport, 2)
DX_STUB(vp, TransformVertices, 5)
DX_STUB(vp, LightElements, 3)
DX_STUB(vp, SetBackground, 2)
DX_STUB(vp, GetBackground, 3)
DX_STUB(vp, SetBackgroundDepth, 2)
DX_STUB(vp, GetBackgroundDepth, 3)
DX_STUB(vp, Clear, 4)
static void vp_AddLight(void)
{
    dxrec_line("#%d.AddLight #%d -> %08x", ID(A32(0)), ID(A32(1)), DD_OK);
    d3d_viewport_light(A32(0), A32(1), 1);
    RET(DD_OK, 2);
}
static void vp_DeleteLight(void)
{
    seen("Viewport3::DeleteLight");
    d3d_viewport_light(A32(0), A32(1), 0);
    RET(DD_OK, 2);
}
DX_STUB(vp, NextLight, 4)
static void vp_GetViewport2(void)                        /* D3DVIEWPORT2: size, x, y, w, h, clip x y w h, min z, max z */
{
    uint32_t v = A32(0), d = A32(1);
    seen("Viewport3::GetViewport2");
    MEM32(d) = 44;
    for (uint32_t i = 0; i < 10; i++)
        MEM32(d + 4 + 4 * i) = MEM32(v + V_X + 4 * i);
    RET(DD_OK, 2);
}
static void vp_SetViewport2(void)
{
    uint32_t v = A32(0), d = A32(1);
    for (uint32_t i = 0; i < 10; i++)
        MEM32(v + V_X + 4 * i) = MEM32(d + 4 + 4 * i);
    dxrec_line("#%d.SetViewport2 %u,%u %ux%u clip=%08x,%08x,%08x,%08x z=%08x,%08x -> %08x", ID(v), MEM32(d + 4),
               MEM32(d + 8), MEM32(d + 12), MEM32(d + 16), MEM32(d + 20), MEM32(d + 24), MEM32(d + 28), MEM32(d + 32),
               MEM32(d + 36), MEM32(d + 40), DD_OK);
    RET(DD_OK, 2);
}
DX_STUB(vp, SetBackgroundDepth2, 2)
DX_STUB(vp, GetBackgroundDepth2, 3)
static void vp_Clear2(void)                              /* (this, count, rects, flags, colour, z, stencil) */
{
    uint32_t n = A32(1), r = A32(2);
    float z;
    uint32_t zb = A32(5);
    memcpy(&z, &zb, sizeof z);
    dxrec_line("#%d.Clear2 n=%u %d,%d,%d,%d flags=%x color=%08x z=%08x -> %08x", ID(A32(0)), n,
               r ? (int)MEM32(r) : -1, r ? (int)MEM32(r + 4) : -1, r ? (int)MEM32(r + 8) : -1, r ? (int)MEM32(r + 12) : -1,
               A32(3), A32(4), zb, DD_OK);
    d3d_clear(A32(0), n, r, A32(3), A32(4), z);
    RET(DD_OK, 7);
}
static const win32hle_shim vp_methods[] = {
    ENTRY(vp, QueryInterface), { "Viewport3::AddRef", com_AddRef }, { "Viewport3::Release", com_Release },
    ENTRY(vp, Initialize), ENTRY(vp, GetViewport), ENTRY(vp, SetViewport), ENTRY(vp, TransformVertices),
    ENTRY(vp, LightElements), ENTRY(vp, SetBackground), ENTRY(vp, GetBackground), ENTRY(vp, SetBackgroundDepth),
    ENTRY(vp, GetBackgroundDepth), ENTRY(vp, Clear), ENTRY(vp, AddLight), ENTRY(vp, DeleteLight), ENTRY(vp, NextLight),
    ENTRY(vp, GetViewport2), ENTRY(vp, SetViewport2), ENTRY(vp, SetBackgroundDepth2), ENTRY(vp, GetBackgroundDepth2),
    ENTRY(vp, Clear2), { NULL, NULL },
};

/* ---- IDirect3DDevice3 ---- */
/* D3DDEVICEDESC (DirectX 6: 0xfc bytes): everything a hardware device of
 * 1999 claims, so the game's checks pass */
static void device_desc(uint32_t d)
{
    uint8_t *p = (uint8_t *)hle_ptr(d);
    memset(p, 0, 0xfc);
    MEM32(d) = 0xfc;
    MEM32(d + 4) = 0x7ff;                               /* dwFlags: every field valid */
    MEM32(d + 8) = 2;                                   /* dcmColorModel: RGB */
    MEM32(d + 12) = 0xfffffff0u;                        /* dwDevCaps: hardware flags */
    MEM32(d + 16) = 8;                                  /* dtcTransformCaps (size, caps) */
    MEM32(d + 20) = 1;
    MEM32(d + 24) = 1;                                  /* bClipping */
    MEM32(d + 28) = 16;                                 /* dlcLightingCaps */
    MEM32(d + 32) = 0xf;
    MEM32(d + 36) = 1;
    MEM32(d + 40) = 8;
    for (uint32_t pc = d + 44; pc < d + 44 + 2 * 56; pc += 56) {   /* dpcLineCaps, dpcTriCaps */
        MEM32(pc) = 56;
        for (uint32_t k = 4; k < 56; k += 4)
            MEM32(pc + k) = 0xffffffffu;
    }
    MEM32(d + 156) = 0x500 | 0x100 | 0x400;             /* dwDeviceRenderBitDepth: DDBD_16, 24, 32 */
    MEM32(d + 160) = 0x400 | 0x200 | 0x100;             /* dwDeviceZBufferBitDepth: 16, 24, 32 */
    MEM32(d + 164) = 0;                                 /* dwMaxBufferSize */
    MEM32(d + 168) = 0xffff;                            /* dwMaxVertexCount */
    MEM32(d + 172) = 1;                                 /* min texture 1x1 */
    MEM32(d + 176) = 1;
    MEM32(d + 180) = 2048;                              /* max texture 2048x2048 */
    MEM32(d + 184) = 2048;
}

QI(dev, "Device3", 0xb0ab3b60u)
static void dev_GetCaps(void) { seen("Device3::GetCaps"); if (A32(1)) device_desc(A32(1)); if (A32(2)) device_desc(A32(2)); RET(DD_OK, 3); }
DX_STUB(dev, GetStats, 2)
static void dev_AddViewport(void)
{
    dxrec_line("#%d.AddViewport #%d -> %08x", ID(A32(0)), ID(A32(1)), DD_OK);
    RET(DD_OK, 2);
}
DX_STUB(dev, DeleteViewport, 2)
DX_STUB(dev, NextViewport, 4)
static void dev_EnumTextureFormats(void)                 /* (this, cb(DDPIXELFORMAT*, ctx), ctx) */
{
    static const uint32_t f[][5] = {
        { 16, 0x7c00, 0x3e0, 0x1f, 0x8000 },            /* 1555: the game's textures */
        { 16, 0xf800, 0x7e0, 0x1f, 0 },                 /* 565 */
        { 16, 0xf00, 0xf0, 0xf, 0xf000 },               /* 4444 */
        { 32, 0xff0000, 0xff00, 0xff, 0xff000000u },    /* 8888 */
    };
    seen("Device3::EnumTextureFormats");
    for (int i = 0; i < 4; i++) {
        uint32_t mark = hle_scratch_mark(), pf = hle_scratch(32);
        pixfmt(pf, f[i][0], f[i][1], f[i][2], f[i][3], f[i][4]);
        uint32_t a[2] = { pf, A32(2) };
        uint32_t go = hle_call_guest(A32(1), 2, a);
        hle_scratch_release(mark);
        if (!go)
            break;
    }
    RET(DD_OK, 3);
}
DX_STUB(dev, BeginScene, 1)
DX_STUB(dev, EndScene, 1)
DX_STUB(dev, GetDirect3D, 2)
static uint32_t cur_viewport;
static void dev_SetCurrentViewport(void)
{
    dxrec_line("#%d.SetCurrentViewport #%d -> %08x", ID(A32(0)), ID(A32(1)), DD_OK);
    cur_viewport = A32(1);
    d3d_viewport(cur_viewport);
    RET(DD_OK, 2);
}
static void dev_GetCurrentViewport(void)
{
    seen("Device3::GetCurrentViewport");
    if (!A32(1))
        RET(DDERR_INVALIDPARAMS, 2);
    if (cur_viewport)
        MEM32(cur_viewport + 4)++;
    MEM32(A32(1)) = cur_viewport;
    RET(cur_viewport ? DD_OK : 0x88760000u + 700u, 2);   /* D3DERR_NOCURRENTVIEWPORT */
}
DX_STUB(dev, SetRenderTarget, 3)
DX_STUB(dev, GetRenderTarget, 2)
DX_STUB(dev, Begin, 4)
DX_STUB(dev, BeginIndexed, 6)
DX_STUB(dev, Vertex, 2)
DX_STUB(dev, Index, 2)
DX_STUB(dev, End, 2)
static void dev_GetRenderState(void) { seen("Device3::GetRenderState"); if (A32(2)) MEM32(A32(2)) = d3d_get_render_state(A32(1)); RET(DD_OK, 3); }
static void dev_SetRenderState(void)
{
    dxrec_line("#%d.SetRenderState %u %x -> %08x", ID(A32(0)), A32(1), A32(2), DD_OK);
    d3d_render_state(A32(1), A32(2));
    RET(DD_OK, 3);
}
static uint32_t light_state[16];
static void dev_GetLightState(void) { seen("Device3::GetLightState"); if (A32(2)) MEM32(A32(2)) = A32(1) < 16 ? light_state[A32(1)] : 0; RET(DD_OK, 3); }
static void dev_SetLightState(void)                      /* recorded, kept, and the material and ambient lit by */
{
    dxrec_line("#%d.SetLightState %u %x -> %08x", ID(A32(0)), A32(1), A32(2), DD_OK);
    if (A32(1) < 16)
        light_state[A32(1)] = A32(2);
    d3d_light_state(A32(1), A32(2));
    RET(DD_OK, 3);
}
static void dev_SetTransform(void)                       /* (this, type, matrix) */
{
    uint32_t m = A32(2);
    if (!m) {
        dxrec_line("#%d.SetTransform %u null -> %08x", ID(A32(0)), A32(1), DD_OK);
        RET(DD_OK, 3);
    }
    dxrec_line("#%d.SetTransform %u %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x"
               " -> %08x", ID(A32(0)), A32(1), MEM32(m), MEM32(m + 4), MEM32(m + 8), MEM32(m + 12), MEM32(m + 16),
               MEM32(m + 20), MEM32(m + 24), MEM32(m + 28), MEM32(m + 32), MEM32(m + 36), MEM32(m + 40), MEM32(m + 44),
               MEM32(m + 48), MEM32(m + 52), MEM32(m + 56), MEM32(m + 60), DD_OK);
    float f[16];
    memcpy(f, hle_ptr(m), sizeof f);
    d3d_transform(A32(1), f);
    RET(DD_OK, 3);
}
static void dev_GetTransform(void)
{
    seen("Device3::GetTransform");
    if (A32(2)) {
        float f[16];
        d3d_get_transform(A32(1), f);
        memcpy(APTR(2), f, sizeof f);
    }
    RET(DD_OK, 3);
}
static void dev_MultiplyTransform(void)                  /* (this, type, matrix) */
{
    seen("Device3::MultiplyTransform");
    if (A32(2)) {
        float f[16];
        memcpy(f, APTR(2), sizeof f);
        d3d_multiply_transform(A32(1), f);
    }
    RET(DD_OK, 3);
}
static void dev_DrawPrimitive(void)                      /* (this, type, fvf, vertices, count, flags) */
{
    uint32_t fvf = A32(2), v = A32(3), n = A32(4);
    if (dxrec_on())
        dxrec_line("#%d.DrawPrimitive %u fvf=%x n=%u flags=%x v=%016llx vr=%016llx -> %08x", ID(A32(0)), A32(1), fvf, n,
                   A32(5), (unsigned long long)(v ? dxrec_fnv(hle_ptr(v), n * fvf_size(fvf), 0) : 0),
                   (unsigned long long)(v ? dxrec_fnv_vertices(hle_ptr(v), n, fvf) : 0), DD_OK);
    d3d_draw(A32(1), fvf, v, n, 0, 0);
    RET(DD_OK, 6);
}
static void dev_DrawIndexedPrimitive(void)               /* (this, type, fvf, vertices, count, indices, index count, flags) */
{
    uint32_t fvf = A32(2), v = A32(3), n = A32(4), ix = A32(5), ni = A32(6);
    if (dxrec_on())
        dxrec_line("#%d.DrawIndexedPrimitive %u fvf=%x n=%u ni=%u flags=%x v=%016llx vr=%016llx i=%016llx -> %08x",
                   ID(A32(0)), A32(1), fvf, n, ni, A32(7),
                   (unsigned long long)(v ? dxrec_fnv(hle_ptr(v), n * fvf_size(fvf), 0) : 0),
                   (unsigned long long)(v ? dxrec_fnv_vertices(hle_ptr(v), n, fvf) : 0),
                   (unsigned long long)(ix ? dxrec_fnv(hle_ptr(ix), ni * 2, 0) : 0), DD_OK);
    d3d_draw(A32(1), fvf, v, n, ix, ni);
    RET(DD_OK, 8);
}
DX_STUB(dev, SetClipStatus, 2)
DX_STUB(dev, GetClipStatus, 2)
DX_STUB(dev, DrawPrimitiveStrided, 6)
DX_STUB(dev, DrawIndexedPrimitiveStrided, 8)
DX_STUB(dev, DrawPrimitiveVB, 6)
DX_STUB(dev, DrawIndexedPrimitiveVB, 6)
DX_STUB(dev, ComputeSphereVisibility, 6)
DX_STUB(dev, GetTexture, 3)
static void dev_SetTexture(void)                         /* (this, stage, IDirect3DTexture2) */
{
    uint32_t t = A32(2);
    dxrec_line("#%d.SetTexture %u #%d -> %08x", ID(A32(0)), A32(1), ID(t), DD_OK);
    if (t && MEM32(t + O_KIND) != K_TEX) {
        uint32_t step = 0, frame = 0;
        if (dx6_now)
            dx6_now(&step, &frame);
        fprintf(stderr, "[dx6] step %u: SetTexture of #%d, kind %u (not a texture): no texture\n", step, ID(t),
                MEM32(t + O_KIND));
        t = 0;
    }
    if (A32(1) == 0)
        d3d_texture(t ? MEM32(t + T_SURF) : 0);
    else
        seen("Device3::SetTexture on a stage other than 0: ignored");
    RET(DD_OK, 3);
}
DX_STUB(dev, GetTextureStageState, 4)
static void dev_SetTextureStageState(void)
{
    seen("Device3::SetTextureStageState: ignored");
    dxrec_line("#%d.SetTextureStageState %u %u %x -> %08x", ID(A32(0)), A32(1), A32(2), A32(3), DD_OK);
    RET(DD_OK, 4);
}
DX_STUB(dev, ValidateDevice, 2)
static const win32hle_shim dev_methods[] = {
    ENTRY(dev, QueryInterface), { "Device3::AddRef", com_AddRef }, { "Device3::Release", com_Release },
    ENTRY(dev, GetCaps), ENTRY(dev, GetStats), ENTRY(dev, AddViewport), ENTRY(dev, DeleteViewport), ENTRY(dev, NextViewport),
    ENTRY(dev, EnumTextureFormats), ENTRY(dev, BeginScene), ENTRY(dev, EndScene), ENTRY(dev, GetDirect3D),
    ENTRY(dev, SetCurrentViewport), ENTRY(dev, GetCurrentViewport), ENTRY(dev, SetRenderTarget), ENTRY(dev, GetRenderTarget),
    ENTRY(dev, Begin), ENTRY(dev, BeginIndexed), ENTRY(dev, Vertex), ENTRY(dev, Index), ENTRY(dev, End),
    ENTRY(dev, GetRenderState), ENTRY(dev, SetRenderState), ENTRY(dev, GetLightState), ENTRY(dev, SetLightState),
    ENTRY(dev, SetTransform), ENTRY(dev, GetTransform), ENTRY(dev, MultiplyTransform), ENTRY(dev, DrawPrimitive),
    ENTRY(dev, DrawIndexedPrimitive), ENTRY(dev, SetClipStatus), ENTRY(dev, GetClipStatus), ENTRY(dev, DrawPrimitiveStrided),
    ENTRY(dev, DrawIndexedPrimitiveStrided), ENTRY(dev, DrawPrimitiveVB), ENTRY(dev, DrawIndexedPrimitiveVB),
    ENTRY(dev, ComputeSphereVisibility), ENTRY(dev, GetTexture), ENTRY(dev, SetTexture), ENTRY(dev, GetTextureStageState),
    ENTRY(dev, SetTextureStageState), ENTRY(dev, ValidateDevice), { NULL, NULL },
};

/* ---- IDirect3D3 ---- */
static const uint8_t IID_IDirect3DHALDevice[16] = { 0xe0, 0x3d, 0xe6, 0x84, 0xaa, 0x46, 0xcf, 0x11,
                                                    0x81, 0x6f, 0x00, 0x00, 0xc0, 0x20, 0x15, 0x6e };
QI(d3d, "Direct3D3", 0xbb223240u)
static void d3d_EnumDevices(void)                        /* (this, cb(guid, desc, name, hw, hel, ctx), ctx) */
{
    seen("Direct3D3::EnumDevices");
    uint32_t mark = hle_scratch_mark();
    uint32_t g = hle_scratch_copy(IID_IDirect3DHALDevice, 16), hw = hle_scratch(0xfc), hel = hle_scratch(0xfc);
    uint32_t desc = hle_scratch_copy("Direct3D HAL", 13), name = hle_scratch_copy("Direct3D HAL", 13);
    device_desc(hw);
    device_desc(hel);
    uint32_t a[6] = { g, desc, name, hw, hel, A32(2) };
    hle_call_guest(A32(1), 6, a);
    hle_scratch_release(mark);
    RET(DD_OK, 3);
}
static void d3d_CreateLight(void)
{
    MEM32(A32(1)) = new_obj(vt_light, K_LIGHT);
    dxrec_line("#%d.CreateLight -> %08x #%d", ID(A32(0)), DD_OK, ID(MEM32(A32(1))));
    RET(DD_OK, 3);
}
static void d3d_CreateMaterial(void)
{
    MEM32(A32(1)) = new_obj(vt_mat, K_MAT);
    dxrec_line("#%d.CreateMaterial -> %08x #%d", ID(A32(0)), DD_OK, ID(MEM32(A32(1))));
    RET(DD_OK, 3);
}
static void d3d_CreateViewport(void)
{
    MEM32(A32(1)) = new_obj(vt_vp, K_VP);
    dxrec_line("#%d.CreateViewport -> %08x #%d", ID(A32(0)), DD_OK, ID(MEM32(A32(1))));
    RET(DD_OK, 3);
}
DX_STUB(d3d, FindDevice, 3)
static void d3d_CreateDevice(void)                       /* (this, guid, render target, &device, outer) */
{
    MEM32(A32(3)) = new_obj(vt_dev, K_DEV);
    if (A32(2))                                         /* the device draws at its target's size */
        hal_gfx_resize(MEM32(A32(2) + S_W), MEM32(A32(2) + S_H)), d3d_target_resized();
    dxrec_line("#%d.CreateDevice {%08x} #%d -> %08x #%d", ID(A32(0)), A32(1) ? MEM32(A32(1)) : 0, ID(A32(2)), DD_OK,
               ID(MEM32(A32(3))));
    if (hal_gfx_ready())
        seen("Direct3D3::CreateDevice: no picture (no OpenGL), the game runs on");
    RET(DD_OK, 5);
}
DX_STUB(d3d, CreateVertexBuffer, 5)
static void d3d_EnumZBufferFormats(void)                 /* (this, device guid, cb(DDPIXELFORMAT*, ctx), ctx) */
{
    seen("Direct3D3::EnumZBufferFormats");
    uint32_t mark = hle_scratch_mark(), pf = hle_scratch(32);
    MEM32(pf) = 32;
    MEM32(pf + 4) = 0x400;                              /* DDPF_ZBUFFER */
    MEM32(pf + 12) = 16;                                /* bit depth */
    MEM32(pf + 20) = 0xffff;                            /* z mask */
    uint32_t a[2] = { pf, A32(3) };
    hle_call_guest(A32(2), 2, a);
    hle_scratch_release(mark);
    RET(DD_OK, 4);
}
DX_STUB(d3d, EvictManagedTextures, 1)
static const win32hle_shim d3d_methods[] = {
    ENTRY(d3d, QueryInterface), { "Direct3D3::AddRef", com_AddRef }, { "Direct3D3::Release", com_Release },
    ENTRY(d3d, EnumDevices), ENTRY(d3d, CreateLight), ENTRY(d3d, CreateMaterial), ENTRY(d3d, CreateViewport),
    ENTRY(d3d, FindDevice), ENTRY(d3d, CreateDevice), ENTRY(d3d, CreateVertexBuffer), ENTRY(d3d, EnumZBufferFormats),
    ENTRY(d3d, EvictManagedTextures), { NULL, NULL },
};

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

/* ---- the DLL's exports ---- */
static void vtables(void)
{
    if (vt_dd4)
        return;
    vt_dd4 = hle_com_vtable(dd_methods);
    vt_surf = hle_com_vtable(surf_methods);
    vt_clip = hle_com_vtable(clip_methods);
    vt_d3d = hle_com_vtable(d3d_methods);
    vt_dev = hle_com_vtable(dev_methods);
    vt_vp = hle_com_vtable(vp_methods);
    vt_light = hle_com_vtable(light_methods);
    vt_mat = hle_com_vtable(mat_methods);
    vt_tex = hle_com_vtable(tex_methods);
}

static void DirectDrawCreate(void)                       /* (guid, &dd, outer) */
{
    fprintf(stderr, "[dx6] DirectDrawCreate\n");
    vtables();
    MEM32(A32(1)) = new_obj(vt_dd4, K_DD);
    dxrec_line("DirectDrawCreate -> %08x #%d", DD_OK, ID(MEM32(A32(1))));
    RET(DD_OK, 3);
}

static void DirectDrawEnumerateA(void)                   /* (cb(guid, description, name, ctx), ctx) */
{
    fprintf(stderr, "[dx6] DirectDrawEnumerateA\n");
    uint32_t mark = hle_scratch_mark();
    uint32_t desc = hle_scratch_copy("Primary Display Driver", 23), name = hle_scratch_copy("display", 8);
    uint32_t a[4] = { 0, desc, name, A32(1) };
    hle_call_guest(A32(0), 4, a);
    hle_scratch_release(mark);
    dxrec_line("DirectDrawEnumerateA -> %08x", DD_OK);
    RET(DD_OK, 2);
}

static const win32hle_shim dx6_exports[] = {
    { "DirectDrawCreate", DirectDrawCreate },
    { "DirectDrawEnumerateA", DirectDrawEnumerateA },
    { NULL, NULL },
};

/* before recomp_host_init: these names then resolve to ours, not to
 * win32hle's DirectDraw 2 */
void dx6_register(void)
{
    win32hle_register(dx6_exports);
}
