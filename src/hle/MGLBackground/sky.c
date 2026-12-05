/* MGLBackground/sky.c — the background's vertices moved each frame: their texture coordinates
 * scrolled or turned (0x10003360), the perspective variant (0x10002f80). Spec:
 * docs/game/hle/MGLBackground/sky.md. Every SSE operation as the lifted code makes it, lane by
 * lane: movlps and register movss keep the upper lanes, so the xmm registers the routine leaves
 * carry what they held on entry where it does.
 * Part of MGLBackground_hle.c, included there: one translation unit per module, never compiled
 * alone. */

static inline xmm_t bk_ss(float f)               /* movss from memory */
{
    xmm_t x;
    memset(&x, 0, sizeof x);
    x.f32[0] = f;
    return x;
}
static inline xmm_t bk_unpcklo(xmm_t a, xmm_t b) /* unpcklps a, b */
{
    xmm_t d;
    d.u32[0] = a.u32[0], d.u32[1] = b.u32[0], d.u32[2] = a.u32[1], d.u32[3] = b.u32[1];
    return d;
}
static inline xmm_t bk_shuf(xmm_t x, int imm)
{
    xmm_t d;
    for (int k = 0; k < 4; k++)
        d.u32[k] = x.u32[(imm >> (2 * k)) & 3];
    return d;
}
static inline void bk_add(xmm_t *d, const xmm_t *s)
{
    for (int k = 0; k < 4; k++)
        d->f32[k] = (float)(d->f32[k] + s->f32[k]);
}
static inline void bk_mul(xmm_t *d, const xmm_t *s)
{
    for (int k = 0; k < 4; k++)
        d->f32[k] = (float)(d->f32[k] * s->f32[k]);
}
static inline void bk_movlps(xmm_t *d, uint32_t a)  /* movlps load: lanes 0-1, the others kept */
{
    memcpy(&d->u32[0], (const void *)ADDR(a), 8);
}

/* the turned loop: n vertices (stride 0x20) from src + off_in to dst + off_out:
 * out = shuf(x - c0, 0xf0) × x7 + x2 + shuf(y - c1, 0xf0) × x6 (lanes 0-1 stored) */
static void bk_turn_loop(uint32_t src, uint32_t dst, uint32_t n, uint32_t off_in, uint32_t off_out,
                         float c0, float c1, const xmm_t *x2, const xmm_t *x6, const xmm_t *x7)
{
    xmm_t x0 = g_xmm[0], x1 = g_xmm[1];
    for (uint32_t k = 0; k < n; k++, src += 0x20, dst += 0x20) {
        x0 = bk_ss(hle_f32(src + off_in)), x1 = bk_ss(hle_f32(src + off_in + 4));
        x0.f32[0] = (float)(x0.f32[0] - c0), x1.f32[0] = (float)(x1.f32[0] - c1);
        x0 = bk_shuf(x0, 0xF0), x1 = bk_shuf(x1, 0xF0);
        bk_mul(&x0, x7);
        bk_mul(&x1, x6);
        bk_add(&x0, x2);
        bk_add(&x0, &x1);
        hle_touch(dst + off_out, 8);
        memcpy((void *)ADDR(dst + off_out), &x0, 8);
    }
    g_xmm[0] = x0, g_xmm[1] = x1;
}

/* the table's two floats at T + 8 (a & 0xffff) into xmm6's lanes 0-1 (its others kept); xmm7 its
 * copy shuffled 1; xmm6 xored with the 16 bytes at sign */
static void bk_table(uint32_t a, uint32_t sign, xmm_t *x6, xmm_t *x7)
{
    *x6 = g_xmm[6];
    bk_movlps(x6, BASE_MGLBackground + 0xE000u + (a & 0xFFFFu) * 8u);
    *x7 = bk_shuf(*x6, 1);
    for (int k = 0; k < 4; k++)
        x6->u32[k] ^= MEM32(sign + 4u * (uint32_t)k);
}

/* MGLBackground:0x10002f80 (A, V) cdecl: r = (A+0x48 × k1 × -k2) / (V+0xc - k3) (x87, 53 bits; the
 * constants at B+0xb15c, 0xb150, 0xb158), then [B+0xc520]'s +0x7c (it, B+0xc540, V+8, r): a point
 * written at B+0xc540; c = (that point's x × A+0x34 + A+0x3c, its +8 × A+0x38 + A+0x40); the
 * offset (V's word bit 1: + V+0x10, +0x14); the angle V+4 from the table at B+0xe000; A+8 vertices
 * from [A+0xc] to [A+0x4c], their +0x18/+0x1c turned about c (sign mask B+0xb1a0). */
static int hle_2f80(void)
{
    const uint32_t B = BASE_MGLBackground, sp = g_esp;
    const uint32_t A = MEM32(sp + 4), V = MEM32(sp + 8), n = MEM32(A + 8);
    if (MEM32(sp) != RECOMP_RETADDR || !n || n > 0x100000u)
        return 0;
    const uint32_t ebp = sp - 4;
    MEM32(ebp) = g_ebp;
    MEM32(sp - 0x18) = g_edi, MEM32(sp - 0x1C) = g_esi, MEM32(sp - 0x20) = g_ebx;
    const uint32_t edi0 = g_edi, esi0 = g_esi, ebx0 = g_ebx;
    double t = hle_f(A + 0x48) * hle_f(B + 0xB15Cu);
    t = t * -hle_f(B + 0xB150u);
    const double d = hle_f(V + 0xC) - hle_f(B + 0xB158u);
    const float r = (float)(t / d);
    hle_x87_clear_from(6);
    const uint32_t obj = MEM32(B + 0xC520u), s = sp - 0x30;
    MEM32(s) = obj, MEM32(s + 4) = B + 0xC540u, MEM32(s + 8) = V + 8;
    hle_put_f32(s + 0xC, r);
    MEM32(s - 4) = RECOMP_RETADDR;
    g_eax = MEM32(obj), g_edx = V + 8, g_ebp = ebp, g_esp = s - 4;
    g_flag_k = FK_ADD, g_flag_a = V, g_flag_b = 8, g_flag_cf = (uint32_t)(V + 8u < V);   /* add edx, 8 */
    recomp_func_t fn = 0;
    RECOMP_RESOLVE(MEM32(MEM32(obj) + 0x7C), fn);
    if (!fn) {
        fprintf(stderr, "[hle] MGLBackground 0x10002f80: the object's +0x7c not found\n");
        abort();
    }
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
    xmm_t x2 = bk_ss(hle_f32(B + 0xC540u)), x3 = bk_ss(hle_f32(B + 0xC548u));
    x2.f32[0] = (float)(x2.f32[0] * hle_f32(A + 0x34)), x3.f32[0] = (float)(x3.f32[0] * hle_f32(A + 0x38));
    x2.f32[0] = (float)(x2.f32[0] + hle_f32(A + 0x3C)), x3.f32[0] = (float)(x3.f32[0] + hle_f32(A + 0x40));
    xmm_t x4 = g_xmm[4], x5 = g_xmm[5];
    x4.u32[0] = x2.u32[0], x5.u32[0] = x3.u32[0];  /* movss between registers */
    const uint32_t w = MEM32(V);
    if (w & 2) {
        x4.f32[0] = (float)(x4.f32[0] + hle_f32(V + 0x10));
        x5.f32[0] = (float)(x5.f32[0] + hle_f32(V + 0x14));
    }
    x4 = bk_unpcklo(x4, x5);
    xmm_t x6, x7;
    bk_table(MEM32(V + 4), B + 0xB1A0u, &x6, &x7);
    bk_turn_loop(MEM32(A + 0xC), MEM32(A + 0x4C), n, 0x18, 0x18, x2.f32[0], x3.f32[0], &x4, &x6, &x7);
    g_xmm[2] = x2, g_xmm[3] = x3, g_xmm[4] = x4, g_xmm[5] = x5, g_xmm[6] = x6, g_xmm[7] = x7;
    g_eax = A, g_ebx = ebx0, g_ecx = 0, g_edx = MEM32(V + 4) & 0xFFFFu;
    g_esi = esi0, g_edi = edi0;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1;  /* the loop's last dec ecx; the carry of the and */
    g_flag_cf = 0;
    g_ebp = MEM32(ebp);
    g_esp = sp + 4;
    return 1;
}

/* the scroll loop: n vertices, their two floats at off (+0x18 or +0) plus (V+0x10, V+0x14) */
static void bk_scroll(uint32_t A, uint32_t V, uint32_t off, uint32_t *edx)
{
    xmm_t x4 = bk_unpcklo(bk_ss(hle_f32(V + 0x10)), bk_ss(hle_f32(V + 0x14)));
    xmm_t x0 = g_xmm[0];
    uint32_t src = MEM32(A + 0xC), dst = MEM32(A + 0x4C), n = MEM32(A + 8);
    for (uint32_t k = 0; k < n; k++, src += 0x20, dst += 0x20) {
        *edx = MEM32(dst);
        bk_movlps(&x0, src + off);
        bk_add(&x0, &x4);
        hle_touch(dst + off, 8);
        memcpy((void *)ADDR(dst + off), &x0, 8);
    }
    g_xmm[0] = x0, g_xmm[4] = x4;
    g_xmm[5] = bk_ss(hle_f32(V + 0x14));
}

/* MGLBackground:0x10003360 (this, V) ret 8: the background's vertices moved by V's word: bit 17
 * and bit 0: 0x10002f80 ([this+0x10], V); bit 17 alone: their texture coordinates (+0x18) scrolled
 * by (V+0x10, V+0x14); bit 16 alone: their positions (+0) scrolled; bits 16 and 0: their positions
 * turned by the angle V+4 about (V+8, V+0xc) (+ the scroll with bit 1), sign mask B+0xb180. The
 * vertices: [A+8] of them from [A+0xc] to [A+0x4c], A = [this+0x10]. */
static int hle_3360(void)
{
    const uint32_t B = BASE_MGLBackground, sp = g_esp;
    const uint32_t self = MEM32(sp + 4), V = MEM32(sp + 8), w = MEM32(V), A = MEM32(self + 0x10);
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    if ((w & 0x30000) && !(w & 0x20000 && w & 1) && !MEM32(A + 8))
        return 0;                               /* the lifted loop would run 2^32 times */
    const uint32_t ebp = sp - 4, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    MEM32(ebp) = g_ebp;
    MEM32(sp - 0x2C) = edi0, MEM32(sp - 0x30) = esi0, MEM32(sp - 0x34) = ebx0;
    g_ebp = ebp;
    uint32_t edx = 0;
    if (w & 0x20000) {
        if (w & 1) {                            /* add esp, -8; call 0x10002f80; add esp, 8 */
            const uint32_t s = sp - 0x3C;
            MEM32(s) = A, MEM32(s + 4) = V, MEM32(s - 4) = RECOMP_RETADDR;
            g_ecx = A, g_edx = V, g_eax = w, g_esp = s - 4;
            const uint32_t caller = g_cur_func;
            sub_10002F80();
            g_cur_func = caller;
            g_flag_k = FK_ADD, g_flag_a = s, g_flag_b = 8, g_flag_cf = (uint32_t)(s + 8u < s);
            g_ebx = ebx0, g_esi = esi0, g_edi = edi0;
            g_ebp = MEM32(ebp);
            g_esp = sp + 0xC;
            return 1;
        }
        MEM32(ebp - 0x14) = V, MEM32(ebp - 0x18) = A;
        bk_scroll(A, V, 0x18, &edx);
    } else if (w & 0x10000) {
        if (!(w & 1)) {
            MEM32(ebp - 0xC) = V, MEM32(ebp - 0x10) = A;
            bk_scroll(A, V, 0, &edx);
        } else {
            MEM32(ebp - 4) = V, MEM32(ebp - 8) = A;
            xmm_t x6, x7;
            bk_table(MEM32(V + 4), B + 0xB180u, &x6, &x7);
            edx = MEM32(V + 4) & 0xFFFFu;
            xmm_t x2 = bk_ss(hle_f32(V + 8)), x3 = bk_ss(hle_f32(V + 0xC));
            if (w & 2) {
                x2.f32[0] = (float)(x2.f32[0] + hle_f32(V + 0x10));
                x3.f32[0] = (float)(x3.f32[0] + hle_f32(V + 0x14));
            }
            x2 = bk_unpcklo(x2, x3);
            bk_turn_loop(MEM32(A + 0xC), MEM32(A + 0x4C), MEM32(A + 8), 0, 0, hle_f32(V + 8), hle_f32(V + 0xC), &x2, &x6, &x7);
            g_xmm[2] = x2, g_xmm[3] = x3, g_xmm[6] = x6, g_xmm[7] = x7;
        }
    } else {
        g_flag_k = FK_TEST, g_flag_a = w, g_flag_b = 0x10000, g_flag_cf = 0;   /* test eax, 0x10000 */
        g_eax = w, g_ecx = self, g_edx = V;
        g_ebp = MEM32(ebp);
        g_esp = sp + 0xC;
        return 1;
    }
    g_eax = A, g_ecx = 0, g_edx = edx;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = 0;   /* dec after test/and: the carry 0 */
    g_ebx = ebx0, g_esi = esi0, g_edi = edi0;
    g_ebp = MEM32(ebp);
    g_esp = sp + 0xC;
    return 1;
}
