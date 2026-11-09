/* exe/grid.c — the 8-unit grid passes: a point put on the grid (0x454360),
 * the pass (0x454500) and its sibling (0x4547b0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* exe:0x454360 (out, q, p; stdcall, ret 0xc): a point of the pass 0x454500
 * draws (~230 a call, 0.3 calls a frame: the slow frames' first cause in the
 * console's run20) put on an 8-unit grid. d = q - p (0x46b730), v = d +
 * (80000, 80000, 80000) (0x46b6f0, the floats at its frame's bottom); per
 * axis: f = v - floor(v) (the library floor, x87 double), i = __ftol(v + c)
 * & 7 with c the float at 0x49acd0, out = (float)((i - c) + f). Every stack
 * slot the function and its four callees write, in their order; the x87
 * pushes and pops; eax the last `& 7`, edx the last __ftol's high word, ecx
 * the last floor's, xmm0-2 the add's; the flags of the final add esp, 0x30.
 * The floor's routine runs where it would be called (or its lifted code). */
static int hle_454360(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t S = E - 0x30, esi0 = g_esi, p = MEM32(E + 0xc), q = MEM32(E + 8);
    const float c = sse_f32(MEM32(0x49ACD0u));
    /* the point's four words at S+0x10, the pushes, the constant vector at S */
    const uint32_t p0 = MEM32(p), p1 = MEM32(p + 4);        /* the reads between the writes, in their order */
    MEM32(S + 0x10) = p0;
    const uint32_t p2 = MEM32(p + 8);
    MEM32(S + 0x14) = p1;
    const uint32_t p3 = MEM32(p + 0xc);
    MEM32(S - 4) = esi0;
    MEM32(S + 0x18) = p2;
    MEM32(S - 8) = S + 0x10;
    MEM32(S + 0x1c) = p3;
    MEM32(S - 0xc) = q;
    MEM32(S - 0x10) = S + 0x10;
    MEM32(S) = MEM32(S + 4) = MEM32(S + 8) = 0x479C4000u;
    MEM32(S - 0x14) = RECOMP_RETADDR;                        /* call 0x46b730: d = q - p at S+0x10 */
    vec3_at(S - 0x14, 1);
    MEM32(S + 0x20) = MEM32(S + 0x10), MEM32(S + 0x24) = MEM32(S + 0x14), MEM32(S + 0x28) = MEM32(S + 0x18);
    MEM32(S - 0x14) = S + 0x20;
    MEM32(S + 0x2c) = MEM32(S + 0x1c);
    MEM32(S - 0x18) = S, MEM32(S - 0x1c) = S;
    MEM32(S - 0x20) = RECOMP_RETADDR;                        /* call 0x46b6f0: v = k + d at S */
    vec3_at(S - 0x20, 0);
    /* x: fld v0; fstp qword [S-0xc]; v0's bits over the third argument's slot */
    const uint32_t v0b = MEM32(S);
    fp_push_impl(g_st, &g_fp_top, (double)sse_f32(v0b));
    {
        const double t = fp_pop_impl(g_st, &g_fp_top);
        memcpy((void *)ADDR(S - 0xc), &t, 8);
    }
    MEM32(S + 0x3c) = v0b;
    g_ecx = v0b;
    hle_touch(MEM32(E + 4), 12);
    uint32_t out = 0;
    for (int k = 0; k < 3; k++) {
        const uint32_t sp = k < 2 ? S - 0xc : S - 4;          /* esp at the axis's ftol: after add esp, 8 for z */
        if (k > 0) {                                         /* fld v_k; fstp qword [S-0xc] */
            fp_push_impl(g_st, &g_fp_top, (double)sse_f32(MEM32(S + 4u * (uint32_t)k)));
            const double t = fp_pop_impl(g_st, &g_fp_top);
            memcpy((void *)ADDR(S - 0xc), &t, 8);
        }
        floor_at(S - 0x10);                                  /* floor(v_k) */
        g_st[0] = (double)sse_f32(MEM32(S + 0x3c)) - g_st[0]; /* fsubr: v_k - floor */
        fp_push_impl(g_st, &g_fp_top, (double)sse_f32(MEM32(S + 4u * (uint32_t)k)));
        g_st[0] += (double)c;
        MEM32(sp - 4) = RECOMP_RETADDR;                      /* call __ftol */
        ftol_at(sp - 4);
        if (k == 0) {
            out = MEM32(S + 0x34);                           /* mov esi, [esp+0x40] */
            g_esi = out;
            g_edx = MEM32(S + 4);
        }
        g_eax &= 7;
        hle_flags_test(g_eax);
        MEM32(S + 0x3c) = g_eax;
        fp_push_impl(g_st, &g_fp_top, (double)(int32_t)g_eax);
        if (k == 0)
            MEM32(S + 0x3c) = g_edx;
        else if (k == 1) {
            g_eax = MEM32(S + 8);
            MEM32(S + 0x3c) = g_eax;
        }
        g_st[0] -= (double)c;
        g_st[0] += g_st[1];
        const float r = (float)fp_pop_impl(g_st, &g_fp_top);
        memcpy((void *)ADDR(out + 4u * (uint32_t)k), &r, 4);
        if (k == 2)
            g_esi = esi0;                                    /* pop esi before the last fstp st(0) */
        (void)fp_pop_impl(g_st, &g_fp_top);                  /* fstp st(0) */
    }
    g_flag_a = S, g_flag_b = 0x30, g_flag_cf = (uint32_t)(S + 0x30u < S), g_flag_k = FK_ADD;
    g_esp = E + 0x10;
    return 1;
}

/* 0x454360's result alone (out's three floats), for every item of the pass
 * but its last: the same operations as hle_454360 (the float subtraction and
 * addition, the floor, the chop to an integer, its low three bits, the double
 * sums rounded to float), none of its stack slots or x87 pushes, which the
 * last item's whole run leaves as the lifted code does (every item writes the
 * same slots and goes as deep on the x87 stack). 0 when a case the routine
 * handles otherwise could arise: the floor not rounding down, the precision
 * exception unmasked, a value not finite or not within 2^31. */
static int place_fast(uint32_t out, uint32_t q, uint32_t p)
{
    const uint16_t cw = g_fpu_cw;
    if (!(cw & 0x20) || ((MEM32(0x4D0430u) >> 10) & 3) != 1)
        return 0;
    const float c = sse_f32(MEM32(0x49ACD0u));
    float r[3];
    for (int k = 0; k < 3; k++) {
        const float d = (float)(sse_f32(MEM32(q + 4u * (uint32_t)k)) - sse_f32(MEM32(p + 4u * (uint32_t)k)));
        const float v = (float)(80000.0f + d);
        const double dv = v;
        if (!(dv > -2147483000.0 && dv < 2147483000.0) || dv == 0.0)
            return 0;                                   /* (a zero: floor keeps its sign) */
        double fl = (double)(int32_t)dv;                /* floor */
        if (fl > dv)
            fl -= 1.0;
        const double f = dv - fl, t = dv + (double)c;
        if (!(t > -2147483648.0 && t < 2147483647.0))
            return 0;
        const int32_t i = (int32_t)t & 7;               /* chop, as __ftol */
        r[k] = (float)(((double)i - (double)c) + f);
    }
    for (int k = 0; k < 3; k++)
        hle_put_f32(out + 4u * (uint32_t)k, r[k]);
    return 1;
}

/* exe:0x454500 (ecx the pass's object, count, index), thiscall ret 8: a pass
 * that draws `count` items (32 bytes each from [obj+0x20]) of the model
 * [[obj+0x18]+0xc] through the 3D device ([0x50b114]) as one batch (+0x68,
 * +0x70 per item, +0x6c), each item put on an 8-unit grid around a point
 * (0x454360, routine above) and tested by the device's +0x100 (radius 0.03,
 * far 10000). Before it: the 2D device ([0x50b118]) +0xac/+0xe8/+0xf0/+0xfc/
 * +0xe4, the texture (+0x54), the origin (0x411690 or [obj+0x14], then
 * 0x4544c0, then plus [obj+0x38+16 index]); after it +0xfc again. Every step
 * as the lifted code makes it: the same calls with the same registers, the
 * frame's slots, the vector helpers 0x46b6f0/0x46b730 and the length 0x46b7a0
 * (its x87 pushes) inline, the sphere test by MGameGL's routine when it is the
 * device's method. The arcade's second course: ~220 items a frame, 3.1 ms on
 * the console with the per-item calls (run23). */
static int hle_454500(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t count = MEM32(E + 4), index = MEM32(E + 8), obj = g_ecx;
    const uint32_t ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    const uint32_t L = E - 0x70;                    /* esp after sub esp, 0x70 */
    if ((int32_t)count <= 0 || !MEM32(0x4E67E4u)) {
        if ((int32_t)count > 0)
            hle_flags_test(0);                      /* test eax, eax on [0x4e67e4] */
        else
            hle_flags_test(count);                  /* test ebx, ebx */
        MEM32(L - 4) = ebx0, MEM32(L - 8) = esi0;
        g_ebx = ebx0, g_esi = esi0;
        if ((int32_t)count > 0)
            g_eax = 0;                              /* mov eax, [0x4e67e4] */
        flags_add(L, 0x70);                         /* pop esi; pop ebx; add esp, 0x70 */
        g_esp = E + 0xc;
        return 1;
    }
    /* every method, looked up before anything is written */
    const uint32_t d2 = MEM32(0x50B118u), v2 = MEM32(d2), d3 = MEM32(0x50B114u), v3 = MEM32(d3);
    const uint32_t m_ac = MEM32(v2 + 0xac), m_e8 = MEM32(v2 + 0xe8), m_f0 = MEM32(v2 + 0xf0), m_fc = MEM32(v2 + 0xfc);
    const uint32_t m_e4 = MEM32(v2 + 0xe4), m_54 = MEM32(v3 + 0x54), m_68 = MEM32(v3 + 0x68), m_70 = MEM32(v3 + 0x70);
    const uint32_t m_6c = MEM32(v3 + 0x6c), m_100 = MEM32(v3 + 0x100);
    if (!icall_fn4(m_ac) || !icall_fn4(m_e8) || !icall_fn4(m_f0) || !icall_fn4(m_fc) || !icall_fn4(m_e4) ||
        !icall_fn4(m_54) || !icall_fn4(m_68) || !icall_fn4(m_70) || !icall_fn4(m_6c) || !icall_fn4(m_100))
        return 0;
    MEM32(L - 4) = ebx0, MEM32(L - 8) = esi0, MEM32(L - 0xc) = edi0;  /* push ebx, esi, edi */
    const uint32_t S = L - 0xc;
    g_ebx = count, g_esi = obj, g_edi = edi0;
    hle_flags_test(MEM32(0x4E67E4u));               /* test eax, eax */
    /* the 2D device's state: (dev, [obj+0x58]) +0xac; (dev, 0) +0xe8; (dev, 1) +0xf0; (dev, 0) +0xfc; (dev, 0) +0xe4 */
    MEM32(S - 4) = MEM32(obj + 0x58), MEM32(S - 8) = d2;
    g_eax = d2, g_ecx = v2, g_edx = MEM32(obj + 0x58);
    gcall(S - 8, m_ac);
    MEM32(S - 4) = 0, MEM32(S - 8) = d2, g_eax = d2, g_ecx = v2;
    gcall(S - 8, m_e8);
    MEM32(S - 4) = 1, MEM32(S - 8) = d2, g_eax = d2, g_edx = v2;
    gcall(S - 8, m_f0);
    MEM32(S - 4) = 0, MEM32(S - 8) = d2, g_eax = d2, g_ecx = v2;
    gcall(S - 8, m_fc);
    MEM32(S - 4) = 0, MEM32(S - 8) = d2, g_eax = d2, g_edx = v2;
    gcall(S - 8, m_e4);
    const uint32_t tex = MEM32(MEM32(obj + 0x18) + 0x10);
    MEM32(S - 4) = tex, MEM32(S - 8) = d3, g_eax = d3, g_ecx = v3, g_edx = tex;
    gcall(S - 8, m_54);
    /* the origin */
    MEM32(S + 0xc) = 0, MEM32(S + 0x10) = 0, MEM32(S + 0x14) = 0x40A00000u;
    g_edi = index;
    const uint32_t mode = MEM32(MEM32(0x50B108u) + 0x38);
    uint32_t org;
    if (mode == 5 || mode == 6) {
        flags_cmp(mode, mode == 5 ? 5 : 6);
        MEM32(S - 4) = mode == 5 ? index : MEM32(0x4D6E08u);
        g_eax = mode, g_ecx = MEM32(0x4E67E4u);
        call_at(S - 4, sub_00411690);
        org = g_eax;
    } else {
        flags_cmp(mode, 6);
        g_edx = MEM32(obj + 0x14);
        org = MEM32(g_edx);
    }
    MEM32(S - 4) = org, MEM32(S - 8) = S + 0xc;
    g_eax = S + 0xc, g_ecx = obj;
    call_at(S - 8, sub_004544C0);
    /* plus the index's offset (0x46b6f0 inline) */
    g_edi = index << 4;
    const uint32_t off = g_edi + obj + 0x38;
    for (int k = 0; k < 4; k++)
        MEM32(S + 0x3c + 4u * (uint32_t)k) = MEM32(off + 4u * (uint32_t)k);
    MEM32(S - 4) = S + 0x3c, MEM32(S - 8) = S + 0xc, MEM32(S - 0xc) = S + 0xc, MEM32(S - 0x10) = RECOMP_RETADDR;
    vec3_at(S - 0x10, 0);
    for (uint32_t a = 0x58; a <= 0x74; a += 4)
        if (a != 0x68)
            MEM32(S + a) = 0;
    g_eax = d3, g_ecx = v3;
    flags_add(S - 0xc, 0xc);
    MEM32(S - 4) = d3;
    gcall(S - 4, m_68);                             /* the batch opened */
    const uint32_t items = MEM32(obj + 0x20), model = MEM32(MEM32(obj + 0x18) + 0xc);
    WORK_ADD(WK_GRID_ITEMS, count);
    const int e30_native_ok = icall_fn4(m_100) == sr2_hle_e30_lifted;
    uint32_t ebx = count, edi = 0;
    for (;;) {
        /* 0x454360 (out S+0x6c, the item, the origin S+0xc) */
        MEM32(S - 4) = S + 0xc, MEM32(S - 8) = items + edi, MEM32(S - 0xc) = S + 0x6c, MEM32(S - 0x10) = RECOMP_RETADDR;
        g_eax = items + edi, g_ecx = obj, g_edx = items, g_ebx = ebx, g_edi = edi, g_esp = S - 0x10;
        flags_add(edi, items);
        if (!(ebx > 1 && place_fast(S + 0x6c, items + edi, S + 0xc)) && !hle_454360()) {
            g_esp = S - 0xc;
            call_at(S - 0xc, sub_00454360);
        }
        g_esp = S;
        /* the point plus the origin (0x46b6f0 inline) into S+0x1c */
        MEM32(S + 0x1c) = MEM32(S + 0xc), MEM32(S + 0x20) = MEM32(S + 0x10), MEM32(S + 0x24) = MEM32(S + 0x14);
        MEM32(S + 0x28) = MEM32(S + 0x18);
        MEM32(S - 4) = S + 0x1c, MEM32(S - 8) = S + 0x6c, MEM32(S - 0xc) = S + 0x1c, MEM32(S - 0x10) = RECOMP_RETADDR;
        vec3_at(S - 0x10, 0);
        /* the sphere (x, y, z, 0.03) at S+0x4c, tested with far 10000 */
        const uint32_t sx = MEM32(S + 0x1c), sy = MEM32(S + 0x20), sz = MEM32(S + 0x24);
        flags_add(S - 0xc, 0xc);
        MEM32(S + 0x4c) = sx, MEM32(S + 0x54) = sz, MEM32(S + 0x58) = MEM32(S + 0x28);
        MEM32(S - 4) = 0x461C4000u, MEM32(S - 8) = S + 0x4c;
        MEM32(S + 0x50) = sy, MEM32(S + 0x58) = 0x3CF5C28Fu;
        MEM32(S - 0xc) = d3, MEM32(S - 0x10) = RECOMP_RETADDR;
        g_eax = d3, g_ecx = v3, g_edx = S + 0x4c, g_esp = S - 0x10;
        {
            const uint32_t caller = g_cur_func;
#ifdef SR2_HLE_DIRECT
            if (!(e30_native_ok && sr2_hle_e30_native()))
#endif
                icall_fn4(m_100)();
            g_cur_func = caller;
        }
        if (g_eax) {
            /* the sphere minus the offset (0x46b730 inline) into S+0x2c, its copy at S+0x5c, its length (0x46b7a0) */
            const uint32_t o0 = MEM32(S + 0x3c), o1 = MEM32(S + 0x40), o2 = MEM32(S + 0x44), o3 = MEM32(S + 0x48);
            MEM32(S + 0x2c) = o0, MEM32(S + 0x30) = o1, MEM32(S + 0x34) = o2;
            MEM32(S - 4) = S + 0x2c, MEM32(S + 0x38) = o3, MEM32(S - 8) = S + 0x4c, MEM32(S - 0xc) = S + 0x2c;
            MEM32(S - 0x10) = RECOMP_RETADDR;
            vec3_at(S - 0x10, 1);
            const uint32_t w0 = MEM32(S + 0x2c), w1 = MEM32(S + 0x30), w2 = MEM32(S + 0x34), w3 = MEM32(S + 0x38);
            MEM32(S + 0x60) = w1, MEM32(S + 0x5c) = w0;
            MEM32(S - 0x10) = S + 0x5c;
            MEM32(S + 0x64) = w2, MEM32(S + 0x68) = w3;
            MEM32(S - 0x14) = RECOMP_RETADDR;
            {                                       /* 0x46b7a0: fld, fmul st0 x3, fxch st2, faddp, faddp, fsqrt */
                const double x = sse_f32(w0), y = sse_f32(w1), z = sse_f32(w2);
                fp_push_impl(g_st, &g_fp_top, x);
                g_st[0] = g_st[0] * g_st[0];
                fp_push_impl(g_st, &g_fp_top, y);
                g_st[0] = g_st[0] * g_st[0];
                fp_push_impl(g_st, &g_fp_top, z);
                g_st[0] = g_st[0] * g_st[0];
                double t = g_st[0];
                g_st[0] = g_st[2], g_st[2] = t;
                int64_t ti = g_st_i64[0];
                g_st_i64[0] = g_st_i64[2], g_st_i64[2] = ti;
                g_st[1] = g_st[1] + g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_st[1] = g_st[1] + g_st[0];
                (void)fp_pop_impl(g_st, &g_fp_top);
                g_st[0] = sqrt(g_st[0]);
                (void)fp_pop_impl(g_st, &g_fp_top);  /* the caller's fstp st(0) */
            }
            g_eax = d3, g_ecx = v3;
            flags_add(S - 0x10, 0x10);
            MEM32(S - 4) = S + 0x4c, MEM32(S - 8) = model, MEM32(S - 0xc) = d3;
            g_edx = model;
            gcall(S - 0xc, m_70);
        }
        const uint32_t cf = (uint32_t)(edi + 0x20u < edi);
        edi += 0x20;
        g_flag_k = FK_DEC, g_flag_a = ebx, g_flag_b = 1, g_flag_cf = cf;   /* dec ebx */
        if (!--ebx)
            break;
    }
    g_ebx = 0, g_edi = edi;
    g_eax = d3, g_ecx = v3;
    MEM32(S - 4) = d3;
    gcall(S - 4, m_6c);                             /* the batch drawn */
    MEM32(S - 4) = 1, MEM32(S - 8) = d2, g_eax = d2, g_edx = v2;
    gcall(S - 8, m_fc);
    g_edi = edi0, g_esi = esi0, g_ebx = ebx0;        /* pop edi, esi, ebx */
    flags_add(L, 0x70);
    g_esp = E + 0xc;
    return 1;
}

/* exe:0x4547b0 (ecx the pass's object, scale, index, an object), thiscall
 * ret 0xc: the second grid pass (0x454500's sibling), once a frame where the
 * championship's longest course draws: the 3D device's +0x94, the fourth
 * argument's method +0xc, the index's 64-byte block copied (+0x12c to +0x1ac)
 * and given to the device's +0x8c; [obj+0x23c+4i] = 1, the table entry
 * [0x505218+4i] taken and cleared; by the low four bits of
 * [obj+0x5c+52i]: 8 or 9, [obj+0x22c+4i] = 1 and 0x453c00, then when it
 * answers 0x454c20 (the index's point obj+0x38+16i) into the table, with its
 * +4 into +0x23c and +0x22c cleared; otherwise +0x22c cleared, 0x4544c0 (an
 * origin at esp+0x10 from (0, 0, 6.0)) plus the index's point. Then the
 * device's +0x98; with +0x22c set, nothing more. Else n = min(+0x23c times the
 * scale, 0x12b) items of 0x60 bytes from [obj+0x24] (+0x30 or, index 0,
 * +0x20 being the slot used); `changed` the table entry against the one taken.
 * A table entry: each item's slot keeps its former point (or 100000.0 three
 * times when changed) 0x20 further, takes the entry's 8-byte pairs and a
 * height from the x87 sum of +4, the entry's [0x505218/0x50521c]+0xc and the
 * float at 0x49acd0. None: each item put on the 8-unit grid by 0x454360
 * (out esp+0x40, the item, the origin) plus the origin (0x46b6f0), into the
 * slot after the former point is kept. Every step as the lifted code makes it;
 * the items but the last get only 0x454360's result (place_fast), the last its
 * whole run (2026-11-06: ~250 items a frame, 1.2 ms on the console). */
static int hle_4547b0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = g_ecx, scale = MEM32(E + 4), idx = MEM32(E + 8), a3 = MEM32(E + 0xc);
    const uint32_t d3 = MEM32(0x50B114u), v3 = MEM32(d3);
    const uint32_t m94 = MEM32(v3 + 0x94), m8c = MEM32(v3 + 0x8c), m98 = MEM32(v3 + 0x98), mc = MEM32(MEM32(a3) + 0xc);
    if (!icall_fn4(m94) || !icall_fn4(m8c) || !icall_fn4(m98) || !icall_fn4(mc))
        return 0;                               /* before anything is written */
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t L = E - 0x50;
    MEM32(E - 0x44) = ebx0, MEM32(E - 0x48) = ebp0, MEM32(E - 0x4c) = esi0, MEM32(E - 0x50) = edi0;
    g_ebp = obj;
    MEM32(L - 4) = d3;                          /* (d3) +0x94 */
    g_eax = d3, g_ecx = v3;
    gcall(L - 4, m94);
    g_ecx = a3, g_edx = MEM32(a3);              /* the argument's +0xc */
    gcall(L, mc);
    /* the index's block */
    const uint32_t blk = (idx << 6) + obj;
    const uint32_t src = blk + 0x12c, dst = blk + 0x1ac;
    hle_touch(src, 0x40);                       /* the device's +0x8c rewrites it: the check puts it back */
    hle_touch(dst, 0x40);
    for (uint32_t k = 0; k < 0x40; k += 4)
        MEM32(dst + k) = MEM32(src + k);
    g_ebx = idx, g_eax = d3, g_ecx = v3, g_edx = src, g_esi = src + 0x40, g_edi = dst + 0x40;
    MEM32(L - 4) = src, MEM32(L - 8) = d3;      /* (d3, block) +0x8c */
    gcall(L - 8, m8c);
    const uint32_t a23c = obj + idx * 4u + 0x23c, a22c = obj + idx * 4u + 0x22c, tab = 0x505218u + idx * 4u;
    hle_touch(a23c, 4), hle_touch(a22c, 4), hle_touch(tab, 4), hle_touch(obj + idx * 4u + 0x30, 4);
    MEM32(a23c) = 1;
    const uint32_t old = MEM32(tab);
    MEM32(tab) = 0;
    const uint32_t mode = MEM32(obj + idx * 52u + 0x5c) & 0xF;
    MEM32(L + 0x10) = 0, MEM32(L + 0x14) = 0, MEM32(L + 0x18) = 0x40C00000u;
    g_esi = old, g_edi = 0, g_edx = idx * 3u, g_ecx = 1, g_eax = mode;
    if (mode == 8 || mode == 9) {
        MEM32(a22c) = 1;
        call_at(L, sub_00453C00);
        if (g_eax) {
            const uint32_t pt = (idx << 4) + obj + 0x38;
            g_ecx = idx << 4, g_edx = pt;
            MEM32(L - 4) = pt;
            call_at(L - 4, sub_00454C20);
            g_esp = L;
            MEM32(tab) = g_eax;
            if (g_eax) {
                g_eax = MEM32(g_eax + 4);
                MEM32(a23c) = g_eax;
                MEM32(a22c) = 0;
            }
        }
    } else {
        MEM32(L - 4) = a3, MEM32(L - 8) = L + 0x10;
        g_ecx = obj, g_edx = L + 0x10;
        MEM32(a22c) = 0;
        call_at(L - 8, sub_004544C0);
        const uint32_t pt = (idx << 4) + obj + 0x38;
        MEM32(L - 4) = pt, MEM32(L - 8) = L + 0x10, MEM32(L - 0xc) = L + 0x10, MEM32(L - 0x10) = RECOMP_RETADDR;
        vec3_at(L - 0x10, 0);                   /* the origin plus the index's point (0x46b6f0) */
    }
    g_eax = d3, g_ecx = v3;
    MEM32(L - 4) = d3;
    gcall(L - 4, m98);                          /* (d3) +0x98 */
    g_esp = L;
    if (MEM32(a22c) != 0) {
        goto out;
    }
    {
        const uint32_t now = MEM32(tab);
        const uint32_t changed = now != old;
        const uint32_t prod = MEM32(a23c) * scale;
        uint32_t n = (int32_t)prod >= 0x12c ? 0x12bu : prod;
        MEM32(L + 0x5c) = changed;
        MEM32(obj + idx * 4u + 0x30) = n;
        WORK_ADD(WK_GRID_ITEMS, n);
        uint32_t esi = MEM32(obj + 0x24);
        g_edx = changed;
        hle_touch(esi, 0x60u * (n & 0xFFFFu));
        if (now) {                              /* the table's entry */
            uint32_t ecx = MEM32(now + 0x18);
            const uint32_t bo = idx ? 0x30u : 0x20u, hs = idx ? 0x50521Cu : 0x505218u;
            uint32_t eax = esi + bo, ebx = 0, ebp = obj;
            for (;;) {
                const uint32_t q = eax + 0x20;
                if (changed) {
                    MEM32(L + 0x20) = MEM32(L + 0x24) = MEM32(L + 0x28) = 0x47C35000u;
                    MEM32(q) = MEM32(q + 4) = MEM32(q + 8) = 0x47C35000u;
                    ebx = MEM32(L + 0x2c);
                } else {
                    MEM32(q) = MEM32(eax);
                    MEM32(q + 4) = MEM32(eax + 4);
                    ebp = MEM32(eax + 8);
                    ebx = MEM32(eax + 0xc);
                    MEM32(q + 8) = ebp;
                }
                MEM32(q + 0xc) = ebx;
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(eax - bo + 4));
                MEM32(eax) = MEM32(ecx);
                const uint32_t h = MEM32(hs);
                g_st[0] = g_st[0] + (double)hle_f32(h + 0xc);
                ecx += 8, eax += 0x60;
                const uint32_t cnt = n;
                g_st[0] = g_st[0] + (double)hle_f32(0x49ACD0u);
                hle_put_f32(eax - 0x5c, (float)fp_pop_impl(g_st, &g_fp_top));
                MEM32(eax - 0x58) = MEM32(ecx - 4);
                n = cnt - 1;
                if (!n) {
                    g_eax = eax, g_ecx = ecx, g_esi = MEM32(ecx - 4), g_ebx = ebx, g_ebp = ebp;
                    break;
                }
            }
        } else {                                /* each item on the grid */
            MEM32(L + 0x40) = MEM32(L + 0x44) = MEM32(L + 0x48) = 0;
            uint32_t ebx = esi + (idx ? 0x30u : 0x20u);
            for (;;) {
                const uint32_t q = ebx + 0x20;
                uint32_t w3;
                if (changed) {
                    MEM32(L + 0x30) = MEM32(L + 0x34) = MEM32(L + 0x38) = 0x47C35000u;
                    w3 = MEM32(L + 0x3c);
                    MEM32(q) = MEM32(q + 4) = MEM32(q + 8) = 0x47C35000u;
                } else {
                    MEM32(q) = MEM32(ebx), MEM32(q + 4) = MEM32(ebx + 4), MEM32(q + 8) = MEM32(ebx + 8);
                    w3 = MEM32(ebx + 0xc);
                }
                MEM32(q + 0xc) = w3;
                /* 0x454360 (out L+0x40, the item, the origin L+0x10) */
                MEM32(L - 4) = L + 0x10, MEM32(L - 8) = esi, MEM32(L - 0xc) = L + 0x40, MEM32(L - 0x10) = RECOMP_RETADDR;
                g_ecx = obj, g_esi = esi, g_edi = n, g_ebx = ebx;
                if (idx)
                    g_eax = changed ? 0x47C35000u : w3, g_edx = L + 0x40;
                else
                    g_eax = L + 0x10, g_edx = changed ? 0x47C35000u : w3;
                g_esp = L - 0x10;
                if (!(n > 1 && place_fast(L + 0x40, esi, L + 0x10)) && !hle_454360()) {
                    g_esp = L - 0xc;
                    call_at(L - 0xc, sub_00454360);
                }
                g_esp = L;
                /* out plus the origin (0x46b6f0) at L+0x20, then into the slot */
                MEM32(L + 0x20) = MEM32(L + 0x10), MEM32(L + 0x24) = MEM32(L + 0x14);
                MEM32(L + 0x28) = MEM32(L + 0x18), MEM32(L + 0x2c) = MEM32(L + 0x1c);
                MEM32(L - 4) = L + 0x20, MEM32(L - 8) = L + 0x40, MEM32(L - 0xc) = L + 0x20, MEM32(L - 0x10) = RECOMP_RETADDR;
                vec3_at(L - 0x10, 0);
                const uint32_t r0 = MEM32(L + 0x20), r1 = MEM32(L + 0x24), r2 = MEM32(L + 0x28), r3 = MEM32(L + 0x2c);
                MEM32(ebx) = r0, MEM32(ebx + 4) = r1, MEM32(ebx + 8) = r2, MEM32(ebx + 0xc) = r3;
                if (idx)
                    g_ecx = ebx, g_edx = r2, g_eax = r3;
                else
                    g_eax = ebx, g_ecx = r2, g_edx = r3;
                esi += 0x60, ebx += 0x60;
                const uint32_t cnt = n;
                n = cnt - 1;
                if (!n) {
                    g_esi = esi, g_ebx = ebx;
                    break;
                }
            }
        }
    }
out:                                            /* the loops' flags: the add below's */
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;   /* pop edi, esi, ebp, ebx */
    flags_add(L + 0x10, 0x40);                  /* add esp, 0x40 */
    g_esp = E + 0x10;
    return 1;
}
