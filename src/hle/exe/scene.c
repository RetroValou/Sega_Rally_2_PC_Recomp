/* exe/scene.c — the scene pass: 0x47bed0 (the scene drawn, its entries sorted natively), 0x47b610,
 * 0x47c050. Spec: docs/game/hle/exe/visibility.md. Split from visibility.c (2026-11-20): part of
 * exe_hle.c, included there after visibility.c, one translation unit per module, never compiled
 * alone. */

/* exe:0x47bed0's sort, natively: the [0x5530f8] entries of 0x14 bytes at 0x54e2c0 put in
 * order of their object's +0xc (unsigned) by the lifted code's exchange (each entry against
 * every later one, swapped when its key is above), on a copy of the keys: the same order,
 * equal keys included, and the frame's swap slot (tmp, 20 bytes) as the last swap left it */
/* the entries sorted on a copy (a global, owner 2026-11-14: no limit written in the code; read
 * once): more are sorted in guest memory, the same exchange, slower, counted (bed0_over) */
uint32_t sr2_scene_sort_max = 1024;
static uint32_t (*bed0_ent)[5], *bed0_key, bed0_max;
static unsigned long bed0_over;

#if defined(SR2_SCENETAG) || defined(SR2_WORK)
/* A study build (SCENETAG=1, with FAST=1 GAMEHLE=1): each draw tagged by the scene's flow that
 * makes it (src/dx6/d3d/scenetag.c counts the freeze's verdict per tag): 1 exe 0x46cfc0's items
 * (the course's nodes), 2 0x47b610's sorted items (bucket 0), 3..14 buckets 1..12, 15 the rest of
 * 0x47bed0, 16 the batch flush 0x47b7a0; sr2_scene_vt the piece's vtable in 0x47b610 */
extern uint32_t sr2_scene_tag, sr2_scene_vt;   /* also the bench's draws by tag (src/hal/work.h WK_DR_*) */
#ifdef SR2_SCENETAG
extern void sr2_st_bucket_frame(uint32_t b, uint32_t hash, uint32_t pieces, uint32_t drawn);
extern uint32_t sr2_st_entry_root[4096], sr2_scene_sec;
static uint32_t st_root_now;
#endif
#define ST_TAG(t) (sr2_scene_tag = (t))
#define ST_VT(v) (sr2_scene_vt = (v))
#else
#define ST_TAG(t) ((void)0)
#define ST_VT(v) ((void)0)
#endif
static void bed0_sort(uint32_t n, uint32_t tmp)
{
    const uint32_t A = 0x54E2C0u;
    if (!bed0_ent && sr2_scene_sort_max) {
        bed0_ent = calloc(sr2_scene_sort_max, sizeof *bed0_ent), bed0_key = calloc(sr2_scene_sort_max, sizeof *bed0_key);
        bed0_max = bed0_ent && bed0_key ? sr2_scene_sort_max : 0;
    }
    if (n > bed0_max) {                         /* the same exchange in guest memory */
        if (pow2_hit(&bed0_over))
            fprintf(stderr, "[hle] exe 0x47bed0: limit reached: %lu sorts of more than sr2_scene_sort_max entries, in guest memory\n", bed0_over);
        for (uint32_t i = 0; i + 1 < n; i++)
            for (uint32_t j = i + 1; j < n; j++)
                if (MEM32(MEM32(A + 0x14 * i) + 0xC) > MEM32(MEM32(A + 0x14 * j) + 0xC)) {
                    memcpy((void *)ADDR(tmp), (const void *)ADDR(A + 0x14 * i), 0x14);
                    memcpy((void *)ADDR(A + 0x14 * i), (const void *)ADDR(A + 0x14 * j), 0x14);
                    memcpy((void *)ADDR(A + 0x14 * j), (const void *)ADDR(tmp), 0x14);
                }
        return;
    }
    memcpy(bed0_ent, (const void *)ADDR(A), 0x14 * n);
    for (uint32_t i = 0; i < n; i++)
        bed0_key[i] = MEM32(bed0_ent[i][0] + 0xC);
    int swapped = 0;
    uint32_t last[5];
    for (uint32_t i = 0; i + 1 < n; i++)
        for (uint32_t j = i + 1; j < n; j++)
            if (bed0_key[i] > bed0_key[j]) {
                memcpy(last, bed0_ent[i], sizeof last);
                memcpy(bed0_ent[i], bed0_ent[j], sizeof last);
                memcpy(bed0_ent[j], last, sizeof last);
                const uint32_t k = bed0_key[i];
                bed0_key[i] = bed0_key[j], bed0_key[j] = k;
                swapped = 1;
            }
    if (swapped) {
        hle_touch(A, 0x14 * n);
        memcpy((void *)ADDR(A), bed0_ent, 0x14 * n);
        memcpy((void *)ADDR(tmp), last, sizeof last);
    }
}

/* exe:0x47bed0 (ecx the scene; three arguments), thiscall ret 0xc: the scene drawn. Spec:
 * docs/game/hle/exe/visibility.md. The calls as the lifted code makes them; the sort of the
 * collected entries natively (bed0_sort). */
static int hle_47bed0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx, F = E - 0x1c;
    MEM32(F) = g_esi;                           /* sub esp, 0x18; push esi */
    g_esi = self;
    uint32_t o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o, MEM32(F + 4) = self;
    method_at(F - 8, MEM32(g_ecx + 0x108));
    g_ecx = g_esi;
    ST_TAG(15);
    RECOMP_CALL_SITE(0x0047BEF1u);
    call_atn(F, 0x00470FF0u, sub_00470FF0);
    g_ecx = g_esi;
    RECOMP_CALL_SITE(0x0047BEF8u);
    call_atn(F, 0x0047B170u, sub_0047B170);
    g_ecx = g_esi;
    hle_touch(0x5530F8u, 4);
    MEM32(0x5530F8u) = 0;
    RECOMP_CALL_SITE(0x0047BF09u);
    call_atn(F, 0x0047B470u, sub_0047B470);
    g_eax = MEM32(g_esi + 0x22E4u);
    hle_flags_test(g_eax);
    int alt = 0;
    if (g_eax) {
        g_edx = MEM32(0x50B108u);
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = (uint32_t)MEM8(g_edx + 0x44) << 24, g_flag_b = 0x10u << 24, g_flag_cf = 0;
        alt = !(MEM8(g_edx + 0x44) & 0x10);
    }
    if (alt) {
        g_eax = MEM32(F + 0x28), g_ecx = MEM32(F + 0x20);
        MEM32(F - 4) = g_eax, MEM32(F - 8) = g_ecx;
        g_ecx = g_esi;
        RECOMP_CALL_SITE(0x0047BF30u);
        call_atn(F - 8, 0x0047BDB0u, sub_0047BDB0);
    } else {
        g_edx = MEM32(F + 0x28), g_eax = MEM32(F + 0x20);
        MEM32(F - 4) = g_edx, MEM32(F - 8) = g_eax;
        g_ecx = g_esi;
        RECOMP_CALL_SITE(0x0047BF43u);
        call_atn(F - 8, 0x0047B8B0u, sub_0047B8B0);
    }
    const uint32_t n = MEM32(0x5530F8u);
    g_ecx = n;
    hle_flags_test(n);
    if ((int32_t)n > 0) {                       /* push ebx, ebp, edi; the sort; pop */
        MEM32(F - 4) = g_ebx, MEM32(F - 8) = g_ebp, MEM32(F - 0xc) = g_edi;
        bed0_sort(n, F + 8);
        /* the loop's registers end as: ebp n + 1, edx the entry after the last, eax n
         * (a compare with ecx n last), esi the scene; ebx, ebp, edi popped back */
        g_eax = n, g_edx = 0x54E2C0u + 0x14u * n;
        g_esi = MEM32(F + 4);
        flags_cmp(n, n);
    }
    o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(F - 4) = 1, MEM32(F - 8) = o;
    method_at(F - 8, MEM32(g_ecx + 0xFC));
    const uint32_t two = MEM32(0x553504u);
    g_eax = two;
    hle_flags_test(two);
    if (two) {
        o = MEM32(0x50B118u);
        g_eax = o, g_edx = MEM32(o);
        MEM32(F - 4) = 1, MEM32(F - 8) = o;
        method_at(F - 8, MEM32(g_edx + 0xE4));
    }
    g_eax = MEM32(0x50AFD8u), g_ecx = MEM32(0x5530F8u);
    MEM32(F - 4) = g_eax, MEM32(F - 8) = g_ecx, MEM32(F - 0xc) = 0x54E2C0u;
    g_ecx = MEM32(0x50B110u);
    RECOMP_CALL_SITE(two ? 0x0047BFFAu : 0x0047C03Au);
    ST_TAG(1), ST_VT(0);
    call_atn(F - 0xc, 0x0046CFC0u, sub_0046CFC0);
    ST_TAG(15);
    if (two) {
        o = MEM32(0x50B118u);
        g_eax = o, g_edx = MEM32(o);
        MEM32(F - 4) = 0, MEM32(F - 8) = o;
        method_at(F - 8, MEM32(g_edx + 0xE4));
    }
    g_edx = MEM32(F + 0x24);
    MEM32(F - 4) = g_edx;
    g_ecx = g_esi;
    RECOMP_CALL_SITE(two ? 0x0047C016u : 0x0047C046u);
    call_atn(F - 4, 0x0047B610u, sub_0047B610);
    ST_TAG(0);
    g_esi = MEM32(F);                           /* pop esi; add esp, 0x18; ret 0xc */
    flags_add(E - 0x18, 0x18);
    g_esp = E + 4 + 0xc;
    return 1;
}

/* exe:0x47b810 inline (2026-12-04, folded into 0x47b610, its only caller; spec docs/game/hle/exe/
 * visibility.md « The sorted items »): cdecl (list), R the esp of its call (the return slot). Every
 * piece of the list's chains (outer +8, inner +4 then +8) written to the array at 0x5530fc, then,
 * when more than two, sorted by the piece's [+0xc]'s +0xc, unsigned, largest first, as the routine
 * does it: for each place i, every later place j whose key is above the best so far is exchanged
 * with i at once (the same exchanges, so the same order). eax the count. What the routine leaves:
 * its frame (the count at R - 0xc + 4, its two locals, esi and, past two, ebx, ebp, edi saved below),
 * the argument's slot counted down to 0 past two, ecx and edx as its loops leave them, the flags
 * of its last `add esp, 8`. The keys read once into a local copy (the lifted loop reloads them:
 * the same values, nothing is written to the pieces). */
static void inl_47b810(uint32_t R)
{
    const uint32_t A = 0x5530FCu;
    uint32_t list = MEM32(R + 4);
    MEM32(R - 0xC) = g_esi;                     /* sub esp, 8; push esi */
    if (!list) {
        g_eax = 0;
        flags_add(R - 8, 8);
        g_esp = R + 4;
        return;
    }
    uint32_t n = 0;
    for (; list; list = MEM32(list + 8))
        for (uint32_t c = MEM32(list + 4); c; c = MEM32(c + 4)) {
            hle_touch(A + 4 * n, 4);
            MEM32(A + 4 * n) = c;
            n++;
            g_edx = A + 4 * n;                  /* lea edx then add edx, 4 */
        }
    g_ecx = 0;
    MEM32(R - 8) = n;
    if (n > 2) {
        MEM32(R - 0x10) = g_ebx, MEM32(R - 0x14) = g_ebp, MEM32(R - 0x18) = g_edi;
        static uint32_t key[8192], it[8192];
        const int local = n <= 8192;
        if (local)
            for (uint32_t k = 0; k < n; k++)
                it[k] = MEM32(A + 4 * k), key[k] = MEM32(MEM32(it[k] + 0xC) + 0xC);
        for (uint32_t i = 0; i + 1 < n; i++) {
            if (local) {
                uint32_t best = key[i];
                for (uint32_t j = i + 1; j < n; j++)
                    if (best < key[j]) {
                        best = key[j];
                        const uint32_t ti = it[i], tk = key[i];
                        it[i] = it[j], key[i] = key[j];
                        it[j] = ti, key[j] = tk;
                    }
            } else {
                uint32_t best = MEM32(MEM32(MEM32(A + 4 * i) + 0xC) + 0xC);
                for (uint32_t j = i + 1; j < n; j++) {
                    const uint32_t pj = MEM32(A + 4 * j), kj = MEM32(MEM32(pj + 0xC) + 0xC);
                    if (best < kj) {
                        best = kj;
                        MEM32(A + 4 * j) = MEM32(A + 4 * i);
                        MEM32(A + 4 * i) = pj;
                    }
                }
            }
        }
        if (local)
            for (uint32_t k = 0; k < n; k++)
                MEM32(A + 4 * k) = it[k];
        MEM32(R - 4) = 0;                       /* the inner count's local, last stored as 0 */
        MEM32(R + 4) = 0;                       /* the argument's slot: the outer count, down to 0 */
        g_ecx = A + 4 * (n - 1), g_edx = A + 4 * n;
    }
    g_eax = n;
    flags_add(R - 8, 8);
    g_esp = R + 4;
}

/* exe:0x47b610 (ecx the scene; arg), thiscall ret 4: the scene's second pass, after 0x46cfc0
 * (0x47bed0 calls it last). Spec: docs/game/hle/exe/visibility.md « exe:0x47b610 ». Skipped when
 * the race block's +0x38 is 4 and bit 5 of its +0x44 is set. Else, between the device
 * [0x50b118]'s +0xf0 and +0xe8 set to 1 and back to 0: the batch [0x5530e0] emptied, the
 * renderer [0x50b110]'s +0xf688 = 0 and its [+8]'s +0x18 (0); the items of the scene's
 * [+0x22d8]'s +4 list sorted by 0x47b810 into 0x5530fc; per item, on a change of its material
 * key (+0xc's +0xc) the batch flushed (0x47b7a0) and the item's +0x14, +0x20 (arg); every
 * piece of its chain (+8) through +0x18; the item's +0x1c. Then the batch flushed, +0xf688 = 1
 * and [+8]'s +0x18 (1); the 12 buckets at [+0x22d8] + 0x10 (0xc apart): each node chain (+8)
 * of each bucket, its pieces (+4, chained by +8): the bucket's first piece's +0x14 and +0x20
 * (arg), each piece's +4 (visible?) then +0x18 when it answers non-zero, the first piece's +0x1c
 * at the bucket's end. The methods called as the lifted code calls them, with its registers. */
static int hle_47b610(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = g_ecx;
    MEM32(E - 4) = g_ecx;                       /* push ecx */
    g_eax = MEM32(0x50B108u);
    MEM32(E - 8) = g_esi;                       /* push esi */
    g_esi = self;
    flags_cmp(MEM32(g_eax + 0x38), 4);
    MEM32(E - 4) = self;                        /* mov [esp + 4], esi */
    if (MEM32(g_eax + 0x38) == 4) {
        const uint32_t b = MEM8(g_eax + 0x44);
        g_flag_k = FK_NARROW(FK_TEST, 24), g_flag_a = b << 24, g_flag_b = 0x20u << 24, g_flag_cf = 0;
        if (b & 0x20) {                         /* 0x47b792: pop esi; pop ecx; ret 4 */
            g_esi = MEM32(E - 8), g_ecx = MEM32(E - 4);
            g_esp = E + 8;
            return 1;
        }
    }
    const uint32_t S = E - 0x14;                /* esp after push ebx, ebp, edi */
    MEM32(E - 0xC) = g_ebx, MEM32(E - 0x10) = g_ebp, MEM32(E - 0x14) = g_edi;
    uint32_t o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(S - 4) = 1, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_ecx + 0xF0));
    o = MEM32(0x50B118u);
    g_eax = o, g_edx = MEM32(o);
    MEM32(S - 4) = 1, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_edx + 0xE8));
    g_eax = MEM32(0x5530E0u);
    g_ebx = 0;
    hle_touch(g_eax + 0xC, 8);
    MEM32(g_eax + 0x10) = 0;
    g_ecx = MEM32(0x5530E0u);
    MEM32(g_ecx + 0xC) = 0;
    g_eax = MEM32(0x50B110u);
    hle_touch(g_eax + 0xF688u, 4);
    MEM32(g_eax + 0xF688u) = 0;
    g_eax = MEM32(g_eax + 8);
    g_edx = MEM32(g_eax);
    MEM32(S - 4) = 0, MEM32(S - 8) = g_eax;
    g_edi = 0xFFFFFFFEu;
    method_at(S - 8, MEM32(g_edx + 0x18));
    g_eax = MEM32(g_esi + 0x22D8u);
    g_ecx = MEM32(g_eax + 4);
    MEM32(S - 4) = g_ecx;
    RECOMP_CALL_SITE(0x0047B687u);
    MEM32(S - 8) = RECOMP_RETADDR;              /* 0x47b810 inline (above) */
    inl_47b810(S - 8);
    g_ebp = g_eax;
    flags_cmp(g_ebp, g_ebx);
    if (g_ebp) {
        g_ebx = 0x5530FCu;
        do {
            g_esi = MEM32(g_ebx);
            g_edx = MEM32(g_esi + 0xC);
            g_eax = MEM32(g_edx + 0xC);
            flags_cmp(g_edi, g_eax);
            if (g_edi != g_eax) {
                g_edi = g_eax;
                RECOMP_CALL_SITE(0x0047B6A8u);
                ST_TAG(16);
                call_atn(S, 0x0047B7A0u, sub_0047B7A0);
                ST_TAG(2);
                g_eax = MEM32(g_esi);
                g_ecx = g_esi;
                method_at(S, MEM32(g_eax + 0x14));
                g_eax = MEM32(S + 0x18);            /* the argument */
                g_edx = MEM32(g_esi);
                MEM32(S - 4) = g_eax;
                g_ecx = g_esi;
                method_at(S - 4, MEM32(g_edx + 0x20));
            }
            do {                                /* 0x47b6c0: the item's pieces */
                ST_TAG(2), ST_VT(MEM32(g_esi));
                g_edx = MEM32(g_esi);
                g_ecx = g_esi;
                method_at(S, MEM32(g_edx + 0x18));
                g_esi = MEM32(g_esi + 8);
                hle_flags_test(g_esi);
            } while (g_esi);
            g_ecx = MEM32(g_ebx);
            g_eax = MEM32(g_ecx);
            method_at(S, MEM32(g_eax + 0x1C));
            flags_add(g_ebx, 4);
            g_ebx += 4;
            g_flag_k = FK_DEC, g_flag_a = g_ebp, g_flag_b = 1;   /* dec ebp: the old value, the carry kept */
            g_ebp--;
        } while (g_ebp);
        g_esi = MEM32(S + 0x10);                /* the scene, from the saved ecx slot */
    }
    RECOMP_CALL_SITE(0x0047B6DFu);
    ST_TAG(16), ST_VT(0);
    call_atn(S, 0x0047B7A0u, sub_0047B7A0);
    g_eax = MEM32(0x50B110u);
    hle_touch(g_eax + 0xF688u, 4);
    MEM32(g_eax + 0xF688u) = 1;
    g_eax = MEM32(g_eax + 8);
    g_ecx = MEM32(g_eax);
    MEM32(S - 4) = 1, MEM32(S - 8) = g_eax;
    method_at(S - 8, MEM32(g_ecx + 0x18));
    g_eax = MEM32(g_esi + 0x22D8u) + 0xC;
    flags_add(g_eax - 0xC, 0xC);
    g_ebp = g_eax + 4;
    MEM32(S + 0x10) = 0xC;                      /* the buckets' count, in the saved ecx slot */
#ifdef SR2_SCENETAG
    uint32_t st_b = 0;
#endif
    do {
#ifdef SR2_SCENETAG
        uint32_t st_h = 2166136261u, st_np = 0, st_nd = 0;
        ST_TAG(3 + st_b);
#endif
        g_ebx = MEM32(g_ebp);
        g_ebp += 0xC;
        g_edi = 0;
        hle_flags_test(g_ebx);
        while (g_ebx) {
            g_esi = MEM32(g_ebx + 4);
            hle_flags_test(g_esi);
            while (g_esi) {
                hle_flags_test(g_edi);
                if (!g_edi) {
                    g_edx = MEM32(g_esi);
                    g_ecx = g_esi;
                    g_edi = g_esi;
                    method_at(S, MEM32(g_edx + 0x14));
                    g_ecx = MEM32(S + 0x18);
                    g_eax = MEM32(g_esi);
                    MEM32(S - 4) = g_ecx;
                    g_ecx = g_esi;
                    method_at(S - 4, MEM32(g_eax + 0x20));
                }
                g_edx = MEM32(g_esi);
                g_ecx = g_esi;
                ST_VT(MEM32(g_esi));
                method_at(S, MEM32(g_edx + 4));
                hle_flags_test(g_eax);
#ifdef SR2_SCENETAG
                st_np++, st_nd += g_eax != 0;
                st_h = (st_h ^ g_esi) * 16777619u, st_h = (st_h ^ (g_eax != 0)) * 16777619u;
#endif
                if (g_eax) {
                    g_eax = MEM32(g_esi);
                    g_ecx = g_esi;
                    method_at(S, MEM32(g_eax + 0x18));
                }
                g_esi = MEM32(g_esi + 8);
                hle_flags_test(g_esi);
            }
            g_ebx = MEM32(g_ebx + 8);
            hle_flags_test(g_ebx);
        }
        hle_flags_test(g_edi);
        if (g_edi) {
            g_edx = MEM32(g_edi);
            g_ecx = g_edi;
            method_at(S, MEM32(g_edx + 0x1C));
        }
#ifdef SR2_SCENETAG
        sr2_st_bucket_frame(st_b++, st_h, st_np, st_nd);
        ST_TAG(15), ST_VT(0);
#endif
        const uint32_t was = MEM32(S + 0x10);    /* dec [esp + 0x10]: the old value, the carry kept */
        MEM32(S + 0x10) = was - 1;
        g_flag_k = FK_DEC, g_flag_a = was, g_flag_b = 1;
    } while (MEM32(S + 0x10));
    o = MEM32(0x50B118u);
    g_eax = o, g_ecx = MEM32(o);
    MEM32(S - 4) = 0, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_ecx + 0xF0));
    o = MEM32(0x50B118u);
    g_eax = o, g_edx = MEM32(o);
    MEM32(S - 4) = 0, MEM32(S - 8) = o;
    method_at(S - 8, MEM32(g_edx + 0xE8));
    g_edi = MEM32(E - 0x14), g_ebp = MEM32(E - 0x10), g_ebx = MEM32(E - 0xC);
    g_esi = MEM32(E - 8), g_ecx = MEM32(E - 4);
    g_esp = E + 8;
    return 1;
}

/* a method of MGameGL's device at its return slot sp: its routine when it is one of
 * gl_method_at's (MGameGL/device.c), else the method through its call (esp sp + 4 after
 * the call's push: the arguments below sp + 4) */
static void gl_method(uint32_t sp, uint32_t va)
{
    MEM32(sp) = RECOMP_RETADDR;
    g_esp = sp;
#ifdef SR2_HLE_DIRECT
    if (sr2_hle_gl_method_at && sr2_hle_gl_method_at(va, sp))
        return;
#endif
    method_at(sp + 4, va);
}

#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
static int cn_take(uint32_t node, uint32_t sph);   /* objects.c: course_native (4a) */
#endif

/* exe:0x47c050 (ecx kept, node), thiscall ret 4: the scene's tree of nodes collected
 * into the list at 0x54e2c0 ([0x5530f8] entries of 0x14 bytes). For the node and its
 * siblings (+0x64): when its level (+0x6c) is not above [[0x50afdc]+0x4c], its centre
 * (+0x10) through the device [0x50b114]'s +0xe8 (MGameGL 0x1000fa80) into the next
 * entry's +4, its radius (+0x1c) into the entry's +0x10, and the sphere test +0xf8
 * (0x10003da0) on that entry: passed, the entry's +0 = the node and the count + 1;
 * then its children (+0x60) the same way (the routine again). Both methods by
 * MGameGL's routines when they are those. */
static void hle_47c050_at(uint32_t E)
{
    const uint32_t ebp0 = g_ebp, edi0 = g_edi, node0 = MEM32(E + 4);
    MEM32(E - 4) = ebp0, MEM32(E - 8) = edi0;   /* push ebp; push edi */
    g_ebp = g_ecx;
    uint32_t edi = node0;
    if (edi) {
        const uint32_t ebx0 = g_ebx, esi0 = g_esi, S = E - 0x10;
        g_eax = MEM32(0x5530F8u);
        MEM32(E - 0xc) = ebx0, MEM32(E - 0x10) = esi0;
        do {
            g_edi = edi;
            g_edx = MEM32(0x50AFDCu);
            g_ecx = MEM32(edi + 0x6C);
            if (!(g_ecx > MEM32(g_edx + 0x4C))) {
                const uint32_t esi = 0x54E2C4u + 0x14u * g_eax, ebx = edi + 0x10;
                uint32_t dev = MEM32(0x50B114u);
                g_eax = dev, g_ecx = MEM32(dev), g_ebx = ebx, g_esi = esi;
                MEM32(S - 4) = ebx, MEM32(S - 8) = esi, MEM32(S - 0xc) = dev;
                gl_method(S - 0x10, MEM32(g_ecx + 0xE8));
                g_edx = MEM32(ebx + 0xC);
                hle_touch(esi + 0xC, 4);
                MEM32(esi + 0xC) = g_edx;
                dev = MEM32(0x50B114u);
                g_eax = dev, g_ecx = MEM32(dev);
                MEM32(S - 4) = esi, MEM32(S - 8) = dev;
                gl_method(S - 0xc, MEM32(g_ecx + 0xF8));
                uint32_t seen = g_eax;
                g_eax = MEM32(0x5530F8u);
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
                if (seen && cn_take(edi, esi))       /* course_native (objects.c): drawn without the item chain */
                    seen = 0;
#endif
                if (seen) {
                    g_edx = g_eax * 5u;
                    hle_touch(0x54E2C0u + 4u * g_edx, 4);
                    hle_touch(0x5530F8u, 4);
                    MEM32(0x54E2C0u + 4u * g_edx) = edi;
#ifdef SR2_SCENETAG
                    if (g_eax < 4096u)          /* the section's tree each entry came from (study) */
                        sr2_st_entry_root[g_eax] = st_root_now;
#endif
                    g_eax += 1;
                    MEM32(0x5530F8u) = g_eax;
                }
            }
            g_ecx = MEM32(edi + 0x60);
            if (g_ecx) {                        /* push ecx; mov ecx, ebp; call 0x47c050 */
                MEM32(S - 4) = g_ecx, MEM32(S - 8) = RECOMP_RETADDR;
                g_esp = S - 8;
                g_edi = edi;
                g_ecx = g_ebp;
                hle_47c050_at(S - 8);
                g_eax = MEM32(0x5530F8u);
            }
            edi = MEM32(edi + 0x64);
            g_edi = edi;
        } while (edi);
        g_esi = MEM32(E - 0x10), g_ebx = MEM32(E - 0xc);
    }
    hle_flags_test(edi);                        /* test edi, edi */
    g_edi = MEM32(E - 8), g_ebp = MEM32(E - 4);
    g_esp = E + 8;                              /* ret 4 */
}

static int hle_47c050(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
#ifdef SR2_SCENETAG
    st_root_now = MEM32(g_esp + 4);             /* the tree's root: one section at one level of detail */
#endif
    hle_47c050_at(g_esp);
    return 1;
}
