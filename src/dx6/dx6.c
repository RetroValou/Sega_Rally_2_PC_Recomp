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
 * every texture slot after the first menu's moved by one) */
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

#include "com/surface.c"
#include "com/direct3d.c"
#include "com/ddraw.c"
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

uint32_t dx6_device_vtable(void)                /* src/hle/gfx_native.h */
{
    return vt_dev;
}

int dx6_recording(void)
{
    return !dxrec_off && dxrec_on();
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
