/* dx6.c — DirectDraw 4 / Direct3D 3 (DirectX 6) as the game calls them, M3
 * spike facade (docs/design.md §7): it accepts every call and draws nothing.
 * MGameD3D, the only module importing DDRAW, calls DirectDrawCreate and
 * DirectDrawEnumerateA; everything else is COM objects reached from them
 * (the 90 methods measured under Wine: docs/game/musashi.md § DirectX).
 *
 * Objects live in guest memory (win32hle's hle_com_new: vtable, reference
 * count, then our fields); their vtables hold the methods in the SDK's
 * order with their exact argument counts (stdcall: the callee pops them, a
 * wrong count shifts the guest's stack). Surfaces own a guest buffer, so
 * Lock hands the game real memory. Each method logs its first call.
 *
 * The rendering itself (src/dx6 on OpenGL, design D11) replaces the bodies
 * that only log here; the structures and the enumerations stay. */
#include <stdio.h>
#include <string.h>
#include "win32hle.h"

#define DD_OK 0u
#define E_NOINTERFACE 0x80004002u
#define DDERR_INVALIDPARAMS 0x80070057u
#define DDERR_NOTFOUND 0x887600FFu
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

/* object layout: +0 vtable, +4 references, +8 kind, then per kind */
enum { K_DD = 1, K_SURF, K_CLIP, K_D3D, K_DEV, K_VP, K_LIGHT, K_MAT, K_TEX };
#define OBJ_SIZE 0x40u
/* surface: +12 width, +16 height, +20 pitch, +24 bytes/pixel, +28 memory,
 * +32 caps, +36 attached back buffer, +40 its texture object, +44 handle */

static uint32_t vt_dd4, vt_surf, vt_clip, vt_d3d, vt_dev, vt_vp, vt_light, vt_mat, vt_tex;
static uint32_t next_handle = 1;

static uint32_t new_obj(uint32_t vt, uint32_t kind)
{
    uint32_t o = hle_com_new(vt, OBJ_SIZE);
    memset((uint8_t *)hle_ptr(o) + 8, 0, OBJ_SIZE - 8);
    MEM32(o + 8) = kind;
    return o;
}

static int guid_is(uint32_t g, uint32_t first)
{
    return g && MEM32(g) == first;
}

/* ---- IUnknown, shared ---- */
static void com_AddRef(void) { RET(++MEM32(A32(0) + 4), 1); }
static void com_Release(void) { RET(MEM32(A32(0) + 4) ? --MEM32(A32(0) + 4) : 0, 1); }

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

/* the display: 640x480, 16-bit 565 (the race's mode, docs/game/musashi.md) */
#define SCREEN_W 640u
#define SCREEN_H 480u

static void surface_desc(uint32_t s, uint32_t d)          /* DDSURFACEDESC2, 0x7c bytes */
{
    memset(hle_ptr(d), 0, 0x7c);
    MEM32(d) = 0x7c;
    MEM32(d + 4) = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000;      /* CAPS HEIGHT WIDTH PITCH PIXELFORMAT */
    MEM32(d + 8) = MEM32(s + 16);
    MEM32(d + 12) = MEM32(s + 12);
    MEM32(d + 16) = MEM32(s + 20);
    if (MEM32(s + 24) == 4)
        pixfmt(d + 0x48, 32, 0xff0000, 0xff00, 0xff, 0);
    else
        pixfmt(d + 0x48, 16, 0xf800, 0x7e0, 0x1f, 0);
    MEM32(d + 0x68) = MEM32(s + 32);
}

/* ---- IDirectDrawSurface4 ---- */
static void surf_QueryInterface(void)                    /* (this, iid, &out) */
{
    uint32_t s = A32(0);
    if (guid_is(A32(1), 0x93281502u)) {                  /* IID_IDirect3DTexture2 */
        if (!MEM32(s + 40)) {
            uint32_t t = new_obj(vt_tex, K_TEX);
            MEM32(t + 12) = s;
            MEM32(s + 40) = t;
        }
        MEM32(MEM32(s + 40) + 4)++;
        MEM32(A32(2)) = MEM32(s + 40);
        RET(DD_OK, 3);
    }
    seen("Surface4::QueryInterface (self)");
    MEM32(s + 4)++;
    MEM32(A32(2)) = s;
    RET(DD_OK, 3);
}
static void surf_AddAttachedSurface(void) { seen("Surface4::AddAttachedSurface"); MEM32(A32(0) + 36) = A32(1); RET(DD_OK, 2); }
DX_STUB(surf, AddOverlayDirtyRect, 2)
DX_STUB(surf, Blt, 6)
DX_STUB(surf, BltBatch, 4)
DX_STUB(surf, BltFast, 6)
DX_STUB(surf, DeleteAttachedSurface, 3)
DX_STUB(surf, EnumAttachedSurfaces, 3)
DX_STUB(surf, EnumOverlayZOrders, 4)
DX_STUB(surf, Flip, 3)
static void surf_GetAttachedSurface(void)                /* (this, caps, &out) */
{
    uint32_t s = A32(0), b = MEM32(s + 36);
    seen("Surface4::GetAttachedSurface");
    if (!b)
        RET(DDERR_NOTFOUND, 3);
    MEM32(b + 4)++;
    MEM32(A32(2)) = b;
    RET(DD_OK, 3);
}
DX_STUB(surf, GetBltStatus, 2)
static void surf_GetCaps(void) { seen("Surface4::GetCaps"); memset(APTR(1), 0, 16); MEM32(A32(1)) = MEM32(A32(0) + 32); RET(DD_OK, 2); }
DX_STUB(surf, GetClipper, 2)
DX_STUB(surf, GetColorKey, 3)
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
static void surf_Lock(void)                              /* (this, rect, &desc, flags, event) */
{
    uint32_t s = A32(0), d = A32(2);
    seen("Surface4::Lock");
    surface_desc(s, d);
    MEM32(d + 4) |= 0x800;                              /* DDSD_LPSURFACE */
    MEM32(d + 0x24) = MEM32(s + 28);
    RET(DD_OK, 5);
}
DX_STUB(surf, ReleaseDC, 2)
DX_STUB(surf, Restore, 1)
DX_STUB(surf, SetClipper, 2)
DX_STUB(surf, SetColorKey, 3)
DX_STUB(surf, SetOverlayPosition, 3)
DX_STUB(surf, SetPalette, 2)
DX_STUB(surf, Unlock, 2)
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

static uint32_t new_surface(uint32_t w, uint32_t h, uint32_t bpp, uint32_t caps)
{
    uint32_t s = new_obj(vt_surf, K_SURF);
    MEM32(s + 12) = w;
    MEM32(s + 16) = h;
    MEM32(s + 24) = bpp;
    MEM32(s + 20) = w * bpp;
    MEM32(s + 32) = caps;
    MEM32(s + 28) = hle_va(hle_alloc(w * h * bpp + 16));
    memset(hle_ptr(MEM32(s + 28)), 0, w * h * bpp);
    return s;
}

/* ---- IDirectDrawClipper ---- */
DX_STUB(clip, QueryInterface, 3)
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
DX_STUB(tex, QueryInterface, 3)
static void tex_GetHandle(void) { seen("Texture2::GetHandle"); if (!MEM32(A32(0) + 44)) MEM32(A32(0) + 44) = next_handle++; MEM32(A32(2)) = MEM32(A32(0) + 44); RET(DD_OK, 3); }
DX_STUB(tex, PaletteChanged, 3)
DX_STUB(tex, Load, 2)
static const win32hle_shim tex_methods[] = {
    ENTRY(tex, QueryInterface), { "Texture2::AddRef", com_AddRef }, { "Texture2::Release", com_Release },
    ENTRY(tex, GetHandle), ENTRY(tex, PaletteChanged), ENTRY(tex, Load), { NULL, NULL },
};
DX_STUB(light, QueryInterface, 3)
DX_STUB(light, Initialize, 2)
DX_STUB(light, SetLight, 2)
DX_STUB(light, GetLight, 2)
static const win32hle_shim light_methods[] = {
    ENTRY(light, QueryInterface), { "Light::AddRef", com_AddRef }, { "Light::Release", com_Release },
    ENTRY(light, Initialize), ENTRY(light, SetLight), ENTRY(light, GetLight), { NULL, NULL },
};
DX_STUB(mat, QueryInterface, 3)
DX_STUB(mat, SetMaterial, 2)
DX_STUB(mat, GetMaterial, 2)
static void mat_GetHandle(void) { seen("Material3::GetHandle"); if (!MEM32(A32(0) + 44)) MEM32(A32(0) + 44) = next_handle++; MEM32(A32(2)) = MEM32(A32(0) + 44); RET(DD_OK, 3); }
static const win32hle_shim mat_methods[] = {
    ENTRY(mat, QueryInterface), { "Material3::AddRef", com_AddRef }, { "Material3::Release", com_Release },
    ENTRY(mat, SetMaterial), ENTRY(mat, GetMaterial), ENTRY(mat, GetHandle), { NULL, NULL },
};

/* ---- IDirect3DViewport3 ---- */
DX_STUB(vp, QueryInterface, 3)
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
DX_STUB(vp, AddLight, 2)
DX_STUB(vp, DeleteLight, 2)
DX_STUB(vp, NextLight, 4)
DX_STUB(vp, GetViewport2, 2)
DX_STUB(vp, SetViewport2, 2)
DX_STUB(vp, SetBackgroundDepth2, 2)
DX_STUB(vp, GetBackgroundDepth2, 3)
DX_STUB(vp, Clear2, 7)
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
 * 1999 claims, so the game's checks pass (the facade draws nothing) */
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

DX_STUB(dev, QueryInterface, 3)
static void dev_GetCaps(void) { seen("Device3::GetCaps"); if (A32(1)) device_desc(A32(1)); if (A32(2)) device_desc(A32(2)); RET(DD_OK, 3); }
DX_STUB(dev, GetStats, 2)
DX_STUB(dev, AddViewport, 2)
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
DX_STUB(dev, SetCurrentViewport, 2)
DX_STUB(dev, GetCurrentViewport, 2)
DX_STUB(dev, SetRenderTarget, 3)
DX_STUB(dev, GetRenderTarget, 2)
DX_STUB(dev, Begin, 4)
DX_STUB(dev, BeginIndexed, 6)
DX_STUB(dev, Vertex, 2)
DX_STUB(dev, Index, 2)
DX_STUB(dev, End, 2)
static void dev_GetRenderState(void) { seen("Device3::GetRenderState"); if (A32(2)) MEM32(A32(2)) = 0; RET(DD_OK, 3); }
DX_STUB(dev, SetRenderState, 3)
static void dev_GetLightState(void) { seen("Device3::GetLightState"); if (A32(2)) MEM32(A32(2)) = 0; RET(DD_OK, 3); }
DX_STUB(dev, SetLightState, 3)
DX_STUB(dev, SetTransform, 3)
static void dev_GetTransform(void)                        /* identity */
{
    seen("Device3::GetTransform");
    if (A32(2)) {
        memset(APTR(2), 0, 64);
        for (int i = 0; i < 4; i++)
            MEM32(A32(2) + 20u * (uint32_t)i) = 0x3f800000u;
    }
    RET(DD_OK, 3);
}
DX_STUB(dev, MultiplyTransform, 3)
DX_STUB(dev, DrawPrimitive, 6)
DX_STUB(dev, DrawIndexedPrimitive, 8)
DX_STUB(dev, SetClipStatus, 2)
DX_STUB(dev, GetClipStatus, 2)
DX_STUB(dev, DrawPrimitiveStrided, 6)
DX_STUB(dev, DrawIndexedPrimitiveStrided, 8)
DX_STUB(dev, DrawPrimitiveVB, 6)
DX_STUB(dev, DrawIndexedPrimitiveVB, 6)
DX_STUB(dev, ComputeSphereVisibility, 6)
DX_STUB(dev, GetTexture, 3)
DX_STUB(dev, SetTexture, 3)
DX_STUB(dev, GetTextureStageState, 4)
DX_STUB(dev, SetTextureStageState, 4)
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
DX_STUB(d3d, QueryInterface, 3)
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
static void d3d_CreateLight(void) { seen("Direct3D3::CreateLight"); MEM32(A32(1)) = new_obj(vt_light, K_LIGHT); RET(DD_OK, 3); }
static void d3d_CreateMaterial(void) { seen("Direct3D3::CreateMaterial"); MEM32(A32(1)) = new_obj(vt_mat, K_MAT); RET(DD_OK, 3); }
static void d3d_CreateViewport(void) { seen("Direct3D3::CreateViewport"); MEM32(A32(1)) = new_obj(vt_vp, K_VP); RET(DD_OK, 3); }
DX_STUB(d3d, FindDevice, 3)
static void d3d_CreateDevice(void) { seen("Direct3D3::CreateDevice"); MEM32(A32(3)) = new_obj(vt_dev, K_DEV); RET(DD_OK, 5); }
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
static void dd_CreateClipper(void) { seen("DirectDraw4::CreateClipper"); MEM32(A32(2)) = new_obj(vt_clip, K_CLIP); RET(DD_OK, 4); }
DX_STUB(dd, CreatePalette, 5)
static void dd_CreateSurface(void)                       /* (this, desc2, &surface, outer) */
{
    uint32_t d = A32(1), flags = MEM32(d + 4), caps = MEM32(d + 0x68);
    uint32_t w = flags & 4 ? MEM32(d + 12) : SCREEN_W, h = flags & 2 ? MEM32(d + 8) : SCREEN_H;
    uint32_t bpp = 2;
    if ((flags & 0x1000) && MEM32(d + 0x48 + 12) >= 24)
        bpp = 4;
    uint32_t s = new_surface(w, h, bpp, caps);
    fprintf(stderr, "[dx6] CreateSurface %ux%u caps %08x flags %08x\n", w, h, caps, flags);
    if ((flags & 0x20) && MEM32(d + 20)) {               /* DDSD_BACKBUFFERCOUNT: a flipping chain */
        uint32_t b = new_surface(w, h, bpp, 0x4 | (caps & 0x2000));   /* DDSCAPS_BACKBUFFER | 3DDEVICE */
        MEM32(s + 36) = b;
    }
    MEM32(A32(2)) = s;
    RET(DD_OK, 4);
}
DX_STUB(dd, DuplicateSurface, 3)
static void dd_EnumDisplayModes(void)                    /* (this, flags, desc2, ctx, cb(desc2*, ctx)) */
{
    static const uint32_t m[][3] = { { 640, 480, 2 }, { 800, 600, 2 }, { 640, 480, 4 }, { 800, 600, 4 } };
    seen("DirectDraw4::EnumDisplayModes");
    for (int i = 0; i < 4; i++) {
        uint32_t mark = hle_scratch_mark(), s = hle_scratch(OBJ_SIZE), d = hle_scratch(0x7c);
        MEM32(s + 12) = m[i][0];
        MEM32(s + 16) = m[i][1];
        MEM32(s + 24) = m[i][2];
        MEM32(s + 20) = m[i][0] * m[i][2];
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
    seen("DirectDraw4::GetDisplayMode");
    uint32_t mark = hle_scratch_mark(), s = hle_scratch(OBJ_SIZE);
    MEM32(s + 12) = SCREEN_W;
    MEM32(s + 16) = SCREEN_H;
    MEM32(s + 24) = 2;
    MEM32(s + 20) = SCREEN_W * 2;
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
DX_STUB(dd, SetCooperativeLevel, 3)
DX_STUB(dd, SetDisplayMode, 6)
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
