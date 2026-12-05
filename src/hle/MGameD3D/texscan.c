/* MGameD3D/texscan.c — sr2-patcher's texture scan in MGameD3D's .sr2 section (origin « patcher »,
 * rules.md « Game HLE »: its code counts as the game's). Spec: docs/game/hle/MGameD3D/texscan.md.
 * Part of MGameD3D_hle.c, included there: one translation unit per module, never compiled alone. */

/* 0x10018f27's widening of a 4-bit channel v to 5 bits: (v >> 3) + 2v; the flags its shr leaves */
static inline uint32_t ts_wide(uint32_t v, uint32_t *fa)
{
    *fa = recomp_flags_pack(v >> 3, (v >> 2) & 1u, 0, 0);
    return (v >> 3) + v * 2;
}

/* MGameD3D:0x10018ed0 (eax a 16-bit pixel, ebx the patcher's object), plain ret: the pixel's three
 * channels, or CF set when it is not taken. [ebx+0x1fd8] = 8 (4444): the alpha nibble not 0xf → CF
 * (edx the alpha nibble); else eax, edx, edi = red, green, blue widened to 5 bits (0x10018f27, three
 * calls: their return slot and pushed edx left below esp), CF clear. Else (1555): bit 15 clear → CF;
 * else eax, edx, edi = the 5-bit red, green, blue, CF clear. The flags as the lifted code leaves
 * them (clc / stc over the last flag-writing instruction's). */
static int hle_18ed0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t p = g_eax;
    if (MEM32(g_ebx + 0x1FD8u) == 8u) {
        const uint32_t a = p >> 12;
        if (a != 0xFu) {                        /* shr edx, 0xc; cmp edx, 0xf; jne; stc */
            g_edx = a;
            g_flag_a = recomp_eflags_setcf(FK_CMP, a, 0xFu, 1, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 1;
            g_esp = sp + 4;
            return 1;
        }
        uint32_t fa;
        const uint32_t r = ts_wide((p >> 8) & 0xFu, &fa), g = ts_wide((p >> 4) & 0xFu, &fa);
        const uint32_t b = ts_wide(p & 0xFu, &fa);  /* the last call's flags */
        MEM32(sp - 4) = RECOMP_RETADDR;         /* the third call's return slot and its push edx (green) */
        MEM32(sp - 8) = g;
        g_eax = r, g_edx = g, g_edi = b;
        g_flag_a = recomp_eflags_setcf(FK_EFLAGS, fa, 0, 0, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 0;
        g_esp = sp + 4;
        return 1;
    }
    if (!(p & 0x8000u)) {                       /* test eax, 0x8000; je; stc */
        g_flag_a = recomp_eflags_setcf(FK_TEST, p, 0x8000u, 1, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 1;
        g_esp = sp + 4;
        return 1;
    }
    g_edx = (p >> 5) & 0x1Fu, g_edi = p & 0x1Fu, g_eax = (p >> 10) & 0x1Fu;
    g_flag_a = recomp_eflags_setcf(FK_TEST, p >> 10, 0x1Fu, 0, 1), g_flag_b = 0, g_flag_k = FK_EFLAGS, g_flag_cf = 0;
    g_esp = sp + 4;
    return 1;
}

/* MGameD3D:0x10018d82, the scan itself (texscan.md « The scan »): entered by a jump from the
 * texture create (0x1000411c → 0x10017068) with that function's frame, esi the texture's number,
 * ebp its description; it leaves by a jump to BASE+0x4129, the create's rest, which the lift calls
 * as a tail (sub_10004129, analysis/MGameD3D/tail_starts.txt). Natively: the object's words and the
 * kind, the pixel walk (0x10018ed0 inlined), the 31 words zeroed at esp+0x20, the stack words its
 * pushes and calls leave, the registers and flags at the jump; then the create's rest called as the
 * lift's tail does. Declined with the trace on (0x100181e2 would report).
 * In check builds the rest cannot run twice (it makes the texture's surfaces): the shim computes,
 * keeps what it would leave, puts memory back and declines; the lifted scan runs, and at the rest's
 * entry (0x10004129, ts_rest_check) the machine is compared with what was kept. */
#define TS_OBJ 0x17040u
#ifdef SR2_GAME_HLE_CHECK
typedef struct {
    int on;
    uint32_t E, esi;
    uint32_t r[8], fk, fa, fb, fcf;
    uint8_t obj[0x34], kind[4], stk[0x1c], zero[0x7c];
} ts_pred;
static ts_pred ts_p;
static unsigned long ts_n_checked, ts_n_bad;

#endif

static void ts_compute(uint32_t B, uint32_t E)
{
    const uint32_t ob = B + TS_OBJ, esi0 = g_esi, edi0 = g_edi, ebx0 = g_ebx, ebp0 = g_ebp;
    MEM32(E - 4) = ebp0, MEM32(E - 8) = ebx0;          /* push ebp; push ebx */
    MEM32(E - 0xc) = RECOMP_RETADDR, MEM32(E - 0x10) = B + 0x17410u;   /* call 0x1001740b; its call/pop */
    MEM32(ob + 0x1FCCu) = 0, MEM32(ob + 0x1FB8u) = 0, MEM32(ob + 0x1FBCu) = 0;
    MEM32(ob + 0x1FC0u) = 0, MEM32(ob + 0x1FC4u) = 0;
    MEM32(ob + 0x1FB4u) = esi0, MEM32(ob + 0x1FB0u) = 1;
    if (esi0 < 0x80u) {
        MEM32(ob + 0x2008u + esi0 * 4u) = 0;
        MEM32(E - 0x10) = edi0;                         /* push esi; push edi */
        const uint32_t desc = ebp0, flags = MEM32(desc + 8);
        MEM32(ob + 0x1FB8u) = flags, MEM32(ob + 0x1FB0u) = 2;
        if (!(flags & 0x1700u)) {
            const uint32_t fmt = flags & 8u, side = MEM32(desc + 4), npix = side * side;
            MEM32(ob + 0x1FD8u) = fmt, MEM32(ob + 0x1FBCu) = side, MEM32(ob + 0x1FB0u) = 3;
            if (npix) {
                MEM32(ob + 0x1FDCu) = npix, MEM32(ob + 0x1FE0u) = 0;
                const uint32_t pix = MEM32(desc);
                const uint8_t *p = (const uint8_t *)ADDR(pix);
                MEM32(ob + 0x1FC0u) = (uint32_t)p[0] | (uint32_t)p[1] << 8;
                uint32_t dark = 0, left = npix, k = 0, green = 0;
                int widened = 0, clear = 0;
                for (; left; left--, k++) {
                    const uint32_t v = (uint32_t)p[2 * k] | (uint32_t)p[2 * k + 1] << 8;
                    uint32_t s;
                    if (fmt == 8u) {
                        if ((v >> 12) != 0xFu) { clear = 1; break; }
                        const uint32_t r = (v >> 8) & 0xFu, g = (v >> 4) & 0xFu, b = v & 0xFu;
                        green = (g >> 3) + 2u * g, widened = 1;
                        s = ((r >> 3) + 2u * r) + green + ((b >> 3) + 2u * b);
                    } else {
                        if (!(v & 0x8000u)) { clear = 1; break; }
                        s = ((v >> 10) & 0x1Fu) + ((v >> 5) & 0x1Fu) + (v & 0x1Fu);
                    }
                    dark += s <= 6u;
                }
                MEM32(E - 0x14) = RECOMP_RETADDR;               /* call 0x10018ed0 */
                if (widened)
                    MEM32(E - 0x18) = RECOMP_RETADDR, MEM32(E - 0x1c) = green;   /* its last widening */
                MEM32(ob + 0x1FE0u) = dark;
                if (clear) {
                    MEM32(ob + 0x1FC4u) = (uint32_t)p[2 * k] | (uint32_t)p[2 * k + 1] << 8;
                    MEM32(ob + 0x1FC8u) = left, MEM32(ob + 0x1FB0u) = 4;
                } else {
                    const uint32_t kind = (dark << 2) < npix * 3u ? 1u : 2u;
                    MEM32(ob + 0x1FCCu) = kind, MEM32(ob + 0x2008u + esi0 * 4u) = kind;
                    MEM32(ob + 0x1FB0u) = 5;
                }
            }
        }
    }
    memset((void *)ADDR(E + 0x20u), 0, 0x7c);           /* xor eax, eax; rep stosd: 31 words */
    MEM32(E - 0xc) = RECOMP_RETADDR;                    /* call 0x100181e2 (the trace off: cmp, ret) */
    g_eax = 0, g_ecx = 0, g_edi = E + 0x9cu, g_edx = B + 0x4129u;
    g_ebx = ebx0, g_ebp = ebp0, g_esi = esi0, g_esp = E;
    g_flag_k = FK_CMP, g_flag_a = 0, g_flag_b = 0, g_flag_cf = 0;
}

#ifdef SR2_GAME_HLE_CHECK
static void ts_regions(uint32_t B, uint32_t E, uint32_t esi, uint8_t *obj, uint8_t *kind, uint8_t *stk, uint8_t *zero, int put)
{
    const uint32_t ob = B + TS_OBJ;
    void *a[4] = {(void *)ADDR(ob + 0x1FB0u), esi < 0x80u ? (void *)ADDR(ob + 0x2008u + esi * 4u) : NULL,
                  (void *)ADDR(E - 0x1cu), (void *)ADDR(E + 0x20u)};
    uint8_t *b[4] = {obj, kind, stk, zero};
    const size_t n[4] = {0x34, 4, 0x1c, 0x7c};
    for (int i = 0; i < 4; i++)
        if (a[i])
            put ? memcpy(a[i], b[i], n[i]) : memcpy(b[i], a[i], n[i]);
}
#endif

static int hle_18d82(void)
{
    const uint32_t B = BASE_MGameD3D, E = g_esp, ob = B + TS_OBJ;
    if (MEM32(ob + 0x142Du) && MEM32(ob + 0x1448u))
        return 0;                                       /* the trace reports the texture */
#ifdef SR2_GAME_HLE_CHECK
    ts_pred old;
    const uint32_t r0[8] = {g_eax, g_ecx, g_edx, g_ebx, g_esp, g_esi, g_edi, g_ebp};
    const uint32_t f0[4] = {g_flag_k, g_flag_a, g_flag_b, g_flag_cf};
    ts_regions(B, E, g_esi, old.obj, old.kind, old.stk, old.zero, 0);
    const uint32_t esi = g_esi;
    ts_compute(B, E);
    ts_p.on = 1, ts_p.E = E, ts_p.esi = esi;
    const uint32_t r[8] = {g_eax, g_ecx, g_edx, g_ebx, g_esp, g_esi, g_edi, g_ebp};
    memcpy(ts_p.r, r, sizeof r);
    ts_p.fk = g_flag_k, ts_p.fa = g_flag_a, ts_p.fb = g_flag_b, ts_p.fcf = g_flag_cf;
    ts_regions(B, E, esi, ts_p.obj, ts_p.kind, ts_p.stk, ts_p.zero, 0);
    ts_regions(B, E, esi, old.obj, old.kind, old.stk, old.zero, 1);   /* memory put back */
    g_eax = r0[0], g_ecx = r0[1], g_edx = r0[2], g_ebx = r0[3], g_esp = r0[4], g_esi = r0[5], g_edi = r0[6], g_ebp = r0[7];
    g_flag_k = f0[0], g_flag_a = f0[1], g_flag_b = f0[2], g_flag_cf = f0[3];
    return 0;                                           /* the lifted scan runs; ts_rest_check compares */
#else
    ts_compute(B, E);
    recomp_func_t fn;
    RECOMP_RESOLVE(B + 0x4129u, fn);                    /* jmp edx: the create's rest, as the lift's tail */
    if (!fn) {
        fprintf(stderr, "[hle] MGameD3D 0x10018d82: BASE+0x4129 not found\n");
        abort();
    }
    const uint32_t caller = g_cur_func;
    fn();
    g_cur_func = caller;
    return 1;
#endif
}

#ifdef SR2_GAME_HLE_CHECK
/* MGameD3D:0x10004129 in check builds only (registry [[outside]]): the texture create's rest, entered
 * from the lifted scan: the machine against what hle_18d82 kept; always declines */
static int ts_rest_check(void)
{
    if (!ts_p.on)
        return 0;
    ts_p.on = 0;
    const uint32_t B = BASE_MGameD3D;
    if (g_esp != ts_p.E)
        return 0;                                       /* not the scan's jump */
    ts_pred now;
    ts_regions(B, ts_p.E, ts_p.esi, now.obj, now.kind, now.stk, now.zero, 0);
    const uint32_t r[8] = {g_eax, g_ecx, g_edx, g_ebx, g_esp, g_esi, g_edi, g_ebp};
    const int regs = !memcmp(r, ts_p.r, sizeof r);
    const int flags = g_flag_k == ts_p.fk && g_flag_a == ts_p.fa && g_flag_b == ts_p.fb && g_flag_cf == ts_p.fcf;
    const int mo = !memcmp(now.obj, ts_p.obj, sizeof now.obj), mk = ts_p.esi >= 0x80u || !memcmp(now.kind, ts_p.kind, 4);
    const int ms = !memcmp(now.stk, ts_p.stk, sizeof now.stk), mz = !memcmp(now.zero, ts_p.zero, sizeof now.zero);
    ts_n_checked++;
    if (!(regs && flags && mo && mk && ms && mz)) {
        ts_n_bad++;
        fprintf(stderr, "[hle] MGameD3D 0x10018d82 differs (native/lifted):%s%s%s%s%s%s\n", regs ? "" : " regs",
                flags ? "" : " flags", mo ? "" : " object", mk ? "" : " kind", ms ? "" : " stack", mz ? "" : " zeroed");
        if (!regs)
            for (int i = 0; i < 8; i++)
                if (r[i] != ts_p.r[i])
                    fprintf(stderr, "[hle]   r%d %08x/%08x\n", i, ts_p.r[i], r[i]);
        if (!ms)
            for (int i = 0; i < 0x1c; i += 4) {
                uint32_t a, b;
                memcpy(&a, ts_p.stk + i, 4), memcpy(&b, now.stk + i, 4);
                if (a != b)
                    fprintf(stderr, "[hle]   [esp-%#x] %08x/%08x\n", 0x1c - i, a, b);
            }
    }
    if (!(ts_n_checked & (ts_n_checked - 1)) || ts_n_bad == 1)
        fprintf(stderr, "[hle] MGameD3D 0x10018d82 scan check: %lu textures, %lu differ\n", ts_n_checked, ts_n_bad);
    return 0;
}
#endif
