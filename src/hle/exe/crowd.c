/* exe/crowd.c — the standing crowd's batch (docs/game/hle/exe/grid.md « The standing
 * crowd's batch »): exe 0x4562a0 (the batch opened), 0x456f90 (a standing person: one
 * billboard quad), 0x456710 (the batch drawn). Natively (SR2_NATIVE_GRID, option
 * `native_crowd`) the quads are made on the render thread from a snapshot, nothing written
 * in MGameGL's shared vertex array; uses grid.c's gq_bases, gq_place, gq_quad, gq_alloc.
 * Part of exe_hle.c, included there after grid.c; never compiled alone. */

#ifdef SR2_NATIVE_GRID
/* one kept quad: what 0x1000e040 / 0x1000e1e0 read, taken when the item is added */
typedef struct {
    float p[4];                     /* the position [[B+0x11460]] */
    float tmpl[16];                 /* the model's template (8 or 16 floats) */
    uint32_t c4, c8, kind;          /* the model's colours, its flag 1; kind 2: sizeless (0x1000e430) */
    float sx, sy, s5, s6;           /* [B+0x128fc]'s scale, the size's turn pair */
    uint32_t slot;                  /* its place in the batch (the cursor's, in quads) */
} cq_quad;
typedef struct {
    uint32_t quads, ni;
} cq_head;                          /* then quads cq_quad, then ni indices */
static struct {
    int mode;                       /* 1 native, 2 verify, 0 the lifted batch */
    uint32_t glb, d3b, n;
    cq_quad *q;
    uint8_t *payload;
} cq;
static unsigned long cq_over, cq_left;

static int cq_alloc(void)
{
    if (cq.q)
        return 1;
    if (!gq_alloc())                /* GQ_MAX read once (sr2_grid_quads_max) */
        return 0;
    cq.q = (cq_quad *)calloc(GQ_MAX, sizeof *cq.q);
    cq.payload = (uint8_t *)malloc(sizeof(cq_head) + (size_t)GQ_MAX * sizeof(cq_quad) + (size_t)GQ_MAX * 6 * 2);
    if (!cq.q || !cq.payload) {
        free(cq.q), free(cq.payload), cq.q = NULL, cq.payload = NULL;
        return 0;
    }
    return 1;
}

static void cq_make(const cq_quad *q, uint8_t *o)
{
    if (q->kind == 2) {             /* 0x1000e430: each corner (x sx + p0, y sy + p1, p2, p3), its uv; no turn */
        for (int c = 0; c < 4; c++, o += 32) {
            const float f[4] = { (float)(q->tmpl[4 * c] * q->sx) + q->p[0], (float)(q->tmpl[4 * c + 1] * q->sy) + q->p[1], q->p[2], q->p[3] };
            memcpy(o, f, 16);
            memcpy(o + 16, &q->c4, 4), memcpy(o + 20, &q->c8, 4), memcpy(o + 24, &q->tmpl[4 * c + 2], 8);
        }
        return;
    }
    gq_head h;
    h.kind = q->kind, h.c4 = q->c4, h.c8 = q->c8;
    memcpy(h.tmpl, q->tmpl, sizeof h.tmpl);
    h.sx = q->sx, h.sy = q->sy, h.s5 = q->s5, h.s6 = q->s6;
    gq_quad(&h, q->p, o);
}

static void cq_gen(const void *payload, uint8_t *out, uint32_t nv)   /* on the render thread */
{
    const cq_head *h = (const cq_head *)payload;
    const cq_quad *q = (const cq_quad *)(const void *)(h + 1);
    for (uint32_t k = 0; k < h->quads && 4 * k + 4 <= nv; k++)
        cq_make(q + k, out + 128 * k);
    memcpy(out + (size_t)nv * 32, q + h->quads, (size_t)h->ni * 2);
}
D3D_CAP_NAME(cq_gen)                     /* the draw capture: named (src/dx6/d3d/drawcap.c) */

/* 0x1000e710 for (model, sphere) on the game's thread: 1 kept (counters made, snapshot),
 * 0 refused, -1 a case left to the lifted call */
static int cq_item(uint32_t model, uint32_t sph)
{
    const uint32_t B = cq.glb;
    const uint32_t w = MEM32(sph + 0xC);
    const int sizeless = w == 0;    /* 0x1000e500 tests the word: -0.0 takes the sized builders */
    if ((sizeless && (MEM32(model + 0xC) & 1)) || !cq_alloc())
        return -1;                  /* sizeless with flag 1: 0x1000e370, not taken */
    if (cq.n >= GQ_MAX) {
        if (pow2_hit(&cq_over))
            fprintf(stderr, "[hle] exe 0x456f90: limit reached: %lu crowd batches past sr2_grid_quads_max, the rest lifted\n", cq_over);
        return -1;
    }
    if (!gq_place(B, model, sph))
        return 0;
    cq_quad *q = &cq.q[cq.n++];
    memcpy(q->p, (const void *)ADDR(MEM32(B + 0x11460u)), 16);
    q->kind = sizeless ? 2 : MEM32(model + 0xC) & 1;
    memcpy(q->tmpl, (const void *)ADDR(MEM32(model)), q->kind == 1 ? 32 : 64);
    q->c4 = MEM32(model + 4), q->c8 = MEM32(model + 8);
    const uint32_t sc = MEM32(B + 0x128FCu);
    q->sx = hle_f32(sc), q->sy = hle_f32(sc + 4), q->s5 = q->s6 = 0;
    if (!sizeless) {
        const uint32_t t = B + 0x15000u + 8u * (w & 0xFFFFu);
        q->s5 = hle_f32(t), q->s6 = hle_f32(t + 4);
    }
    q->slot = (MEM32(B + 0x12C10u) - MEM32(B + 0x12920u)) / 128u;
    MEM32(B + 0x12C10u) += 0x80, MEM32(B + 0x12904u) += 4, MEM32(B + 0x12900u) += 6;
    return 1;
}

/* the kept quads written into their slots (the lifted draw then reads them) */
static void cq_materialize(void)
{
    const uint32_t B = cq.glb, nv = MEM32(B + 0x12904u);
    uint8_t *b = (uint8_t *)ADDR(MEM32(B + 0x12920u));
    for (uint32_t k = 0; k < cq.n; k++)
        if (4 * cq.q[k].slot + 4 <= nv)
            cq_make(&cq.q[k], b + 128 * cq.q[k].slot);
    cq.n = 0;
}

/* the batch drawn natively (MGameD3D's draw path as its routine leaves memory, as grid.c's
 * gq_draw), or 0: the quads written for the lifted draw */
static int cq_draw(void)
{
    const uint32_t B = cq.glb, D = cq.d3b, hb = D + 0x17040u, nv = MEM32(B + 0x12904u), ni = MEM32(B + 0x12900u);
    int native = nv == 4 * cq.n && ni == 6 * cq.n;
    for (uint32_t k = 0; native && k < cq.n; k++)
        native = cq.q[k].slot == k;             /* every quad ours, in order */
    const uint32_t dev = MEM32(D + 0x12564u), fvf = MEM32(D + 0x1121Cu);
    native = native && !MEM32(hb + 0x1634u) && fvf == 0x1E2u && MEM32(dev) == dx6_device_vtable() && !dx6_recording();
    if (native && !MEM32(hb + 0x1F9Cu) && MEM32(hb + 0x142Du) && MEM32(hb + 0x1448u))
        native = 0;                             /* the hook's debug text */
    if (!native) {
        if (pow2_hit(&cq_left))
            fprintf(stderr, "[hle] exe 0x456710: %lu crowd batches drawn by the lifted code (mixed or not in the draw path's state)\n", cq_left);
        cq_materialize();
        return 0;
    }
    cq_head *h = (cq_head *)(void *)cq.payload;
    h->quads = cq.n, h->ni = ni;
    memcpy(h + 1, cq.q, (size_t)cq.n * sizeof *cq.q);
    memcpy((uint8_t *)(h + 1) + (size_t)cq.n * sizeof *cq.q, (const void *)ADDR(MEM32(B + 0x12908u)), (size_t)ni * 2);
    MEM32(D + 0x12764u) += ni;
    d3d_draw_gen_indexed(4, fvf, nv, ni, cq_gen, cq.payload, (uint32_t)(sizeof *h + (size_t)cq.n * sizeof *cq.q + (size_t)ni * 2));
    MEM32(D + 0x11FC4u) = 0;
    MEM32(D + 0x12D64u) += 1;
    static unsigned long drawn;
    if (!(drawn++ & 1023))
        fprintf(stderr, "[hle] exe 0x456710: %lu native crowd draws (%u quads)\n", drawn, cq.n);
    cq.n = 0;
    return 1;
}

/* `crowd_verify`: the quad the lifted +0x70 just wrote in its slot against the generator's */
static void cq_verify(uint32_t slot)
{
    static unsigned long quads, bad;
    const uint32_t B = cq.glb;
    if (!cq.n || 4 * slot + 4 > MEM32(B + 0x12904u))
        return;
    uint8_t o[128];
    cq_make(&cq.q[cq.n - 1], o);
    const uint8_t *b = (const uint8_t *)ADDR(MEM32(B + 0x12920u)) + 128 * slot;
    int diff = 0;
    for (int c = 0; c < 4 && !diff; c++)        /* all but each vertex's reserved word */
        diff = memcmp(o + 32 * c, b + 32 * c, 12) || memcmp(o + 32 * c + 16, b + 32 * c + 16, 16);
    quads++, bad += (unsigned long)diff;
    if (quads == 1 || !(quads & 1023) || (diff && bad <= 8))
        fprintf(stderr, "[hle] crowd_verify: %lu quads, %lu differ\n", quads, bad);
    cq.n = 0;
}
#endif

/* exe:0x4562a0 (ecx an object) plain ret: the 3D device's +0x68 (MGameGL's batch opened) */
static int hle_4562a0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t d3 = MEM32(G_MGAMEGL_DEVICE), v3 = MEM32(d3), m68 = MEM32(v3 + 0x68);
    if (!icall_fn4(m68))
        return 0;
    g_eax = d3, g_ecx = v3;
    MEM32(E - 4) = d3;                          /* push eax; call [ecx+0x68] (stdcall, ret 4) */
    call_at(E - 4, icall_fn4(m68));
#ifdef SR2_NATIVE_GRID
    static int verify = -1;
    if (verify < 0)
        verify = hal_option("crowd_verify", 0) != 0;
    cq.n = 0;
    cq.mode = gq_bases(v3) ? (verify ? 2 : GFX_NATIVE_ON("native_crowd") ? 1 : 0) : 0;
    cq.glb = gq.glb, cq.d3b = gq.d3b;
    static int said;
    if (!said++)
        fprintf(stderr, "[hle] exe 0x4562a0: the object batches' crowd quads %s\n",
                cq.mode == 1 ? "made on the render thread (native_crowd)" : cq.mode == 2 ? "verified against the lifted ones (crowd_verify)"
                                                                         : "left to the lifted code (MGameGL's methods not found, or native_crowd=0)");
#endif
    g_esp = E + 4;
    return 1;
}

/* exe:0x456f90 (ecx a standing person) plain ret: the sphere test (far 150), the night
 * colour, then the device's +0x70 (the object's +0x90, its +0xc) */
static int hle_456f90(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, d3 = MEM32(G_MGAMEGL_DEVICE), v3 = MEM32(d3);
    const uint32_t m100 = MEM32(v3 + 0x100), m70 = MEM32(v3 + 0x70);
    if (!icall_fn4(m100) || !icall_fn4(m70))
        return 0;
    const uint32_t S = E - 4;
    MEM32(S) = g_esi;                           /* push esi */
    MEM32(S - 4) = 0x43160000u, MEM32(S - 8) = self + 0xA0u, MEM32(S - 0xC) = d3;
    g_eax = d3, g_esi = self, g_ecx = v3, g_edx = self + 0xA0u;
    gcall(S - 0xC, m100);
    hle_flags_test(g_eax);
    if (g_eax) {
        g_ecx = MEM32(0x50AFD8u);
        call_atn(S, 0x004812C0u, sub_004812C0);
        hle_flags_test(g_eax);
        if (g_eax) {
            g_eax = MEM32(0x50B108u);
            g_ecx = MEM32(g_eax + 0x10) | 0xFF000000u;
            hle_flags_test(g_ecx);              /* or ecx, 0xff000000 */
            MEM32(self + 0x94) = g_ecx;
        }
        g_eax = d3, g_edx = v3, g_ecx = self + 0xC;
        MEM32(S - 4) = self + 0xC, MEM32(S - 8) = self + 0x90u, MEM32(S - 0xC) = d3;
        flags_add(self, 0x90);                  /* add esi, 0x90 */
        g_esi = self + 0x90u;
#ifdef SR2_NATIVE_GRID
        if (cq.mode == 1) {
            const int r = cq_item(self + 0x90u, self + 0xC);
            if (r >= 0) {                       /* as 0x1000e710 leaves them (kept: the counters') */
                if (r) {
                    g_eax = MEM32(cq.glb + 0x12C10u), g_edx = MEM32(cq.glb + 0x12904u);
                    flags_add(MEM32(cq.glb + 0x12900u) - 6, 6);
                }
                hle_x87_clear_from(7);          /* 0x1000e500's fld / fcomp pairs */
                goto done;
            }
            cq_materialize();                   /* a case left to the lifted code */
            cq.mode = 0;
        } else if (cq.mode == 2) {
            const uint32_t n0 = cq.n, slot = (MEM32(cq.glb + 0x12C10u) - MEM32(cq.glb + 0x12920u)) / 128u;
            if (cq_item(self + 0x90u, self + 0xC) > 0)
                MEM32(cq.glb + 0x12C10u) -= 0x80, MEM32(cq.glb + 0x12904u) -= 4, MEM32(cq.glb + 0x12900u) -= 6;
            gcall(S - 0xC, m70);
            if (cq.n != n0)
                cq_verify(slot);
            cq.n = 0;
            goto done;
        }
#endif
        gcall(S - 0xC, m70);
    }
#ifdef SR2_NATIVE_GRID
done:
#endif
    g_esi = MEM32(S);                           /* pop esi */
    g_esp = E + 4;
    return 1;
}

/* exe:0x456710 (ecx an object) plain ret: the 3D device's +0x6c (MGameGL's batch drawn) */
static int hle_456710(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t d3 = MEM32(G_MGAMEGL_DEVICE), v3 = MEM32(d3), m6c = MEM32(v3 + 0x6C);
    if (!icall_fn4(m6c))
        return 0;
    g_eax = d3, g_ecx = v3;
    MEM32(E - 4) = d3;                          /* push eax; call [ecx+0x6c] (stdcall, ret 4) */
#ifdef SR2_NATIVE_GRID
    if (cq.mode == 1 && cq.n && cq.glb == MEM32(v3 + 0x6C) - 0xE6C0u) {
        if (cq_draw()) {
            g_esp = E + 4;
            return 1;
        }
    } else if (cq.n)
        cq_materialize();
    cq.mode = 0;
#endif
    call_at(E - 4, icall_fn4(m6c));
    g_esp = E + 4;
    return 1;
}
