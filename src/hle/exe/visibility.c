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
    uint32_t last = 0xFFFFFFFFu;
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
            for (uint32_t i = n; i-- > 0;)     /* the last entry with a model, from the end: the list read once */
                if (MEM32(ents + 0x18u * i + 0x14)) {
                    last = i;
                    break;
                }
            batch = last != 0xFFFFFFFFu ? (sr2_hle_e30_batch ? 2 : 1) : 0;
            if (batch) {
                static int told;
                if (!told++)
                    fprintf(stderr, "[hle] exe 0x452570: the visibility loop in one go (all but its last test as verdicts)\n");
                hle_touch(t0, 4u * n);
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
            if (sr2_hle_e30_batch(MEM32(list + 4), last, MEM32(G_SCENE_VISIBILITY_TABLE), 75.0f, &reached, &cnt) == 0) {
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
            if (!hle_452af0()) {
                g_esp = fp - 4;
                call_at(fp - 4, sub_00452AF0);
            }
            ecx = g_ecx, edx = g_edx;
            ebx++;
        }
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
        call_at(s2 - 0x14, sub_0046D240);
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
        call_at(e - 4, icall_must(MEM32(v + 0x90), 0x0045E31Fu));
        e = g_esp, d = MEM32(G_MGAMEGL_DEVICE), v = MEM32(d);            /* lea edx, [esi+0x10]; push edx; push eax; call [ecx+0xa0] */
        MEM32(e - 4) = g_esi + 0x10, MEM32(e - 8) = d;
        g_eax = d, g_ecx = v, g_edx = g_esi + 0x10;
        RECOMP_CALL_SITE(0x0045E337u);
        call_at(e - 8, icall_must(MEM32(v + 0xA0), 0x0045E331u));
        e = g_esp;                                                /* mov eax, [esi+0xc]; mov ecx, [0x50b110]; push eax; call */
        g_eax = MEM32(g_esi + 0xC), g_ecx = MEM32(0x50B110u);
        MEM32(e - 4) = g_eax;
        RECOMP_CALL_SITE(0x0045E346u);
        call_at(e - 4, sub_0046CEF0);
        e = g_esp, d = MEM32(G_MGAMEGL_DEVICE), v = MEM32(d);            /* push eax; call [ecx+0x98] */
        MEM32(e - 4) = d;
        g_eax = d, g_ecx = v;
        RECOMP_CALL_SITE(0x0045E354u);
        call_at(e - 4, icall_must(MEM32(v + 0x98), 0x0045E34Eu));
    }
    g_esi = MEM32(g_esp);                       /* pop esi; ret */
    g_esp = g_esp + 8;
    return 1;
}
