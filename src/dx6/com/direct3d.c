/* com/direct3d.c — IDirect3DTexture2, IDirect3DLight, IDirect3DMaterial3,
 * IDirect3DViewport3, IDirect3DDevice3, IDirect3D3.
 * Part of dx6.c, included there in its place (one translation unit: dx6.c's
 * static state and ENTRY tables are shared); never compiled alone. */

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
/* SetTexture's work for stage 0 (src/hle's MGameD3D 0x10005360 calls it when the device is this
 * one and no ddraw record runs): a texture object's surface current, else none */
void dx6_set_texture0(uint32_t t)
{
    if (t && MEM32(t + O_KIND) != K_TEX) {
        uint32_t step = 0, frame = 0;
        if (dx6_now)
            dx6_now(&step, &frame);
        fprintf(stderr, "[dx6] step %u: SetTexture of #%d, kind %u (not a texture): no texture\n", step, ID(t),
                MEM32(t + O_KIND));
        t = 0;
    }
    d3d_texture(t ? MEM32(t + T_SURF) : 0);
}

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

