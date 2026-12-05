/* MGameD3D/state.c — MGameD3D's state methods each object's draw calls (owner, 2026-11-16: the
 * small lifted methods): the texture, three render states and the projection, each through the
 * Direct3D device [BASE+0x12564]. Spec: docs/game/hle/MGameD3D/state.md. When the device is src/dx6's
 * own (and no ddraw record runs) its method's work is called straight away (SetRenderState:
 * d3d_render_state; SetTexture stage 0: dx6_set_texture0; SetTransform: d3d_transform), DD_OK, as
 * 0x10005170 / 0x10005dd0 do (draw.c); else declined before anything is written. The frame's
 * pushes are the lifted code's; registers and flags as it leaves them.
 * Part of MGameD3D_hle.c, included there: one translation unit per module, never compiled alone. */

static int d3d_own(uint32_t *dev)
{
    *dev = MEM32(BASE_MGameD3D + 0x12564u);
    return *dev && MEM32(*dev) == dx6_device_vtable() && !dx6_recording();
}

/* a SetRenderState(dev, state, value) call from E, its three pushes below E (ret 0xc) */
static void d3d_rs_call(uint32_t E, uint32_t dev, uint32_t state, uint32_t value)
{
    MEM32(E - 4) = value, MEM32(E - 8) = state, MEM32(E - 0xc) = dev, MEM32(E - 0x10) = RECOMP_RETADDR;
    d3d_render_state(state, value);
    g_eax = 0;
}

/* MGameD3D:0x10005360 (this, t) ret 8: the texture t (an index into the table [BASE+0x12580], or
 * none with bit 31): the same as [BASE+0x11224] → [BASE+0x11fc4] = eax = 0; else the device's
 * SetTexture(0, the table's entry or 0), its result to [BASE+0x11fc4], [BASE+0x11224] = t, the
 * texture count [BASE+0x12d6c] + 1 (ecx; inc: the carry as left). esi kept (push/pop). */
static int hle_5360(void)
{
    const uint32_t B = BASE_MGameD3D, sp = g_esp, t = MEM32(sp + 8);
    uint32_t dev;
    if (MEM32(sp) != RECOMP_RETADDR || !d3d_own(&dev))
        return 0;
    MEM32(sp - 4) = g_esi;                      /* push esi */
    hle_touch(B + 0x11FC4u, 4);
    if (t == MEM32(B + 0x11224u)) {
        MEM32(B + 0x11FC4u) = 0;
        g_eax = 0;
        hle_flags_test(0);                      /* xor eax, eax */
        g_esp = sp + 0xC;
        return 1;
    }
    const uint32_t E = sp - 4;
    uint32_t obj = 0;
    if (!(t & 0x80000000u)) {
        obj = MEM32(MEM32(B + 0x12580u) + t * 4u);
        g_edx = MEM32(dev);
    }
    MEM32(E - 4) = obj, MEM32(E - 8) = 0, MEM32(E - 0xc) = dev, MEM32(E - 0x10) = RECOMP_RETADDR;
    hle_flags_test(t & 0x80000000u);            /* test esi, 0x80000000 */
    dx6_set_texture0(obj);
    g_eax = 0;
    const uint32_t n = MEM32(B + 0x12D6Cu);
    hle_touch(B + 0x11224u, 4);
    hle_touch(B + 0x12D6Cu, 4);
    MEM32(B + 0x11224u) = t, MEM32(B + 0x11FC4u) = 0, MEM32(B + 0x12D6Cu) = n + 1;
    g_ecx = n + 1;
    g_flag_k = FK_INC, g_flag_a = n, g_flag_b = 1;
    g_esp = sp + 0xC;
    return 1;
}

/* A render state cached at [BASE+cache] (this, v) ret 8: the same → [BASE+0x11fc4] = eax = 0, ecx 0
 * (xor), the flags of that xor; else the state count [BASE+0x12d68] + 1 (inc: the carry 0 after the
 * xor), the cache = v, SetRenderState(state, v), its result to [BASE+0x11fc4]; ecx the device, edx
 * its vtable. MGameD3D:0x100054e0 (0x1b ALPHABLENDENABLE, [BASE+0x11234]), 0x10005490 (0x1d,
 * [BASE+0x11230]), 0x10005760 (0x1c FOGENABLE, [BASE+0x11244]), 0x10005580 (0x29 COLORKEYENABLE,
 * [BASE+0x11238]). */
static int rs_cached(uint32_t cache, uint32_t state)
{
    const uint32_t B = BASE_MGameD3D, sp = g_esp, v = MEM32(sp + 8);
    uint32_t dev;
    if (MEM32(sp) != RECOMP_RETADDR || !d3d_own(&dev))
        return 0;
    hle_touch(B + 0x11FC4u, 4);
    if (v == MEM32(B + cache)) {
        MEM32(B + 0x11FC4u) = 0;
        g_ecx = 0, g_eax = 0;
        hle_flags_test(0);
        g_esp = sp + 0xC;
        return 1;
    }
    const uint32_t n = MEM32(B + 0x12D68u);
    hle_touch(B + 0x12D68u, 4);
    hle_touch(B + cache, 4);
    MEM32(B + 0x12D68u) = n + 1, MEM32(B + cache) = v;
    g_flag_k = FK_INC, g_flag_a = n, g_flag_b = 1, g_flag_cf = 0;
    g_ecx = dev, g_edx = MEM32(dev);
    d3d_rs_call(sp, dev, state, v);
    MEM32(B + 0x11FC4u) = 0;
    g_esp = sp + 0xC;
    return 1;
}
static int hle_54e0(void) { return rs_cached(0x11234u, 0x1Bu); }
static int hle_5490(void) { return rs_cached(0x11230u, 0x1Du); }
static int hle_5760(void) { return rs_cached(0x11244u, 0x1Cu); }
static int hle_5580(void) { return rs_cached(0x11238u, 0x29u); }

/* MGameD3D:0x10005a40 (this, v) ret 8: render state 0x16 (CULLMODE) cached at [BASE+0x11258]: the
 * same → as above; else the count + 1, the cache = v, SetRenderState(0x16, v == 0x64 ? 2 : v ? 3 :
 * 1), its result to [BASE+0x11fc4]; the flags of cmp v, 0x64. */
static int hle_5a40(void)
{
    const uint32_t B = BASE_MGameD3D, sp = g_esp, v = MEM32(sp + 8);
    uint32_t dev;
    if (MEM32(sp) != RECOMP_RETADDR || !d3d_own(&dev))
        return 0;
    hle_touch(B + 0x11FC4u, 4);
    if (v == MEM32(B + 0x11258u)) {
        MEM32(B + 0x11FC4u) = 0;
        g_ecx = v, g_eax = 0;
        hle_flags_test(0);
        g_esp = sp + 0xC;
        return 1;
    }
    hle_touch(B + 0x12D68u, 4);
    hle_touch(B + 0x11258u, 4);
    MEM32(B + 0x12D68u) += 1;
    MEM32(B + 0x11258u) = v;
    const uint32_t mode = v == 0x64u ? 2u : v ? 3u : 1u;
    g_flag_k = FK_CMP, g_flag_a = v, g_flag_b = 0x64, g_flag_cf = (uint32_t)(v < 0x64u);
    g_ecx = dev, g_edx = MEM32(dev);
    d3d_rs_call(sp, dev, 0x16, mode);
    MEM32(B + 0x11FC4u) = 0;
    g_esp = sp + 0xC;
    return 1;
}

/* MGameD3D:0x10005530 (this, a, b) ret 0xc: SetRenderState(0x13, a) (SRCBLEND), its result to
 * [BASE+0x11fc4]; when not negative, the count [BASE+0x12d68] + 2 and SetRenderState(0x14, b)
 * (DESTBLEND), its result to [BASE+0x11fc4]. eax 0, ecx the vtable, edx b; the flags of the add. */
static int hle_5530(void)
{
    const uint32_t B = BASE_MGameD3D, sp = g_esp, a = MEM32(sp + 8), b = MEM32(sp + 0xC);
    uint32_t dev;
    if (MEM32(sp) != RECOMP_RETADDR || !d3d_own(&dev))
        return 0;
    hle_touch(B + 0x11FC4u, 4);
    hle_touch(B + 0x12D68u, 4);
    d3d_rs_call(sp, dev, 0x13, a);
    MEM32(B + 0x11FC4u) = 0;
    const uint32_t n = MEM32(B + 0x12D68u);
    MEM32(B + 0x12D68u) = n + 2;
    g_flag_k = FK_ADD, g_flag_a = n, g_flag_b = 2, g_flag_cf = (uint32_t)(n + 2u < n);
    d3d_rs_call(sp, dev, 0x14, b);
    MEM32(B + 0x11FC4u) = 0;
    g_ecx = MEM32(dev), g_edx = b;
    g_esp = sp + 0x10;
    return 1;
}

/* MGameD3D:0x10005d90 (this, m) ret 8: SetTransform(3 PROJECTION, m) (m null: nothing); eax 0,
 * ecx the vtable, edx m; the flags as the caller left them. */
static int hle_5d90(void)
{
    const uint32_t sp = g_esp, m = MEM32(sp + 8);
    uint32_t dev;
    if (MEM32(sp) != RECOMP_RETADDR || !d3d_own(&dev))
        return 0;
    MEM32(sp - 4) = m, MEM32(sp - 8) = 3, MEM32(sp - 0xc) = dev, MEM32(sp - 0x10) = RECOMP_RETADDR;
    if (m) {
        float f[16];
        memcpy(f, (const void *)ADDR(m), sizeof f);
        d3d_transform(3u, f);
    }
    g_eax = 0, g_ecx = MEM32(dev), g_edx = m;
    g_esp = sp + 0xC;
    return 1;
}

/* MGameD3D:0x10004f00 (this, fvf, flags) ret 0xc, the device's +0x94: the vertex format and the
 * draw flags kept ([BASE+0x1121c], [BASE+0x11220]: what 0x10005170 draws with), result 0; eax 0
 * (xor), ecx the flags */
static int hle_4f00(void)
{
    const uint32_t B = BASE_MGameD3D, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t fvf = MEM32(sp + 8), fl = MEM32(sp + 0xC);
    hle_touch(B + 0x1121Cu, 8);
    hle_touch(B + 0x11FC4u, 4);
    MEM32(B + 0x1121Cu) = fvf, MEM32(B + 0x11220u) = fl, MEM32(B + 0x11FC4u) = 0;
    g_eax = 0, g_ecx = fl;
    hle_flags_test(0);
    g_esp = sp + 0x10;
    return 1;
}
