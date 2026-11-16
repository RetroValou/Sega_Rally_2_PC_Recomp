/* MGameGL/faces.c — a model of four-vertex faces lit vertex by vertex (0x1000cf30), with its
 * per-vertex routine 0x1000de00 and the directional lighting 0x1000c960 run natively.
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). Spec: docs/game/hle/MGameGL/faces.md. */

/* MGameGL:0x1000c960 (vertex) -> a packed colour: the vertex normal (+0xc..+0x14) and the face's
 * normal ([BASE + 0x129e4] + 0x10..+0x18) dotted with the light [BASE + 0x1288c], blended by the
 * parameters' +0x38 (the vertex's by [BASE + 0x113f0] - it), plus +0x34, masked by BASE + 0x113e0's
 * first word, minus +0xc, times +0x1c, broadcast, plus the four bases +0x0, floored by +0x10's
 * four (maxps), three converted (cvtss2si) and packed with +0x30. The parameters at [BASE +
 * 0x129ac]. Its frame: ebp at sp-4, esi at sp-8, ebx at sp-0xc. Leaves xmm0 the four lanes,
 * xmm1 lane 1 and xmm2 lane 2 in all four, xmm3 the vertex's weight, xmm4 the face's term, xmm5
 * and xmm6 the face's products (upper lanes 0); eax the colour (the flags of its last or), ecx
 * the third channel with +0x30, edx +0x30. sp: its return slot. */
static void c960_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4);
    MEM32(sp - 4) = g_ebp, MEM32(sp - 8) = g_esi, MEM32(sp - 0xc) = g_ebx;
    const uint32_t l = MEM32(B + 0x1288Cu), f = MEM32(B + 0x129E4u), q = MEM32(B + 0x129ACu);
    float x0 = hle_f32(v + 0xc) * hle_f32(l);
    const float x1 = hle_f32(v + 0x10) * hle_f32(l + 4), x2 = hle_f32(v + 0x14) * hle_f32(l + 8);
    float x4 = hle_f32(f + 0x10) * hle_f32(l);
    const float x5 = hle_f32(f + 0x14) * hle_f32(l + 4), x6 = hle_f32(f + 0x18) * hle_f32(l + 8);
    x0 = x0 + x1;
    x0 = x0 + x2;
    const float x3 = hle_f32(B + 0x113F0u) - hle_f32(q + 0x38);
    x0 = x0 * x3;
    x4 = x4 + x5;
    x4 = x4 + x6;
    x4 = x4 * hle_f32(q + 0x38);
    x0 = x0 + x4;
    x0 = x0 + hle_f32(q + 0x34);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= MEM32(B + 0x113E0u);                   /* andps: lanes 1-3 are 0 */
    memcpy(&x0, &u, 4);
    x0 = x0 - hle_f32(q + 0xc);
    x0 = x0 * hle_f32(q + 0x1c);
    xmm_t r;
    for (int k = 0; k < 4; k++) {
        const float a = (float)(x0 + hle_f32(q + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(a, hle_f32(q + 0x10 + 4u * (uint32_t)k));
    }
    const uint32_t edx = MEM32(q + 0x30);
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]), b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    const uint32_t col = (a << 16) | (c | edx) | (b << 8);
    g_xmm[0] = r;
    for (int k = 0; k < 4; k++)
        g_xmm[1].u32[k] = r.u32[1], g_xmm[2].u32[k] = r.u32[2];
    g_xmm[3] = ss(x3), g_xmm[4] = ss(x4), g_xmm[5] = ss(x5), g_xmm[6] = ss(x6);
    g_eax = col, g_ecx = c | edx, g_edx = edx;  /* ebx, esi, ebp popped back */
    hle_flags_test(col);
}

/* MGameGL:0x1000c680 (vertex) -> a packed colour (the specular): the vertex normal dotted with the
 * second light [BASE + 0x12880], plus [BASE + 0x113b0], times the parameters' +0x2c, broadcast,
 * plus their four +0x20.., floored by BASE + 0x129b0's four (maxps), three converted and packed
 * (no +0x30). No frame of its own. Leaves xmm0 the four lanes, xmm1 lane 1 and xmm2 lane 2 in all
 * four; eax the colour (the flags of its last or), edx the second channel shifted, ecx the third.
 * sp: its return slot. */
static void c680_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), l = MEM32(B + 0x12880u), q = MEM32(B + 0x129ACu);
    float x0 = hle_f32(v + 0xc) * hle_f32(l);
    const float x1 = hle_f32(v + 0x10) * hle_f32(l + 4), x2 = hle_f32(v + 0x14) * hle_f32(l + 8);
    x0 = x0 + x1;
    x0 = x0 + x2;
    x0 = x0 + hle_f32(B + 0x113B0u);
    x0 = x0 * hle_f32(q + 0x2c);
    xmm_t r;
    for (int k = 0; k < 4; k++) {
        const float a = (float)(x0 + hle_f32(q + 0x20 + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(a, hle_f32(B + 0x129B0u + 4u * (uint32_t)k));
    }
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]), b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    const uint32_t col = (a << 16) | c | (b << 8);
    g_xmm[0] = r;
    for (int k = 0; k < 4; k++)
        g_xmm[1].u32[k] = r.u32[1], g_xmm[2].u32[k] = r.u32[2];
    g_eax = col, g_edx = b << 8, g_ecx = c;
    hle_flags_test(col);
}

/* the parameters' own routine m on the vertex at [slot + 4] (slot: its return slot), as the lifted
 * function leaves the machine: 0x1000c960, 0x1000c5f0, or 0x1000c830 (push edi; push esi;
 * 0x1000c700 on the caller's esi and edi) */
static void method_at(uint32_t m, uint32_t slot)
{
    const uint32_t B = BASE_MGameGL;
    if (m == B + 0xC960u)
        c960_at(slot);
    else if (m == B + 0xC5F0u)
        c5f0_at(slot);
    else
        c830_at(slot);
}

static int method_known(uint32_t m)
{
    const uint32_t B = BASE_MGameGL;
    return m == B + 0xC960u || m == B + 0xC5F0u || m == B + 0xC830u;
}

/* MGameGL:0x1000de30 (vertex, out): the parameters' own routine on the vertex, its eax at
 * out+0x10; 0x1000c680 on the vertex, its eax at out+0x14. Its frame: ebx pushed at sp-4, the
 * vertex at sp-0xc for both calls; the flags of `add esp, 8`, ebx popped. */
static void de30_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), out = MEM32(sp + 8);
    const uint32_t ebx0 = g_ebx, q = MEM32(B + 0x129ACu);
    MEM32(sp - 4) = ebx0;
    g_ebx = v, g_eax = q;
    MEM32(sp - 0xc) = v;
    MEM32(sp - 0x10) = RECOMP_RETADDR;
    method_at(MEM32(q + 0x3c), sp - 0x10);
    g_edx = v, g_ebx = out;
    hle_touch(out + 0x10, 8);
    MEM32(out + 0x10) = g_eax;
    MEM32(sp - 0xc) = v;
    MEM32(sp - 0x10) = RECOMP_RETADDR;
    c680_at(sp - 0x10);
    MEM32(out + 0x14) = g_eax;
    g_flag_k = FK_ADD, g_flag_a = sp - 0xc, g_flag_b = 8, g_flag_cf = (uint32_t)(sp - 4 < sp - 0xc);
    g_ebx = ebx0;
}

/* MGameGL:0x1000de00 (vertex, out): the parameters' own routine ([[BASE + 0x129ac] + 0x3c], here
 * 0x1000c960, 0x1000c5f0 or 0x1000c830, the caller checked) on the vertex; its eax at out+0x10, 0 at
 * out+0x14. Its frame: the vertex at sp-0xc, edi at sp-4; the flags of `add esp, 0xc`. */
static void de00_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), out = MEM32(sp + 8);
    const uint32_t q = MEM32(B + 0x129ACu), m = MEM32(q + 0x3c);
    (void)B;
    g_eax = q, g_edx = v;
    MEM32(sp - 0xc) = v;
    MEM32(sp - 0x10) = RECOMP_RETADDR;
    method_at(m, sp - 0x10);
    MEM32(sp - 4) = g_edi;
    g_edx = out;
    hle_touch(out + 0x10, 8);
    MEM32(out + 0x10) = g_eax, MEM32(out + 0x14) = 0;
    g_flag_k = FK_ADD, g_flag_a = sp - 0xc, g_flag_b = 0xc, g_flag_cf = (uint32_t)(sp < sp - 0xc);
}

/* MGameGL:0x1000cf30 (model), cdecl: for each of its faces (+0x10 of them, 32 bytes each from
 * +4: four vertex indices, a normal at +0x10, a parameter block's index at +0x1c), unless the
 * back-face test is on ([BASE + 0x113f4]) and the normal's view z ([BASE + 0x12c68]'s third
 * column) is above [BASE + 0x113f0 + 8]: [0x100129ac] its parameters ([BASE + 0x128f0] + 64
 * index), [0x100129e4] the face; its four vertices (16 bytes from the model's vertices [model],
 * 32 each, by index) with their texture coordinates (8 bytes each from +0x18's 32 a face) at
 * [BASE + 0x12920] onwards, 32 bytes each; the per-vertex routine [BASE + 0x129f0] on each
 * pair; the counts [0x10012918] += 4 and [0x10012914] += 6. Run here when that routine is
 * 0x1000de00 or 0x1000de30 and every face's parameters' routine is 0x1000c960, 0x1000c5f0 or 0x1000c830 (declined
 * otherwise: the lifted function). Its frame: ebp at sp-4, edi sp-8, esi sp-0xc, ebx sp-0x10,
 * the face count pushed at sp-0x14, the calls' arguments below. */
static int hle_cf30(void)
{
    LP_READ(5);
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t model = MEM32(sp + 4), n = MEM32(model + 0x10);
    static unsigned long seen, declined_fn, declined_m;
    static uint32_t last_fn, last_m;
    if (!(++seen & 4095))
        fprintf(stderr, "[hle] MGameGL 0x1000cf30: %lu calls, declined %lu (per-vertex routine, last 0x%08x), %lu (a face's routine, last 0x%08x)\n",
                seen, declined_fn, last_fn, declined_m, last_m);
    if (!n)
        return 0;
    const uint32_t fn = MEM32(B + 0x129F0u);
    if (fn != B + 0xDE00u && fn != B + 0xDE30u) {
        declined_fn++, last_fn = fn;
        return 0;
    }
    void (*vertex_at)(uint32_t) = fn == B + 0xDE00u ? de00_at : de30_at;
    const uint32_t faces = MEM32(model + 4), pblk = MEM32(B + 0x128F0u);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t m = MEM32(pblk + 64u * MEM32(faces + 32u * i + 0x1c) + 0x3c);
        if (!method_known(m)) {
            declined_m++, last_m = m;
            return 0;
        }
    }
    const uint32_t ebp0 = g_ebp, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = ebp0;                       /* push ebp; mov ebp, esp; sub esp, 0xc; the three saved */
    MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
    g_ebp = sp - 4;
    uint32_t edi = MEM32(B + 0x12920u), ebx = faces, esi = MEM32(model + 0x18), ecx = n;
    const uint32_t verts = MEM32(model);
    g_ecx = MEM32(model + 0x10);
    hle_touch(B + 0x129F4u, 4);
    MEM32(B + 0x129F4u) = verts;
    const uint32_t s = sp - 0x14;               /* the pushed count */
    uint32_t cf = 0;
    for (;;) {
        MEM32(s) = ecx;
        g_eax = MEM32(B + 0x113F4u);
        int culled = 0;
        if (g_eax) {
            const uint32_t mx = MEM32(B + 0x12C68u);
            g_eax = mx;
            xmm_t a = ss(hle_f32(mx + 8) * hle_f32(ebx + 0x10));
            const xmm_t b = ss(hle_f32(mx + 0x18) * hle_f32(ebx + 0x14));
            const xmm_t c = ss(hle_f32(mx + 0x28) * hle_f32(ebx + 0x18));
            a.f32[0] = a.f32[0] + b.f32[0];
            a.f32[0] = a.f32[0] + c.f32[0];
            g_xmm[0] = a, g_xmm[1] = b, g_xmm[2] = c;
            comi(a.f32[0], hle_f32(B + 0x113F8u));
            culled = g_flag_a == 0;             /* ja */
        }
        if (!culled) {
            hle_touch(B + 0x129ACu, 4), hle_touch(B + 0x129E4u, 4);
            MEM32(B + 0x129ACu) = (MEM32(ebx + 0x1c) << 6) + pblk;
            MEM32(B + 0x129E4u) = ebx;
            g_ebx = ebx, g_esi = esi;
            for (int h = 0; h < 2; h++) {       /* the two pairs */
                const uint32_t va = (MEM32(ebx + 8u * (uint32_t)h) << 5) + verts;
                const uint32_t vc = (MEM32(ebx + 8u * (uint32_t)h + 4) << 5) + verts;
                const uint32_t out1 = edi + 0x20;
                g_xmm[0] = ld4(va);
                memcpy(&g_xmm[1], (const void *)ADDR(esi + 0x10u * (uint32_t)h), 8);       /* movlps */
                g_xmm[2] = ld4(vc);
                memcpy(&g_xmm[3], (const void *)ADDR(esi + 0x10u * (uint32_t)h + 8), 8);
                hle_touch(edi, 64);
                memcpy((void *)ADDR(edi), &g_xmm[0], 16);
                memcpy((void *)ADDR(edi + 0x18), &g_xmm[1], 8);
                memcpy((void *)ADDR(out1), &g_xmm[2], 16);
                memcpy((void *)ADDR(out1 + 0x18), &g_xmm[3], 8);
                g_eax = va, g_ecx = vc, g_edx = out1, g_edi = edi;
                MEM32(s - 4) = out1, MEM32(s - 8) = vc, MEM32(s - 0xc) = edi, MEM32(s - 0x10) = va;
                MEM32(s - 0x14) = RECOMP_RETADDR;
                vertex_at(s - 0x14);            /* (va, edi) */
                MEM32(s - 0xc) = RECOMP_RETADDR;
                vertex_at(s - 0xc);             /* add esp, 8: (vc, out1) */
                edi += 0x40;
            }
            g_edi = edi;
            const uint32_t nv = MEM32(B + 0x12918u) + 4, ni = MEM32(B + 0x12914u) + 6;
            hle_touch(B + 0x12914u, 8);
            MEM32(B + 0x12918u) = nv, MEM32(B + 0x12914u) = ni;
            g_eax = nv, g_ecx = ni;
        }
        cf = (uint32_t)(esi + 0x20 < esi);
        ebx += 0x20, esi += 0x20;
        if (!--ecx)
            break;
    }
    g_ecx = 0;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
    g_ebx = ebx0, g_esi = esi0, g_edi = edi0, g_ebp = ebp0;
    g_esp = sp + 4;
    return 1;
}
