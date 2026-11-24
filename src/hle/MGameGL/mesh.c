#include <time.h>
/* MGameGL/mesh.c — meshes: the vertex loops (0x1000cce0, 0x1000cd30), a type-0xa mesh's
 * draw (0x1000d440), the draw by mesh type (0x1000db40).
 * Part of MGameGL_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* MGameGL:0x1000cce0 (list): for each of the list's vertices (+0xc of them,
 * 32 bytes each from [list]) its first 16 bytes and +0x18..+0x1f copied to
 * the output array at [BASE + 0x12920], then the lighting routine at
 * [BASE + 0x129e8] called on the pair (esi source, edi copy). Run here when
 * that routine is 0x1000c850, 0x1000c870, 0x1000c810, 0x1000c830 or 0x1000c840 (called natively:
 * the indirect call's dispatch was most of the loop's cost); any other, an
 * empty list, or lights the lifted code alone handles, declined. */
#ifdef SR2_DEFER_LIGHT
static int lit_direct(void)                     /* hal_option `lit_direct`: 0, 1 (default), 2 (the output array filled with 0xff) */
{
    static int v = -1;
    if (v < 0) {
        v = hal_option("lit_direct", 1);
        if (v < 0 || v > 2)
            v = 1;
    }
    return v;
}
#endif

static int hle_c180(void);                     /* device.c: a material's colours made ready for the lighting */
static int hle_cbe0(void);                      /* device.c: a vertex's texture coordinates (an environment map) */

#ifdef SR2_DEFER_LIGHT
/* 0x1000cce0's lighting handed to src/dx6 (d3d_defer_light) for the n vertices of list's array, of
 * kind `kind`: the output array left unwritten (`lit_direct` 1), copied (0) or filled with 0xff (2),
 * the snapshot of the lights written in the command list. 1 handed over; 0 not (`defer_light` off,
 * too many lights or vertices: nothing written; or src/dx6 refused: the output array then holds the
 * source, to be lit as before) */
static int cce0_defer(uint32_t list, int kind, uint32_t n)
{
    if (!GFX_NATIVE_ON("defer_light"))
        return 0;
    const uint32_t B = BASE_MGameGL;
    const uint32_t sz = light_snapshot_size(kind);
    const uint32_t src = MEM32(list), out = MEM32(B + 0x12920u);
    if (!sz || n > 0x10000u)
        return 0;
    /* `lit_direct` (hal_option, 1 by default): the output array not
     * written; the draw takes the vertices from their source (src/dx6
     * d3d_defer_light, dl.direct). Only the draw reads that array
     * between here and the next such loop (2 fills it with 0xff
     * instead, to show any other reader: traces and shots) */
    const int direct = lit_direct();
    if (direct == 2)
        memset((void *)ADDR(out), 0xFF, (size_t)n * 32);
    else if (!direct)
        memmove((void *)ADDR(out), (const void *)ADDR(src), (size_t)n * 32);
    int dl_ok;
    if (sr2_lit_study) {                        /* the study's part (scene_lit_stat; d3d_study_add counts only under a capture) */
        struct timespec ta, tb;
        clock_gettime(CLOCK_MONOTONIC, &ta);
        dl_ok = d3d_defer_light(out, out + n * 32, src, light_vertex, light_to_gpu, light_snapshot_into, kind, sz, direct != 0);
        clock_gettime(CLOCK_MONOTONIC, &tb);
        d3d_study_add(1, (uint64_t)((tb.tv_sec - ta.tv_sec) * 1000000000ll + (tb.tv_nsec - ta.tv_nsec)));
    } else
        dl_ok = d3d_defer_light(out, out + n * 32, src, light_vertex, light_to_gpu, light_snapshot_into, kind, sz, direct != 0);
    if (!dl_ok)
        memmove((void *)ADDR(out), (const void *)ADDR(src), (size_t)n * 32);   /* lit below, as before */
    return dl_ok;
}
#endif

static int hle_cce0(void)
{
    LP_READ(3);
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t list = MEM32(sp + 4), fn = MEM32(B + 0x129E8u);
    const int kind = fn == B + 0xC850u ? 1 : fn == B + 0xC870u ? 2 : fn == B + 0xC810u ? 3 : fn == B + 0xC830u ? 4 :
                     fn == B + 0xC840u ? 5 : 0;
    uint32_t n = MEM32(list + 0xc);
    WORK_ADD(WK_LIT_VERTS, n);
    if (!kind || !n || (kind_lights(kind) && !c2d0_ok())) {
#ifdef SR2_FREEZE_SCENERY
        d3d_fade_flush_why(MEM32(list), MEM32(list) + 32u * n, 3);   /* the lifted loop reads the colours */
#endif
        return 0;
    }
    const uint32_t ebp0 = g_ebp, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
#ifdef SR2_DEFER_LIGHT
    if (cce0_defer(list, kind, n)) {            /* the vertices whole and unlit; lit where the draw runs */
        MEM32(sp - 4) = ebp0;                   /* the frame's pushes, as the routine leaves them */
        MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
        g_esp = sp + 4;
        return 1;
    }
#endif
#ifdef SR2_FREEZE_SCENERY
    /* lit here: a handed-over fade of the source (exe 0x4810b0) made first (the lighting reads
     * +0x10/+0x14); deferred above, it is made where the draw runs (src/dx6 d3d_draw) */
    d3d_fade_flush_why(MEM32(list), MEM32(list) + 32u * n, 3);
#endif
    MEM32(sp - 4) = ebp0;                       /* push ebp; mov ebp, esp; sub esp, 0xc */
    MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
    const uint32_t call_sp = sp - 0x14;
    uint32_t esi = MEM32(list), edi = MEM32(B + 0x12920u);
    for (;;) {
        memcpy(&g_xmm[0], (const void *)ADDR(esi), 16);
        memcpy(&g_xmm[1], (const void *)ADDR(esi + 0x18), 8);
        hle_touch(edi, 32);
        memcpy((void *)ADDR(edi), &g_xmm[0], 16);
        memcpy((void *)ADDR(edi + 0x18), &g_xmm[1], 8);
        g_esi = esi, g_edi = edi, g_ebx = n, g_ebp = sp - 4;
        MEM32(call_sp) = RECOMP_RETADDR;
        if (kind == 1) {                        /* 0x1000c850 */
            MEM32(call_sp - 4) = esi, MEM32(call_sp - 8) = RECOMP_RETADDR;
            c5f0_at(call_sp - 8);
            MEM32(edi + 0x10) = g_eax, MEM32(edi + 0x14) = 0;
            g_ecx = 0;
            hle_flags_test(0);
        } else if (kind == 2)
            c870_at(call_sp);
        else if (kind == 3)
            c810_at(call_sp);
        else if (kind == 4)
            c830_at(call_sp);
        else
            c840_at(call_sp);
        const uint32_t cf = (uint32_t)(esi + 0x20 < esi);
        edi += 0x20, esi += 0x20;
        if (!--n) {
            g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
            break;
        }
    }
    g_ebx = ebx0, g_esi = esi0, g_edi = edi0, g_ebp = ebp0;
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000cd30 (list), cdecl: the vertex loop of the materials with a texture-coordinate
 * kind (MGameGL/methods.md « +0x54 »: flag bits 2-5; the cars' bodies): for each of the list's
 * vertices (+0xc of them, 32 bytes each from [list]) its first 16 bytes copied to the output array
 * at [BASE + 0x12920], then the lighting routine at [BASE + 0x129e8] and the texture-coordinate
 * routine at [BASE + 0x129ec] called on the pair (esi source, edi copy); after each vertex edx =
 * the output's next word. Run here, the two routines called natively without their lifted entries
 * (2026-11-19: the loop and its ~2 calls a vertex in one native block, performance-facts.md §4k),
 * when the lighting is one of 0x1000cce0's kinds and the coordinates 0x1000cbe0's; else declined.
 * Frame and registers as the lifted loop leaves them: ebx, esi, edi, ebp restored, edx the last
 * word read, ecx and the xmm registers as the last vertex's routines leave them, the flags of the
 * last `dec ebx` (CF from `add esi`). */
static int hle_cd30(void)
{
    LP_READ(3);
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t list = MEM32(sp + 4), fn = MEM32(B + 0x129E8u), tc = MEM32(B + 0x129ECu);
    const int kind = fn == B + 0xC850u ? 1 : fn == B + 0xC870u ? 2 : fn == B + 0xC810u ? 3 : fn == B + 0xC830u ? 4 :
                     fn == B + 0xC840u ? 5 : 0;
    uint32_t n = MEM32(list + 0xc);
#ifdef SR2_FREEZE_SCENERY
    if (n)
        d3d_fade_flush_why(MEM32(list), MEM32(list) + 32u * n, 3);   /* the lighting reads the colours */
#endif
    if (!kind || tc != B + 0xCBE0u || !n || (kind_lights(kind) && !c2d0_ok()))
        return 0;
    WORK_ADD(WK_LIT_VERTS, n);
    const uint32_t ebp0 = g_ebp, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi;
    MEM32(sp - 4) = ebp0;                       /* push ebp; mov ebp, esp; sub esp, 0xc; the saves */
    MEM32(sp - 8) = edi0, MEM32(sp - 0xc) = esi0, MEM32(sp - 0x10) = ebx0;
    const uint32_t call_sp = sp - 0x14;
    uint32_t esi = MEM32(list), edi = MEM32(B + 0x12920u), edx = 0;
    for (;;) {
        memcpy(&g_xmm[0], (const void *)ADDR(esi), 16);   /* movaps: the 16 bytes */
        hle_touch(edi, 16);
        memcpy((void *)ADDR(edi), &g_xmm[0], 16);
        g_esi = esi, g_edi = edi, g_ebx = n, g_ebp = sp - 4, g_edx = edx;
        MEM32(call_sp) = RECOMP_RETADDR;
        if (kind == 1) {                        /* 0x1000c850 */
            MEM32(call_sp - 4) = esi, MEM32(call_sp - 8) = RECOMP_RETADDR;
            c5f0_at(call_sp - 8);
            hle_touch(edi + 0x10, 8);
            MEM32(edi + 0x10) = g_eax, MEM32(edi + 0x14) = 0;
            g_ecx = 0;
            hle_flags_test(0);
        } else if (kind == 2)
            c870_at(call_sp);
        else if (kind == 3)
            c810_at(call_sp);
        else if (kind == 4)
            c830_at(call_sp);
        else
            c840_at(call_sp);
        g_esi = esi, g_edi = edi;               /* (the lighting routines leave them so) */
        MEM32(call_sp) = RECOMP_RETADDR;
        g_esp = call_sp;
        if (!hle_cbe0())                        /* never declines with its return slot set */
            abort();
        const uint32_t cf = (uint32_t)(esi + 0x20 < esi);
        edi += 0x20, esi += 0x20;
        edx = MEM32(edi);                       /* mov edx, [edi] */
        if (!--n) {
            g_flag_k = FK_DEC, g_flag_a = 1, g_flag_b = 1, g_flag_cf = cf;
            break;
        }
    }
    g_edx = edx;
    g_ebx = ebx0, g_esi = esi0, g_edi = edi0, g_ebp = ebp0;
    g_esp = sp + 4;
    return 1;
}

/* MGameGL:0x1000d440 (mesh), cdecl: draws a mesh of type 0xa (from
 * 0x1000db40): [0x10012c14] = mesh; by the render flags [0x10012910]:
 *  - bit 0x2000, or neither bit 1 nor 0x80 with the lighting off
 *    ([0x10012958] zero, then [0x100129ac] = [0x100128f0]): the mesh's own
 *    vertices ([mesh]), the pre-lit branch;
 *  - the lit branches, the vertices lit into [0x10012920] by the routine at
 *    [0x10012a04] (0x1000cce0 or 0x1000cd30; cdecl, the mesh), called after
 *    `add esp, -8; mov [esp], mesh`, then `add esp, 8`:
 *    L1 neither bit 1 nor 0x80, the lighting on: [0x100129ac] = [0x100128f0],
 *       eax that value, edx [0x10012958];
 *    L2 bit 0x80 (not 1): [0x100129e0] = eax = [mesh + 8];
 *    L3 bit 1: 0x1000c180 (cdecl, the mesh: the light block at [0x100128f0])
 *       first, then [0x100129ac] = eax = [0x100128f0].
 * Then [0x10012918] = the vertex count (+0xc), [0x10012914] = the index count
 * (+0x10), and when the count is not zero the device [0x1001274c]'s +0xc4
 * (stdcall: device, vertices, count, indices (+4), index count). Its frame:
 * ebp at sp-4, ebx at sp-0x24, the calls' arguments below. Registers and
 * flags after a call as the callee leaves them, ebx from its slot, ebp
 * popped. The pre-lit branch names the draw's data to src/dx6
 * (d3d_static_hint), for the scenery's freezing; a lit draw's source is
 * named by defer_light. 0x1000cce0 is called through its routine (hle_cce0,
 * the lifted function when it declines), the others through their lifted
 * entries. */
static void db40_call(uint32_t s, recomp_func_t fn, int (*native)(void), uint32_t va);
static int hle_d440(void)
{
    LP_READ(2);
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t fl = MEM32(B + 0x12910u), mesh = MEM32(sp + 4);
    const int direct = (fl & 0x2000u) || (!(fl & 1u) && !(fl & 0x80u) && !MEM32(B + 0x12958u));
    const int br = direct ? 0 : (fl & 1u) ? 3 : (fl & 0x80u) ? 2 : 1;
    recomp_func_t lf = 0;
    int (*lnat)(void) = 0;
    uint32_t lva = 0;                           /* lnat's address, for the probe */
    if (br) {
        const uint32_t t = MEM32(B + 0x12A04u);
        if (br == 3) {                          /* 0x1000c180 writes [0x100128f0]'s block: not over the pointer */
            const uint32_t blk = MEM32(B + 0x128F0u);
            if (blk + 0x38u > B + 0x12A04u && blk < B + 0x12A08u)
                return 0;
        }
        if (t == B + 0xCCE0u)
            lf = sub_1000CCE0, lnat = hle_cce0, lva = 0x1000CCE0u;
        else if (t == B + 0xCD30u)
            lf = sub_1000CD30, lnat = hle_cd30, lva = 0x1000CD30u;
        else
            RECOMP_RESOLVE(t, lf);
        if (!lf)
            return 0;                           /* before anything is written */
        WORK_ADD(WK_MESH_LIT, 1);
    } else
        WORK_ADD(WK_MESH_PRELIT, 1);
    const uint32_t n = MEM32(mesh + 0xc);
    recomp_func_t fn = 0;
    const uint32_t dev = MEM32(B + 0x1274Cu);
    if (n) {
        const uint32_t va = MEM32(MEM32(dev) + 0xC4u);
        RECOMP_RESOLVE(va, fn);
        if (!fn)
            return 0;                           /* before anything is written */
    }
    MEM32(sp - 4) = g_ebp;                      /* push ebp; mov ebp, esp; sub esp, 0x20; mov [esp], ebx */
    MEM32(sp - 0x24) = g_ebx;
    hle_touch(B + 0x12C14u, 4);
    MEM32(B + 0x12C14u) = mesh;
    uint32_t verts;
    if (br) {
        const uint32_t e = sp - 0x24, s = e - 8; /* add esp, -8; mov [esp], ebx; call */
        g_ebx = mesh, g_ebp = sp - 4;
        if (br == 1) {
            const uint32_t v = MEM32(B + 0x128F0u);
            g_edx = MEM32(B + 0x12958u);
            hle_touch(B + 0x129ACu, 4);
            MEM32(B + 0x129ACu) = v;
            g_eax = v;
        } else if (br == 2) {
            g_eax = MEM32(mesh + 8);
            hle_touch(B + 0x129E0u, 4);
            MEM32(B + 0x129E0u) = g_eax;
        } else
            g_eax = fl;
        MEM32(s) = mesh;
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(e + 0xFFFFFFF8u < e);
        if (br == 3) {
            db40_call(s, sub_1000C180, hle_c180, 0x1000C180u);   /* esp back at s (cdecl); its routine without the entry */
            const uint32_t v = MEM32(B + 0x128F0u);
            MEM32(s) = mesh;
            hle_touch(B + 0x129ACu, 4);
            MEM32(B + 0x129ACu) = v;
            g_eax = v;
        }
        db40_call(s, lf, lnat, lva);
        {                                       /* add esp, 8 */
            const uint32_t a = g_esp;
            g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 8, g_flag_cf = (uint32_t)(a + 8u < a);
        }
        verts = MEM32(B + 0x12920u);
    } else {
        if (!(fl & 0x2000u)) {
            hle_touch(B + 0x129ACu, 4);
            MEM32(B + 0x129ACu) = MEM32(B + 0x128F0u);
        }
        verts = MEM32(mesh);
    }
    const uint32_t idx = MEM32(mesh + 4), ni = MEM32(mesh + 0x10);
    hle_touch(B + 0x12914u, 8);
    MEM32(B + 0x12918u) = n;
    MEM32(B + 0x12914u) = ni;
    if (!n) {
        g_eax = idx, g_ecx = verts, g_edx = ni, g_ebx = MEM32(sp - 0x24);
        hle_flags_test(0);                      /* test ebx, ebx */
        g_ebp = MEM32(sp - 4);
        g_esp = sp + 4;                         /* mov esp, ebp; pop ebp; ret */
        return 1;
    }
    const uint32_t s = sp - 0x38;               /* the five arguments, then the call */
    MEM32(s) = dev, MEM32(s + 4) = verts, MEM32(s + 8) = n, MEM32(s + 0xc) = idx, MEM32(s + 0x10) = ni;
    MEM32(s - 4) = RECOMP_RETADDR;
    g_eax = ni, g_ecx = n, g_edx = MEM32(dev), g_ebx = n, g_ebp = sp - 4, g_esp = s - 4;
    {                                           /* add esp, -0x14: the flags the method starts from */
        const uint32_t e = sp - 0x24;
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFECu, g_flag_cf = (uint32_t)(e + 0xFFFFFFECu < e);
    }
#ifdef SR2_FREEZE_SCENERY
    if (!br)
        d3d_static_hint(verts, verts + 32u * n, idx, idx + 2u * ni);
#endif
    {
        const uint32_t caller = g_cur_func;
#if defined(SR2_HLE_DIRECT) && !defined(SR2_GAME_HLE_CHECK)
        if (!(sr2_hle_d3d_method_at && sr2_hle_d3d_method_at(MEM32(MEM32(dev) + 0xC4u), s - 4)))
#endif
            fn();
        g_cur_func = caller;
    }
#ifdef SR2_FREEZE_SCENERY
    if (!br)
        d3d_static_hint(0, 0, 0, 0);
#endif
    g_ebx = MEM32(g_esp);                       /* mov ebx, [esp] */
    g_ebp = MEM32(sp - 4);
    g_esp = sp + 4;
    return 1;
}

#if defined(SR2_DEFER_LIGHT) && defined(SR2_HLE_DIRECT)
/* The scenery's skip, a lit item (exe objects.c sk_before; docs/game/hle/exe/scene_skip.md « The
 * lit skip »; gfx_native.h sr2_hle_lit_prep): of mesh_draw for a type-0xa mesh on hle_d440's lit
 * branches with 0x1000cce0 as its vertex loop, everything up to its draw: the words hle_d440 writes
 * (+0x12c14 the mesh; +0x129ac [+0x128f0], or +0x129e0 the mesh's +8, or 0x1000c180's block then
 * +0x129ac; +0x12918 and +0x12914 the counts), then the loop's lighting handed to src/dx6 with the
 * lights of now (cce0_defer). s: a free stack slot for 0x1000c180's call (its frame below it). 1
 * done; 0 not such a mesh (nothing written), or the lighting not handed over (the words written:
 * mesh_draw, run next, writes them again the same) */
static int lit_prep(uint32_t mesh, uint32_t s)
{
    const uint32_t B = BASE_MGameGL;
    if (MEM32(mesh + 0x18) != 0xAu)
        return 0;
    const uint32_t fl = MEM32(B + 0x12910u), n = MEM32(mesh + 0xc);
    const int direct = (fl & 0x2000u) || (!(fl & 1u) && !(fl & 0x80u) && !MEM32(B + 0x12958u));
    const int br = direct ? 0 : (fl & 1u) ? 3 : (fl & 0x80u) ? 2 : 1;
    if (!br || !n || MEM32(B + 0x12A04u) != B + 0xCCE0u)
        return 0;
    if (br == 3) {                              /* as hle_d440: 0x1000c180's block not over the loop's pointer */
        const uint32_t blk = MEM32(B + 0x128F0u);
        if (blk + 0x38u > B + 0x12A04u && blk < B + 0x12A08u)
            return 0;
    }
    MEM32(B + 0x12C14u) = mesh;
    if (br == 1)
        MEM32(B + 0x129ACu) = MEM32(B + 0x128F0u);
    else if (br == 2)
        MEM32(B + 0x129E0u) = MEM32(mesh + 8);
    else {
        const uint32_t esp0 = g_esp;
        MEM32(s) = mesh, MEM32(s - 4) = RECOMP_RETADDR;
        g_esp = s - 4;
        hle_c180();
        g_esp = esp0;
        MEM32(B + 0x129ACu) = MEM32(B + 0x128F0u);
    }
    MEM32(B + 0x12918u) = n;
    MEM32(B + 0x12914u) = MEM32(mesh + 0x10);
    const uint32_t fn = MEM32(B + 0x129E8u);
    const int kind = fn == B + 0xC850u ? 1 : fn == B + 0xC870u ? 2 : fn == B + 0xC810u ? 3 : fn == B + 0xC830u ? 4 :
                     fn == B + 0xC840u ? 5 : 0;
    if (!kind || (kind_lights(kind) && !c2d0_ok()))
        return 0;
    WORK_ADD(WK_MESH_LIT, 1);
    WORK_ADD(WK_LIT_VERTS, n);
    return cce0_defer(mesh, kind, n);
}
#endif

/* MGameGL:0x1000db40 (this, mesh), stdcall 8: the device [0x1001274c]'s
 * method +0x148 (stdcall: device, the matrix [0x10012c68]), then the mesh
 * drawn by its type (+0x18): 0xa 0x1000d440, 0xb 0x1000d320, 1 0x1000d1f0,
 * else 0x1000d290 (cdecl, the mesh). ~135 calls a race frame (~210 in the
 * dense scenery's slow frames). Its frame: ebp at sp-4, the method's two
 * arguments at sp-0x14 (esp at sp-0x14 after sub esp, 8 and add esp, -8),
 * then the mesh 8 bytes below where the method left esp. Registers as the
 * callees leave them, eax the mesh and edx its type when the draw is
 * called, the flags of the last add esp, 8. A 0xa mesh goes straight to
 * 0x1000d440's routine (hle_d440; the lifted function when it declines),
 * without the lifted entry and the module's dispatcher. Writes only the
 * stack. */
static void db40_call(uint32_t s, recomp_func_t fn, int (*native)(void), uint32_t va)
{
    (void)va;
    MEM32(s - 4) = RECOMP_RETADDR;
    g_esp = s - 4;
    const uint32_t caller = g_cur_func;
#ifndef SR2_GAME_HLE_CHECK
    int done = 0;
    if (native) {
        HLE_HP_BEGIN("MGameGL", va);         /* probe builds: its own record (performance-facts §4n) */
        done = native();
        HLE_HP_END();
    }
    if (!done)
#else
    (void)native;                               /* checked builds: through the lifted entry (its own check) */
#endif
        fn();
    g_cur_func = caller;
}

/* a method of MGameD3D's device at va (its return slot at s - 4, the arguments from s up, the
 * registers as the caller set them): MGameD3D's routine without its lifted entry when it is one
 * (sr2_hle_d3d_method_at, 2026-11-19: the +0x148 and the draw's +0xc4 of every mesh, ~100 calls a
 * frame, performance-facts.md §4k), else fn. Checked builds: through the lifted entry, as
 * db40_call. */
static void d3d_call(uint32_t s, uint32_t va, recomp_func_t fn)
{
    MEM32(s - 4) = RECOMP_RETADDR;
    g_esp = s - 4;
    const uint32_t caller = g_cur_func;
#if defined(SR2_HLE_DIRECT) && !defined(SR2_GAME_HLE_CHECK)
    if (sr2_hle_d3d_method_at && sr2_hle_d3d_method_at(va, s - 4)) {
        g_cur_func = caller;
        return;
    }
#else
    (void)va;
#endif
    fn();
    g_cur_func = caller;
}

static int hle_db40(void)
{
    LP_READ(1);
#if defined(SR2_DEFER_LIGHT) && defined(SR2_HLE_DIRECT)
    sr2_hle_lit_prep = lit_prep;                /* for the scenery's skip (exe objects.c) */
#endif
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t dev = MEM32(B + 0x1274Cu), vt = MEM32(dev), mat = MEM32(B + 0x12C68u);
    recomp_func_t m148 = 0;
    RECOMP_RESOLVE(MEM32(vt + 0x148u), m148);
    if (!m148)
        return 0;                               /* before anything is written */
    MEM32(sp - 4) = g_ebp;                      /* push ebp; mov ebp, esp; sub esp, 8; add esp, -8 */
    MEM32(sp - 0x10) = mat, MEM32(sp - 0x14) = dev;
    g_ebp = sp - 4, g_eax = vt, g_edx = dev;
    {
        const uint32_t e = sp - 0xC;
        g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(e + 0xFFFFFFF8u < e);
    }
    d3d_call(sp - 0x14, MEM32(vt + 0x148u), m148);
    const uint32_t mesh = MEM32(sp + 8), type = MEM32(mesh + 0x18);
    recomp_func_t fn = type == 0xA ? sub_1000D440 : type == 0xB ? sub_1000D320 : type == 1 ? sub_1000D1F0 : sub_1000D290;
#ifdef SR2_FREEZE_SCENERY
    if (type != 0xA)
        d3d_fade_flush_why(0, 0xFFFFFFFFu, 4);        /* lifted draw paths read the colours: every handed-over fade made */
#endif
    const uint32_t e = g_esp, s = e - 8;        /* add esp, -8; mov [esp], eax; call */
    MEM32(s) = mesh;
    g_eax = mesh, g_edx = type;
    g_flag_k = FK_ADD, g_flag_a = e, g_flag_b = 0xFFFFFFF8u, g_flag_cf = (uint32_t)(e + 0xFFFFFFF8u < e);
    db40_call(s, fn, type == 0xA ? hle_d440 : 0, 0x1000D440u);
    {                                           /* add esp, 8; mov esp, ebp; pop ebp; ret 8 */
        const uint32_t a = g_esp;
        g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = 8, g_flag_cf = (uint32_t)(a + 8u < a);
    }
    g_ebp = MEM32(sp - 4);
    g_esp = sp + 0xC;
    return 1;
}
