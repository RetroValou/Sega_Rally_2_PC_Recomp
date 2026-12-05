/* Champagn/people.c — the podium's people (0x10006e10). Spec: docs/game/hle/Champagn/people.md.
 * Part of Champagn_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */

/* a device method at va (relocated), its arguments pushed below s, as the lifted code's
 * `call [reg+off]`: MGameGL's and MGameD3D's routines natively (what their modules publish),
 * else the lifted function. esp after its ret as the callee leaves it. */
static void ch_method(uint32_t s, uint32_t va)
{
    MEM32(s - 4) = RECOMP_RETADDR;
    g_esp = s - 4;
    const uint32_t caller = g_cur_func;
#if defined(SR2_HLE_DIRECT) && !defined(SR2_GAME_HLE_CHECK)
    if ((sr2_hle_gl_method_at && sr2_hle_gl_method_at(va, s - 4)) ||
        (sr2_hle_d3d_method_at && sr2_hle_d3d_method_at(va, s - 4))) {
        g_cur_func = caller;
        return;
    }
#endif
    recomp_func_t fn = 0;
    RECOMP_RESOLVE(va, fn);
    if (!fn) {
        fprintf(stderr, "[hle] Champagn: the method at 0x%08x not found\n", va);
        abort();                                /* the lifted code's call would fail as well */
    }
    fn();
    g_cur_func = caller;
}

static inline void flags_cmp_i(uint32_t a, uint32_t b)   /* cmp a, b */
{
    g_flag_k = FK_CMP, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a < b);
}

static void ch_call(uint32_t s, recomp_func_t fn)   /* a direct call, its arguments below s */
{
    MEM32(s - 4) = RECOMP_RETADDR;
    g_esp = s - 4;
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
}

/* Champagn:0x10006e10 (first, end, angle, k) cdecl: 0x10007650 (thiscall [B+0xa7c14]; k); then
 * each person first..end-1 of the table at B+0xa6af8 (16 bytes: x, y, z, its frame): when its frame
 * differs from the last one's, 0x10006f20 (the model [[B+0xa7790]]'s vertices, the frame); the
 * device [B+0xa7c18]'s +0x90 (push), +0xa8 (x, y, z), +0xd4 (angle), +0xe8 (B+0xa3530, 0: the
 * origin), [B+0xa353c] = 2.0 and +0xf8 (B+0xa3530: the sphere's test); visible: +0x50 (0) and
 * 0x10009760 (thiscall [B+0xa7c14]; the model); +0x98 (pop). The count's argument slot is the
 * loop's counter. Each call made as the lifted code makes it (its arguments, the registers it
 * sets); the device's methods natively when they are routines. ~200 people, ~1 400 method calls a
 * podium frame: through their lifted entries 0.5 ms of core 0 (run78). */
static int hle_10006e10(void)
{
    const uint32_t B = BASE_Champagn, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = ebx0, MEM32(sp - 8) = ebp0, MEM32(sp - 0xc) = esi0;
    {                                           /* push k; ecx [B+0xa7c14]; call 0x10007650 (ret 4) */
        const uint32_t k = MEM32(sp + 0x10);
        g_eax = k, g_ecx = MEM32(B + 0xA7C14u);
        MEM32(sp - 0x10) = k;
        ch_call(sp - 0x10, sub_10007650);
    }
    const uint32_t model = MEM32(MEM32(B + 0xA7790u));
    const uint32_t first = MEM32(sp + 4), end = MEM32(sp + 8);
    uint32_t esi = (first << 4) + B + 0xA6AF8u, ebx = 0xFFFFFFFFu;
    g_ecx = first, g_eax = end, g_ebp = model, g_esi = esi, g_ebx = ebx;
    flags_cmp_i(first, end);
    if ((int32_t)first >= (int32_t)end)
        goto out;
    {
        const uint32_t angle = MEM32(sp + 0xc);
        MEM32(sp - 0x10) = edi0;                /* push edi */
        const uint32_t E = sp - 0x10;           /* esp in the loop */
        g_edi = angle;
        MEM32(sp + 0x10) = end - first;         /* the counter, over k's slot */
        uint32_t cf = 0;
        for (;;) {
            const uint32_t frame = MEM32(esi + 0xc);
            if (frame != ebx) {                 /* 0x10006f20 (vertices, frame), cdecl */
                MEM32(E - 4) = frame, MEM32(E - 8) = MEM32(model);
                g_eax = frame, g_edx = MEM32(model), ebx = frame, g_ebx = ebx;
                ch_call(E - 8, sub_10006F20);
                g_esp = E;
            }
            uint32_t D = MEM32(B + 0xA7C18u), vt = MEM32(D);
            MEM32(E - 4) = D, g_eax = D, g_ecx = vt;
            ch_method(E - 4, MEM32(vt + 0x90));
            D = MEM32(B + 0xA7C18u), vt = MEM32(D);
            MEM32(E - 4) = MEM32(esi + 8), MEM32(E - 8) = MEM32(esi + 4), MEM32(E - 0xc) = MEM32(esi), MEM32(E - 0x10) = D;
            g_eax = D, g_edx = vt, g_ecx = MEM32(esi);
            ch_method(E - 0x10, MEM32(vt + 0xA8));
            D = MEM32(B + 0xA7C18u), vt = MEM32(D);
            MEM32(E - 4) = g_edi, MEM32(E - 8) = D, g_eax = D, g_edx = vt;
            ch_method(E - 8, MEM32(vt + 0xD4));
            D = MEM32(B + 0xA7C18u), vt = MEM32(D);
            MEM32(E - 4) = 0, MEM32(E - 8) = B + 0xA3530u, MEM32(E - 0xc) = D, g_eax = D, g_ecx = vt;
            ch_method(E - 0xc, MEM32(vt + 0xE8));
            D = MEM32(B + 0xA7C18u);
            MEM32(E - 4) = B + 0xA3530u;
            hle_touch(B + 0xA353Cu, 4);
            MEM32(B + 0xA353Cu) = 0x40000000u;  /* 2.0, the sphere's radius */
            vt = MEM32(D);
            MEM32(E - 8) = D, g_eax = D, g_edx = vt;
            ch_method(E - 8, MEM32(vt + 0xF8));
            hle_flags_test(g_eax);
            if (g_eax) {
                D = MEM32(B + 0xA7C18u), vt = MEM32(D);
                MEM32(E - 4) = 0, MEM32(E - 8) = D, g_eax = D, g_ecx = vt;
                ch_method(E - 8, MEM32(vt + 0x50));
                g_ecx = MEM32(B + 0xA7C14u);
                MEM32(E - 4) = model;
                ch_call(E - 4, sub_10009760);  /* thiscall (the model), ret 4 */
            }
            D = MEM32(B + 0xA7C18u), vt = MEM32(D);
            MEM32(E - 4) = D, g_eax = D, g_edx = vt;
            ch_method(E - 4, MEM32(vt + 0x98));
            const uint32_t c = MEM32(sp + 0x10);
            cf = (uint32_t)(esi + 0x10 < esi);
            esi += 0x10, g_esi = esi;
            MEM32(sp + 0x10) = c - 1;
            g_eax = c - 1;
            if (c == 1)
                break;
        }
        g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
        g_edi = edi0;                           /* pop edi */
    }
out:
    g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
    g_esp = sp + 4;                             /* ret */
    return 1;
}
