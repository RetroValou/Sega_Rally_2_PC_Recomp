/* ddrec — proxy ddraw.dll that records the DirectDraw / Direct3D calls of the
 * ORIGINAL game under Wine (study and test only, never part of the
 * recompiled build). The record is the corpus src/dx6 is tested against
 * (docs/testing/recomp-tests.md, TODO "DirectDraw / Direct3D call recorder").
 *
 * Placed in games/Raw_Comparison/MUSASHI\ (MGameD3D.dll, the only importer of
 * DDRAW, is a COM server loaded with its own folder as search path) and
 * enabled with WINEDLLOVERRIDES="ddraw=n,b": tests/oracle/run.py --ddrec.
 * Without SR2H_OUT it is a plain pass-through.
 *
 * Every method of every interface the game gets (DirectDraw 1/2/4, surfaces,
 * clipper, palette, Direct3D3, device 3, viewport 3, light, material 3,
 * texture 2) goes through a thunk that logs the call and jumps to the real
 * method with the stack untouched; the methods whose arguments matter for
 * rendering have a typed wrapper that also logs the arguments and the
 * result. Objects are named by creation order (#n), never by address, so
 * two runs give the same record. Floats are written as hex: exact, and the
 * recorder never touches the FPU. The step comes from the test hook
 * (dinput.dll, sr2h_now) when it is loaded.
 *
 * Environment: SR2H_OUT (Windows path of the output folder), SR2D_STEPS
 * "<from>:<to>" (steps recorded, default all). Output: <out>/ddraw.txt,
 * format docs/testing/ddraw-record.md.
 */
#define WIN32_LEAN_AND_MEAN
#define INITGUID
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------ interfaces */
enum { I_DD, I_DD2, I_DD4, I_SURF, I_SURF4, I_CLIP, I_PAL, I_D3D3, I_DEV3, I_VP3, I_LIGHT, I_MAT3, I_TEX2, I_N };

static const char *const DD_M[] = {"QueryInterface", "AddRef", "Release", "Compact", "CreateClipper", "CreatePalette",
    "CreateSurface", "DuplicateSurface", "EnumDisplayModes", "EnumSurfaces", "FlipToGDISurface", "GetCaps",
    "GetDisplayMode", "GetFourCCCodes", "GetGDISurface", "GetMonitorFrequency", "GetScanLine",
    "GetVerticalBlankStatus", "Initialize", "RestoreDisplayMode", "SetCooperativeLevel", "SetDisplayMode",
    "WaitForVerticalBlank", "GetAvailableVidMem", "GetSurfaceFromDC", "RestoreAllSurfaces", "TestCooperativeLevel",
    "GetDeviceIdentifier"};
static const char *const SURF_M[] = {"QueryInterface", "AddRef", "Release", "AddAttachedSurface",
    "AddOverlayDirtyRect", "Blt", "BltBatch", "BltFast", "DeleteAttachedSurface", "EnumAttachedSurfaces",
    "EnumOverlayZOrders", "Flip", "GetAttachedSurface", "GetBltStatus", "GetCaps", "GetClipper", "GetColorKey",
    "GetDC", "GetFlipStatus", "GetOverlayPosition", "GetPalette", "GetPixelFormat", "GetSurfaceDesc", "Initialize",
    "IsLost", "Lock", "ReleaseDC", "Restore", "SetClipper", "SetColorKey", "SetOverlayPosition", "SetPalette",
    "Unlock", "UpdateOverlay", "UpdateOverlayDisplay", "UpdateOverlayZOrder", "GetDDInterface", "PageLock",
    "PageUnlock", "SetSurfaceDesc", "SetPrivateData", "GetPrivateData", "FreePrivateData", "GetUniquenessValue",
    "ChangeUniquenessValue"};
static const char *const CLIP_M[] = {"QueryInterface", "AddRef", "Release", "GetClipList", "GetHWnd", "Initialize",
    "IsClipListChanged", "SetClipList", "SetHWnd"};
static const char *const PAL_M[] = {"QueryInterface", "AddRef", "Release", "GetCaps", "GetEntries", "Initialize",
    "SetEntries"};
static const char *const D3D3_M[] = {"QueryInterface", "AddRef", "Release", "EnumDevices", "CreateLight",
    "CreateMaterial", "CreateViewport", "FindDevice", "CreateDevice", "CreateVertexBuffer", "EnumZBufferFormats",
    "EvictManagedTextures"};
static const char *const DEV3_M[] = {"QueryInterface", "AddRef", "Release", "GetCaps", "GetStats", "AddViewport",
    "DeleteViewport", "NextViewport", "EnumTextureFormats", "BeginScene", "EndScene", "GetDirect3D",
    "SetCurrentViewport", "GetCurrentViewport", "SetRenderTarget", "GetRenderTarget", "Begin", "BeginIndexed",
    "Vertex", "Index", "End", "GetRenderState", "SetRenderState", "GetLightState", "SetLightState", "SetTransform",
    "GetTransform", "MultiplyTransform", "DrawPrimitive", "DrawIndexedPrimitive", "SetClipStatus", "GetClipStatus",
    "DrawPrimitiveStrided", "DrawIndexedPrimitiveStrided", "DrawPrimitiveVB", "DrawIndexedPrimitiveVB",
    "ComputeSphereVisibility", "GetTexture", "SetTexture", "GetTextureStageState", "SetTextureStageState",
    "ValidateDevice"};
static const char *const VP3_M[] = {"QueryInterface", "AddRef", "Release", "Initialize", "GetViewport",
    "SetViewport", "TransformVertices", "LightElements", "SetBackground", "GetBackground", "SetBackgroundDepth",
    "GetBackgroundDepth", "Clear", "AddLight", "DeleteLight", "NextLight", "GetViewport2", "SetViewport2",
    "SetBackgroundDepth2", "GetBackgroundDepth2", "Clear2"};
static const char *const LIGHT_M[] = {"QueryInterface", "AddRef", "Release", "Initialize", "SetLight", "GetLight"};
static const char *const MAT3_M[] = {"QueryInterface", "AddRef", "Release", "SetMaterial", "GetMaterial",
    "GetHandle"};
static const char *const TEX2_M[] = {"QueryInterface", "AddRef", "Release", "GetHandle", "PaletteChanged", "Load"};

#define N(a) ((int)(sizeof a / sizeof *a))
static const struct { const char *name; const char *const *m; int n; } IFACE[I_N] = {
    {"DD", DD_M, 23}, {"DD2", DD_M, 24}, {"DD4", DD_M, 28}, {"Surf", SURF_M, 36}, {"Surf4", SURF_M, N(SURF_M)},
    {"Clip", CLIP_M, N(CLIP_M)}, {"Pal", PAL_M, N(PAL_M)}, {"D3D3", D3D3_M, N(D3D3_M)},
    {"Dev3", DEV3_M, N(DEV3_M)}, {"VP3", VP3_M, N(VP3_M)}, {"Light", LIGHT_M, N(LIGHT_M)},
    {"Mat3", MAT3_M, N(MAT3_M)}, {"Tex2", TEX2_M, N(TEX2_M)},
};

/* ------------------------------------------------------------ output */
static FILE *out;
static uint32_t from_step, to_step = 0xffffffffu, own_frames;
static void (*hook_now)(uint32_t *step, uint32_t *frame);
static CRITICAL_SECTION lock;

static HMODULE self_module;
static uint32_t last_step = 0xffffffffu;

static uint32_t now_step(uint32_t *frame)
{
    uint32_t s = 0, f = own_frames;
    if (!hook_now) {
        /* the test hook is MUSASHI\dinput.dll, next to this file; the real
         * dinput.dll it loads has the same name, so look it up by path */
        char path[MAX_PATH], *slash;
        HMODULE h;
        GetModuleFileNameA(self_module, path, sizeof path);
        if ((slash = strrchr(path, '\\'))) {
            strcpy(slash + 1, "dinput.dll");
            if ((h = GetModuleHandleA(path)))
                hook_now = (void (*)(uint32_t *, uint32_t *))GetProcAddress(h, "sr2h_now");
        }
    }
    if (hook_now)
        hook_now(&s, &f);
    *frame = f;
    return s;
}

static int recording(void)
{
    uint32_t f, s;
    if (!out)
        return 0;
    s = now_step(&f);
    return s >= from_step && s <= to_step;
}

/* one record line: "<step> <frame> <text>" */
static void line(const char *fmt, ...)
{
    va_list ap;
    uint32_t f, s;
    if (!recording())
        return;
    s = now_step(&f);
    EnterCriticalSection(&lock);
    if (s != last_step) {        /* the hook ends the game with TerminateProcess: flush each finished step */
        fflush(out);
        last_step = s;
    }
    fprintf(out, "%u %u ", s, f);
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
    LeaveCriticalSection(&lock);
}

static uint64_t fnv(const void *p, uint32_t len, uint64_t h)
{
    const uint8_t *b = (const uint8_t *)p;
    if (!h)
        h = 0xcbf29ce484222325ull;
    while (len--) {
        h ^= *b++;
        h *= 0x100000001b3ull;
    }
    return h;
}

/* ------------------------------------------------------------ object ids */
#define MAX_OBJ 4096
/* grp: the interfaces of one COM object (QueryInterface results share the
 * group of the object asked); they live and die together */
static struct { void *p; int id, type, grp; } objs[MAX_OBJ];
static int nobjs, next_id = 1;

static int obj_id(void *p)
{
    int i;
    if (!p)
        return 0;
    for (i = nobjs - 1; i >= 0; i--)
        if (objs[i].p == p)
            return objs[i].id;
    return -1;
}

static int obj_grp(void *p)
{
    int i;
    for (i = nobjs - 1; i >= 0; i--)
        if (objs[i].p == p)
            return objs[i].grp;
    return -1;
}

/* ------------------------------------------------------------ vtable patching */
/* Wine shares one vtable between the objects of a class: each slot is
 * patched once and its original kept per (vtable, slot). */
typedef struct {
    void **vtbl;
    int iface, slot;
    void *orig;
} rec;
#define MAX_REC 1024
static rec recs[MAX_REC];
static int nrecs;
static uint8_t *thunks;                 /* MAX_REC thunks of THUNK bytes, executable */
#define THUNK 19

static void *orig_of(void *obj, int slot)
{
    void **vtbl = *(void ***)obj;
    int i;
    for (i = 0; i < nrecs; i++)
        if (recs[i].vtbl == vtbl && recs[i].slot == slot)
            return recs[i].orig;
    return vtbl[slot];
}

/* called by a thunk before the real method: the stack is the method's own */
static void __cdecl generic_log(uint32_t r)
{
    if (!recording())
        return;
    line("%s.%s", IFACE[recs[r].iface].name, IFACE[recs[r].iface].m[recs[r].slot]);
}

static void *make_thunk(int r)
{
    uint8_t *t = thunks + r * THUNK;
    uint32_t rel = (uint32_t)(uintptr_t)generic_log - (uint32_t)(uintptr_t)(t + 10);
    uint32_t slot = (uint32_t)(uintptr_t)&recs[r].orig;
    t[0] = 0x68;                                  /* push r */
    memcpy(t + 1, &r, 4);
    t[5] = 0xe8;                                  /* call generic_log */
    memcpy(t + 6, &rel, 4);
    t[10] = 0x83; t[11] = 0xc4; t[12] = 0x04;     /* add esp, 4 */
    t[13] = 0xff; t[14] = 0x25;                   /* jmp [recs[r].orig] */
    memcpy(t + 15, &slot, 4);
    return t;
}

static void *typed_for(int iface, int slot);

static void wrap(void *obj, int iface)
{
    void **vtbl;
    int s, i, known = 0;
    if (!obj)
        return;
    if (obj_id(obj) < 0 && nobjs < MAX_OBJ) {
        objs[nobjs].p = obj;
        objs[nobjs].id = next_id++;
        objs[nobjs].type = iface;
        objs[nobjs].grp = objs[nobjs].id;
        nobjs++;
        line("new #%d %s", next_id - 1, IFACE[iface].name);
    }
    vtbl = *(void ***)obj;
    for (i = 0; i < nrecs && !known; i++)
        known = recs[i].vtbl == vtbl;
    if (known)
        return;
    for (s = 0; s < IFACE[iface].n && nrecs < MAX_REC; s++) {
        DWORD prot;
        void *fn;
        rec *r = &recs[nrecs];
        r->vtbl = vtbl;
        r->iface = iface;
        r->slot = s;
        r->orig = vtbl[s];
        fn = typed_for(iface, s);
        if (!fn)
            fn = make_thunk(nrecs);
        nrecs++;
        VirtualProtect(&vtbl[s], sizeof(void *), PAGE_READWRITE, &prot);
        vtbl[s] = fn;
        VirtualProtect(&vtbl[s], sizeof(void *), prot, &prot);
    }
}

static int iface_of_iid(REFIID r)
{
    if (IsEqualGUID(r, &IID_IDirectDraw)) return I_DD;
    if (IsEqualGUID(r, &IID_IDirectDraw2)) return I_DD2;
    if (IsEqualGUID(r, &IID_IDirectDraw4)) return I_DD4;
    if (IsEqualGUID(r, &IID_IDirectDrawSurface)) return I_SURF;
    if (IsEqualGUID(r, &IID_IDirectDrawSurface4)) return I_SURF4;
    if (IsEqualGUID(r, &IID_IDirect3D3)) return I_D3D3;
    if (IsEqualGUID(r, &IID_IDirect3DDevice3)) return I_DEV3;
    if (IsEqualGUID(r, &IID_IDirect3DTexture2)) return I_TEX2;
    return -1;
}

/* ------------------------------------------------------------ typed wrappers */
/* The real methods are stdcall with a fixed arity: they pop their own
 * arguments. They must be called through a pointer of the same arity (a
 * variadic pointer is cdecl: the caller would pop the arguments again). */
typedef uintptr_t W;
#define CALL1(s, n, a) ((HRESULT (WINAPI *)(void *, W))orig_of(s, n))(s, (W)(a))
#define CALL2(s, n, a, b) ((HRESULT (WINAPI *)(void *, W, W))orig_of(s, n))(s, (W)(a), (W)(b))
#define CALL3(s, n, a, b, c) ((HRESULT (WINAPI *)(void *, W, W, W))orig_of(s, n))(s, (W)(a), (W)(b), (W)(c))
#define CALL4(s, n, a, b, c, d) ((HRESULT (WINAPI *)(void *, W, W, W, W))orig_of(s, n))(s, (W)(a), (W)(b), (W)(c), (W)(d))
#define CALL5(s, n, a, b, c, d, e) \
    ((HRESULT (WINAPI *)(void *, W, W, W, W, W))orig_of(s, n))(s, (W)(a), (W)(b), (W)(c), (W)(d), (W)(e))
#define CALL6(s, n, a, b, c, d, e, f) \
    ((HRESULT (WINAPI *)(void *, W, W, W, W, W, W))orig_of(s, n))(s, (W)(a), (W)(b), (W)(c), (W)(d), (W)(e), (W)(f))
#define CALL7(s, n, a, b, c, d, e, f, g) \
    ((HRESULT (WINAPI *)(void *, W, W, W, W, W, W, W))orig_of(s, n))(s, (W)(a), (W)(b), (W)(c), (W)(d), (W)(e), (W)(f), (W)(g))
#define ID(p) obj_id((void *)(p))

static HRESULT WINAPI w_qi(void *self, REFIID riid, void **o)
{
    HRESULT r = CALL2(self, 0, riid, o);
    int k = iface_of_iid(riid);
    line("#%d.QueryInterface {%08lx} -> %08lx", ID(self), riid ? riid->Data1 : 0, (unsigned long)r);
    if (SUCCEEDED(r) && o && *o && k >= 0) {
        int fresh = obj_id(*o) < 0, g = obj_grp(self);
        wrap(*o, k);
        if (fresh && g > 0)
            objs[nobjs - 1].grp = g;
    }
    return r;
}

/* Release: when the object goes away the pointers of all its interfaces
 * may be reused by new objects (Wine's texture interface shares the
 * surface's count); forget them all, so ids follow creation order and not
 * address reuse */
static HRESULT WINAPI w_release(void *self)
{
    ULONG n = (ULONG)((ULONG (WINAPI *)(void *))orig_of(self, 2))(self);
    if (n == 0) {
        int i;
        int g = obj_grp(self);
        line("#%d.Release -> 0", ID(self));
        for (i = nobjs - 1; i >= 0; i--)
            if (objs[i].p == self || (g > 0 && objs[i].grp == g))
                objs[i] = objs[--nobjs];
    } else
        line("#%d.Release -> %lu", ID(self), n);
    return (HRESULT)n;
}

static int iface_of_obj(void *p)
{
    int i;
    for (i = nobjs - 1; i >= 0; i--)
        if (objs[i].p == p)
            return objs[i].type;
    return -1;
}

static void log_desc(const char *what, void *self, DDSURFACEDESC2 *d, HRESULT r, void *made)
{
    if (!d) {
        line("#%d.%s null -> %08lx", ID(self), what, (unsigned long)r);
        return;
    }
    line("#%d.%s size=%lu flags=%lx caps=%lx,%lx %lux%lu bpp=%lu pf=%lx,%lx,%lx,%lx,%lx,%lx back=%lu -> %08lx #%d", ID(self), what,
         d->dwSize, d->dwFlags, d->ddsCaps.dwCaps, d->dwSize >= sizeof *d ? d->ddsCaps.dwCaps2 : 0, d->dwWidth, d->dwHeight, d->ddpfPixelFormat.dwRGBBitCount,
         d->ddpfPixelFormat.dwFlags, d->ddpfPixelFormat.dwFourCC, d->ddpfPixelFormat.dwRBitMask,
         d->ddpfPixelFormat.dwGBitMask, d->ddpfPixelFormat.dwBBitMask, d->ddpfPixelFormat.dwRGBAlphaBitMask,
         d->dwBackBufferCount, (unsigned long)r, ID(made));
}

static HRESULT WINAPI w_dd_create_surface(void *self, DDSURFACEDESC2 *d, void **o, void *unk)
{
    HRESULT r = CALL3(self, 6, d, o, unk);
    int k = iface_of_obj(self);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, k == I_DD4 ? I_SURF4 : I_SURF);
    log_desc("CreateSurface", self, d, r, o ? *o : NULL);
    return r;
}

static HRESULT WINAPI w_dd_create_clipper(void *self, DWORD f, void **o, void *unk)
{
    HRESULT r = CALL3(self, 4, f, o, unk);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, I_CLIP);
    line("#%d.CreateClipper %lx -> %08lx #%d", ID(self), f, (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_dd_create_palette(void *self, DWORD f, void *e, void **o, void *unk)
{
    HRESULT r = CALL4(self, 5, f, e, o, unk);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, I_PAL);
    line("#%d.CreatePalette %lx -> %08lx #%d", ID(self), f, (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_dd_coop(void *self, HWND h, DWORD f)
{
    HRESULT r = CALL2(self, 20, h, f);
    line("#%d.SetCooperativeLevel %lx -> %08lx", ID(self), f, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dd_set_mode(void *self, DWORD w, DWORD h, DWORD bpp, DWORD rate, DWORD f)
{
    HRESULT r = CALL5(self, 21, w, h, bpp, rate, f);
    line("#%d.SetDisplayMode %lux%lux%lu -> %08lx", ID(self), w, h, bpp, (unsigned long)r);
    return r;
}

/* IDirectDraw v1 SetDisplayMode has 3 arguments (stdcall pops them): its own wrapper */
static HRESULT WINAPI w_dd1_set_mode(void *self, DWORD w, DWORD h, DWORD bpp)
{
    HRESULT r = CALL3(self, 21, w, h, bpp);
    line("#%d.SetDisplayMode %lux%lux%lu -> %08lx", ID(self), w, h, bpp, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_surf_blt(void *self, RECT *dr, void *src, RECT *sr, DWORD f, DDBLTFX *fx)
{
    HRESULT r = CALL5(self, 5, dr, src, sr, f, fx);
    line("#%d.Blt dst=%ld,%ld,%ld,%ld src=#%d %ld,%ld,%ld,%ld flags=%lx fill=%lx -> %08lx", ID(self),
         dr ? dr->left : -1, dr ? dr->top : -1, dr ? dr->right : -1, dr ? dr->bottom : -1, ID(src),
         sr ? sr->left : -1, sr ? sr->top : -1, sr ? sr->right : -1, sr ? sr->bottom : -1, f,
         fx && (f & DDBLT_COLORFILL) ? fx->dwFillColor : 0, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_surf_bltfast(void *self, DWORD x, DWORD y, void *src, RECT *sr, DWORD f)
{
    HRESULT r = CALL5(self, 7, x, y, src, sr, f);
    line("#%d.BltFast %lu,%lu src=#%d %ld,%ld,%ld,%ld flags=%lx -> %08lx", ID(self), x, y, ID(src),
         sr ? sr->left : -1, sr ? sr->top : -1, sr ? sr->right : -1, sr ? sr->bottom : -1, f, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_surf_flip(void *self, void *to, DWORD f)
{
    HRESULT r = CALL2(self, 11, to, f);
    own_frames++;
    line("#%d.Flip #%d %lx -> %08lx", ID(self), ID(to), f, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_surf_attached(void *self, DDSCAPS2 *c, void **o)
{
    HRESULT r = CALL2(self, 12, c, o);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, iface_of_obj(self));
    line("#%d.GetAttachedSurface %lx -> %08lx #%d", ID(self), c ? c->dwCaps : 0, (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_surf_add_attached(void *self, void *s)
{
    HRESULT r = CALL1(self, 3, s);
    line("#%d.AddAttachedSurface #%d -> %08lx", ID(self), ID(s), (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_surf_colorkey(void *self, DWORD f, DDCOLORKEY *k)
{
    HRESULT r = CALL2(self, 29, f, k);
    line("#%d.SetColorKey %lx %lx,%lx -> %08lx", ID(self), f, k ? k->dwColorSpaceLowValue : 0,
         k ? k->dwColorSpaceHighValue : 0, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_surf_clipper(void *self, void *c)
{
    HRESULT r = CALL1(self, 28, c);
    line("#%d.SetClipper #%d -> %08lx", ID(self), ID(c), (unsigned long)r);
    return r;
}

/* Lock: remember where the pixels are; Unlock: hash what was written */
#define MAX_LOCK 64
static struct { void *s; uint8_t *bits; LONG pitch; DWORD w, h, bpp; } locks[MAX_LOCK];

static HRESULT WINAPI w_surf_lock(void *self, RECT *rc, DDSURFACEDESC2 *d, DWORD f, HANDLE ev)
{
    HRESULT r = CALL4(self, 25, rc, d, f, ev);
    int i;
    if (SUCCEEDED(r) && d && !rc)
        for (i = 0; i < MAX_LOCK; i++)
            if (!locks[i].s) {
                locks[i].s = self;
                locks[i].bits = (uint8_t *)d->lpSurface;
                locks[i].pitch = d->lPitch;
                locks[i].w = d->dwWidth;
                locks[i].h = d->dwHeight;
                locks[i].bpp = d->ddpfPixelFormat.dwRGBBitCount;
                break;
            }
    line("#%d.Lock %s flags=%lx -> %08lx %lux%lu bpp=%lu", ID(self), rc ? "rect" : "all", f, (unsigned long)r,
         d ? d->dwWidth : 0, d ? d->dwHeight : 0, d ? d->ddpfPixelFormat.dwRGBBitCount : 0);
    return r;
}

static HRESULT WINAPI w_surf_unlock(void *self, RECT *rc)
{
    uint64_t h = 0;
    int i, found = 0;
    for (i = 0; i < MAX_LOCK; i++)
        if (locks[i].s == self) {
            DWORD y, row = locks[i].w * (locks[i].bpp / 8);
            for (y = 0; y < locks[i].h && locks[i].bits; y++)
                h = fnv(locks[i].bits + (size_t)y * locks[i].pitch, row, h);
            locks[i].s = NULL;
            found = 1;
            break;
        }
    {
        HRESULT r = CALL1(self, 32, rc);
        if (found)
            line("#%d.Unlock pixels=%016llx -> %08lx", ID(self), (unsigned long long)h, (unsigned long)r);
        else
            line("#%d.Unlock -> %08lx", ID(self), (unsigned long)r);
        return r;
    }
}

static HRESULT WINAPI w_d3d_create_device(void *self, REFCLSID g, void *surf, void **o, void *unk)
{
    HRESULT r = CALL4(self, 8, g, surf, o, unk);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, I_DEV3);
    line("#%d.CreateDevice {%08lx} #%d -> %08lx #%d", ID(self), g ? g->Data1 : 0, ID(surf), (unsigned long)r,
         o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_d3d_create_vp(void *self, void **o, void *unk)
{
    HRESULT r = CALL2(self, 6, o, unk);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, I_VP3);
    line("#%d.CreateViewport -> %08lx #%d", ID(self), (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_d3d_create_light(void *self, void **o, void *unk)
{
    HRESULT r = CALL2(self, 4, o, unk);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, I_LIGHT);
    line("#%d.CreateLight -> %08lx #%d", ID(self), (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_d3d_create_mat(void *self, void **o, void *unk)
{
    HRESULT r = CALL2(self, 5, o, unk);
    if (SUCCEEDED(r) && o && *o)
        wrap(*o, I_MAT3);
    line("#%d.CreateMaterial -> %08lx #%d", ID(self), (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

static HRESULT WINAPI w_dev_rs(void *self, DWORD s, DWORD v)
{
    HRESULT r = CALL2(self, 22, s, v);
    line("#%d.SetRenderState %lu %lx -> %08lx", ID(self), s, v, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_ls(void *self, DWORD s, DWORD v)
{
    HRESULT r = CALL2(self, 24, s, v);
    line("#%d.SetLightState %lu %lx -> %08lx", ID(self), s, v, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_transform(void *self, DWORD t, uint32_t *m)
{
    HRESULT r = CALL2(self, 25, t, m);
    if (m)
        line("#%d.SetTransform %lu %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x"
             " -> %08lx", ID(self), t, m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12],
             m[13], m[14], m[15], (unsigned long)r);
    else
        line("#%d.SetTransform %lu null -> %08lx", ID(self), t, (unsigned long)r);
    return r;
}

static uint32_t fvf_size(DWORD fvf)
{
    uint32_t n = 0;
    switch (fvf & D3DFVF_POSITION_MASK) {
    case D3DFVF_XYZ: n = 12; break;
    case D3DFVF_XYZRHW: n = 16; break;
    }
    if (fvf & D3DFVF_NORMAL) n += 12;
    if (fvf & D3DFVF_RESERVED1) n += 4;
    if (fvf & D3DFVF_DIFFUSE) n += 4;
    if (fvf & D3DFVF_SPECULAR) n += 4;
    return n + 8 * ((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT);
}

/* the vertices without D3DFVF_RESERVED1's dword, which nothing reads (the
 * game leaves it as the heap had it: v= differs between hosts, vr= not) */
static uint64_t fnv_vertices(const void *v, DWORD n, DWORD fvf)
{
    uint32_t size = fvf_size(fvf), res = (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW ? 16 : 12;
    uint64_t h = 0;
    DWORD i;
    if (fvf & D3DFVF_NORMAL)
        res += 12;
    for (i = 0; i < n; i++) {
        const uint8_t *p = (const uint8_t *)v + (size_t)i * size;
        if (fvf & D3DFVF_RESERVED1) {
            h = fnv(p, res, h);
            h = fnv(p + res + 4, size - res - 4, h);
        } else
            h = fnv(p, size, h);
    }
    return h;
}

static HRESULT WINAPI w_dev_draw(void *self, DWORD pt, DWORD fvf, void *v, DWORD n, DWORD f)
{
    uint64_t h = v ? fnv(v, n * fvf_size(fvf), 0) : 0, hr = v ? fnv_vertices(v, n, fvf) : 0;
    HRESULT r = CALL5(self, 28, pt, fvf, v, n, f);
    line("#%d.DrawPrimitive %lu fvf=%lx n=%lu flags=%lx v=%016llx vr=%016llx -> %08lx", ID(self), pt, fvf, n, f,
         (unsigned long long)h, (unsigned long long)hr, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_draw_idx(void *self, DWORD pt, DWORD fvf, void *v, DWORD n, WORD *ix, DWORD ni, DWORD f)
{
    uint64_t hv = v ? fnv(v, n * fvf_size(fvf), 0) : 0, hi = ix ? fnv(ix, ni * 2, 0) : 0;
    uint64_t hr = v ? fnv_vertices(v, n, fvf) : 0;
    HRESULT r = CALL7(self, 29, pt, fvf, v, n, ix, ni, f);
    line("#%d.DrawIndexedPrimitive %lu fvf=%lx n=%lu ni=%lu flags=%lx v=%016llx vr=%016llx i=%016llx -> %08lx", ID(self),
         pt, fvf, n, ni, f, (unsigned long long)hv, (unsigned long long)hr, (unsigned long long)hi, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_settex(void *self, DWORD st, void *t)
{
    HRESULT r = CALL2(self, 38, st, t);
    line("#%d.SetTexture %lu #%d -> %08lx", ID(self), st, ID(t), (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_tss(void *self, DWORD st, DWORD ty, DWORD v)
{
    HRESULT r = CALL3(self, 40, st, ty, v);
    line("#%d.SetTextureStageState %lu %lu %lx -> %08lx", ID(self), st, ty, v, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_cur_vp(void *self, void *vp)
{
    HRESULT r = CALL1(self, 12, vp);
    line("#%d.SetCurrentViewport #%d -> %08lx", ID(self), ID(vp), (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_dev_add_vp(void *self, void *vp)
{
    HRESULT r = CALL1(self, 5, vp);
    line("#%d.AddViewport #%d -> %08lx", ID(self), ID(vp), (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_vp_set2(void *self, D3DVIEWPORT2 *v)
{
    HRESULT r = CALL1(self, 17, v);
    if (v) {
        uint32_t c[6];          /* the six floats as bits */
        memcpy(c, &v->dvClipX, sizeof c);
        line("#%d.SetViewport2 %lu,%lu %lux%lu clip=%08x,%08x,%08x,%08x z=%08x,%08x -> %08lx", ID(self), v->dwX,
             v->dwY, v->dwWidth, v->dwHeight, c[0], c[1], c[2], c[3], c[4], c[5], (unsigned long)r);
    }
    return r;
}

static HRESULT WINAPI w_vp_clear2(void *self, DWORD n, D3DRECT *rc, DWORD f, DWORD col, DWORD z, DWORD sten)
{
    HRESULT r = CALL6(self, 20, n, rc, f, col, z, sten);
    line("#%d.Clear2 n=%lu %ld,%ld,%ld,%ld flags=%lx color=%08lx z=%08lx -> %08lx", ID(self), n,
         rc ? rc->x1 : -1, rc ? rc->y1 : -1, rc ? rc->x2 : -1, rc ? rc->y2 : -1, f, col, z, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_vp_add_light(void *self, void *l)
{
    HRESULT r = CALL1(self, 13, l);
    line("#%d.AddLight #%d -> %08lx", ID(self), ID(l), (unsigned long)r);
    return r;
}

static void dwords(char *buf, size_t len, const void *p, int n)
{
    const uint32_t *d = (const uint32_t *)p;
    size_t at = 0;
    int i;
    buf[0] = 0;
    for (i = 0; i < n && at + 10 < len; i++)
        at += snprintf(buf + at, len - at, "%s%08x", i ? "," : "", d[i]);
}

static HRESULT WINAPI w_light_set(void *self, D3DLIGHT2 *l)
{
    char buf[400];
    HRESULT r = CALL1(self, 4, l);
    dwords(buf, sizeof buf, l, l ? (int)(l->dwSize / 4) : 0);
    line("#%d.SetLight %s -> %08lx", ID(self), buf, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_mat_set(void *self, D3DMATERIAL *m)
{
    char buf[400];
    HRESULT r = CALL1(self, 3, m);
    dwords(buf, sizeof buf, m, m ? (int)(m->dwSize / 4) : 0);
    line("#%d.SetMaterial %s -> %08lx", ID(self), buf, (unsigned long)r);
    return r;
}

static HRESULT WINAPI w_tex_load(void *self, void *src)
{
    HRESULT r = CALL1(self, 5, src);
    line("#%d.Load #%d -> %08lx", ID(self), ID(src), (unsigned long)r);
    return r;
}

static void *typed_for(int iface, int slot)
{
    if (slot == 0)
        return (void *)w_qi;
    if (slot == 2)
        return (void *)w_release;
    switch (iface) {
    case I_DD: case I_DD2: case I_DD4:
        switch (slot) {
        case 4: return (void *)w_dd_create_clipper;
        case 5: return (void *)w_dd_create_palette;
        case 6: return (void *)w_dd_create_surface;
        case 20: return (void *)w_dd_coop;
        case 21: return iface == I_DD ? (void *)w_dd1_set_mode : (void *)w_dd_set_mode;
        }
        break;
    case I_SURF: case I_SURF4:
        switch (slot) {
        case 3: return (void *)w_surf_add_attached;
        case 5: return (void *)w_surf_blt;
        case 7: return (void *)w_surf_bltfast;
        case 11: return (void *)w_surf_flip;
        case 12: return (void *)w_surf_attached;
        case 25: return (void *)w_surf_lock;     /* v1's DDSURFACEDESC has v4's layout up to ddsCaps (0x68) */
        case 28: return (void *)w_surf_clipper;
        case 29: return (void *)w_surf_colorkey;
        case 32: return (void *)w_surf_unlock;   /* v1 Unlock takes a pointer: one argument either way */
        }
        break;
    case I_D3D3:
        switch (slot) {
        case 4: return (void *)w_d3d_create_light;
        case 5: return (void *)w_d3d_create_mat;
        case 6: return (void *)w_d3d_create_vp;
        case 8: return (void *)w_d3d_create_device;
        }
        break;
    case I_DEV3:
        switch (slot) {
        case 5: return (void *)w_dev_add_vp;
        case 12: return (void *)w_dev_cur_vp;
        case 22: return (void *)w_dev_rs;
        case 24: return (void *)w_dev_ls;
        case 25: return (void *)w_dev_transform;
        case 28: return (void *)w_dev_draw;
        case 29: return (void *)w_dev_draw_idx;
        case 38: return (void *)w_dev_settex;
        case 40: return (void *)w_dev_tss;
        }
        break;
    case I_VP3:
        switch (slot) {
        case 13: return (void *)w_vp_add_light;
        case 17: return (void *)w_vp_set2;
        case 20: return (void *)w_vp_clear2;
        }
        break;
    case I_LIGHT:
        if (slot == 4) return (void *)w_light_set;
        break;
    case I_MAT3:
        if (slot == 3) return (void *)w_mat_set;
        break;
    case I_TEX2:
        if (slot == 5) return (void *)w_tex_load;
        break;
    }
    return NULL;
}

/* ------------------------------------------------------------ setup and exports */
static HMODULE real;

static FARPROC real_proc(const char *name)
{
    if (!real) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, sizeof path);
        lstrcatA(path, "\\ddraw.dll");
        real = LoadLibraryA(path);
    }
    return real ? GetProcAddress(real, name) : NULL;
}

static void install(void)
{
    char dir[MAX_PATH], path[MAX_PATH + 16], steps[64];
    InitializeCriticalSection(&lock);
    if (!GetEnvironmentVariableA("SR2H_OUT", dir, sizeof dir))
        return;
    if (GetEnvironmentVariableA("SR2D_STEPS", steps, sizeof steps)) {
        unsigned a = 0, b = 0;
        if (sscanf(steps, "%u:%u", &a, &b) == 2) {
            from_step = a;
            to_step = b;
        }
    }
    thunks = (uint8_t *)VirtualAlloc(NULL, MAX_REC * THUNK, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    snprintf(path, sizeof path, "%s\\ddraw.txt", dir);
    if (!thunks || !(out = fopen(path, "w")))
        return;
    setvbuf(out, NULL, _IOFBF, 1 << 20);
    fprintf(out, "# ddrec 3 steps=%u:%u\n", from_step, to_step);
}

/* signatures as in <ddraw.h> */
__declspec(dllexport) HRESULT WINAPI DirectDrawCreate(GUID *g, LPDIRECTDRAW *o, IUnknown *unk)
{
    HRESULT (WINAPI *f)(GUID *, LPDIRECTDRAW *, IUnknown *) =
        (HRESULT (WINAPI *)(GUID *, LPDIRECTDRAW *, IUnknown *))real_proc("DirectDrawCreate");
    HRESULT r = f ? f(g, o, unk) : E_FAIL;
    if (out && SUCCEEDED(r) && o && *o)
        wrap(*o, I_DD);
    line("DirectDrawCreate -> %08lx #%d", (unsigned long)r, o ? ID(*o) : 0);
    return r;
}

__declspec(dllexport) HRESULT WINAPI DirectDrawCreateEx(GUID *g, LPVOID *o, REFIID iid, IUnknown *unk)
{
    HRESULT (WINAPI *f)(GUID *, LPVOID *, REFIID, IUnknown *) =
        (HRESULT (WINAPI *)(GUID *, LPVOID *, REFIID, IUnknown *))real_proc("DirectDrawCreateEx");
    return f ? f(g, o, iid, unk) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, LPVOID ctx)
{
    HRESULT (WINAPI *f)(LPDDENUMCALLBACKA, LPVOID) = (HRESULT (WINAPI *)(LPDDENUMCALLBACKA, LPVOID))real_proc("DirectDrawEnumerateA");
    HRESULT r = f ? f(cb, ctx) : E_FAIL;
    line("DirectDrawEnumerateA -> %08lx", (unsigned long)r);
    return r;
}

__declspec(dllexport) HRESULT WINAPI DirectDrawEnumerateExA(LPDDENUMCALLBACKEXA cb, LPVOID ctx, DWORD fl)
{
    HRESULT (WINAPI *f)(LPDDENUMCALLBACKEXA, LPVOID, DWORD) =
        (HRESULT (WINAPI *)(LPDDENUMCALLBACKEXA, LPVOID, DWORD))real_proc("DirectDrawEnumerateExA");
    return f ? f(cb, ctx, fl) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DirectDrawCreateClipper(DWORD fl, LPDIRECTDRAWCLIPPER *o, IUnknown *unk)
{
    HRESULT (WINAPI *f)(DWORD, LPDIRECTDRAWCLIPPER *, IUnknown *) =
        (HRESULT (WINAPI *)(DWORD, LPDIRECTDRAWCLIPPER *, IUnknown *))real_proc("DirectDrawCreateClipper");
    return f ? f(fl, o, unk) : E_FAIL;
}

__declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}

__declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID c, REFIID i, void **o)
{
    HRESULT (WINAPI *f)(REFCLSID, REFIID, void **) = (HRESULT (WINAPI *)(REFCLSID, REFIID, void **))real_proc("DllGetClassObject");
    return f ? f(c, i, o) : E_FAIL;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        self_module = inst;
        install();
    } else if (reason == DLL_PROCESS_DETACH && out) {
        fflush(out);
    }
    return TRUE;
}
