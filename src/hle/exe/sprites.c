/* exe/sprites.c — screen-space sprites of a pass (0x454cf0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */
#include "../../game/sprites.c"   /* the kernel (readable layer) */

/* outside the native draw's block: secwalk.c's sw_scan and course.c use it in every build */
static uint32_t sp_gl_base(void)                 /* MGameGL's base from the device's methods, 0 when they are others */
{
    const uint32_t vt = MEM32(MEM32(G_MGAMEGL_DEVICE));
    const uint32_t b = MEM32(vt + 0xE8) - 0xFA80u;
    static const uint32_t m[][2] = {{0xF8, 0x3DA0}, {0x78, 0x3A80}, {0x44, 0x3970}, {0x40, 0x3990},
                                    {0x90, 0xF1D0}, {0x88, 0xF160}, {0x98, 0xF250}};
    for (unsigned k = 0; k < sizeof m / sizeof m[0]; k++)
        if (MEM32(vt + m[k][0]) != b + m[k][1])
            return 0;
    return b;
}

#ifdef SR2_NATIVE_SPRITES
/* The native draw (fast builds, docs/design.md D14; option `native_sprites`, on by default): the
 * items culled here on the game's thread (sprite_cull), their vertices made where the draw runs
 * (the render thread) from a snapshot (sprite_vertices, sprite_place), the 2D device's draw
 * replaced by d3d_draw_gen with what MGameD3D's draw path leaves in memory (the vertex total, the
 * result, the draw counter, sr2-patcher's two kept values). Not written, unlike the lifted code:
 * the vertices in the pass's buffer, the scratch of the helpers (0x5085c4, 0x5085cc), the matrix
 * stack's slot above the top, sr2-patcher's projection state (+0x718, +0x7cc) and its batch copy
 * (+0x2590): read by nothing else but the draw (traces equal). When MGameD3D's draw path is not
 * the one read (another patch, its log, its edge snapping, four vertices or fewer), the vertices
 * are made here into the buffer and the lifted draw runs. Option `sprites_verify` (1): the lifted
 * path runs and each call's vertices are compared with the kernel's (the kernel's proof). */
#define SP_MAX 0x12Bu
typedef struct {
    sprite_snap s;
    uint32_t items;
} sp_head;
static struct {
    int pending;
    uint32_t n, buf, glb;
    float it[SP_MAX][6];                        /* each drawn item: A through the matrix, then B */
    sprite_snap s;
} spn;
static uint8_t sp_payload[sizeof(sp_head) + SP_MAX * 24 + SP_MAX * 3 * 12];

static float sp_rcp(float x)
{
    return sse_rcpf(x);
}


static int sp_fill(sprite_snap *s, uint32_t glb, uint32_t obj, uint32_t index, uint32_t planes)
{
    const uint32_t X = glb + 0x98000u, h = MEM32(X + 0x7C8u);
    if (!h || MEM32(X + 0x702u))                /* the projection's patch not ready, or its log on */
        return 0;
    memcpy(s->top, (const void *)ADDR(MEM32(glb + 0x12C68u)), 64);
    memcpy(s->near_m, (const void *)ADDR(obj + 0x1ACu + 64u * index), 64);
    s->z_near = hle_f32(glb + 0x128E0u), s->z_far = hle_f32(glb + 0x128E4u) * draw_far_k(), s->side_k = hle_f32(glb + 0x12940u);
    static const uint32_t pl[4] = {0x1289Cu, 0x128A0u, 0x12898u, 0x12894u};
    for (int k = 0; k < 4; k++) {
        const uint32_t p = MEM32(glb + pl[k]);
        s->plane[k][0] = hle_f32(p), s->plane[k][1] = hle_f32(p + 4);
    }
    s->proj_k = hle_f32(glb + 0x128E8u);
    s->proj_y1 = hle_f32(glb + 0x128C4u), s->proj_x1 = hle_f32(glb + 0x128C8u), s->proj_y2 = hle_f32(glb + 0x128B8u);
    s->cx = hle_f32(glb + 0x128D0u), s->cy = hle_f32(glb + 0x128CCu);
    s->size_a = hle_f32(glb + 0x14D5Cu), s->size_b = hle_f32(glb + 0x128D8u), s->size_c = hle_f32(glb + 0x14D64u);
    s->depth_k = hle_f32(glb + 0x14D68u);
    s->wide_w = (float)(double)(int32_t)MEM32(h + 0x123FCu), s->wide_h = (float)(double)(int32_t)MEM32(h + 0x12400u);
    s->wide_k = hle_f32(X + 0x7A8u), s->wide_hk = hle_f32(X + 0x7ACu), s->wide_b4 = hle_f32(X + 0x7B4u), s->wide_b8 = hle_f32(X + 0x7B8u);
    s->wide = (double)s->wide_w > (double)s->wide_k;
    s->len2_max = hle_f32(0x49B6BCu), s->z_min = hle_f32(0x4953B0u), s->near_len = hle_f32(0x49D2B8u);
    s->table_len = hle_f32(0x495368u), s->z_bias = hle_f32(0x495314u), s->z_low = hle_f32(0x49533Cu);
    memcpy(s->colour, (const void *)ADDR(MEM32(MEM32(obj + 0x1Cu))), 64);
    s->planes = planes != 0;
    s->round_mode = (int)((g_mxcsr >> 13) & 3);
    s->place = 0;
    return 1;
}

/* the items culled: spn.n drawn, spn.it their points; 0 declined (nothing changed) */
static int sp_cull_all(uint32_t obj, uint32_t index, uint32_t planes, uint32_t item, uint32_t count, uint32_t buf)
{
    if (!count || count > SP_MAX || !(spn.glb = sp_gl_base()) || !sp_fill(&spn.s, spn.glb, obj, index, planes))
        return 0;
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; i++, item += 0x60) {
        float a[3], b[3], va[4];
        for (int k = 0; k < 3; k++)
            a[k] = hle_f32(item - 0x20 + 4u * (uint32_t)k), b[k] = hle_f32(item + 4u * (uint32_t)k);
        if (!sprite_cull(&spn.s, a, b, va))
            continue;
        spn.it[n][0] = va[0], spn.it[n][1] = va[1], spn.it[n][2] = va[2];
        spn.it[n][3] = b[0], spn.it[n][4] = b[1], spn.it[n][5] = b[2];
        n++;
    }
    spn.n = n, spn.buf = buf, spn.pending = n != 0;
    static int said;
    if (!said++)
        fprintf(stderr, "[hle] exe 0x454cf0: the sprites culled natively, their vertices made where the draw runs\n");
    return 1;
}

static void sp_gen(const void *payload, uint8_t *out, uint32_t nv)   /* on the render thread */
{
    const sp_head *h = payload;
    const float *it = (const float *)(const void *)(h + 1);
    const uint8_t *rest = (const uint8_t *)(it + 6 * h->items);
    for (uint32_t v = 0; v < nv; v++)
        memcpy(out + 32 * v + 0x14, rest + 12 * v, 12);
    for (uint32_t k = 0; k < h->items && 3 * k + 3 <= nv; k++)
        sprite_vertices(&h->s, it + 6 * k, it + 6 * k + 3, out + 96 * k, sp_rcp);
    sprite_place(&h->s, out, nv);
}
D3D_CAP_NAME(sp_gen)                     /* the draw capture: named (src/dx6/d3d/drawcap.c) */

/* the 2D device's draw of the spn.n items (nv vertices): 1 drawn natively (registers as MGameD3D's
 * draw path leaves eax, ecx, edx), 0 the vertices made into the buffer for the lifted draw */
static int sp_draw(uint32_t nv)
{
    const uint32_t vt = MEM32(MEM32(G_MGAMED3D_DEVICE)), d3b = MEM32(vt + 0xB8) - 0x4FE0u, XB = d3b + 0x17040u;
    int native = MEM8(d3b + 0x4FE0u) == 0xE9 && d3b + 0x4FE5u + MEM32(d3b + 0x4FE1u) == d3b + 0x1704Au && nv == 3 * spn.n;
    const uint32_t fvf = MEM32(d3b + 0x1121Cu);
    if (native && ((MEM32(XB + 0x1634u) && MEM32(d3b + 0x12554u)) || fvf != 0x1C4u))
        native = 0;                             /* its one-time work pending, or another vertex format */
    const int skip = native && MEM32(XB + 0x1F9Cu) != 0;
    if (native && !skip && MEM32(XB + 0x142Du) && MEM32(XB + 0x1448u))
        native = 0;                             /* its log */
    const int32_t w = (int32_t)MEM32(d3b + 0x123FCu), h = (int32_t)MEM32(d3b + 0x12400u);
    const int place = native && !skip && nv <= 0x800 && !(w == 640 && h == 480);
    if (place && (nv <= 4 || MEM32(XB + 0x1F38u)))
        native = 0;                             /* its paths for small batches, its edge snapping */
    static unsigned long drawn, made;
    if (!native || !GFX_NATIVE_ON("native_sprites_draw")) {
        if (!(made++ & 1023))
            fprintf(stderr, "[hle] exe 0x454cf0: %lu native draws, %lu made here for the lifted draw\n", drawn, made);
        for (uint32_t k = 0; k < spn.n; k++)
            sprite_vertices(&spn.s, spn.it[k], spn.it[k] + 3, (uint8_t *)ADDR(spn.buf + 96 * k), sp_rcp);
        return 0;
    }
    sp_head *hd = (sp_head *)(void *)sp_payload;
    hd->s = spn.s, hd->items = spn.n;
    hd->s.place = place, hd->s.scr_w = w, hd->s.scr_h = h;
    hd->s.pk08 = hle_f32(XB + 0x1F08u), hd->s.pk0c = hle_f32(XB + 0x1F0Cu), hd->s.pk10 = hle_f32(XB + 0x1F10u), hd->s.pk14 = hle_f32(XB + 0x1F14u);
    if (place) {
        float off, sc;
        sprite_place_kept(&hd->s, &off, &sc);
        hle_put_f32(XB + 0x1F4Cu, off), hle_put_f32(XB + 0x1F50u, sc);
    }
    float *it = (float *)(void *)(hd + 1);
    memcpy(it, spn.it, (size_t)spn.n * 24);
    uint8_t *rest = (uint8_t *)(it + 6 * spn.n);
    for (uint32_t v = 0; v < nv; v++)
        memcpy(rest + 12 * v, (const void *)ADDR(spn.buf + 32 * v + 0x14), 12);
    if (!(drawn++ & 1023))
        fprintf(stderr, "[hle] exe 0x454cf0: %lu native draws (place %d, %dx%d), %lu made here for the lifted draw\n", drawn,
                place, w, h, made);
    MEM32(d3b + 0x12764u) += nv;
    d3d_draw_gen(4, fvf, nv, sp_gen, sp_payload, (uint32_t)(sizeof *hd + (size_t)spn.n * 24 + (size_t)nv * 12));
    MEM32(d3b + 0x11FC4u) = 0;
    MEM32(d3b + 0x12D64u) += 1;
    g_eax = 0, g_ecx = MEM32(d3b + 0x12D64u), g_edx = MEM32(MEM32(d3b + 0x12564u));
    return 1;
}

/* `sprites_verify`: the lifted path's vertices against the kernel's, the pass's items again */
static void sp_verify(uint32_t obj, uint32_t index, uint32_t planes, uint32_t item, uint32_t count, uint32_t buf, uint32_t nv)
{
    static unsigned long calls, items, bad, bad_n;
    if (!sp_cull_all(obj, index, planes, item, count, buf))
        return;
    spn.pending = 0;
    calls++, items += spn.n;
    int diff = 3 * spn.n != nv;
    for (uint32_t k = 0; k < spn.n && !diff; k++) {
        uint8_t v[96];
        memcpy(v, (const void *)ADDR(buf + 96 * k), 96);
        uint8_t o[96];
        memcpy(o, v, 96);
        sprite_vertices(&spn.s, spn.it[k], spn.it[k] + 3, o, sp_rcp);
        if (memcmp(o, v, 96)) {
            diff = 1;
            if (bad_n++ < 8) {
                float fo[24], fv[24];
                memcpy(fo, o, 96), memcpy(fv, v, 96);
                fprintf(stderr, "[hle] sprites_verify: item %u of %u differs: kernel %g %g %g %g / lifted %g %g %g %g (v2 %g %g / %g %g)\n",
                        k, spn.n, fo[0], fo[1], fo[2], fo[3], fv[0], fv[1], fv[2], fv[3], fo[16], fo[17], fv[16], fv[17]);
            }
        }
    }
    bad += diff;
    if (!(calls & 1023) || diff)
        if (!(calls & 1023) || bad <= 8)
            fprintf(stderr, "[hle] sprites_verify: %lu calls, %lu items drawn, %lu calls differ\n", calls, items, bad);
}
#endif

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
#define P_PUSH(v) do { const uint32_t _v = (uint32_t)(v); g_esp -= 4; MEM32(g_esp) = _v; } while (0)
#define P_AT(o) (g_esp + (uint32_t)(o))
#define P_FLD(a) fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a))
#define P_FPOP() fp_pop_impl(g_st, &g_fp_top)
#define P_FSTP(a) do { const uint32_t _a = (a); const float _v = (float)P_FPOP(); hle_put_f32(_a, _v); } while (0)
#define P_FSW(c) (g_eax = (g_eax & 0xFFFF0000u) | ((c) == 2 ? 0x4500u : (c) < 0 ? 0x0100u : (c) == 0 ? 0x4000u : 0u))
#define P_ICALL(off, site) call_va(g_esp, MEM32(MEM32(MEM32(G_MGAMEGL_DEVICE)) + (off)), (site))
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
#ifdef SR2_NATIVE_SPRITES
            const uint32_t sp_item0 = g_edi, sp_count = MEM32(P_AT(0x80)), sp_index = MEM32(P_AT(0x84)), sp_buf = g_esi;
            static int sp_verify_on = -1;
            if (sp_verify_on < 0)
                sp_verify_on = hal_option("sprites_verify", 0) != 0;
            const int sp_mode = sp_verify_on ? 2 : GFX_NATIVE_ON("native_sprites") ? 1 : 0;
            if (sp_mode == 1 && sp_cull_all(g_ebp, sp_index, g_ebx, sp_item0, sp_count, sp_buf)) {
                MEM32(P_AT(0x24)) = 3 * spn.n;    /* the vertices' count, the loop's counter at its end */
                MEM32(P_AT(0x80)) = 0;
                g_edi = sp_item0 + 0x60 * sp_count, g_esi = sp_buf + 0x60 * spn.n, g_eax = 0;
                goto sp_done;
            }
#endif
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
#ifdef SR2_NATIVE_SPRITES
            if (sp_mode == 2)
                sp_verify(g_ebp, sp_index, g_ebx, sp_item0, sp_count, sp_buf, MEM32(P_AT(0x24)));
sp_done:
#endif
            g_esi = MEM32(P_AT(0x24));           /* the vertices' count */
            g_ebx = MEM32(g_esp);                /* pop ebx */
            g_esp += 4;
            if (g_esi) {
                g_ecx = MEM32(0x50B110u);
                P_PUSH(0xFFFFFFFFu);
                RECOMP_CALL_SITE(0x004550AAu);
                call_atn(g_esp, 0x0046BD40u, sub_0046BD40);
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
                    call_va(g_esp, MEM32(vt + D2[k].off), D2[k].site);
                }
                g_eax = MEM32(G_MGAMED3D_DEVICE);
                g_ecx = MEM32(g_eax);
                P_PUSH(8);
                P_PUSH(0x1C4u);
                P_PUSH(g_eax);
                call_va(g_esp, MEM32(g_ecx + 0x94), 0x004550F9u);
#ifdef SR2_NATIVE_SPRITES
                if (spn.pending) {
                    spn.pending = 0;
                    if (sp_draw(g_esi))
                        goto sp_drawn;
                }
#endif
                g_ecx = MEM32(MEM32(g_ebp + 0x1C) + 8);
                g_eax = MEM32(G_MGAMED3D_DEVICE);
                g_edx = MEM32(g_eax);
                P_PUSH(g_esi);
                P_PUSH(g_ecx);
                P_PUSH(g_eax);
                call_va(g_esp, MEM32(g_edx + 0xB8), 0x0045510Fu);
#ifdef SR2_NATIVE_SPRITES
sp_drawn:;
#endif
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
