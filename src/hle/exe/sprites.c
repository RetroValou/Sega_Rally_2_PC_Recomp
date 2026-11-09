/* exe/sprites.c — screen-space sprites of a pass (0x454cf0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* exe:0x454cf0 (ecx a pass's object, count, index), thiscall ret 8, from the
 * pass's caller near 0x454357: up to `count` (capped by 0x12b and the item
 * table) items of 0x60 bytes at [obj+0x24] + 16 (index + 4), each a point and
 * a direction: the vector and its length (0x46b730, 0x46b7c0) against the
 * float at 0x49b6bc; the 3D device ([0x50b114]) projects it (+0xe8), its depth
 * against 0x4953b0's float; with the [[0x50b108]+0x44] & 6 bits, its
 * visibility (+0xf8, radius 0.03); its length (0x46b7a0), +0x78; far ones
 * (+0x90, +0x88 the index's colour at obj+0x1ac+64 index, +0xe8, +0x78, +0x98)
 * or near ones (+0xe8, +0x78); a texture by distance ([[obj+0x1c]] +0x3c or
 * the table by 0x46b660); sizes from +0x44 and +0x40; a screen distance through
 * 0x46b580 and 0x46b5a0; three XYZRHW vertices of 0x20 bytes written to
 * [[obj+0x1c]+8]. When some were written: 0x46bd40 (thiscall [0x50b110], -1),
 * the 2D device ([0x50b118]) +0xe8, +0xf0, +0xe4, +0x124, +0x94 (8, 0x1c4) and
 * +0xb8 (the texture, the vertices, their count). Every step as the lifted
 * code makes it: registers at each call, the frame's slots, the x87 pushes and
 * pops through the runtime's own primitives, eax as each fnstsw leaves it;
 * the indirect calls' targets looked up once (icall_fn). The flags of the
 * final add esp, 0x6c. */
/* a method of the 3D device: MGameGL's own routine when it is one of the small methods
 * device.c runs natively (the same machine after it), else the lifted function */
static void dev_call(uint32_t va, uint32_t site)
{
#ifdef SR2_HLE_DIRECT
    if (sr2_hle_gl_method_at) {
        const uint32_t caller = g_cur_func;
        MEM32(g_esp - 4) = RECOMP_RETADDR;
        if (sr2_hle_gl_method_at(va, g_esp - 4)) {
            static int told;
            if (!told++)
                fprintf(stderr, "[hle] exe 0x454cf0: the 3D device's methods run natively (MGameGL/device.c)\n");
            g_cur_func = caller;
            return;
        }
    }
#endif
    call_at(g_esp, icall_must(va, site));
}

#define P_PUSH(v) do { const uint32_t _v = (uint32_t)(v); g_esp -= 4; MEM32(g_esp) = _v; } while (0)
#define P_AT(o) (g_esp + (uint32_t)(o))
#define P_FLD(a) fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a))
#define P_FPOP() fp_pop_impl(g_st, &g_fp_top)
#define P_FSTP(a) do { const uint32_t _a = (a); const float _v = (float)P_FPOP(); hle_put_f32(_a, _v); } while (0)
#define P_FSW(c) (g_eax = (g_eax & 0xFFFF0000u) | ((c) == 2 ? 0x4500u : (c) < 0 ? 0x0100u : (c) == 0 ? 0x4000u : 0u))
#define P_ICALL(off, site) call_at(g_esp, icall_must(MEM32(MEM32(MEM32(G_MGAMEGL_DEVICE)) + (off)), (site)))
static int hle_454cf0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    g_esp = sp - 0x6C;                           /* sub esp, 0x6c; push ebp; mov ebp, ecx */
    P_PUSH(g_ebp);
    g_ebp = g_ecx;
    g_ecx = MEM32(P_AT(0x74));                   /* count */
    WORK_ADD(WK_SPRITE_ITEMS, (int32_t)g_ecx > 0 ? g_ecx : 0);
    P_PUSH(g_esi);
    P_PUSH(g_edi);
    if ((int32_t)g_ecx > 0) {
        g_edi = MEM32(P_AT(0x80));               /* index */
        g_eax = MEM32(g_ebp + g_edi * 4 + 0x22C);
        if (!g_eax) {
            g_eax = MEM32(g_ebp + g_edi * 4 + 0x23C) * g_ecx;   /* imul eax, ecx */
            MEM32(P_AT(0x7C)) = (int32_t)g_eax >= 0x12C ? 0x12Bu : g_eax;
            g_edx = MEM32(G_RACE_BLOCK);
            g_eax = MEM32(g_ebp + 0x24);
            g_ecx = MEM32(g_ebp + 0x1C);
            P_PUSH(g_ebx);
            MEM32(P_AT(0x5C)) = 0, MEM32(P_AT(0x60)) = 0, MEM32(P_AT(0x64)) = 0;
            MEM32(P_AT(0x2C)) = 0, MEM32(P_AT(0x30)) = 0, MEM32(P_AT(0x34)) = 0;
            MEM32(P_AT(0x3C)) = 0, MEM32(P_AT(0x40)) = 0, MEM32(P_AT(0x44)) = 0;
            g_ebx = MEM32(g_edx + 0x44) & 6;
            g_esi = MEM32(g_ecx + 8);
            g_edi = ((g_edi + 4) << 4) + g_eax;
            MEM32(P_AT(0x28)) = g_ebx;
            MEM32(P_AT(0x24)) = 0;
            for (;;) {                           /* L_454da9: one item */
                g_eax = g_edi;
                g_ecx = MEM32(g_eax);
                g_edx = MEM32(g_eax + 4);
                MEM32(P_AT(0x4C)) = g_ecx;
                g_ecx = MEM32(g_eax + 8);
                MEM32(P_AT(0x50)) = g_edx;
                g_edx = MEM32(g_eax + 0xC);
                MEM32(P_AT(0x54)) = g_ecx;
                g_ecx = P_AT(0x4C);
                P_PUSH(g_ecx);
                g_eax = g_edi - 0x20;
                MEM32(P_AT(0x5C)) = g_edx;
                P_PUSH(g_eax);
                g_edx = P_AT(0x54);
                P_PUSH(g_edx);
                RECOMP_CALL_SITE(0x00454DD9u);
                inl_46b730();
                g_ecx = MEM32(P_AT(0x5C));
                g_eax = MEM32(P_AT(0x58));
                g_edx = MEM32(P_AT(0x60));
                MEM32(P_AT(0x6C)) = g_ecx;
                MEM32(P_AT(0x68)) = g_eax;
                g_eax = MEM32(P_AT(0x64));
                g_ecx = P_AT(0x68);
                P_PUSH(g_ecx);
                MEM32(P_AT(0x74)) = g_edx;
                MEM32(P_AT(0x78)) = g_eax;
                RECOMP_CALL_SITE(0x00454E03u);
                inl_len2(0);
                int c = FPU_CMP(g_st[0], (double)hle_f32(0x49B6BCu));   /* fcomp [0x49b6bc] */
                P_FPOP();
                g_esp += 0x10;
                P_FSW(c);
                if (!((g_eax >> 8) & 0x41u))     /* test ah, 0x41; je: the next item */
                    goto next;
                g_ecx = MEM32(G_MGAMEGL_DEVICE);
                g_edx = MEM32(g_ecx);
                g_eax = g_edi - 0x20;
                P_PUSH(g_eax);
                g_eax = P_AT(0x30);
                P_PUSH(g_eax);
                P_PUSH(g_ecx);
                RECOMP_CALL_SITE(0x00454E2Fu);
                dev_call(MEM32(g_edx + 0xE8), 0x00454E29u);
                P_FLD(P_AT(0x34));
                c = FPU_CMP(g_st[0], (double)hle_f32(0x4953B0u));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u)           /* test ah, 1; jne: the next item */
                    goto next;
                if (g_ebx) {                     /* the visibility test */
                    g_edx = MEM32(P_AT(0x30));
                    g_eax = MEM32(P_AT(0x34));
                    g_ecx = MEM32(P_AT(0x2C));
                    MEM32(P_AT(0x70)) = g_edx;
                    MEM32(P_AT(0x74)) = g_eax;
                    g_eax = MEM32(G_MGAMEGL_DEVICE);
                    g_edx = P_AT(0x6C);
                    P_PUSH(g_edx);
                    MEM32(P_AT(0x70)) = g_ecx;
                    MEM32(P_AT(0x7C)) = 0x3CF5C28Fu;
                    g_ecx = MEM32(g_eax);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454E7Bu);
                    dev_call(MEM32(g_ecx + 0xF8), 0x00454E75u);
                    if (!g_eax)
                        goto next;
                }
                g_eax = P_AT(0x2C);              /* L_454e83 */
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454E8Du);
                inl_len2(1);
                P_FSTP(P_AT(0x18));
                g_eax = MEM32(G_MGAMEGL_DEVICE);
                g_ecx = MEM32(g_eax);
                g_esp += 4;
                g_edx = P_AT(0x2C);
                P_PUSH(g_edx);
                g_edx = P_AT(0x30);
                P_PUSH(g_edx);
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454EA9u);
                dev_call(MEM32(g_ecx + 0x78), 0x00454EA6u);
                P_FLD(P_AT(0x14));
                c = FPU_CMP(g_st[0], (double)hle_f32(0x49D2B8u));
                P_FPOP();
                P_FSW(c);
                const int far = (g_eax >> 8) & 1u;
                g_eax = MEM32(G_MGAMEGL_DEVICE);
                g_ecx = MEM32(g_eax);
                if (far) {                       /* L_454ec1 */
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454EC8u);
                    dev_call(MEM32(g_ecx + 0x90), 0x00454EC2u);
                    g_ecx = MEM32(P_AT(0x84));
                    g_eax = MEM32(G_MGAMEGL_DEVICE);
                    g_edx = MEM32(g_eax);
                    g_ecx = (g_ecx << 6) + g_ebp + 0x1AC;
                    P_PUSH(g_ecx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454EE8u);
                    dev_call(MEM32(g_edx + 0x88), 0x00454EE2u);
                    g_eax = MEM32(G_MGAMEGL_DEVICE);
                    g_edx = MEM32(g_eax);
                    P_PUSH(g_edi);
                    g_ecx = P_AT(0x40);
                    P_PUSH(g_ecx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454EFCu);
                    dev_call(MEM32(g_edx + 0xE8), 0x00454EF6u);
                    g_eax = MEM32(G_MGAMEGL_DEVICE);
                    g_edx = MEM32(g_eax);
                    g_ecx = P_AT(0x3C);
                    P_PUSH(g_ecx);
                    g_ecx = P_AT(0x40);
                    P_PUSH(g_ecx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F11u);
                    dev_call(MEM32(g_edx + 0x78), 0x00454F0Eu);
                    g_eax = MEM32(G_MGAMEGL_DEVICE);
                    g_edx = MEM32(g_eax);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F1Fu);
                    dev_call(MEM32(g_edx + 0x98), 0x00454F19u);
                } else {                         /* L_454f21 */
                    P_PUSH(g_edi);
                    g_edx = P_AT(0x40);
                    P_PUSH(g_edx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F2Eu);
                    dev_call(MEM32(g_ecx + 0xE8), 0x00454F28u);
                    g_eax = MEM32(G_MGAMEGL_DEVICE);
                    g_ecx = MEM32(g_eax);
                    g_edx = P_AT(0x3C);
                    P_PUSH(g_edx);
                    g_edx = P_AT(0x40);
                    P_PUSH(g_edx);
                    P_PUSH(g_eax);
                    RECOMP_CALL_SITE(0x00454F43u);
                    dev_call(MEM32(g_ecx + 0x78), 0x00454F40u);
                }
                P_FLD(0x495368u);                /* L_454f43 */
                g_ebx = MEM32(g_ebp + 0x1C);
                c = FPU_CMP(g_st[0], (double)hle_f32(P_AT(0x14)));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u) {
                    g_eax = MEM32(g_ebx);
                    g_ebx = MEM32(g_eax + 0x3C);
                } else {
                    g_ecx = MEM32(P_AT(0x14));
                    P_PUSH(g_ecx);
                    RECOMP_CALL_SITE(0x00454F68u);
                    inl_46b660();
                    g_edx = MEM32(g_ebx);
                    g_ebx = MEM32(g_edx + g_eax * 4);
                    g_esp += 4;
                }
                P_FLD(P_AT(0x34));               /* L_454f70 */
                g_st[0] -= (double)hle_f32(0x495314u);
                hle_put_f32(P_AT(0x10), (float)g_st[0]);
                c = FPU_CMP(g_st[0], (double)hle_f32(0x49533Cu));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u)
                    MEM32(P_AT(0x10)) = 0x3DCCCCCDu;
                g_edx = MEM32(P_AT(0x10));
                g_eax = MEM32(G_MGAMEGL_DEVICE);
                g_ecx = MEM32(g_eax);
                P_PUSH(g_edx);
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454FA3u);
                dev_call(MEM32(g_ecx + 0x44), 0x00454FA0u);
                P_FSTP(P_AT(0x20));
                g_edx = MEM32(P_AT(0x10));
                g_eax = MEM32(G_MGAMEGL_DEVICE);
                g_ecx = MEM32(g_eax);
                P_PUSH(g_edx);
                P_PUSH(g_eax);
                RECOMP_CALL_SITE(0x00454FB7u);
                dev_call(MEM32(g_ecx + 0x40), 0x00454FB4u);
                P_FSTP(P_AT(0x10));
                P_FLD(P_AT(0x2C));
                P_PUSH(g_ecx);
                g_st[0] -= (double)hle_f32(P_AT(0x40));
                P_FSTP(P_AT(0x20));
                P_FLD(P_AT(0x34));
                g_st[0] -= (double)hle_f32(P_AT(0x44));
                hle_put_f32(P_AT(0x1C), (float)g_st[0]);
                g_st[0] *= (double)hle_f32(P_AT(0x1C));
                P_FLD(P_AT(0x20));
                g_st[0] *= (double)hle_f32(P_AT(0x20));
                {
                    const double v = P_FPOP();   /* faddp st(1) */
                    g_st[0] += v;
                }
                P_FSTP(P_AT(0));
                RECOMP_CALL_SITE(0x00454FEAu);
                inl_46b580();
                P_FSTP(P_AT(0));
                RECOMP_CALL_SITE(0x00454FF2u);
                inl_46b5a0();
                P_FLD(P_AT(0x18));
                g_esp += 4;
                c = FPU_CMP(g_st[0], (double)hle_f32(0x49D2B8u));
                P_FPOP();
                P_FSW(c);
                if ((g_eax >> 8) & 1u)
                    g_st[0] += g_st[0];          /* fadd st(0), st(0) */
                g_eax = MEM32(P_AT(0x3C));       /* L_455008: the three vertices */
                fp_push_impl(g_st, &g_fp_top, g_st[0]);   /* fld st(0) */
                g_st[0] *= (double)hle_f32(P_AT(0x18));
                hle_touch(g_esi, 0x60);
                g_edx = MEM32(P_AT(0x10));
                MEM32(g_esi) = g_eax;
                g_ecx = MEM32(P_AT(0x40));
                g_eax = MEM32(P_AT(0x20));
                MEM32(g_esi + 0xC) = g_eax;
                g_eax = MEM32(P_AT(0x10));
                MEM32(g_esi + 4) = g_ecx;
                MEM32(g_esi + 8) = g_edx;
                MEM32(g_esi + 0x10) = g_ebx;
                g_ecx = MEM32(P_AT(0x2C));
                MEM32(g_esi + 0x20) = g_ecx;
                g_edx = MEM32(P_AT(0x30));
                g_ecx = MEM32(P_AT(0x20));
                MEM32(g_esi + 0x28) = g_eax;
                MEM32(g_esi + 0x24) = g_edx;
                MEM32(g_esi + 0x30) = g_ebx;
                MEM32(g_esi + 0x2C) = g_ecx;
                g_st[0] += (double)hle_f32(P_AT(0x2C));
                g_edx = g_eax;
                g_eax = g_ecx;
                P_FSTP(g_esi + 0x40);
                g_esi += 0x60;
                g_st[0] *= (double)hle_f32(P_AT(0x1C));
                g_st[0] = (double)hle_f32(P_AT(0x30)) - g_st[0];
                MEM32(g_esi - 0x14) = g_eax;
                g_eax = MEM32(P_AT(0x24));
                MEM32(g_esi - 0x10) = g_ebx;
                P_FSTP(g_esi - 0x1C);
                g_ebx = MEM32(P_AT(0x28));
                MEM32(g_esi - 0x18) = g_edx;
                g_eax += 3;
                MEM32(P_AT(0x24)) = g_eax;
next:                                            /* L_45507c */
                g_eax = MEM32(P_AT(0x80)) - 1;
                g_edi += 0x60;
                MEM32(P_AT(0x80)) = g_eax;
                if (!g_eax)
                    break;
            }
            g_esi = MEM32(P_AT(0x24));           /* the vertices' count */
            g_ebx = MEM32(g_esp);                /* pop ebx */
            g_esp += 4;
            if (g_esi) {
                g_ecx = MEM32(0x50B110u);
                P_PUSH(0xFFFFFFFFu);
                RECOMP_CALL_SITE(0x004550AAu);
                call_at(g_esp, sub_0046BD40);
                static const struct { uint32_t off, n, a1, a2, site; } D2[] = {
                    {0xE8, 1, 1, 0, 0x004550B4u}, {0xF0, 1, 0, 0, 0x004550C4u}, {0xE4, 1, 0, 0, 0x004550D4u},
                    {0x124, 1, 0, 0, 0x004550E4u}};
                for (unsigned k = 0; k < sizeof D2 / sizeof D2[0]; k++) {
                    g_eax = MEM32(G_MGAMED3D_DEVICE);
                    const uint32_t vt = MEM32(g_eax);
                    if (k & 1)
                        g_edx = vt;
                    else
                        g_ecx = vt;
                    P_PUSH(D2[k].a1);
                    P_PUSH(g_eax);
                    call_at(g_esp, icall_must(MEM32(vt + D2[k].off), D2[k].site));
                }
                g_eax = MEM32(G_MGAMED3D_DEVICE);
                g_ecx = MEM32(g_eax);
                P_PUSH(8);
                P_PUSH(0x1C4u);
                P_PUSH(g_eax);
                call_at(g_esp, icall_must(MEM32(g_ecx + 0x94), 0x004550F9u));
                g_ecx = MEM32(MEM32(g_ebp + 0x1C) + 8);
                g_eax = MEM32(G_MGAMED3D_DEVICE);
                g_edx = MEM32(g_eax);
                P_PUSH(g_esi);
                P_PUSH(g_ecx);
                P_PUSH(g_eax);
                call_at(g_esp, icall_must(MEM32(g_edx + 0xB8), 0x0045510Fu));
            }
        }
    }
    {                                            /* L_455115: pop edi, esi, ebp; add esp, 0x6c; ret 8 */
        const uint32_t e = g_esp;
        g_edi = MEM32(e), g_esi = MEM32(e + 4), g_ebp = MEM32(e + 8);
        const uint32_t a = e + 0xC;
        g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 0x6C, g_flag_cf = (uint32_t)(a + 0x6Cu < a);
        g_esp = a + 0x6C + 4 + 8;
    }
    return 1;
}
#undef P_PUSH
#undef P_AT
#undef P_FLD
#undef P_FPOP
#undef P_FSTP
#undef P_FSW
#undef P_ICALL
