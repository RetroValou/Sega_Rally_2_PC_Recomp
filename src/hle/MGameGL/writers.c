/* MGameGL/writers.c — MGameGL's writers of model vertices, told to the freeze before they write.
 * Spec: docs/game/hle/MGameGL/writers.md. 0x10003fb0 computes natively since 2026-11-20 (its two
 * leaves inlined); the freeze is told before any write.
 * Part of MGameGL_hle.c, included there: one translation unit per module, never compiled alone
 * (src/hle/README.md « Files »). */

/* MGameGL:0x10003fb0 (_, parts, n) ret 0xc: mesh_compose (docs/game/hle/MGameGL/writers.md). Each of
 * the n 16-byte parts writes one vertex of a mesh, [[part+0]] + [part+4] x 32, from the vertex
 * [part+8] of the array at [[B+0x12c14]]: its position through the current matrix [B+0x12c68]
 * (0x10003b50: 16 bytes, (x row0 + row3) + (y row1 + z row2)); flag 1 its normal (0x10003b90: 12
 * bytes at +0xc, (x row0 + y row1) + z row2); else flag 2 the texture coordinates (+0x18, +0x1c),
 * or the colours (+0x10, +0x14) when the device's state [[B+0x12c14]+0x18] is 1 or 0xa. Those
 * vertices' pages are told never frozen first (the starter's figure, made every step; the podium).
 * Since 2026-11-20 computed natively, the two leaves inlined in NEON lanes where they give the
 * SSE's bits (hle_neon_exact, as 0x1000fa80); declines elsewhere, when n is 0 (the lifted loop
 * would run 2^32 times), on a null holder (a fault), or under a rounding mode other than nearest. */
static int hle_3fb0(void)
{
    const uint32_t sp = g_esp;
    const uint32_t parts = MEM32(sp + 8), n = MEM32(sp + 0xC);
    if (!n || n >= 65536 || MEM32(sp) != RECOMP_RETADDR)
        return 0;
    for (uint32_t k = 0; k < n; k++)
        if (!MEM32(parts + 16u * k))
            return 0;
#ifdef SR2_FREEZE_SCENERY
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t e = parts + 16u * k;
        d3d_vertices_mobile(MEM32(MEM32(e)) + MEM32(e + 4) * 32u, 32u);
    }
#endif
    if (!hle_neon_exact() || ((g_mxcsr >> 13) & 3))
        return 0;
    const uint32_t B = BASE_MGameGL, dev = MEM32(B + 0x12C14u), st = MEM32(dev + 0x18);
    const uint32_t arr = MEM32(dev), m = MEM32(B + 0x12C68u);
    const uint32_t uvo = (st == 1 || st == 0xA) ? 0x10u : 0x18u;
    const float *row = (const float *)ADDR(m);
    const float32x4_t r0 = vld1q_f32(row), r1 = vld1q_f32(row + 4), r2 = vld1q_f32(row + 8), r3 = vld1q_f32(row + 12);
    /* push ebp; mov ebp, esp; sub esp, 0xc; the three saved registers */
    MEM32(sp - 4) = g_ebp, MEM32(sp - 8) = g_edi, MEM32(sp - 0xC) = g_esi, MEM32(sp - 0x10) = g_ebx;
    float32x4_t x0 = vdupq_n_f32(0), x1 = x0, x2 = x0;
    uint32_t eax = 0, ecx = 0, edx = 0, cf = 0;
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t e = parts + 16u * k, fl = MEM32(e + 0xC);
        const uint32_t dst = MEM32(MEM32(e)) + (MEM32(e + 4) << 5), src = arr + (MEM32(e + 8) << 5);
        {                                       /* 0x10003b50 (src, dst) */
            const float32x4_t zk = vmulq_f32(vdupq_n_f32(hle_f32(src + 8)), r2);
            const float32x4_t yz = vaddq_f32(vmulq_f32(vdupq_n_f32(hle_f32(src + 4)), r1), zk);
            const float32x4_t x3 = vaddq_f32(vmulq_f32(vdupq_n_f32(hle_f32(src)), r0), r3);
            x0 = vaddq_f32(x3, yz), x1 = yz, x2 = zk;
            hle_touch(dst, 16);
            vst1q_f32((float *)ADDR(dst), x0);
        }
        MEM32(sp - 0x14) = dst, MEM32(sp - 0x18) = src, MEM32(sp - 0x1C) = RECOMP_RETADDR;
        eax = dst, ecx = src, edx = fl;
        if (fl & 1) {                           /* 0x10003b90 (src + 0xc, dst + 0xc) */
            const float32x4_t t = vaddq_f32(vaddq_f32(vmulq_f32(vdupq_n_f32(hle_f32(src + 0xC)), r0),
                                                      vmulq_f32(vdupq_n_f32(hle_f32(src + 0x10)), r1)),
                                            vmulq_f32(vdupq_n_f32(hle_f32(src + 0x14)), r2));
            float tv[4];
            vst1q_f32(tv, t);
            /* shufps 0, 1, 2: lane 0 the selected one, lanes 1-3 the first */
            const float s1[4] = {tv[1], tv[0], tv[0], tv[0]}, s2[4] = {tv[2], tv[0], tv[0], tv[0]};
            x0 = vdupq_n_f32(tv[0]), x1 = vld1q_f32(s1), x2 = vld1q_f32(s2);
            hle_touch(dst + 0xC, 12);
            memcpy((void *)ADDR(dst + 0xC), tv, 12);
            MEM32(sp - 0x14) = dst + 0xC, MEM32(sp - 0x18) = src + 0xC;
            eax = m, ecx = src + 0xC, edx = dst + 0xC;
        } else if (fl & 2) {                    /* the two words copied */
            edx = MEM32(src + uvo), ecx = MEM32(src + uvo + 4);
            hle_touch(dst + uvo, 8);
            MEM32(dst + uvo) = edx, MEM32(dst + uvo + 4) = ecx;
        }
        cf = (uint32_t)(e + 0x10u < e);         /* add edi, 0x10 (dec keeps its carry) */
    }
    vst1q_f32(g_xmm[0].f32, x0), vst1q_f32(g_xmm[1].f32, x1), vst1q_f32(g_xmm[2].f32, x2);
    g_eax = eax, g_ecx = ecx, g_edx = edx;
    g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;   /* the last dec ebx */
    g_esp = sp + 0x10;                          /* ret 0xc */
    return 1;
}
