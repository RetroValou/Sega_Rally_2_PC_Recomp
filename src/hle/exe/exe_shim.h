/* exe/exe_shim.h — the helpers the exe's shims share: guest calls (direct,
 * through a kept indirect-call target, a COM method), flags, the vector and
 * length helpers inlined as their lifted code leaves the machine.
 * Included once, by exe_hle.c, after hle_common.h (static functions). */
#ifndef SR2_EXE_SHIM_H
#define SR2_EXE_SHIM_H

extern uint32_t sr2_modules_gen;               /* platform/common/modules.c */
#ifdef SR2_HLE_DIRECT
void (*sr2_hle_e30_lifted)(void);              /* MGameGL's sphere test, published (gfx_native.h) */
int (*sr2_hle_e30_native)(void);
int (*sr2_hle_e30_verdict)(uint32_t p, float far, int *reached);
int (*sr2_hle_e30_batch)(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count);
int (*sr2_hle_e30_defer)(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count, sr2_vis_marks *marks);
int (*sr2_hle_gl_method_at)(uint32_t va, uint32_t sp);
int (*sr2_hle_d3d_method_at)(uint32_t va, uint32_t sp);
int (*sr2_hle_lit_prep)(uint32_t mesh, uint32_t s);
#endif

static recomp_func_t icall_fn(uint32_t va)     /* RECOMP_ICALL's lookup, kept */
{
#ifdef RECOMP_LOOKUP_INLINE
    /* the lift's own inline cache (4 096 slots, PCR-38): one kept target missed on every call
     * of a routine that alternates methods (wheelfx, cardraw; performance-facts.md §4h) */
    recomp_func_t r_;
    RECOMP_RESOLVE(va, r_);
    return r_;
#endif
    static uint32_t c_va, c_gen;
    static recomp_func_t c_fn;
    if (c_fn && c_va == va && c_gen == sr2_modules_gen)
        return c_fn;
    recomp_func_t f = recomp_lookup_manual(va);
    if (!f)
        f = recomp_lookup(va);
    if (!f)
        return recomp_lookup_import(va);        /* a host function: never kept (win32hle's shim_entry
                                                   is told which by the lookup itself) */
    c_va = va, c_gen = sr2_modules_gen, c_fn = f;
    return f;
}

/* a call from a routine to a guest function (lifted or through the module
 * table), its arguments already on the stack below sp, as RECOMP_CALL makes it */
static void call_at(uint32_t sp, recomp_func_t fn)
{
    MEM32(sp - 4) = RECOMP_RETADDR;
    g_esp = sp - 4;
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
}

/* A guest call to the address va from native code, its return slot R written: the routine run
 * natively straight away when va is one (the exe's own, through its dispatcher; MGameGL's and
 * MGameD3D's methods, through what their modules publish), as the lifted entry would run it,
 * without that entry (its frame of nine registers) and the lookup (2026-11-18,
 * performance-facts.md §4h). 1 done; 0 not run, nothing changed. */
#ifdef SR2_HLE_STAT
int sr2_hle_from_native;
static struct { uint64_t mod; uint32_t va; unsigned long total, native; } hle_st_[1024];
static unsigned long hle_st_n_;
#ifdef RECOMP_TRACK_CALL_SITES
#ifndef SR2_HOTPROBE
uint32_t g_call_site, g_jump_slot;                     /* written by the lift before each call (hotprobe.c's otherwise) */
#endif
static struct { uint64_t mod; uint32_t va, site; unsigned long n; } hle_ss_[16384];
#endif
void sr2_hle_stat(const char *module, uint32_t va)
{
    uint64_t m = 0;
    for (int i = 0; i < 8 && module[i]; i++)
        m |= (uint64_t)(uint8_t)module[i] << (8 * i);
    unsigned k = ((va * 2654435761u) ^ (uint32_t)m) & 1023u;
    while (hle_st_[k].total && (hle_st_[k].va != va || hle_st_[k].mod != m))
        k = (k + 1) & 1023u;
    hle_st_[k].mod = m, hle_st_[k].va = va, hle_st_[k].total++;
    hle_st_[k].native += sr2_hle_from_native != 0;
#ifdef RECOMP_TRACK_CALL_SITES
    {   /* from lifted code: the call's site; from native code: the outer routine (g_cur_func, set
         * by its lifted entry), its site with bit 31 set */
        const uint32_t site = sr2_hle_from_native ? (g_cur_func | 0x80000000u) : g_call_site;
        unsigned j = ((va * 2654435761u) ^ (site * 40503u) ^ (uint32_t)m) & 16383u;
        while (hle_ss_[j].n && (hle_ss_[j].va != va || hle_ss_[j].site != site || hle_ss_[j].mod != m))
            j = (j + 1) & 16383u;
        hle_ss_[j].mod = m, hle_ss_[j].va = va, hle_ss_[j].site = site, hle_ss_[j].n++;
    }
#endif
    sr2_hle_from_native = 0;
    if (!(++hle_st_n_ & 0x3FFFFFu)) {                  /* every 4M calls: the table so far */
        fprintf(stderr, "[hlestat] after %lu calls\n", hle_st_n_);
        for (unsigned i = 0; i < 1024; i++)
            if (hle_st_[i].total)
                fprintf(stderr, "[hlestat] %.8s 0x%08x %lu %lu\n", (const char *)&hle_st_[i].mod, hle_st_[i].va,
                        hle_st_[i].total, hle_st_[i].native);
#ifdef RECOMP_TRACK_CALL_SITES
        for (unsigned i = 0; i < 16384; i++)
            if (hle_ss_[i].n)
                fprintf(stderr, "[hlesite] %.8s 0x%08x 0x%08x %lu\n", (const char *)&hle_ss_[i].mod, hle_ss_[i].va,
                        hle_ss_[i].site, hle_ss_[i].n);
#endif
    }
}
#endif

static inline void flags_cmp(uint32_t a, uint32_t b);
static void ftol_at(uint32_t sp);              /* crt.c: the library's __ftol */

/* The exe's trivial functions, folded into every native caller (2026-12-04, performance-facts
 * §4z21; docs/game/hle/exe/trivial.md): a few instructions each, no call, reached ~150 times a
 * frame from Game HLE routines (traces/ed2_champ10_1). Each written as its lifted code leaves the
 * machine: eax (ecx, edx where they change), the flags, the memory it writes, esp after its ret.
 * Only for native callers (nat_at, call_atn): the lifted code still calls the lifted functions
 * (a dispatch at their lifted entry would cost the lifted callers more than the body, §4h).
 * R: esp at the call (the return slot); returns 1 with g_esp after the ret. */
#define TRIV_EXE(va)                                                                                   \
    ((va) == 0x456E10u || (va) == 0x455840u || (va) == 0x401380u || (va) == 0x43F990u ||               \
     (va) == 0x47ED20u || (va) == 0x459FE0u || (va) == 0x459F00u || (va) == 0x483970u ||               \
     (va) == 0x47D810u || (va) == 0x455850u || (va) == 0x41F050u || (va) == 0x455830u ||               \
     (va) == 0x410DB0u || (va) == 0x410DA0u || (va) == 0x413970u || (va) == 0x413990u ||               \
     (va) == 0x441FE0u || (va) == 0x485360u || (va) == 0x4139A0u || (va) == 0x41F060u ||               \
     (va) == 0x486160u || (va) == 0x488630u)
static inline int triv_exe(uint32_t R, uint32_t va)
{
    uint32_t pop = 0;
    switch (va) {
    case 0x455840u:                             /* [ecx+0x2c] & [0x4a1728] != 0 (neg; sbb; neg) */
    case 0x456E10u: {                           /* its twin on [ecx+0x28] & [0x49d440] */
        const uint32_t v = va == 0x455840u ? MEM32(g_ecx + 0x2c) & MEM32(0x4A1728u) : MEM32(g_ecx + 0x28) & MEM32(0x49D440u);
        g_eax = v != 0;
        flags_cmp(0, (uint32_t)-(int32_t)g_eax);   /* the last neg: 0 - (sbb's 0 or -1) */
        break;
    }
    case 0x401380u:                             /* ret */
    case 0x43F990u:
        break;
    case 0x47D810u:                             /* ret 4 */
        pop = 4;
        break;
    case 0x47ED20u:                             /* xor eax, eax; ret */
    case 0x459FE0u:
        g_eax = 0;
        hle_flags_test(0);
        break;
    case 0x459F00u:                             /* xor eax, eax; ret 0xc */
    case 0x483970u:
        g_eax = 0;
        hle_flags_test(0);
        pop = 0xc;
        break;
    case 0x455850u: {                           /* and [ecx+0x2c], 0xffff0000; ret */
        const uint32_t v = MEM32(g_ecx + 0x2c) & 0xFFFF0000u;
        hle_touch(g_ecx + 0x2c, 4);
        MEM32(g_ecx + 0x2c) = v;
        hle_flags_test(v);
        break;
    }
    case 0x41F050u:                             /* eax = [ecx + 4 i + 0x280]; ret 4 */
        g_eax = MEM32(g_ecx + MEM32(R + 4) * 4u + 0x280u);
        pop = 4;
        break;
    case 0x455830u:                             /* eax = [[[0x4d64b8] + 0x10]], ecx = [[0x4d64b8] + 0x10] */
        g_ecx = MEM32(MEM32(0x4D64B8u) + 0x10);
        g_eax = MEM32(g_ecx);
        break;
    case 0x410DB0u:                             /* lea eax, [ecx + 0x10] */
        g_eax = g_ecx + 0x10;
        break;
    case 0x410DA0u:                             /* lea eax, [ecx + 4] */
        g_eax = g_ecx + 4;
        break;
    case 0x413970u:                             /* mov eax, [ecx + 0x270] */
        g_eax = MEM32(g_ecx + 0x270);
        break;
    case 0x413990u:                             /* mov eax, [ecx + 0x278] */
        g_eax = MEM32(g_ecx + 0x278);
        break;
    case 0x441FE0u:                             /* mov eax, 1 */
        g_eax = 1;
        break;
    case 0x485360u:                             /* mov eax, [ecx + 0x64] */
        g_eax = MEM32(g_ecx + 0x64);
        break;
    case 0x4139A0u:                             /* eax = [ecx + 52 i + 0x304], edx = 3 i; ret 4 */
    case 0x41F060u: {                           /* the same at + 0x6e0 */
        const uint32_t i = MEM32(R + 4);
        g_edx = i * 3u;
        g_eax = MEM32(g_ecx + (i + g_edx * 4u) * 4u + (va == 0x4139A0u ? 0x304u : 0x6E0u));
        pop = 4;
        break;
    }
    case 0x486160u: {                           /* the slot i (3 when i >= 3 or i < 0); a null slot: [ecx+0x14]; ret 4 */
        int32_t i = (int32_t)MEM32(R + 4);
        if (i >= 3 || i < 0)
            i = 3;
        g_eax = MEM32(g_ecx + (uint32_t)i * 4u + 0xc);
        hle_flags_test(g_eax);
        if (!g_eax)
            g_eax = MEM32(g_ecx + 0x14);
        pop = 4;
        break;
    }
    case 0x488630u:                             /* __ftol (crt.c ftol_at: its frame below R, st0 popped) */
        ftol_at(R);
        break;
    default:
        return 0;
    }
    g_esp = R + 4 + pop;
    return 1;
}

static inline int nat_at(uint32_t R, uint32_t va)
{
    const uint32_t caller = g_cur_func;
    if (va - 0x400000u < 0x240000u) {             /* the exe's image */
        if (triv_exe(R, va))
            return 1;
        const uint32_t e = g_esp;
        g_esp = R;
        HLE_FROM_NATIVE(1);
        const int done = sr2_hle_exe(va);
        HLE_FROM_NATIVE(0);
        if (done) {
            g_cur_func = caller;
            return 1;
        }
        g_esp = e;
        return 0;
    }
#ifdef SR2_HLE_DIRECT
    if ((sr2_hle_gl_method_at && sr2_hle_gl_method_at(va, R)) ||
        (sr2_hle_d3d_method_at && sr2_hle_d3d_method_at(va, R))) {
        g_cur_func = caller;
        return 1;
    }
#endif
    return 0;
}

static recomp_func_t icall_must(uint32_t va, uint32_t site);

/* call rel32 from sp to va: an exe routine run natively (game_hle.h's list, folded away when va
 * is a constant and not one) goes to its native code without the lifted entry; else, or when it
 * declines or is left out (SR2_HLE_SKIP), the lifted function */
static inline __attribute__((always_inline)) void call_atn(uint32_t sp, uint32_t va, recomp_func_t fn)
{
    if (SR2_HLE_LIST(va) || TRIV_EXE(va)) {
        MEM32(sp - 4) = RECOMP_RETADDR;
        if (nat_at(sp - 4, va))
            return;
    }
    call_at(sp, fn);
}

/* call [va] from sp (its arguments below sp, the return slot at sp - 4): natively when it can be */
static void call_va(uint32_t sp, uint32_t va, uint32_t site)
{
    MEM32(sp - 4) = RECOMP_RETADDR;
    if (nat_at(sp - 4, va))
        return;
    call_at(sp, icall_must(va, site));
}

/* exe:0x46b6f0 / 0x46b730 (out, a, b): out = a + b / a - b, three floats in
 * SSE (movss, addss/subss), all three computed before any store; xmm0-2 the
 * results (upper lanes zero), eax/ecx/edx the three pointers. `sp` holds the
 * return address. Not routines of their own: called by 0x454360's below. */
static void vec3_at(uint32_t sp, int sub)
{
    const uint32_t o = MEM32(sp + 4), a = MEM32(sp + 8), b = MEM32(sp + 0xc);
    float u[3], v[3], r[3];
    memcpy(u, (const void *)ADDR(a), 12), memcpy(v, (const void *)ADDR(b), 12);
    for (int k = 0; k < 3; k++)                  /* each lane rounded to float, as subss/addss */
        r[k] = sub ? (float)(u[k] - v[k]) : (float)(u[k] + v[k]);
    for (int k = 0; k < 3; k++) {                /* movss: the result in lane 0, the others zero */
        memcpy(&g_xmm[k].u32[0], &r[k], 4);
        g_xmm[k].u32[1] = g_xmm[k].u32[2] = g_xmm[k].u32[3] = 0;
    }
    memcpy((void *)ADDR(o), r, 12);              /* the three stores after the three operations */
    g_eax = o, g_ecx = a, g_edx = b;
}

/* a few indirect-call targets kept (RECOMP_ICALL's lookup), while the modules
 * stay as they are (sr2_modules_gen): 0x454500 calls ten methods */
static recomp_func_t icall_fn4(uint32_t va)
{
#ifdef RECOMP_LOOKUP_INLINE
    return icall_fn(va);
#endif
    static uint32_t c_va[16], c_gen[16];
    static recomp_func_t c_fn[16];
    const unsigned k = (va >> 2) & 15;
    if (c_fn[k] && c_va[k] == va && c_gen[k] == sr2_modules_gen)
        return c_fn[k];
    recomp_func_t f = recomp_lookup_manual(va);
    if (!f)
        f = recomp_lookup(va);
    if (!f)
        return recomp_lookup_import(va);        /* a host function: never kept (as icall_fn) */
    c_va[k] = va, c_gen[k] = sr2_modules_gen, c_fn[k] = f;
    return f;
}

/* fnstsw ax after an x87 compare of st0 = a with b, as the lift writes it: ax's C0/C2/C3
 * bits (less 0x0100, equal 0x4000, unordered 0x4500), the TOP field left zero */
static inline uint32_t fnstsw_ax(uint32_t eax, double a, double b)
{
    const int c = FPU_CMP(a, b);
    return (eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
}

static inline void flags_add(uint32_t a, uint32_t b)
{
    g_flag_k = FK_ADD, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a + b < a);
}

static inline void flags_cmp(uint32_t a, uint32_t b)
{
    g_flag_k = FK_CMP, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a < b);
}

/* a guest call through a method's address whose arguments are on the stack
 * down to sp (its return slot at sp - 4), looked up right before it (a host
 * function is named to win32hle's shim_entry by its lookup); the registers set
 * by the caller */
static inline void gcall(uint32_t sp, uint32_t va)
{
    MEM32(sp - 4) = RECOMP_RETADDR;
    if (nat_at(sp - 4, va))
        return;
    call_at(sp, icall_fn4(va));
}

/* the vector helpers 0x454cf0 and 0x45d4a0 call, inline: each as its lifted
 * code leaves the machine (the return slot below esp, eax, the xmm lanes,
 * the x87 pushes and pops with the popped slots' contents, the globals the
 * square root and the reciprocal go through); esp is the caller's at the call */
static inline void inl_46b730(void)              /* out = a - b (SSE) */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    vec3_at(g_esp - 4, 1);
}
static inline void inl_len2(int root)            /* 0x46b7c0 (x² + y² + z², x87), 0x46b7a0 its square root */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    const uint32_t a = MEM32(g_esp);
    g_eax = a;
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a));
    g_st[0] *= g_st[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a + 4));
    g_st[0] *= g_st[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(a + 8));
    g_st[0] *= g_st[0];
    {
        const double t = g_st[0];
        g_st[0] = g_st[2], g_st[2] = t;
        const int64_t ti = g_st_i64[0];
        g_st_i64[0] = g_st_i64[2], g_st_i64[2] = ti;
    }
    double v = fp_pop_impl(g_st, &g_fp_top);
    g_st[0] += v;
    v = fp_pop_impl(g_st, &g_fp_top);
    g_st[0] += v;
    if (root)
        g_st[0] = sqrt(g_st[0]);
}
static inline void inl_46b660(void)              /* cvtss2si */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    g_eax = (uint32_t)hle_cvt_i32((double)hle_f32(g_esp));
}
static inline void inl_46b580(void)              /* sqrtss through [0x5085c4], then fld */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    g_xmm[0].f32[0] = (float)sqrtf(hle_f32(g_esp));
    hle_touch(0x5085C4u, 4);
    MEM32(0x5085C4u) = g_xmm[0].u32[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5085C4u));
}
static inline void inl_46b5a0(void)              /* rcpss through [0x5085cc], then fld */
{
    MEM32(g_esp - 4) = RECOMP_RETADDR;
    g_xmm[0].f32[0] = (float)sse_rcpf(hle_f32(g_esp));
    hle_touch(0x5085CCu, 4);
    MEM32(0x5085CCu) = g_xmm[0].u32[0];
    fp_push_impl(g_st, &g_fp_top, (double)hle_f32(0x5085CCu));
}

/* A method of a COM object, through icall_fn: the lifted code's RECOMP_ICALL
 * on an unknown target would fail the same way. */
static recomp_func_t icall_must(uint32_t va, uint32_t site)
{
    recomp_func_t f = icall_fn(va);
    if (!f) {
        fprintf(stderr, "[hle] exe: the indirect call at 0x%08x to 0x%08x has no target\n", site, va);
        abort();
    }
    return f;
}

/* a method of the 3D device: MGameGL's own routine when it is one of the small methods
 * device.c runs natively (the same machine after it), else the lifted function */
static void dev_call(uint32_t va, uint32_t site)
{
    call_va(g_esp, va, site);
}
/* draw_far's factor for the native draw paths' own far limits (owner, 2026-11-23: 400 % looked like
 * 100 %, later cuts at the game's distance; picture only): 1 when draw_far is 100 % and in check
 * builds */
static inline float draw_far_k(void)
{
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    return d3d_far_on() ? d3d_far_factor() : 1.0f;
#else
    return 1.0f;
#endif
}
#endif
