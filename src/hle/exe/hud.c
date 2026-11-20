/* exe/hud.c — the race's head-up display (0x429d70). Spec: docs/game/hle/exe/hud.md.
 * Part of exe_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */

#define HUD_DEV 0x50B118u                       /* the state device (MGameD3D) */

/* D's method at off with n arguments (a[0] the first after D), pushed from esp B as the lifted
 * code pushes them, D last; eax D and the vtable in ecx or edx (vt_ecx), the other register
 * `other`, as the code sets them before the call. esp back at B after (stdcall). */
static void hud_call(uint32_t B, uint32_t off, int n, const uint32_t *a, int vt_ecx, uint32_t other)
{
    const uint32_t D = MEM32(HUD_DEV), vt = MEM32(D);
    uint32_t s = B;
    for (int i = n - 1; i >= 0; i--)
        MEM32(s -= 4) = a[i];
    MEM32(s -= 4) = D;
    g_eax = D;
    if (vt_ecx)
        g_ecx = vt, g_edx = other;
    else
        g_edx = vt, g_ecx = other;
    method_at(s, MEM32(vt + off));
}

#define HUD_CALL(off, vt_ecx, other, ...)                                                       \
    do {                                                                                        \
        const uint32_t a_[] = {__VA_ARGS__};                                                    \
        hud_call(B, off, (int)(sizeof a_ / sizeof a_[0]), a_, vt_ecx, other);                   \
    } while (0)

/* a bucket's ranges drawn (step 4): (b0, e0) and (b1, e1) its two ranges' globals, tex its
 * texture's; registers as the lifted code sets them around each call */
static void hud_bucket(uint32_t B, uint32_t b0, uint32_t e0, uint32_t b1, uint32_t e1, uint32_t tex)
{
    uint32_t esi = MEM32(e0), ebp = MEM32(b0), edi = MEM32(e1), edx = MEM32(b1);
    esi -= ebp, edi -= edx;
    esi >>= 5, edi >>= 5;
    g_esi = esi, g_ebp = ebp, g_edi = edi, g_edx = edx;
    if (!esi && !edi) {
        g_flag_k = FK_CMP, g_flag_a = edi, g_flag_b = 0, g_flag_cf = 0;   /* cmp edi, ebx */
        return;
    }
    HUD_CALL(0xAC, 0, MEM32(tex), MEM32(tex));  /* ecx the texture, edx the vtable */
    for (int k = 0; k < 2; k++) {
        const uint32_t cnt = k ? edi : esi, beg = k ? b1 : b0;
        if (!cnt)
            continue;
        const uint32_t D = MEM32(HUD_DEV);
        g_ebp = MEM32(D);
        if (k)
            g_esi = D;
        else
            g_edx = D;
        MEM32(B + 0x18) = cnt, MEM32(B + 0x1c) = 0;
        fp_push_impl(g_st, &g_fp_top, (double)(int64_t)cnt), g_st_i64[0] = (int64_t)cnt;
        {
            double c;
            memcpy(&c, (const void *)ADDR(0x49B688u), 8);
            g_st[0] *= c;                       /* fmul qword [0x49b688] */
        }
        MEM32(B - 4) = RECOMP_RETADDR;
        ftol_at(B - 4);
        const uint32_t n = g_eax, D2 = MEM32(HUD_DEV), idx = MEM32(0x5B2434u);
        MEM32(B - 4) = n, MEM32(B - 8) = idx, MEM32(B - 0xc) = cnt, MEM32(B - 0x10) = MEM32(beg), MEM32(B - 0x14) = D2;
        g_eax = idx, g_ecx = MEM32(beg);
        if (k)
            g_esi = D2;
        else
            g_edx = D2;
        g_edi = edi;
        method_at(B - 0x14, MEM32(g_ebp + 0xC4));
    }
}

static int hle_429d70(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t B = sp - 0x20;               /* esp after sub esp, 0x10 and the four pushes */
    MEM32(sp - 0x14) = ebx0, MEM32(sp - 0x18) = ebp0, MEM32(sp - 0x1c) = esi0, MEM32(sp - 0x20) = edi0;
    /* 1. the states saved and set */
    HUD_CALL(0xA8, 1, B + 0x14, 0x1D, B + 0x14);
    HUD_CALL(0xA8, 1, B + 0x10, 4, B + 0x10);
    HUD_CALL(0xF0, 1, g_edx, 1);               /* (the other register as the last call left it) */
    HUD_CALL(0xE8, 0, g_ecx, 1);
    g_ebx = 0;                                  /* xor ebx, ebx */
    HUD_CALL(0xE4, 1, g_edx, 0);
    HUD_CALL(0x108, 0, g_ecx, 0);
    HUD_CALL(0xFC, 1, g_edx, 0);
    HUD_CALL(0xF8, 0, g_ecx, 0);
    HUD_CALL(0xF4, 1, g_edx, 0);
    HUD_CALL(0x124, 0, g_ecx, 0);
    /* 2. the renderer */
    {
        const uint32_t R = MEM32(0x50B110u);
        hle_touch(R + 0xF688u, 4);
        MEM32(R + 0xF688u) = 0;
        const uint32_t O = MEM32(R + 8), ovt = MEM32(O);
        MEM32(B - 4) = 0, MEM32(B - 8) = O;
        g_eax = O, g_ecx = ovt;
        method_at(B - 8, MEM32(ovt + 0x18));
    }
    /* 3. the buckets emptied, the elements */
    HUD_CALL(0x94, 0, g_ecx, 0x1C4, 8);
    {
        const uint32_t a = MEM32(0x5B2450u), c = MEM32(0x5B2458u), d = MEM32(0x5B2460u);
        hle_touch(0x5B23E0u, 4), hle_touch(0x5B2454u, 4), hle_touch(0x5B245Cu, 4), hle_touch(0x5B2464u, 4);
        MEM32(0x5B23E0u) = 0xFFFFFFF0u;
        MEM32(0x5B2454u) = a, MEM32(0x5B245Cu) = c, MEM32(0x5B2464u) = d;
        g_eax = a, g_ecx = c, g_edx = d;
        MEM32(B - 4) = 0x4E6948u;
        RECOMP_CALL_SITE(0x00429E7Du);
        call_atn(B - 4, 0x004010D0u, sub_004010D0);
        g_esp = B;                              /* add esp, 4 */
    }
    HUD_CALL(0x94, 1, g_edx, 0x1C4, 8);
    /* 4. the buckets drawn */
    hud_bucket(B, 0x5B2460u, 0x5B2464u, 0x5B2448u, 0x5B244Cu, 0x5B23E8u);
    hud_bucket(B, 0x5B2458u, 0x5B245Cu, 0x5B2440u, 0x5B2444u, 0x5B23ECu);
    hud_bucket(B, 0x5B2450u, 0x5B2454u, 0x5B2438u, 0x5B243Cu, 0x5B23F0u);
    /* 5. the black quad */
    {
        const uint32_t mode = MEM32(0x5B2250u);
        g_eax = mode;
        if (mode == 4 || mode == 5) {
            const uint32_t Q = MEM32(0x4E6A60u);
            hle_touch(Q, 0x78);
            MEM32(Q + 0x40) = 0, MEM32(Q) = 0;
            MEM32(B - 4) = 0xFFFFFFFFu;         /* push -1: +0xac's argument */
            static const uint32_t sums[3][4] = {   /* out, its copy, a, b: a + b (the third a − b) */
                {0x60, 0x20, 0x4E6A50u, 0x4E699Cu}, {0x24, 0x04, 0x4E696Cu, 0x4956F8u}, {0x64, 0x44, 0x4E6A5Cu, 0x4956F8u}};
            for (int i = 0; i < 3; i++) {
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(sums[i][2]));
                if (i == 2)
                    g_st[0] -= (double)hle_f32(sums[i][3]);
                else
                    g_st[0] += (double)hle_f32(sums[i][3]);
                hle_put_f32(Q + sums[i][0], (float)fp_pop_impl(g_st, &g_fp_top));
                MEM32(Q + sums[i][1]) = MEM32(Q + sums[i][0]);
            }
            for (uint32_t r = 0; r < 4; r++) {
                MEM32(Q + 0x08 + 0x20 * r) = 0x398A697Bu;
                MEM32(Q + 0x0C + 0x20 * r) = 0x44340000u;
                MEM32(Q + 0x10 + 0x20 * r) = 0xFF000000u;
                MEM32(Q + 0x14 + 0x20 * r) = 0xFF000000u;
            }
            {
                const uint32_t D = MEM32(HUD_DEV), vt = MEM32(D);
                MEM32(B - 8) = D;
                g_eax = D, g_edx = vt, g_ecx = Q;
                method_at(B - 8, MEM32(vt + 0xAC));
            }
            {
                const uint32_t idx = MEM32(0x5B2434u);
                HUD_CALL(0xC4, 1, Q, Q, 4, idx, 6);
            }
        } else
            g_flag_k = FK_CMP, g_flag_a = mode, g_flag_b = 5, g_flag_cf = (uint32_t)(mode < 5u);
    }
    /* 6. restored */
    {
        HUD_CALL(0xF4, 1, MEM32(B + 0x10), MEM32(B + 0x10));
        HUD_CALL(0xF8, 1, MEM32(MEM32(0x50B108u) + 0x34), MEM32(MEM32(0x50B108u) + 0x34));
        HUD_CALL(0xFC, 1, MEM32(MEM32(0x50B108u) + 0x28), MEM32(MEM32(0x50B108u) + 0x28));
        HUD_CALL(0x108, 1, MEM32(MEM32(0x50B108u) + 0x30), MEM32(MEM32(0x50B108u) + 0x30));
        HUD_CALL(0xE4, 1, MEM32(B + 0x14), MEM32(B + 0x14));
        HUD_CALL(0xE8, 1, g_edx, 0);
        HUD_CALL(0xF0, 0, MEM32(MEM32(0x50B108u) + 0x2C), MEM32(MEM32(0x50B108u) + 0x2C));
    }
    g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
    flags_add(sp - 0x10, 0x10);
    g_esp = sp + 4;
    return 1;
}
#undef HUD_CALL

/* exe:0x42d5d0 (out, items, n, x, y, glyphs) cdecl: n quads of the HUD (glyphs) at out, 0x80
 * bytes each (four 32-byte vertices), from n items of 0x34 bytes: corners (x + item+4, y +
 * item+8) and (x + item+0xc, y + item+0x10) (x87 sums stored as float), z 0x397ba882, rhw
 * 800.0, the colours item+0x14..+0x30 (each second word's alpha byte less one), u, v from the
 * table at 0x5aa820 (0x14 bytes an entry, at item+0 + glyphs[i]; glyphs[i] 0x7fffffff: the
 * entry at 0x5ac274). eax the end of what it wrote. Its argument slots are its scratch (the
 * last quad's y0, x1, y1). Spec: docs/game/hle/exe/hud.md. The x87 sums in locals, the window
 * set once (st6, st7 zero: two deep). NEON: no (sums in double, a few quads a call; RunFast would
 * flush the float lanes' denormals). */
static int hle_42d5d0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t n = MEM32(sp + 0xc);
    MEM32(sp - 4) = g_ecx;                      /* push ecx */
    if (!n) {
        g_eax = MEM32(sp + 4);
        hle_flags_test(0);
        g_esp = sp + 4;                         /* pop ecx; ret */
        return 1;
    }
    MEM32(sp - 8) = g_ebx, MEM32(sp - 0xc) = g_ebp, MEM32(sp - 0x10) = g_esi, MEM32(sp - 0x14) = g_edi;
    hle_touch(sp + 4, 4), hle_touch(sp + 0xc, 4), hle_touch(sp + 0x18, 4);   /* its argument slots, its scratch */
    uint32_t out = MEM32(sp + 4), it = MEM32(sp + 8), gl = MEM32(sp + 0x18), edx = 0, cf = 0;
    MEM32(sp - 4) = n;
    for (uint32_t left = n; left; left--) {
        const double x = (double)hle_f32(sp + 0x10), y = (double)hle_f32(sp + 0x14);
        const double x0 = x + (double)hle_f32(it + 4);                              /* kept on the x87 */
        hle_put_f32(sp + 0xc, (float)(y + (double)hle_f32(it + 8)));               /* y0 */
        hle_put_f32(sp + 4, (float)(x + (double)hle_f32(it + 0xc)));               /* x1 */
        hle_put_f32(sp + 0x18, (float)(y + (double)hle_f32(it + 0x10)));           /* y1 */
        const uint32_t g = MEM32(gl);
        const uint32_t T = g == 0x7FFFFFFFu ? 0x5AC274u : 0x5AA820u + 0x14u * (MEM32(it) + g);
        hle_touch(out, 0x80);
        hle_put_f32(out + 0x40, (float)x0), hle_put_f32(out, (float)x0);
        const uint32_t y0 = MEM32(sp + 0xc), x1 = MEM32(sp + 4), y1 = MEM32(sp + 0x18);
        MEM32(out + 0x60) = x1, MEM32(out + 0x20) = x1;
        MEM32(out + 0x24) = y0, MEM32(out + 0x04) = y0;
        MEM32(out + 0x64) = y1, MEM32(out + 0x44) = y1;
        for (uint32_t v = 0; v < 0x80; v += 0x20)
            MEM32(out + v + 8) = 0x397BA882u, MEM32(out + v + 0xc) = 0x44480000u;
        static const uint8_t uv[4][3] = {{4, 0x58, 0x18}, {0xc, 0x78, 0x38}, {8, 0x3c, 0x1c}, {0x10, 0x7c, 0x5c}};
        for (int k = 0; k < 4; k++) {           /* fld; fst; fstp: a float's bits through the x87 */
            const float f = (float)(double)hle_f32(T + uv[k][0]);
            hle_put_f32(out + uv[k][1], f), hle_put_f32(out + uv[k][2], f);
        }
        for (uint32_t v = 0; v < 4; v++) {      /* the colours, the second word's alpha less one */
            MEM32(out + 0x20 * v + 0x10) = MEM32(it + 0x14 + 8 * v);
            const uint32_t s2 = MEM32(it + 0x18 + 8 * v);
            edx = s2 - 0x1000000u, cf = s2 < 0x1000000u;
            MEM32(out + 0x20 * v + 0x14) = edx;
        }
        it += 0x34, gl += 4, out += 0x80;
        MEM32(sp - 4) = left - 1;
    }
    hle_x87_clear_from(6);                      /* each quad's x87 work: two deep (in locals here) */
    g_eax = out, g_edx = edx;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;   /* the last dec [esp+0x10] */
    g_edi = MEM32(sp - 0x14), g_esi = MEM32(sp - 0x10), g_ebp = MEM32(sp - 0xc), g_ebx = MEM32(sp - 8);
    g_ecx = MEM32(sp - 4);                      /* pop ecx: its slot, the counter now (0) */
    g_esp = sp + 4;
    return 1;
}
