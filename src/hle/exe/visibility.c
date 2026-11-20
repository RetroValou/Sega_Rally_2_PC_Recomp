/* exe/visibility.c — what is drawn: the scene list's sphere tests and draw
 * (0x452570, 0x452af0), an object's sphere test and draw (0x45e2f0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* exe:0x452af0 (ecx an entry, [esp+4] its index): the entry's sphere tested
 * by the 3D device (the object at [0x50b114], its method +0x100: MGameGL's
 * 0x10003e30, (sphere, far) with far 75.0); visible, the entry's +0x10 into
 * the table at [0x4d6a40] + 8 at the index, else 0. ret 4. ~1 400 calls a
 * frame. The method is called as the lifted code calls it, with the
 * indirect call's target looked up once and kept while the modules stay
 * as they are (sr2_modules_gen): the lookup was most of the cost. */

static int hle_452af0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = MEM32(G_MGAMEGL_DEVICE), vt = MEM32(obj), entry = g_ecx;
    const recomp_func_t fn = icall_fn(MEM32(vt + 0x100));
    if (!fn)
        return 0;
    const uint32_t esi0 = g_esi, idx = MEM32(sp + 4);
    MEM32(sp - 4) = esi0;                       /* push esi; push 75.0; push the entry; push the object */
    MEM32(sp - 8) = 0x42960000u;
    MEM32(sp - 0xc) = entry;
    MEM32(sp - 0x10) = obj;
    MEM32(sp - 0x14) = RECOMP_RETADDR;          /* the call */
    g_eax = obj, g_ecx = vt, g_esi = entry, g_esp = sp - 0x14;
    const uint32_t caller = g_cur_func;
#ifdef SR2_HLE_DIRECT
    if (!(fn == sr2_hle_e30_lifted && sr2_hle_e30_native()))   /* its routine straight away, or the call */
#endif
        fn();
    g_cur_func = caller;
    const uint32_t r = g_eax, tab = MEM32(G_SCENE_VISIBILITY_TABLE);
    hle_flags_test(r);                          /* test eax, eax */
    if (r) {
        const uint32_t v = MEM32(g_esi + 0x10);   /* esi as the method left it */
        hle_touch(tab + idx * 4 + 8, 4);
        MEM32(tab + idx * 4 + 8) = v;
        g_edx = v, g_eax = idx, g_ecx = tab;
    } else {
        hle_touch(tab + idx * 4 + 8, 4);
        MEM32(tab + idx * 4 + 8) = 0;
        g_edx = idx, g_eax = tab;
    }
    g_esi = esi0;                               /* pop esi; ret 4 */
    g_esp = sp + 8;
    return 1;
}

/* exe:0x452570 (ecx the scene's list, [esp+4] a mode), once a frame: each of
 * the [0x505208] entries (24 bytes from [ecx+4]) with a model (+0x14) through
 * 0x452af0 (above: the sphere test, its verdict into the table), counted;
 * none visible, or the list off ([0x5051f8] zero), nothing more. Else the
 * draw's settings (a float, 0.8, or 0.62 where edi is 3, which the loop's
 * edi, a multiple of 24, never is; flags from [0x50b108]'s +0x38 and +0x44),
 * the 3D device's method +0x28 (0), 0x46d240 (thiscall [0x50b110]: the
 * list's +8, the float, [0x505200], the flags, the count), the method +0x28
 * again ([[0x50b108]+0x14]). ret 4; the pushed ecx slot holds the float. The
 * loop's calls of 0x452af0 go straight to its routine, without the dispatch. */
static int hle_452570(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    if (!icall_fn(MEM32(MEM32(MEM32(G_MGAMEGL_DEVICE)) + 0x28)))
        return 0;                               /* before anything is written */
    const uint32_t ecx0 = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi, arg = MEM32(sp + 4);
    const uint32_t fp = sp - 0x14;              /* esp after the five pushes */
    MEM32(sp - 4) = ecx0, MEM32(sp - 8) = ebx0, MEM32(sp - 0xc) = ebp0, MEM32(sp - 0x10) = esi0, MEM32(sp - 0x14) = edi0;
    const uint32_t list = ecx0;
    uint32_t eax = MEM32(G_SCENE_LIST_ON), ebx = ebx0, esi = esi0, edi = edi0, ecx = ecx0, edx = g_edx;
    if (!eax) {
        hle_flags_test(0);
        goto out;
    }
    eax = MEM32(G_SCENE_LIST_COUNT), ebx = 0, esi = 0;
    WORK_ADD(WK_VIS_ENTRIES, (int32_t)eax > 0 ? eax : 0);
#if defined(SR2_GAME_HLE) && !defined(SR2_GAME_HLE_CHECK)
    d3d_scene_frame();                          /* a race's frame: draw_far's fog fade (picture only) */
#endif
    if ((int32_t)eax <= 0) {
        hle_flags_test(eax);
        goto out;
    }
    edi = 0;
#ifdef SR2_HLE_DIRECT
    /* The loop in one go: every entry tested but the last with
     * a model gets only its verdict (MGameGL's test without its state,
     * gfx_native.h) and its table slot; the last runs the whole way below,
     * leaving the registers, flags, xmm, frames and scratch as the lifted
     * loop does (each call wrote the same places). The one slot only some
     * calls write, 0x10003bf0's return address, is written when an earlier
     * test got that far. Only when the device's +0x100 is MGameGL's lifted
     * test and the table cannot overlap what the loop reads; else as before. */
    uint32_t last = 0xFFFFFFFFu, scan_n = 0;
    int batch = 0, reached_any = 0;
    {
        const uint32_t n = MEM32(G_SCENE_LIST_COUNT), ents = MEM32(list + 4), tab = MEM32(G_SCENE_VISIBILITY_TABLE);
        const uint32_t t0 = tab + 8, t1 = t0 + 4u * n, e1 = ents + 0x18u * n;
        const uint32_t obj = MEM32(G_MGAMEGL_DEVICE);
#define SR2_OUTSIDE(a, n_) ((a) + (n_) <= t0 || (a) >= t1)
        if (sr2_hle_e30_verdict && n < 0x10000u && t1 > t0 && (e1 <= t0 || ents >= t1) &&
            SR2_OUTSIDE(G_SCENE_LIST_COUNT, 4) && SR2_OUTSIDE(list + 4, 4) && SR2_OUTSIDE(G_SCENE_VISIBILITY_TABLE, 4) &&
            SR2_OUTSIDE(G_MGAMEGL_DEVICE, 4) && SR2_OUTSIDE(obj, 4) && SR2_OUTSIDE(MEM32(obj), 0x104) &&
            icall_fn(MEM32(MEM32(obj) + 0x100)) == sr2_hle_e30_lifted) {
            for (uint32_t i = n; i-- > 0;) {   /* the last entry with a model, from the end: the list read once */
                if (i >= 32)                    /* fetched ahead, going down (2026-11-20, run78: the walk waits on memory) */
                    __builtin_prefetch((const void *)ADDR(ents + 0x18u * (i - 32) + 0x14));
                if (MEM32(ents + 0x18u * i + 0x14)) {
                    last = i;
                    break;
                }
            }
            batch = last != 0xFFFFFFFFu ? (sr2_hle_e30_batch ? 2 : 1) : 0;
            if (batch) {
                static int told;
                if (!told++)
                    fprintf(stderr, "[hle] exe 0x452570: the visibility loop in one go (all but its last test as verdicts)\n");
                hle_touch(t0, 4u * n);
                if (e1 <= fp - 0x100u || ents >= sp + 8)
                    scan_n = n;                 /* the list clear of the stack the tests write: the tail may be skipped */
            }
        }
#undef SR2_OUTSIDE
    }
#endif
    do {
        ecx = MEM32(list + 4) + edi;
        eax = MEM32(ecx + 0x14);
#ifdef SR2_HLE_DIRECT
        if (batch == 2 && esi == 0) {         /* every entry before the last in one call (MGameGL's e30_batch) */
            uint32_t cnt;
            int reached;
            int got;
            {
                HLE_HP_BEGIN("MGameGL", 0x10003E30u);  /* probe builds: the batch's own record (performance-facts §4n) */
                got = (sr2_hle_e30_defer &&
                       sr2_hle_e30_defer(MEM32(list + 4), last, MEM32(G_SCENE_VISIBILITY_TABLE), 75.0f, &reached, &cnt) == 0) ||
                      sr2_hle_e30_batch(MEM32(list + 4), last, MEM32(G_SCENE_VISIBILITY_TABLE), 75.0f, &reached, &cnt) == 0;
                HLE_HP_END();
            }
            if (got) {
                reached_any = reached, ebx = cnt;
                esi = last, edi = 0x18u * last;
                ecx = MEM32(list + 4) + edi;
                eax = MEM32(ecx + 0x14);
            }
        }
        if (eax && batch && esi != last) {
            int reached;
            const int v = sr2_hle_e30_verdict(ecx, 75.0f, &reached);
            if (v >= 0) {
                const uint32_t tab = MEM32(G_SCENE_VISIBILITY_TABLE);
                MEM32(tab + esi * 4 + 8) = v ? MEM32(ecx + 0x10) : 0;
                reached_any |= reached;
                ebx++;
                eax = MEM32(G_SCENE_LIST_COUNT);
                esi++, edi += 0x18;
                continue;
            }
        }
        if (eax && batch && esi == last && reached_any)
            MEM32(fp - 0x20) = RECOMP_RETADDR;      /* an earlier test's call of 0x10003bf0 */
#endif
        if (eax) {
            MEM32(fp - 4) = esi;                /* push esi; call 0x452af0 */
            MEM32(fp - 8) = RECOMP_RETADDR;
            g_esp = fp - 8, g_ecx = ecx, g_eax = eax, g_ebx = ebx, g_esi = esi, g_edi = edi, g_ebp = list, g_edx = edx;
            int done;
            {
                HLE_HP_BEGIN("exe", 0x00452AF0u);
                done = hle_452af0();
                HLE_HP_END();
            }
            if (!done) {
                g_esp = fp - 4;
                call_atn(fp - 4, 0x00452AF0u, sub_00452AF0);
            }
            ecx = g_ecx, edx = g_edx;
            ebx++;
        }
#ifdef SR2_HLE_DIRECT
        if (batch && esi == last && scan_n) {
            /* the entries after the last with a model have none (the scan above read them; the last's
             * test writes the stack, the table and MGameGL's globals, none of them): the loop's walk
             * over them, which writes nothing, skipped to its last turn (2026-11-20, run78) */
            const uint32_t cnt = MEM32(G_SCENE_LIST_COUNT);
            if (cnt == scan_n && (int32_t)cnt > (int32_t)esi + 1) {
                esi = cnt - 1, edi = 0x18u * (cnt - 1);
                ecx = MEM32(list + 4) + edi;
            }
        }
#endif
        eax = MEM32(G_SCENE_LIST_COUNT);
        esi++, edi += 0x18;
    } while ((int32_t)esi < (int32_t)eax);
    if (!ebx) {
        hle_flags_test(0);
        goto out;
    }
    {
        edx = MEM32(0x4E67E4u);
        eax = arg;
        ecx = MEM32(edx + 0x14);
        MEM32(fp + 0x10) = 0x3F4CCCCDu;
        if (edi == 3) {
            ecx = MEM32(edx + 0x20);
            esi = MEM32(ecx + 0x84);
            if ((int32_t)esi <= 0)
                MEM32(fp + 0x10) = 0x3F1EB852u;
        }
        ecx = MEM32(G_RACE_BLOCK);
        ebx = MEM32(ecx + 0x38);
        esi = 0;
        if (ebx == 5 && eax == 1)
            esi = 3;
        if (MEM8(ecx + 0x44) & 0x84) {
            if (edi == 3) {
                edx = MEM32(edx + 0x20);
                if ((int32_t)MEM32(eax + 0x84) <= 1)
                    esi = 0;
                else
                    esi |= 1;
            } else
                esi |= 1;
        }
        const uint32_t dev = MEM32(G_MGAMEGL_DEVICE), vt = MEM32(dev);
        recomp_func_t m28 = icall_fn(MEM32(vt + 0x28));
        if (!m28) {
            fprintf(stderr, "[hle] exe 0x452570: the device's +0x28 not found\n");
            abort();                            /* the lifted code's icall would fail here as well */
        }
        MEM32(fp - 4) = 0, MEM32(fp - 8) = dev; /* push 0; push eax; call [ecx+0x28] */
        g_eax = dev, g_ecx = vt, g_edx = edx, g_ebx = ebx, g_esi = esi, g_edi = edi, g_ebp = list;
        RECOMP_CALL_SITE(0x0045263Du);
        call_at(fp - 8, m28);
        edx = MEM32(G_SCENE_LIST_COUNT), eax = MEM32(0x505200u), ecx = MEM32(g_esp + 0x10);
        const uint32_t s2 = g_esp;
        MEM32(s2 - 4) = edx, MEM32(s2 - 8) = g_esi, MEM32(s2 - 0xc) = eax, MEM32(s2 - 0x10) = ecx;
        g_ebp = list + 8;
        MEM32(s2 - 0x14) = g_ebp;
        g_ecx = MEM32(0x50B110u), g_eax = eax, g_edx = edx;
        RECOMP_CALL_SITE(0x0045265Fu);
        call_atn(s2 - 0x14, 0x0046D240u, sub_0046D240);
        const uint32_t dev2 = MEM32(G_MGAMEGL_DEVICE), vt2 = MEM32(dev2);
        recomp_func_t m28b = icall_fn(MEM32(vt2 + 0x28));
        if (!m28b) {
            fprintf(stderr, "[hle] exe 0x452570: the device's +0x28 not found after 0x46d240\n");
            abort();                            /* the lifted code would crash here as well */
        }
        const uint32_t s3 = g_esp, arg2 = MEM32(MEM32(G_RACE_BLOCK) + 0x14);
        MEM32(s3 - 4) = arg2, MEM32(s3 - 8) = dev2;
        g_ecx = arg2, g_eax = dev2, g_edx = vt2;
        RECOMP_CALL_SITE(0x00452674u);
        call_at(s3 - 8, m28b);
        eax = g_eax, ecx = g_ecx, edx = g_edx;
    }
    {                                           /* pop edi, esi, ebp, ebx, ecx; ret 4 */
        const uint32_t e = g_esp;
        g_edi = MEM32(e), g_esi = MEM32(e + 4), g_ebp = MEM32(e + 8), g_ebx = MEM32(e + 0xc), g_ecx = MEM32(e + 0x10);
        g_eax = eax, g_edx = edx;
        g_esp = e + 0x14 + 8;
    }
    return 1;
out:
    g_eax = eax, g_edx = edx;
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0, g_ecx = MEM32(fp + 0x10);
    g_esp = sp + 8;
    (void)ebx, (void)esi, (void)edi, (void)ecx;
    return 1;
}

/* exe:0x45e2f0 (ecx an object), thiscall, a method (0x49db90): [this+0x5c] =
 * [[this+0xc]+0x1c]; the 3D device [0x50b114]'s +0x100 on the sphere at
 * this+0x50 with far 10000.0 (MGameGL's 0x10003e30); when visible, the
 * device's +0x90, its +0xa0 (this+0x10), 0x46cef0 (thiscall [0x50b110],
 * [this+0xc]) and its +0x98. The sphere test goes straight to MGameGL's
 * routine as from 0x452af0 (not in check builds). */
static int hle_45e2f0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, dev = MEM32(G_MGAMEGL_DEVICE), vt = MEM32(dev);
    const recomp_func_t m100 = icall_fn(MEM32(vt + 0x100));
    if (!m100)
        return 0;                               /* before anything is written */
    const uint32_t esi0 = g_esi;
    MEM32(sp - 4) = esi0;                       /* push esi; mov esi, ecx */
    const uint32_t ecx = MEM32(MEM32(self + 0xC) + 0x1C);
    hle_touch(self + 0x5C, 4);
    MEM32(self + 0x5C) = ecx;
    MEM32(sp - 8) = 0x461C4000u;                /* push 10000.0; lea ecx, [esi+0x50]; push ecx; push eax */
    MEM32(sp - 0xc) = self + 0x50;
    MEM32(sp - 0x10) = dev;
    g_esi = self, g_eax = dev, g_edx = vt, g_ecx = self + 0x50;
    RECOMP_CALL_SITE(0x0045E313u);
    MEM32(sp - 0x14) = RECOMP_RETADDR;
    g_esp = sp - 0x14;
    {
        const uint32_t caller = g_cur_func;
#ifdef SR2_HLE_DIRECT
        if (!(m100 == sr2_hle_e30_lifted && sr2_hle_e30_native()))
#endif
            m100();
        g_cur_func = caller;
    }
    hle_flags_test(g_eax);                      /* test eax, eax */
    if (g_eax) {
        uint32_t e = g_esp, d = MEM32(G_MGAMEGL_DEVICE), v = MEM32(d);   /* push eax; call [edx+0x90] */
        MEM32(e - 4) = d;
        g_eax = d, g_edx = v;
        RECOMP_CALL_SITE(0x0045E325u);
        call_va(e - 4, MEM32(v + 0x90), 0x0045E31Fu);
        e = g_esp, d = MEM32(G_MGAMEGL_DEVICE), v = MEM32(d);            /* lea edx, [esi+0x10]; push edx; push eax; call [ecx+0xa0] */
        MEM32(e - 4) = g_esi + 0x10, MEM32(e - 8) = d;
        g_eax = d, g_ecx = v, g_edx = g_esi + 0x10;
        RECOMP_CALL_SITE(0x0045E337u);
        call_va(e - 8, MEM32(v + 0xA0), 0x0045E331u);
        e = g_esp;                                                /* mov eax, [esi+0xc]; mov ecx, [0x50b110]; push eax; call */
        g_eax = MEM32(g_esi + 0xC), g_ecx = MEM32(0x50B110u);
        MEM32(e - 4) = g_eax;
        RECOMP_CALL_SITE(0x0045E346u);
        call_atn(e - 4, 0x0046CEF0u, sub_0046CEF0);
        e = g_esp, d = MEM32(G_MGAMEGL_DEVICE), v = MEM32(d);            /* push eax; call [ecx+0x98] */
        MEM32(e - 4) = d;
        g_eax = d, g_ecx = v;
        RECOMP_CALL_SITE(0x0045E354u);
        call_va(e - 4, MEM32(v + 0x98), 0x0045E34Eu);
    }
    g_esi = MEM32(g_esp);                       /* pop esi; ret */
    g_esp = g_esp + 8;
    return 1;
}

/* a method of a guest object called as the lifted code calls it: its arguments and
 * `this` already pushed below s (esp s), the indirect call's target looked up and
 * called; a stdcall method pops them (esp back above them). A target that is a Game HLE
 * routine (the exe's, MGameGL's, MGameD3D's) runs natively, without its lifted entry
 * (2026-11-19: ~300 calls a frame from 0x47bed0's tree, performance-facts.md §4k) */
static void method_at(uint32_t s, uint32_t va)
{
    MEM32(s - 4) = RECOMP_RETADDR;
    if (nat_at(s - 4, va))                      /* a Game HLE routine: its native code, without the lifted entry */
        return;
    const recomp_func_t fn = icall_fn4(va);
    if (!fn) {
        fprintf(stderr, "[hle] exe: the method at 0x%08x not found\n", va);
        abort();                                /* the lifted code's icall would fail here as well */
    }
    call_at(s, fn);
}

#ifdef SR2_NATIVE_QUADS
/* 0x46d240's native draw (fast builds, docs/design.md D14; option `native_quads`, on by
 * default; docs/game/hle/exe/visibility.md « The native draw »). On the game's thread, per
 * entry, what decides the batch: each of its four vertices' depth as MGameGL 0x1000fa80 makes
 * it (lane 2 of (x r0 + r3) + (y r1 + z r2), the matrix [BASE+0x12c68]), kept below the double
 * at 0x49e010 and not below the one at 0x49533c (unordered refused, as the x87 compares); the
 * batch's flush at 4 000 vertices and at the end through MGameD3D's draw path left as its
 * routine leaves it (the vertex total, the result, the draw counter), its DrawIndexedPrimitive
 * replaced by d3d_draw_gen_indexed. On the render thread, sq_gen: each kept quad's four
 * 32-byte vertices, 0x1000fa80's 16 bytes, the entry's colour (+0x10), and the 12 bytes the
 * batch's buffer holds there at the call (0x46d240 writes neither). Not written, unlike the
 * lifted code: the batch's vertices in guest memory, the frame's scratch and the count's slot
 * as the loop leaves them: read by nothing but the draw (traces equal). `quads_verify` (1):
 * the lifted path, each of its draws' vertices and indices compared with sq_gen's. */
#define SQ_MAX 1000u                            /* 4 000 vertices: the lifted batch's flush */
typedef struct {
    float M[16];
    uint32_t quads, ni;
} sq_head;
typedef struct {
    float xyz[3];
    uint32_t color;
    uint8_t rest[12];                           /* the buffer's bytes 0x14-0x1f */
} sq_in;
static struct {
    int verify, vq;                             /* quads_verify; the quads kept so far */
    uint32_t glb, vent[SQ_MAX];
    float vM[16];
    unsigned long calls, quads, bad;
} sq = { -1, 0, 0, {0}, {0}, 0, 0, 0 };
static uint8_t sq_payload[sizeof(sq_head) + SQ_MAX * 4 * sizeof(sq_in) + SQ_MAX * 6 * 2];

static inline float sq_z(const float *M, float x, float y, float z)   /* 0x1000fa80's lane 2 */
{
    const float a = (float)((float)(x * M[2]) + M[14]);
    const float b = (float)((float)(y * M[6]) + (float)(z * M[10]));
    return (float)(a + b);
}

static void sq_vertex(const float *M, const sq_in *v, uint8_t *o)
{
    float r[4];
    for (int k = 0; k < 4; k++) {               /* as dev_fa80 (MGameGL/device.c) */
        const float a = (float)((float)(v->xyz[0] * M[k]) + M[12 + k]);
        const float b = (float)((float)(v->xyz[1] * M[4 + k]) + (float)(v->xyz[2] * M[8 + k]));
        r[k] = (float)(a + b);
    }
    memcpy(o, r, 16), memcpy(o + 16, &v->color, 4), memcpy(o + 20, v->rest, 12);
}

static void sq_gen(const void *payload, uint8_t *out, uint32_t nv)   /* on the render thread */
{
    const sq_head *h = payload;
    const sq_in *v = (const sq_in *)(const void *)(h + 1);
    for (uint32_t k = 0; k < 4 * h->quads && k < nv; k++)
        sq_vertex(h->M, v + k, out + 32 * k);
    memcpy(out + (size_t)nv * 32, v + 4 * h->quads, (size_t)h->ni * 2);
}

/* the payload of the q quads of ents (their entries' vertices) in the batch at buf */
static uint32_t sq_fill(const float *M, const uint32_t *ents, uint32_t q, uint32_t buf)
{
    sq_head *h = (sq_head *)(void *)sq_payload;
    sq_in *v = (sq_in *)(void *)(h + 1);
    memcpy(h->M, M, 64);
    h->quads = q, h->ni = 6 * q;
    for (uint32_t j = 0; j < q; j++)
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t s = ents[j] + 0x20u * k;
            sq_in *d = &v[4 * j + k];
            memcpy(d->xyz, (const void *)ADDR(s), 12);
            d->color = MEM32(s + 0x10);
            memcpy(d->rest, (const void *)ADDR(buf + 0x80u * j + 0x20u * k + 0x14u), 12);
        }
    memcpy(v + 4 * q, (const void *)ADDR(buf + 0x1F400u), (size_t)h->ni * 2);
    return (uint32_t)(sizeof *h + (size_t)q * 4 * sizeof *v + (size_t)h->ni * 2);
}

/* the bases: MGameGL's device ([self]: +0xe8 0x1000fa80, +0x100 0x10003e30) and MGameD3D's
 * ([self+4]: +0xc4 the draw hook 0x10005170, +0xb8 0x10004fe0); 0 when not those */
static int sq_bases(uint32_t self, uint32_t *glb, uint32_t *d3b)
{
    const uint32_t gvt = MEM32(MEM32(self)), g = MEM32(gvt + 0xE8) - 0xFA80u;
    if (MEM32(gvt + 0x100) != g + 0x3E30u)
        return 0;
    const uint32_t dvt = MEM32(MEM32(self + 4)), d = MEM32(dvt + 0xC4) - 0x5170u;
    if (MEM32(dvt + 0xB8) != d + 0x4FE0u)
        return 0;
    *glb = g, *d3b = d;
    return 1;
}

static int sq_verify_on(void)
{
    if (sq.verify < 0)
        sq.verify = hal_option("quads_verify", 0) != 0;
    return sq.verify;
}

/* the batch drawn: the draw hook's bookkeeping as hle_5170 leaves it, the vertices made on the
 * render thread */
static void sq_flush(uint32_t D, const float *M, const uint32_t *ents, uint32_t q, uint32_t buf)
{
    const uint32_t bytes = sq_fill(M, ents, q, buf), nv = 4 * q, ni = 6 * q;
    /* `quads_nocount` (a diagnostic, 0 by default): the draw hook's two counters left as they
     * are; who reads them: docs/game/hle/exe/visibility.md « Who reads the draw counters » */
    static int nocount = -1;
    if (nocount < 0)
        nocount = hal_option("quads_nocount", 0) != 0;
    if (!nocount)
        MEM32(D + 0x12764u) += ni;
    d3d_draw_gen_indexed(4, MEM32(D + 0x1121Cu), nv, ni, sq_gen, sq_payload, bytes);
    MEM32(D + 0x11FC4u) = 0;
    if (!nocount)
        MEM32(D + 0x12D64u) += 1;
}

/* the loop natively, or 0 (nothing written): the lifted loop then */
static int sq_loop(uint32_t self, uint32_t F)
{
    if (sq_verify_on() || !GFX_NATIVE_ON("native_quads"))
        return 0;
    uint32_t glb, D;
    if (!sq_bases(self, &glb, &D))
        return 0;
    const uint32_t hb = D + 0x17040u;
    if (MEM32(hb + 0x1634u) || MEM32(D + 0x1121Cu) != 0x1E2u || MEM32(MEM32(D + 0x12564u)) != dx6_device_vtable() ||
        dx6_recording() || (!MEM32(hb + 0x1F9Cu) && MEM32(hb + 0x142Du) && MEM32(hb + 0x1448u)))
        return 0;                               /* an overlay, another format, another device, the hook's debug text */
    static uint32_t ents[SQ_MAX + 1];
    float M[16];
    memcpy(M, (const void *)ADDR(MEM32(glb + 0x12C68u)), 64);
    const double far_z = hle_f(0x49E010u), near_z = hle_f(0x49533Cu);
    const uint32_t buf = MEM32(self + 0x5670u), cnt = MEM32(F + 0x54);
    uint32_t lp = MEM32(F + 0x44), q = 0;
    int tested = 0;
    for (uint32_t i = 0; (int32_t)i < (int32_t)cnt; i++) {
        if ((int32_t)(i + 8) < (int32_t)cnt) {  /* the quad 8 entries on fetched ahead, its four vertices (2026-11-20) */
            const uint32_t pe = MEM32(lp + 32);
            if (pe)
                for (uint32_t k = 0; k < 4; k++)
                    __builtin_prefetch((const void *)ADDR(pe + 0x20u * k));
        }
        const uint32_t e = MEM32(lp);
        lp += 4;
        if (!e)
            continue;
        int keep = 1;
        for (uint32_t k = 0; k < 4 && keep; k++) {
            const uint32_t s = e + 0x20u * k;
            const double z = sq_z(M, hle_f32(s), hle_f32(s + 4), hle_f32(s + 8));
            tested = 1;
            keep = z < far_z && z >= near_z;
        }
        if (!keep)
            continue;
        ents[q++] = e;
        if (q == SQ_MAX)
            sq_flush(D, M, ents, q, buf), q = 0;
    }
    if (q)
        sq_flush(D, M, ents, q, buf);
    if (tested)
        hle_x87_clear_from(7);                  /* as the lifted loop's compares leave the x87 stack */
    MEM32(F + 0x44) = lp, MEM32(F + 0x1c) = 0, MEM32(F + 0x10) = 0, MEM32(F + 0x14) = 0;
    MEM32(F + 0x18) = MEM32(self), MEM32(F + 0x54) = 0;
    g_ebp = buf;
    static unsigned long calls;
    if (!(calls++ & 4095))
        fprintf(stderr, "[hle] exe 0x46d240: %lu native draws of the scene list's quads\n", calls);
    return 1;
}

/* quads_verify: the lifted loop's kept entries, and each of its draws against sq_gen */
static void sq_verify_begin(uint32_t self)
{
    uint32_t D;
    sq.vq = 0;
    if (!sq_bases(self, &sq.glb, &D))
        sq.glb = 0;
    else
        memcpy(sq.vM, (const void *)ADDR(MEM32(sq.glb + 0x12C68u)), 64);
}

static void sq_verify_keep(uint32_t e)
{
    if (sq.vq < (int)SQ_MAX)
        sq.vent[sq.vq] = e;
    sq.vq++;
}

static void sq_verify_draw(uint32_t buf, uint32_t nv, uint32_t ni)
{
    static uint8_t out[SQ_MAX * 128 + SQ_MAX * 12];
    const uint32_t q = (uint32_t)sq.vq;
    int bad = !sq.glb || q > SQ_MAX || nv != 4 * q || ni != 6 * q;
    if (!bad) {
        sq_fill(sq.vM, sq.vent, q, buf);
        sq_gen(sq_payload, out, nv);
        bad = memcmp(out, (const void *)ADDR(buf), (size_t)nv * 32) != 0 ||
              memcmp(out + (size_t)nv * 32, (const void *)ADDR(buf + 0x1F400u), (size_t)ni * 2) != 0;
    }
    sq.calls++, sq.quads += q, sq.bad += bad;
    if ((bad && sq.bad <= 8) || !(sq.calls & (sq.calls - 1)))
        fprintf(stderr, "[hle] quads_verify: %lu draws, %lu quads, %lu differ%s\n", sq.calls, sq.quads, sq.bad,
                bad ? " (this one)" : "");
    sq.vq = 0;
}
#endif

/* exe:0x46d240 (ecx the draw object [0x50b110]; list, f, a, flags, count), thiscall ret 0x14,
 * from 0x452570 once a frame: the scene list's quads. Spec: docs/game/hle/exe/visibility.md.
 * The state calls before and after as the lifted code makes them; each of the count entries
 * of the list (a pointer each, null skipped) is four 32-byte vertices: each through the
 * device's +0xe8 (MGameGL 0x1000fa80, run natively by its module's gl_method_at when it is
 * that method) into the batch at [this+0x5670], kept while its depth (+8) is below the float
 * at 0x49e010 and not below the one at 0x49533c (x87 compares: fld, fcomp, fnstsw ax); all
 * four kept: their colours (+0x10) copied, 4 vertices and 6 indices more, the batch drawn by
 * the device's +0xc4 at 4 000 vertices and at the end. A vertex refused: the batch's write
 * position back to the quad's first. */
static int hle_46d240(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t F = E - 0x40, self = g_ecx;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    hle_touch(E + 0x14, 4);                     /* the count's slot, the quads' counter: outside the check's window */
    MEM32(E - 0x34) = ebx0, MEM32(E - 0x38) = ebp0, MEM32(E - 0x3c) = esi0, MEM32(E - 0x40) = edi0;
    g_esi = self;
    uint32_t o;
    /* the state calls before the loop */
    o = MEM32(self + 4), g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0xE8));
    o = MEM32(self + 4), g_eax = o, g_edx = MEM32(o), g_ebx = 0;
    hle_flags_test(0);                          /* xor ebx, ebx */
    MEM32(F - 4) = g_ebx, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_edx + 0xE4));
    o = MEM32(self + 8), g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = g_ebx, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0x18));
    o = MEM32(self + 4), g_eax = o, g_edx = MEM32(o);
    MEM32(F - 4) = 0xFFFFFFFFu, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_edx + 0xAC));
    MEM32(F + 0x20) = 0x1B00u;
    hle_touch(self + 0x9A80u, 4);
    MEM32(self + 0x9A80u) = 0x1B00u;
    o = MEM32(self), g_eax = o, g_ecx = MEM32(o), g_edx = F + 0x20;
    MEM32(F - 4) = F + 0x20, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0x54));
    o = MEM32(0x50B114u), g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = o;
    method_at(F - 4, MEM32(g_ecx + 0x94));
    o = MEM32(0x50B118u), g_eax = o, g_edx = MEM32(o);
    MEM32(F - 4) = 0x508608u, MEM32(F - 8) = 1, MEM32(F - 0xc) = o;
    method_at(F - 0xc, MEM32(g_edx + 0x13C));
    o = MEM32(0x50B114u), g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 0x508648u, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0x8C));
    o = MEM32(0x50B118u), g_eax = o, g_edx = MEM32(o);
    MEM32(F - 4) = 0x508648u, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_edx + 0x148));
    o = MEM32(0x50B114u), g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = o;
    method_at(F - 4, MEM32(g_ecx + 0x98));
    o = MEM32(self + 4), g_eax = o, g_edx = MEM32(o);
    MEM32(F - 4) = 8, MEM32(F - 8) = 0x1E2u, MEM32(F - 0xc) = o;
    method_at(F - 0xc, MEM32(g_edx + 0x94));
    /* the loop */
#ifdef SR2_NATIVE_QUADS
    if (sq_loop(self, F))
        goto after;
#endif
    const uint32_t buf = MEM32(self + 0x5670u), dev = MEM32(self);
    g_ebp = buf, g_ecx = dev;
    MEM32(F + 0x1c) = buf + 0x1F400u;
    const uint32_t cnt = MEM32(F + 0x54);
    g_eax = cnt;
    flags_cmp(cnt, g_ebx);                      /* cmp eax, ebx */
    MEM32(F + 0x18) = dev, MEM32(F + 0x10) = g_ebx, MEM32(F + 0x14) = g_ebx;
    g_edi = buf;
    const double far_z = hle_f(0x49E010u), near_z = hle_f(0x49533Cu);
    int x87 = 0;
#ifdef SR2_NATIVE_QUADS
    if (sq.verify)
        sq_verify_begin(self);
#endif
    if ((int32_t)cnt > (int32_t)g_ebx) {
        MEM32(F + 0x1c) = cnt;
        int first = 1;
        do {
            if (!first)
                g_ecx = MEM32(F + 0x18);
            first = 0;
            const uint32_t lp = MEM32(F + 0x44);
            g_ebx = MEM32(lp);
            g_eax = lp + 4;
            hle_flags_test(g_ebx);
            MEM32(F + 0x44) = lp + 4;
            if (g_ebx) {
                int k = 0;
                for (;;) {                      /* the quad's vertices, through the device's +0xe8 */
                    uint32_t vt;
                    if (k == 0) {
                        vt = MEM32(g_ecx), g_eax = vt;
                        MEM32(F - 4) = g_ebx, MEM32(F - 8) = g_edi, MEM32(F - 0xc) = g_ecx;
                        MEM32(F + 0x54) = 4;
                    } else {
                        g_eax = MEM32(F + 0x18), vt = MEM32(g_eax), g_ecx = vt;
                        MEM32(F - 4) = g_ebx, MEM32(F - 8) = g_edi, MEM32(F - 0xc) = g_eax;
                    }
                    const uint32_t va = MEM32(vt + 0xE8);
                    MEM32(F - 0x10) = RECOMP_RETADDR;
                    g_esp = F - 0x10;
#ifdef SR2_HLE_DIRECT
                    if (!(sr2_hle_gl_method_at && sr2_hle_gl_method_at(va, F - 0x10)))
#endif
                        method_at(F - 0xc, va);
                    const double z = hle_f(g_edi + 8);
                    g_eax = fnstsw_ax(g_eax, z, far_z);   /* fld [edi+8]; fcomp far; fnstsw ax */
                    if (!x87)
                        hle_x87_clear_from(7), x87 = 1;
                    int keep = 0;
                    const int near_seen = !(z >= far_z);   /* C0: below or unordered */
                    if (near_seen) {
                        g_eax = fnstsw_ax(g_eax, z, near_z);
                        keep = z >= near_z;     /* jne on C0: below or unordered */
                    }
                    g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = ((g_eax >> 8) & 0xFFu) << 24, g_flag_b = 1u << 24, g_flag_cf = 0;
                    if (!keep) {                /* refused: [esp+0x54] not zero; the write position back */
                        if (k > 0 || near_seen) {   /* through 0x46d3b6: mov eax, [esp+0x54]; test eax, eax */
                            g_eax = MEM32(F + 0x54);
                            hle_flags_test(g_eax);
                        }
                        g_edx = (MEM32(F + 0x54) - 4u) << 5;   /* add edx, -4; shl edx, 5; add edi, edx */
                        flags_add(g_edi, g_edx);
                        g_edi += g_edx;
                        break;
                    }
                    g_eax = MEM32(F + 0x54) - 1u;
                    g_edi += 0x20, g_ebx += 0x20;
                    g_flag_k = FK_DEC, g_flag_a = g_eax + 1u, g_flag_b = 1;
                    MEM32(F + 0x54) = g_eax;
                    if (g_eax) {
                        k++;
                        continue;
                    }
                    /* all four kept: their colours copied */
                    g_edi -= 0x80, g_ebx -= 0x70;
                    for (int c = 0; c < 4; c++) {
                        g_edx = MEM32(g_ebx);
                        hle_touch(g_edi + 0x10, 4);
                        MEM32(g_edi + 0x10) = g_edx;
                        g_edi += 0x20, g_ebx += 0x20;
                    }
#ifdef SR2_NATIVE_QUADS
                    if (sq.verify)
                        sq_verify_keep(MEM32(MEM32(F + 0x44) - 4u));
#endif
                    const uint32_t nv = MEM32(F + 0x10) + 4u, ni = MEM32(F + 0x14) + 6u;
                    MEM32(F + 0x14) = ni, MEM32(F + 0x10) = nv;
                    g_eax = nv, g_ebx = ni;
                    flags_cmp(nv, 0xFA0u);
                    if (nv >= 0xFA0u) {         /* the batch full: drawn */
#ifdef SR2_NATIVE_QUADS
                        if (sq.verify)
                            sq_verify_draw(buf, nv, ni);
#endif
                        o = MEM32(self + 4), g_eax = o, g_edx = MEM32(o);
                        MEM32(F - 4) = ni, MEM32(F - 8) = buf + 0x1F400u, MEM32(F - 0xc) = nv;
                        MEM32(F - 0x10) = buf, MEM32(F - 0x14) = o;
                        g_ecx = nv;
                        method_at(F - 0x14, MEM32(g_edx + 0xC4));
                        g_eax = 0;
                        hle_flags_test(0);
                        MEM32(F + 0x14) = 0, MEM32(F + 0x10) = 0;
                        g_edi = buf;
                    }
                    break;
                }
            }
            const uint32_t left = MEM32(F + 0x1c) - 1u;   /* dec [esp+0x1c] */
            MEM32(F + 0x1c) = left;
            g_flag_k = FK_DEC, g_flag_a = left + 1u, g_flag_b = 1;
            if (!left)
                break;
        } while (1);
        g_edx = MEM32(F + 0x10);
        hle_flags_test(g_edx);
        if (g_edx) {                            /* the rest of the batch */
#ifdef SR2_NATIVE_QUADS
            if (sq.verify)
                sq_verify_draw(buf, g_edx, MEM32(F + 0x14));
#endif
            g_ecx = MEM32(F + 0x14);
            o = MEM32(self + 4), g_eax = o, g_edi = MEM32(o);
            MEM32(F - 4) = g_ecx, MEM32(F - 8) = buf + 0x1F400u, MEM32(F - 0xc) = g_edx;
            MEM32(F - 0x10) = buf, MEM32(F - 0x14) = o;
            g_ecx = buf + 0x1F400u;
            method_at(F - 0x14, MEM32(g_edi + 0xC4));
        }
    }
#ifdef SR2_NATIVE_QUADS
after:
#endif
    /* the state calls after */
    o = MEM32(0x50B118u), g_eax = o, g_edx = MEM32(o);
    MEM32(F - 4) = 0x508608u, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_edx + 0x148));
    o = MEM32(self + 4), g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0xE4));
    o = MEM32(self + 4), g_eax = o, g_edx = MEM32(o);
    MEM32(F - 4) = 0, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_edx + 0xE8));
    o = MEM32(self + 8), g_esi = o, g_eax = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_eax + 0x18));
    g_edi = MEM32(F), g_esi = MEM32(F + 4), g_ebp = MEM32(F + 8), g_ebx = MEM32(F + 0xc);   /* the pops */
    flags_add(F + 0x10, 0x30);                  /* add esp, 0x30 */
    g_esp = E + 4 + 0x14;                       /* ret 0x14 */
    return 1;
}

/* exe:0x47bed0's sort, natively: the [0x5530f8] entries of 0x14 bytes at 0x54e2c0 put in
 * order of their object's +0xc (unsigned) by the lifted code's exchange (each entry against
 * every later one, swapped when its key is above), on a copy of the keys: the same order,
 * equal keys included, and the frame's swap slot (tmp, 20 bytes) as the last swap left it */
/* the entries sorted on a copy (a global, owner 2026-11-14: no limit written in the code; read
 * once): more are sorted in guest memory, the same exchange, slower, counted (bed0_over) */
uint32_t sr2_scene_sort_max = 1024;
static uint32_t (*bed0_ent)[5], *bed0_key, bed0_max;
static unsigned long bed0_over;
static void bed0_sort(uint32_t n, uint32_t tmp)
{
    const uint32_t A = 0x54E2C0u;
    if (!bed0_ent && sr2_scene_sort_max) {
        bed0_ent = calloc(sr2_scene_sort_max, sizeof *bed0_ent), bed0_key = calloc(sr2_scene_sort_max, sizeof *bed0_key);
        bed0_max = bed0_ent && bed0_key ? sr2_scene_sort_max : 0;
    }
    if (n > bed0_max) {                         /* the same exchange in guest memory */
        if (pow2_hit(&bed0_over))
            fprintf(stderr, "[hle] exe 0x47bed0: limit reached: %lu sorts of more than sr2_scene_sort_max entries, in guest memory\n", bed0_over);
        for (uint32_t i = 0; i + 1 < n; i++)
            for (uint32_t j = i + 1; j < n; j++)
                if (MEM32(MEM32(A + 0x14 * i) + 0xC) > MEM32(MEM32(A + 0x14 * j) + 0xC)) {
                    memcpy((void *)ADDR(tmp), (const void *)ADDR(A + 0x14 * i), 0x14);
                    memcpy((void *)ADDR(A + 0x14 * i), (const void *)ADDR(A + 0x14 * j), 0x14);
                    memcpy((void *)ADDR(A + 0x14 * j), (const void *)ADDR(tmp), 0x14);
                }
        return;
    }
    memcpy(bed0_ent, (const void *)ADDR(A), 0x14 * n);
    for (uint32_t i = 0; i < n; i++)
        bed0_key[i] = MEM32(bed0_ent[i][0] + 0xC);
    int swapped = 0;
    uint32_t last[5];
    for (uint32_t i = 0; i + 1 < n; i++)
        for (uint32_t j = i + 1; j < n; j++)
            if (bed0_key[i] > bed0_key[j]) {
                memcpy(last, bed0_ent[i], sizeof last);
                memcpy(bed0_ent[i], bed0_ent[j], sizeof last);
                memcpy(bed0_ent[j], last, sizeof last);
                const uint32_t k = bed0_key[i];
                bed0_key[i] = bed0_key[j], bed0_key[j] = k;
                swapped = 1;
            }
    if (swapped) {
        hle_touch(A, 0x14 * n);
        memcpy((void *)ADDR(A), bed0_ent, 0x14 * n);
        memcpy((void *)ADDR(tmp), last, sizeof last);
    }
}

/* exe:0x47bed0 (ecx the scene; three arguments), thiscall ret 0xc: the scene drawn. Spec:
 * docs/game/hle/exe/visibility.md. The calls as the lifted code makes them; the sort of the
 * collected entries natively (bed0_sort). */
static int hle_47bed0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, F = E - 0x1c;
    MEM32(F) = g_esi;                           /* sub esp, 0x18; push esi */
    g_esi = self;
    uint32_t o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o, MEM32(F + 4) = self;
    method_at(F - 8, MEM32(g_ecx + 0x108));
    g_ecx = g_esi;
    RECOMP_CALL_SITE(0x0047BEF1u);
    call_atn(F, 0x00470FF0u, sub_00470FF0);
    g_ecx = g_esi;
    RECOMP_CALL_SITE(0x0047BEF8u);
    call_atn(F, 0x0047B170u, sub_0047B170);
    g_ecx = g_esi;
    hle_touch(0x5530F8u, 4);
    MEM32(0x5530F8u) = 0;
    RECOMP_CALL_SITE(0x0047BF09u);
    call_atn(F, 0x0047B470u, sub_0047B470);
    g_eax = MEM32(g_esi + 0x22E4u);
    hle_flags_test(g_eax);
    int alt = 0;
    if (g_eax) {
        g_edx = MEM32(0x50B108u);
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = (uint32_t)MEM8(g_edx + 0x44) << 24, g_flag_b = 0x10u << 24, g_flag_cf = 0;
        alt = !(MEM8(g_edx + 0x44) & 0x10);
    }
    if (alt) {
        g_eax = MEM32(F + 0x28), g_ecx = MEM32(F + 0x20);
        MEM32(F - 4) = g_eax, MEM32(F - 8) = g_ecx;
        g_ecx = g_esi;
        RECOMP_CALL_SITE(0x0047BF30u);
        call_atn(F - 8, 0x0047BDB0u, sub_0047BDB0);
    } else {
        g_edx = MEM32(F + 0x28), g_eax = MEM32(F + 0x20);
        MEM32(F - 4) = g_edx, MEM32(F - 8) = g_eax;
        g_ecx = g_esi;
        RECOMP_CALL_SITE(0x0047BF43u);
        call_atn(F - 8, 0x0047B8B0u, sub_0047B8B0);
    }
    const uint32_t n = MEM32(0x5530F8u);
    g_ecx = n;
    hle_flags_test(n);
    if ((int32_t)n > 0) {                       /* push ebx, ebp, edi; the sort; pop */
        MEM32(F - 4) = g_ebx, MEM32(F - 8) = g_ebp, MEM32(F - 0xc) = g_edi;
        bed0_sort(n, F + 8);
        /* the loop's registers end as: ebp n + 1, edx the entry after the last, eax n
         * (a compare with ecx n last), esi the scene; ebx, ebp, edi popped back */
        g_eax = n, g_edx = 0x54E2C0u + 0x14u * n;
        g_esi = MEM32(F + 4);
        flags_cmp(n, n);
    }
    o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0xFC));
    const uint32_t two = MEM32(0x553504u);
    g_eax = two;
    hle_flags_test(two);
    if (two) {
        o = MEM32(0x50B118u);
        g_eax = o, g_edx = MEM32(o);
        MEM32(F - 4) = 1, MEM32(F - 8) = o;
        method_at(F - 8, MEM32(g_edx + 0xE4));
    }
    g_eax = MEM32(0x50AFD8u), g_ecx = MEM32(0x5530F8u);
    MEM32(F - 4) = g_eax, MEM32(F - 8) = g_ecx, MEM32(F - 0xc) = 0x54E2C0u;
    g_ecx = MEM32(0x50B110u);
    RECOMP_CALL_SITE(two ? 0x0047BFFAu : 0x0047C03Au);
    call_atn(F - 0xc, 0x0046CFC0u, sub_0046CFC0);
    if (two) {
        o = MEM32(0x50B118u);
        g_eax = o, g_edx = MEM32(o);
        MEM32(F - 4) = 0, MEM32(F - 8) = o;
        method_at(F - 8, MEM32(g_edx + 0xE4));
    }
    g_edx = MEM32(F + 0x24);
    MEM32(F - 4) = g_edx;
    g_ecx = g_esi;
    RECOMP_CALL_SITE(two ? 0x0047C016u : 0x0047C046u);
    call_atn(F - 4, 0x0047B610u, sub_0047B610);
    g_esi = MEM32(F);                           /* pop esi; add esp, 0x18; ret 0xc */
    flags_add(E - 0x18, 0x18);
    g_esp = E + 4 + 0xc;
    return 1;
}

/* exe:0x47b610 (ecx the scene; arg), thiscall ret 4: the scene's second pass, after 0x46cfc0
 * (0x47bed0 calls it last). Spec: docs/game/hle/exe/visibility.md « exe:0x47b610 ». Skipped when
 * the race block's +0x38 is 4 and bit 5 of its +0x44 is set. Else, between the device
 * [0x50b118]'s +0xf0 and +0xe8 set to 1 and back to 0: the batch [0x5530e0] emptied, the
 * renderer [0x50b110]'s +0xf688 = 0 and its [+8]'s +0x18 (0); the items of the scene's
 * [+0x22d8]'s +4 list sorted by 0x47b810 into 0x5530fc; per item, on a change of its material
 * key (+0xc's +0xc) the batch flushed (0x47b7a0) and the item's +0x14, +0x20 (arg); every
 * piece of its chain (+8) through +0x18; the item's +0x1c. Then the batch flushed, +0xf688 = 1
 * and [+8]'s +0x18 (1); the 12 buckets at [+0x22d8] + 0x10 (0xc apart): each node chain (+8)
 * of each bucket, its pieces (+4, chained by +8): the bucket's first piece's +0x14 and +0x20
 * (arg), each piece's +4 (visible?) then +0x18 when it answers non-zero, the first piece's +0x1c
 * at the bucket's end. The methods called as the lifted code calls them, with its registers. */
static int hle_47b610(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    MEM32(E - 4) = g_ecx;                       /* push ecx */
    g_eax = MEM32(0x50B108u);
    MEM32(E - 8) = g_esi;                       /* push esi */
    g_esi = self;
    flags_cmp(MEM32(g_eax + 0x38), 4);
    MEM32(E - 4) = self;                        /* mov [esp + 4], esi */
    if (MEM32(g_eax + 0x38) == 4) {
        const uint32_t b = MEM8(g_eax + 0x44);
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = b << 24, g_flag_b = 0x20u << 24, g_flag_cf = 0;
        if (b & 0x20) {                         /* 0x47b792: pop esi; pop ecx; ret 4 */
            g_esi = MEM32(E - 8), g_ecx = MEM32(E - 4);
            g_esp = E + 8;
            return 1;
        }
    }
    const uint32_t S = E - 0x14;                /* esp after push ebx, ebp, edi */
    MEM32(E - 0xC) = g_ebx, MEM32(E - 0x10) = g_ebp, MEM32(E - 0x14) = g_edi;
    uint32_t o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(S - 4) = 1, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_ecx + 0xF0));
    o = MEM32(0x50B118u);
    g_eax = o, g_edx = MEM32(o);
    MEM32(S - 4) = 1, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_edx + 0xE8));
    g_eax = MEM32(0x5530E0u);
    g_ebx = 0;
    hle_touch(g_eax + 0xC, 8);
    MEM32(g_eax + 0x10) = 0;
    g_ecx = MEM32(0x5530E0u);
    MEM32(g_ecx + 0xC) = 0;
    g_eax = MEM32(0x50B110u);
    hle_touch(g_eax + 0xF688u, 4);
    MEM32(g_eax + 0xF688u) = 0;
    g_eax = MEM32(g_eax + 8);
    g_edx = MEM32(g_eax);
    MEM32(S - 4) = 0, MEM32(S - 8) = g_eax;
    g_edi = 0xFFFFFFFEu;
    method_at(S - 8, MEM32(g_edx + 0x18));
    g_eax = MEM32(g_esi + 0x22D8u);
    g_ecx = MEM32(g_eax + 4);
    MEM32(S - 4) = g_ecx;
    RECOMP_CALL_SITE(0x0047B687u);
    call_atn(S - 4, 0x0047B810u, sub_0047B810);
    g_ebp = g_eax;
    flags_cmp(g_ebp, g_ebx);
    if (g_ebp) {
        g_ebx = 0x5530FCu;
        do {
            g_esi = MEM32(g_ebx);
            g_edx = MEM32(g_esi + 0xC);
            g_eax = MEM32(g_edx + 0xC);
            flags_cmp(g_edi, g_eax);
            if (g_edi != g_eax) {
                g_edi = g_eax;
                RECOMP_CALL_SITE(0x0047B6A8u);
                call_atn(S, 0x0047B7A0u, sub_0047B7A0);
                g_eax = MEM32(g_esi);
                g_ecx = g_esi;
                method_at(S, MEM32(g_eax + 0x14));
                g_eax = MEM32(S + 0x18);            /* the argument */
                g_edx = MEM32(g_esi);
                MEM32(S - 4) = g_eax;
                g_ecx = g_esi;
                method_at(S - 4, MEM32(g_edx + 0x20));
            }
            do {                                /* 0x47b6c0: the item's pieces */
                g_edx = MEM32(g_esi);
                g_ecx = g_esi;
                method_at(S, MEM32(g_edx + 0x18));
                g_esi = MEM32(g_esi + 8);
                hle_flags_test(g_esi);
            } while (g_esi);
            g_ecx = MEM32(g_ebx);
            g_eax = MEM32(g_ecx);
            method_at(S, MEM32(g_eax + 0x1C));
            flags_add(g_ebx, 4);
            g_ebx += 4;
            g_flag_k = FK_DEC, g_flag_a = g_ebp, g_flag_b = 1;   /* dec ebp: the old value, the carry kept */
            g_ebp--;
        } while (g_ebp);
        g_esi = MEM32(S + 0x10);                /* the scene, from the saved ecx slot */
    }
    RECOMP_CALL_SITE(0x0047B6DFu);
    call_atn(S, 0x0047B7A0u, sub_0047B7A0);
    g_eax = MEM32(0x50B110u);
    hle_touch(g_eax + 0xF688u, 4);
    MEM32(g_eax + 0xF688u) = 1;
    g_eax = MEM32(g_eax + 8);
    g_ecx = MEM32(g_eax);
    MEM32(S - 4) = 1, MEM32(S - 8) = g_eax;
    method_at(S - 8, MEM32(g_ecx + 0x18));
    g_eax = MEM32(g_esi + 0x22D8u) + 0xC;
    flags_add(g_eax - 0xC, 0xC);
    g_ebp = g_eax + 4;
    MEM32(S + 0x10) = 0xC;                      /* the buckets' count, in the saved ecx slot */
    do {
        g_ebx = MEM32(g_ebp);
        g_ebp += 0xC;
        g_edi = 0;
        hle_flags_test(g_ebx);
        while (g_ebx) {
            g_esi = MEM32(g_ebx + 4);
            hle_flags_test(g_esi);
            while (g_esi) {
                hle_flags_test(g_edi);
                if (!g_edi) {
                    g_edx = MEM32(g_esi);
                    g_ecx = g_esi;
                    g_edi = g_esi;
                    method_at(S, MEM32(g_edx + 0x14));
                    g_ecx = MEM32(S + 0x18);
                    g_eax = MEM32(g_esi);
                    MEM32(S - 4) = g_ecx;
                    g_ecx = g_esi;
                    method_at(S - 4, MEM32(g_eax + 0x20));
                }
                g_edx = MEM32(g_esi);
                g_ecx = g_esi;
                method_at(S, MEM32(g_edx + 4));
                hle_flags_test(g_eax);
                if (g_eax) {
                    g_eax = MEM32(g_esi);
                    g_ecx = g_esi;
                    method_at(S, MEM32(g_eax + 0x18));
                }
                g_esi = MEM32(g_esi + 8);
                hle_flags_test(g_esi);
            }
            g_ebx = MEM32(g_ebx + 8);
            hle_flags_test(g_ebx);
        }
        hle_flags_test(g_edi);
        if (g_edi) {
            g_edx = MEM32(g_edi);
            g_ecx = g_edi;
            method_at(S, MEM32(g_edx + 0x1C));
        }
        const uint32_t was = MEM32(S + 0x10);    /* dec [esp + 0x10]: the old value, the carry kept */
        MEM32(S + 0x10) = was - 1;
        g_flag_k = FK_DEC, g_flag_a = was, g_flag_b = 1;
    } while (MEM32(S + 0x10));
    o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(S - 4) = 0, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_ecx + 0xF0));
    o = MEM32(0x50B118u);
    g_eax = o, g_edx = MEM32(o);
    MEM32(S - 4) = 0, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_edx + 0xE8));
    g_edi = MEM32(E - 0x14), g_ebp = MEM32(E - 0x10), g_ebx = MEM32(E - 0xC);
    g_esi = MEM32(E - 8), g_ecx = MEM32(E - 4);
    g_esp = E + 8;
    return 1;
}

/* a method of MGameGL's device at its return slot sp: its routine when it is one of
 * gl_method_at's (MGameGL/device.c), else the method through its call (esp sp + 4 after
 * the call's push: the arguments below sp + 4) */
static void gl_method(uint32_t sp, uint32_t va)
{
    MEM32(sp) = RECOMP_RETADDR;
    g_esp = sp;
#ifdef SR2_HLE_DIRECT
    if (sr2_hle_gl_method_at && sr2_hle_gl_method_at(va, sp))
        return;
#endif
    method_at(sp + 4, va);
}

/* exe:0x47c050 (ecx kept, node), thiscall ret 4: the scene's tree of nodes collected
 * into the list at 0x54e2c0 ([0x5530f8] entries of 0x14 bytes). For the node and its
 * siblings (+0x64): when its level (+0x6c) is not above [[0x50afdc]+0x4c], its centre
 * (+0x10) through the device [0x50b114]'s +0xe8 (MGameGL 0x1000fa80) into the next
 * entry's +4, its radius (+0x1c) into the entry's +0x10, and the sphere test +0xf8
 * (0x10003da0) on that entry: passed, the entry's +0 = the node and the count + 1;
 * then its children (+0x60) the same way (the routine again). Both methods by
 * MGameGL's routines when they are those. */
static void hle_47c050_at(uint32_t E)
{
    const uint32_t ebp0 = g_ebp, edi0 = g_edi, node0 = MEM32(E + 4);
    MEM32(E - 4) = ebp0, MEM32(E - 8) = edi0;   /* push ebp; push edi */
    g_ebp = g_ecx;
    uint32_t edi = node0;
    if (edi) {
        const uint32_t ebx0 = g_ebx, esi0 = g_esi, S = E - 0x10;
        g_eax = MEM32(0x5530F8u);
        MEM32(E - 0xc) = ebx0, MEM32(E - 0x10) = esi0;
        do {
            g_edi = edi;
            g_edx = MEM32(0x50AFDCu);
            g_ecx = MEM32(edi + 0x6C);
            if (!(g_ecx > MEM32(g_edx + 0x4C))) {
                const uint32_t esi = 0x54E2C4u + 0x14u * g_eax, ebx = edi + 0x10;
                uint32_t dev = MEM32(0x50B114u);
                g_eax = dev, g_ecx = MEM32(dev), g_ebx = ebx, g_esi = esi;
                MEM32(S - 4) = ebx, MEM32(S - 8) = esi, MEM32(S - 0xc) = dev;
                gl_method(S - 0x10, MEM32(g_ecx + 0xE8));
                g_edx = MEM32(ebx + 0xC);
                hle_touch(esi + 0xC, 4);
                MEM32(esi + 0xC) = g_edx;
                dev = MEM32(0x50B114u);
                g_eax = dev, g_ecx = MEM32(dev);
                MEM32(S - 4) = esi, MEM32(S - 8) = dev;
                gl_method(S - 0xc, MEM32(g_ecx + 0xF8));
                const uint32_t seen = g_eax;
                g_eax = MEM32(0x5530F8u);
                if (seen) {
                    g_edx = g_eax * 5u;
                    hle_touch(0x54E2C0u + 4u * g_edx, 4);
                    hle_touch(0x5530F8u, 4);
                    MEM32(0x54E2C0u + 4u * g_edx) = edi;
                    g_eax += 1;
                    MEM32(0x5530F8u) = g_eax;
                }
            }
            g_ecx = MEM32(edi + 0x60);
            if (g_ecx) {                        /* push ecx; mov ecx, ebp; call 0x47c050 */
                MEM32(S - 4) = g_ecx, MEM32(S - 8) = RECOMP_RETADDR;
                g_esp = S - 8;
                g_edi = edi;
                g_ecx = g_ebp;
                hle_47c050_at(S - 8);
                g_eax = MEM32(0x5530F8u);
            }
            edi = MEM32(edi + 0x64);
            g_edi = edi;
        } while (edi);
        g_esi = MEM32(E - 0x10), g_ebx = MEM32(E - 0xc);
    }
    hle_flags_test(edi);                        /* test edi, edi */
    g_edi = MEM32(E - 8), g_ebp = MEM32(E - 4);
    g_esp = E + 8;                              /* ret 4 */
}

static int hle_47c050(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    hle_47c050_at(g_esp);
    return 1;
}
