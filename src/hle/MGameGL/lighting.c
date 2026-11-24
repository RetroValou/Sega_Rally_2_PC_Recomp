/* MGameGL/lighting.c — vertex lighting: the directional colour (0x1000c5f0) and its
 * kinds (0x1000c850, 0x1000c870, 0x1000c700; 0x1000c810, 0x1000c830, 0x1000c840
 * reached from the vertex loop), the point lights (0x1000c2d0).
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* MGameGL:0x1000c5f0 (vertex) -> a packed colour, 0x00RRGGBB-like: a lit
 * intensity per channel. The vertex's normal (+0xc, +0x10, +0x14) dotted with
 * the light direction at [BASE + 0x1288c], plus the parameters' +0x34, its
 * absolute value (the mask at BASE + 0x113a0), minus +0xc, times +0x1c; that
 * value broadcast, plus the parameters' four bases (+0x0..), floored by their
 * four minima (+0x10..), and the first three converted to integers and packed
 * with the parameters' +0x30 (the parameters at [BASE + 0x129ac]). `sp` is esp
 * at its entry. */
static void c5f0_at(uint32_t sp)
{
    const uint32_t v = MEM32(sp + 4);
    MEM32(sp - 4) = g_ebx;                       /* push ebx */
    const uint32_t l = MEM32(BASE_MGameGL + 0x1288Cu), q = MEM32(BASE_MGameGL + 0x129ACu);
    float x0 = hle_f32(v + 0xc) * hle_f32(l);
    const float x1 = hle_f32(v + 0x10) * hle_f32(l + 4);
    const float x2 = hle_f32(v + 0x14) * hle_f32(l + 8);
    x0 = x0 + x1;
    x0 = x0 + x2;
    x0 = x0 + hle_f32(q + 0x34);
    xmm_t m;                                     /* andps: lanes 1-3 are 0 after movss */
    memcpy(&m, (const void *)ADDR(BASE_MGameGL + 0x113A0u), 16);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= m.u32[0];
    memcpy(&x0, &u, 4);
    x0 = x0 - hle_f32(q + 0xc);
    x0 = x0 * hle_f32(q + 0x1c);
    xmm_t r;
    for (int k = 0; k < 4; k++) {
        float t = (float)(x0 + hle_f32(q + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(t, hle_f32(q + 0x10 + 4u * (uint32_t)k));
    }
    const uint32_t edx = MEM32(q + 0x30);
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]);
    const uint32_t b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    g_xmm[0] = r;
    g_xmm[1].u32[0] = r.u32[1], g_xmm[1].u32[1] = r.u32[0], g_xmm[1].u32[2] = r.u32[0], g_xmm[1].u32[3] = r.u32[0];
    g_xmm[2].u32[0] = r.u32[2], g_xmm[2].u32[1] = r.u32[0], g_xmm[2].u32[2] = r.u32[0], g_xmm[2].u32[3] = r.u32[0];
    const uint32_t col = (a << 16) | (c | edx) | (b << 8);
    g_eax = col, g_ecx = c | edx, g_edx = edx;   /* ebx popped back */
    hle_flags_test(col);                         /* or eax, ebx */
}

static int hle_c5f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    c5f0_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c850: 0x1000c5f0 (esi) stored at edi + 0x10, 0 at edi + 0x14
 * (registers, not arguments: an internal routine). */
static int hle_c850(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    MEM32(sp - 4) = g_esi;                       /* push esi; call */
    MEM32(sp - 8) = RECOMP_RETADDR;
    c5f0_at(sp - 8);
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = g_eax;
    MEM32(g_edi + 0x14) = 0;
    g_ecx = 0;
    hle_flags_test(0);                           /* xor ecx, ecx */
    g_esp = sp + 4;
    return 1;
}


/* 0x1000c2d0 can run: off ([BASE + 0x12958] zero), or with at least one light
 * (a count of zero would loop 2^32 times in the lifted code: left to it) */
static inline int c2d0_ok(void)
{
    return !MEM32(BASE_MGameGL + 0x12958u) || MEM32(BASE_MGameGL + 0x1295Cu);
}

/* MGameGL:0x1000c2d0 (esi the source vertex, edi the vertex out; sp its return
 * slot): the point lights added to the vertex's two colours. Off when
 * [BASE + 0x12958] is zero. With [BASE + 0x12954] the vertex's normal (+0xc)
 * through the matrix at [BASE + 0x12c68] (3x3) into [BASE + 0x12960]; the
 * position (+0) through the matrix with its translation; for each of the
 * [BASE + 0x1295c] lights (64 bytes from [BASE + 0x12964]; flags +0x1c: bit 31
 * off, 8 a cone, 4 facing) its weight at +0x38: 0 unless lit, else
 * 1 - k d² (the float at BASE + 0x11390, k at +0x34, d² under the range at
 * +0x30), inside the cone (direction +0x10, dot above zero), times
 * 1 - dot(normal, d) / |d| (rsqrtss) when facing (dot below zero). When one
 * is lit, the colour at out+0x10 (flags bit 0) and the second at out+0x14
 * (bit 1) get each light's colour (+0x20) times its weight (and +0x2c for the
 * second) added, clamped by the bounds at BASE + 0x12990 and BASE + 0x11380
 * and stored back. Registers, flags and xmm0-5, 7 as the lifted code leaves
 * them; the vertex pointers at BASE + 0x129a0/0x129a4. */
static void c2d0_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL;
    if (!MEM32(B + 0x12958u)) {
        g_eax = 0;
        hle_flags_test(0);
        return;
    }
    xmm_t x[8];
    memcpy(x, g_xmm, sizeof x);
    const uint32_t vin = g_esi, vout = g_edi, ebx0 = g_ebx;
    uint32_t eax, ebx, ecx = g_ecx, edx = g_edx, esi, edi;
    if (MEM32(B + 0x12954u)) {
        edx = MEM32(B + 0x12960u), ecx = MEM32(B + 0x12C68u);
        x[0] = bcast(hle_f32(vin + 0xc)), x[1] = bcast(hle_f32(vin + 0x10)), x[2] = bcast(hle_f32(vin + 0x14));
        mul4m(&x[0], ecx), mul4m(&x[1], ecx + 0x10), mul4m(&x[2], ecx + 0x20);
        add4(&x[0], &x[1]), add4(&x[0], &x[2]);
        hle_touch(edx, 16);
        memcpy((void *)ADDR(edx), &x[0], 16);
    }
    hle_touch(B + 0x129A0u, 8);
    MEM32(B + 0x129A0u) = vin, MEM32(B + 0x129A4u) = vout;
    MEM32(sp - 4) = ebx0, MEM32(sp - 8) = vin, MEM32(sp - 0xc) = vout;   /* push ebx, esi, edi */
    esi = MEM32(B + 0x12964u), edi = MEM32(B + 0x1295Cu);
    ebx = vin, ecx = MEM32(B + 0x12C68u), edx = MEM32(B + 0x12960u);
    x[0] = bcast(hle_f32(ebx)), x[1] = bcast(hle_f32(ebx + 4)), x[2] = bcast(hle_f32(ebx + 8));
    mul4m(&x[0], ecx), mul4m(&x[1], ecx + 0x10), mul4m(&x[2], ecx + 0x20);
    {
        const xmm_t t = ld4(ecx + 0x30);
        add4(&x[0], &t);
    }
    add4(&x[1], &x[2]), add4(&x[0], &x[1]);
    const float zero = hle_f32(B + 0x129A8u);
    ecx = 0;
    do {
        eax = MEM32(esi + 0x1c);
        x[7] = ss(zero);
        if (!(eax & 0x80000000u)) {
            x[1] = x[0];
            for (int k = 0; k < 4; k++)
                x[1].f32[k] = (float)(x[1].f32[k] - hle_f32(esi + 4u * (uint32_t)k));
            x[2] = x[1], mul4(&x[2], &x[2]);
            hsum3(&x[2], &x[3], &x[4]);
            if (!(x[2].f32[0] >= hle_f32(esi + 0x30))) {           /* jae: on, unless below or unordered */
                int lit = 1;
                if (eax & 8) {
                    x[3] = x[1], mul4m(&x[3], esi + 0x10);
                    hsum3(&x[3], &x[4], &x[5]);
                    lit = x[3].f32[0] > zero;                       /* jbe: off on below, equal, unordered */
                }
                if (lit) {
                    x[3] = ss(hle_f32(B + 0x11390u)), x[4] = ss(hle_f32(esi + 0x34));
                    x[4].f32[0] = (float)(x[4].f32[0] * x[2].f32[0]);
                    x[3].f32[0] = (float)(x[3].f32[0] - x[4].f32[0]);
                    if (eax & 4) {
                        mul4m(&x[1], edx);
                        hsum3(&x[1], &x[4], &x[5]);
                        if (x[1].f32[0] >= zero)                    /* jae */
                            lit = 0;
                        else {
                            x[2].f32[0] = (float)sse_rsqrtf(x[2].f32[0]);
                            x[4] = ss(zero);
                            x[1].f32[0] = (float)(x[1].f32[0] * x[2].f32[0]);
                            x[4].f32[0] = (float)(x[4].f32[0] - x[1].f32[0]);
                            x[3].f32[0] = (float)(x[3].f32[0] * x[4].f32[0]);
                        }
                    }
                    if (lit)
                        x[7].u32[0] = x[3].u32[0], ecx++;
                }
            }
        }
        hle_touch(esi + 0x38, 4);
        MEM32(esi + 0x38) = x[7].u32[0];
        esi += 0x40;
    } while (--edi);
    if (ecx) {
        edi = MEM32(B + 0x129A4u);
        unpack3(MEM32(edi + 0x10), &x[0], &x[1], &x[2]);
        unpack3(MEM32(edi + 0x14), &x[1], &x[2], &x[3]);
        esi = MEM32(B + 0x12964u), edi = MEM32(B + 0x1295Cu);
        ecx = 0, edx = 0;
        do {
            ebx = MEM32(esi + 0x38), eax = MEM32(esi + 0x1c);
            if (ebx) {
                x[2] = bcast(hle_f32(esi + 0x38)), mul4m(&x[2], esi + 0x20);
                if (eax & 1)
                    add4(&x[0], &x[2]), ecx++;
                if (eax & 2) {
                    x[3] = bcast(hle_f32(esi + 0x2c)), mul4(&x[3], &x[2]);
                    add4(&x[1], &x[3]), edx++;
                }
            }
            esi += 0x40;
        } while (--edi);
        edi = MEM32(B + 0x129A4u);
        if (ecx) {
            uint32_t a, b, c;
            clamp3(&x[0], &x[2], &x[3], &a, &b, &c);
            hle_touch(edi + 0x10, 3);
            MEM8(edi + 0x12) = (uint8_t)a, MEM8(edi + 0x11) = (uint8_t)b, MEM8(edi + 0x10) = (uint8_t)c;
            eax = a, ebx = b, ecx = c;
        }
        if (edx) {
            uint32_t a, b, c;
            clamp3(&x[1], &x[2], &x[3], &a, &b, &c);
            eax = (a << 16 | c) | b << 8, ebx = b << 8, ecx = c;
            hle_touch(edi + 0x14, 4);
            MEM32(edi + 0x14) = eax;
            hle_flags_test(eax);                                    /* or eax, ebx */
        } else
            hle_flags_test(0);                                      /* test edx, edx */
    } else
        hle_flags_test(0);                                          /* test ecx, ecx */
    memcpy(g_xmm, x, sizeof x);
    g_eax = eax, g_ecx = ecx, g_edx = edx;                          /* ebx, esi, edi popped back */
}

static int hle_c2d0(void)
{
    const uint32_t sp = g_esp;
    LP_READ(4);
    if (MEM32(sp) != RECOMP_RETADDR || !c2d0_ok())
        return 0;
    c2d0_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c870 (esi, edi as 0x1000c850): 0x1000c5f0's colour at
 * edi+0x10, 0 at edi+0x14, then 0x1000c2d0; flags of `add esp, 8` */
static void c870_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;  /* push edi, esi; call */
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c5f0_at(sp - 0xc);
    g_ecx = 0;
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = g_eax, MEM32(g_edi + 0x14) = 0;
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

static int hle_c870(void)
{
    const uint32_t sp = g_esp;
    LP_READ(4);
    if (MEM32(sp) != RECOMP_RETADDR || !c2d0_ok())
        return 0;
    c870_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c810 (esi, edi): the source's two colours copied, then
 * 0x1000c2d0 (reached only from 0x1000cce0's call; not in the table) */
static void c810_at(uint32_t sp)
{
    const uint32_t c0 = MEM32(g_esi + 0x10), c1 = MEM32(g_esi + 0x14);
    g_ecx = c0, g_eax = c1;
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = c0, MEM32(g_edi + 0x14) = c1;
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

/* MGameGL:0x1000c700 (vertex, out), cdecl: two packed colours of the vertex.
 * The first as 0x1000c5f0's (the normal (+0xc..+0x14) dotted with [BASE +
 * 0x1288c], plus the parameters' +0x34, masked by BASE + 0x113c0's first word,
 * minus +0xc, times +0x1c, broadcast, plus the four bases +0x0, floored by
 * +0x10, three converted and packed with +0x30) at out+0x10; the second (the
 * normal dotted with [BASE + 0x12880], plus BASE + 0x113d0's float, times the
 * parameters' +0x2c, broadcast, plus +0x20's four, floored by BASE + 0x129d0's
 * four, three converted and packed) at out+0x14. The parameters at [BASE +
 * 0x129ac]. Leaves xmm0 the first's four lanes, xmm1/xmm2 its lanes 1/2 then
 * lane 0, xmm4 the second's four, xmm5/xmm6 its lanes 1/2 in all four; eax the
 * second colour (the flags of its last or), ecx its third channel, edx +0x30;
 * ebx and esi pushed and popped. Through 0x1000c830 (alone) and 0x1000c840
 * (then 0x1000c2d0), the vertex loop's lighting in the lit courses. */
static void c700_at(uint32_t sp)
{
    const uint32_t B = BASE_MGameGL, v = MEM32(sp + 4), out = MEM32(sp + 8);
    MEM32(sp - 4) = g_ebx, MEM32(sp - 8) = g_esi;  /* push ebx; push esi */
    const uint32_t l = MEM32(B + 0x1288Cu), l2 = MEM32(B + 0x12880u), q = MEM32(B + 0x129ACu);
    const float nx = hle_f32(v + 0xc), ny = hle_f32(v + 0x10), nz = hle_f32(v + 0x14);
    float x0 = nx * hle_f32(l);
    const float x1 = ny * hle_f32(l + 4), x2 = nz * hle_f32(l + 8);
    float y4 = nx * hle_f32(l2);
    const float y5 = ny * hle_f32(l2 + 4), y6 = nz * hle_f32(l2 + 8);
    x0 = x0 + x1;
    y4 = y4 + y5;
    x0 = x0 + x2;
    y4 = y4 + y6;
    x0 = x0 + hle_f32(q + 0x34);
    uint32_t u;
    memcpy(&u, &x0, 4);
    u &= MEM32(B + 0x113C0u);                    /* andps: lanes 1-3 are 0 after movss */
    memcpy(&x0, &u, 4);
    x0 = x0 - hle_f32(q + 0xc);
    x0 = x0 * hle_f32(q + 0x1c);
    xmm_t r, t;
    for (int k = 0; k < 4; k++) {
        const float a = (float)(x0 + hle_f32(q + 4u * (uint32_t)k));
        r.f32[k] = (float)sse_maxf(a, hle_f32(q + 0x10 + 4u * (uint32_t)k));
    }
    y4 = y4 + hle_f32(B + 0x113D0u);
    y4 = y4 * hle_f32(q + 0x2c);
    for (int k = 0; k < 4; k++) {
        const float a = (float)(y4 + hle_f32(q + 0x20 + 4u * (uint32_t)k));
        t.f32[k] = (float)sse_maxf(a, hle_f32(B + 0x129D0u + 4u * (uint32_t)k));
    }
    const uint32_t edx = MEM32(q + 0x30);
    const uint32_t a = (uint32_t)hle_cvt_i32((double)r.f32[0]), b = (uint32_t)hle_cvt_i32((double)r.f32[1]);
    const uint32_t c = (uint32_t)hle_cvt_i32((double)r.f32[2]);
    const uint32_t d = (uint32_t)hle_cvt_i32((double)t.f32[0]), e = (uint32_t)hle_cvt_i32((double)t.f32[1]);
    const uint32_t f = (uint32_t)hle_cvt_i32((double)t.f32[2]);
    const uint32_t col = (a << 16) | (c | edx) | (b << 8), spec = (d << 16) | f | (e << 8);
    hle_touch(out + 0x10, 8);
    MEM32(out + 0x10) = col, MEM32(out + 0x14) = spec;
    g_xmm[0] = r;
    g_xmm[1].u32[0] = r.u32[1], g_xmm[1].u32[1] = r.u32[0], g_xmm[1].u32[2] = r.u32[0], g_xmm[1].u32[3] = r.u32[0];
    g_xmm[2].u32[0] = r.u32[2], g_xmm[2].u32[1] = r.u32[0], g_xmm[2].u32[2] = r.u32[0], g_xmm[2].u32[3] = r.u32[0];
    g_xmm[4] = t;
    for (int k = 0; k < 4; k++)
        g_xmm[5].u32[k] = t.u32[1], g_xmm[6].u32[k] = t.u32[2];
    g_eax = spec, g_ecx = f, g_edx = edx;        /* esi, ebx popped back */
    hle_flags_test(spec);                        /* or eax, ebx */
}

static int hle_c700(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    c700_at(sp);
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000c830 / 0x1000c840 (esi the source, edi the copy; reached
 * only from 0x1000cce0's call, not in the table): 0x1000c700 (esi, edi), and
 * for c840 then 0x1000c2d0 on the same pair; flags of `add esp, 8` */
static void c830_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;  /* push edi; push esi; call */
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c700_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

static void c840_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c700_at(sp - 0xc);
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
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

/* MGameGL:0x1000c890 / 0x1000c8b0 (esi the source, edi the copy; reached only from the vertex
 * loops' call, not in the table): 0x1000c680's colour (the specular, from the source vertex) at
 * edi+0x10, [[BASE + 0x129ac] + 0x30] | 0xffffff at edi+0x14 (ecx), and for c8b0 then 0x1000c2d0
 * on the same pair. c890: push esi, the call, add esp 4, then the flags of `or ecx`; c8b0: push edi,
 * push esi, the call, the stores, 0x1000c2d0, the flags of `add esp, 8` (2026-11-24, the lifted
 * kinds left in Riviera: docs/game/hle/MGameGL/lighting.md) */
static void c890_at(uint32_t sp)
{
    MEM32(sp - 4) = g_esi;                      /* push esi; call */
    MEM32(sp - 8) = RECOMP_RETADDR;
    c680_at(sp - 8);
    g_ecx = MEM32(MEM32(BASE_MGameGL + 0x129ACu) + 0x30) | 0x00FFFFFFu;
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = g_eax, MEM32(g_edi + 0x14) = g_ecx;
    g_flag_k = FK_TEST, g_flag_a = g_ecx, g_flag_b = g_ecx, g_flag_cf = 0;
}

static void c8b0_at(uint32_t sp)
{
    MEM32(sp - 4) = g_edi, MEM32(sp - 8) = g_esi;  /* push edi; push esi; call */
    MEM32(sp - 0xc) = RECOMP_RETADDR;
    c680_at(sp - 0xc);
    g_ecx = MEM32(MEM32(BASE_MGameGL + 0x129ACu) + 0x30) | 0x00FFFFFFu;
    hle_touch(g_edi + 0x10, 8);
    MEM32(g_edi + 0x10) = g_eax, MEM32(g_edi + 0x14) = g_ecx;
    c2d0_at(sp - 0xc);
    g_flag_k = FK_ADD, g_flag_a = sp - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(sp < sp - 8);
}

/* the vertex loop's lighting kinds (0x1000cce0's routine at [BASE + 0x129e8]):
 * 1 c850, 2 c870, 3 c810, 4 c830, 5 c840, 6 c890, 7 c8b0; the point lights (c2d0) in 2, 3, 5, 7 */
static inline int kind_lights(int kind)
{
    return kind == 2 || kind == 3 || kind == 5 || kind == 7;
}

/* the kind of the routine fn, 0 when none of them */
static inline int light_kind_of(uint32_t fn)
{
    const uint32_t o = fn - BASE_MGameGL;
    return o == 0xC850u ? 1 : o == 0xC870u ? 2 : o == 0xC810u ? 3 : o == 0xC830u ? 4 : o == 0xC840u ? 5 :
           o == 0xC890u ? 6 : o == 0xC8B0u ? 7 : 0;
}

/* the kind's routine on (g_esi, g_edi), call_sp its return slot (RECOMP_RETADDR there), as the
 * lifted routine leaves the machine */
static void light_kind_at(int kind, uint32_t call_sp)
{
    switch (kind) {
    case 1: {                                   /* 0x1000c850 */
        const uint32_t esi = g_esi, edi = g_edi;
        MEM32(call_sp - 4) = esi, MEM32(call_sp - 8) = RECOMP_RETADDR;
        c5f0_at(call_sp - 8);
        hle_touch(edi + 0x10, 8);
        MEM32(edi + 0x10) = g_eax, MEM32(edi + 0x14) = 0;
        g_ecx = 0;
        hle_flags_test(0);
        break;
    }
    case 2: c870_at(call_sp); break;
    case 3: c810_at(call_sp); break;
    case 4: c830_at(call_sp); break;
    case 5: c840_at(call_sp); break;
    case 6: c890_at(call_sp); break;
    default: c8b0_at(call_sp); break;
    }
}
