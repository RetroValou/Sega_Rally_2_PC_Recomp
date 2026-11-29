/* exe/objects.c — per-object scene work: the objects near a point (0x45d4a0),
 * an object's item list (0x46cfc0).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* the near models' x/z distance (the float at 0x4956fc), times draw_far in fast builds (owner,
 * 2026-11-23: the scenery's pieces appear late at 400 %): picture only, this routine draws */
static inline double nm_limit(void)
{
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    if (d3d_far_on())
        return (double)hle_f32(0x4956FCu) * (double)d3d_far_factor();
#endif
    return (double)hle_f32(0x4956FCu);
}

/* exe:0x45d4a0 (ecx an object, a point), thiscall ret 4: nothing when [[0x50afdc]+0x4c] is zero or
 * the mode's table ([0x50b108]: mode +0x38, +0x54, +0x58; entries of 12
 * bytes at 0x4cf410 for mode 0, else at 0x4cf4dc: by +0x54 times 3 for any
 * mode but 6 and 9, by (+0x54 times 3 plus +0x58) for those) gives no model
 * (its first word set: [0x4cacb8 + 4 (+8 + 4 +4)], else [0x4caca8 + 4 +8]).
 * Else the 3D device ([0x50b114]) +0x90, then for each of the object's 128
 * slots from +0x2068 up to the first empty one: an entry with a model (+0x2c)
 * and +0x28 clear whose x/z distance to the point (0x46b7a0 on (dx, 0, dz),
 * dx, dz rounded to float) is not above the float at 0x4956fc: +0x90, +0xa8
 * (its x, y, z), +0xe8 (into esp+0x20, 0), +0xf8 (the sphere esp+0x20 with
 * +0x1c), visible: [0x50b124]'s +0x1c (the model's first word, +0x1c, +0x20,
 * the model's +0xc | 4, then three zeros), +0x98. At the end +0x98. Every
 * step as the lifted code makes it; the distance's helper inline. */
/* what a tested slot of 0x45d4a0 leaves (the native distance test below): the frame's three floats
 * at L+0x10, the two slots below L, edx, and the x87 window as the sequence leaves it (o the window's
 * offset then) */
static inline void nm_pend_write(uint32_t L, int o, float fx, float fz, double x2, double len)
{
    g_edx = L + 0x10;
    MEM32(L - 4) = L + 0x10;
    hle_put_f32(L + 0x10, fx);
    MEM32(L + 0x14) = 0;
    hle_put_f32(L + 0x18, fz);
    MEM32(L - 8) = RECOMP_RETADDR;
    g_st_buf[o - 1] = len, g_st_buf[o - 2] = 0.0 + x2, g_st_buf[o - 3] = x2;
    g_st_i64_buf[o - 1] = g_st_i64_buf[o - 2] = g_st_i64_buf[o - 3] = 0;
    g_st_buf[o + 5] = g_st_buf[o + 6] = g_st_buf[o + 7] = 0.0;
    g_st_i64_buf[o + 5] = g_st_i64_buf[o + 6] = g_st_i64_buf[o + 7] = 0;
    (void)fz;
}

static int hle_45d4a0(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
    const uint32_t obj = g_ecx, ebx0 = g_ebx, esi0 = g_esi, edi0 = g_edi, ebp0 = g_ebp;
    const uint32_t L0 = E - 0x4c;               /* esp after the three pushes */
    uint32_t eax = MEM32(0x50AFDCu), ecx = MEM32(eax + 0x4c), edx = g_edx;
    int go = 0;
    if (ecx) {
        const uint32_t st = MEM32(G_RACE_BLOCK), mode = MEM32(st + 0x38), a54 = MEM32(st + 0x54);
        const int six = mode == 6 || mode == 9;
        const uint32_t a = !six ? (mode == 0 ? a54 * 12u + 0x4CF410u : a54 * 36u + 0x4CF4DCu)
                                : (a54 * 3u + MEM32(st + 0x58)) * 12u + 0x4CF4DCu;
        if (MEM32(a)) {
            const uint32_t c4 = MEM32(a + 4);
            edx = MEM32(a + 8);
            eax = edx + c4 * 4u;
            ecx = MEM32(eax * 4u + 0x4CACB8u);
            go = ecx != 0;
        } else {
            ecx = MEM32(a + 8);
            eax = MEM32(ecx * 4u + 0x4CACA8u);
            edx = (mode == 0 || six) ? mode : a54 * 9u;
            go = eax != 0;
        }
    }
    uint32_t d3 = 0, v3 = 0, m90 = 0, m98 = 0, ma8 = 0, me8 = 0, mf8 = 0, dr = 0, m1c = 0;
    if (go) {                                   /* every method, looked up before anything is written */
        d3 = MEM32(G_MGAMEGL_DEVICE), v3 = MEM32(d3), dr = MEM32(0x50B124u);
        if (!dr)
            return 0;
        m90 = MEM32(v3 + 0x90), m98 = MEM32(v3 + 0x98), ma8 = MEM32(v3 + 0xa8), me8 = MEM32(v3 + 0xe8);
        mf8 = MEM32(v3 + 0xf8), m1c = MEM32(MEM32(dr) + 0x1c);
        if (!icall_fn4(m90) || !icall_fn4(m98) || !icall_fn4(ma8) || !icall_fn4(me8) || !icall_fn4(mf8) || !icall_fn4(m1c))
            return 0;
    }
    MEM32(E - 0x44) = ebx0, MEM32(E - 0x48) = esi0, MEM32(E - 0x4c) = edi0;
    g_edi = obj;
    if (go) {
        const uint32_t st = MEM32(G_RACE_BLOCK), mode = MEM32(st + 0x38);
        g_ebx = (mode == 6 || mode == 9) ? MEM32(st + 0x58) : ebx0;
        g_esi = st;
        const uint32_t L = L0 - 4, p = MEM32(E + 4);
        MEM32(L) = ebp0;                        /* push ebp */
        MEM32(L + 0x10) = 0, MEM32(L + 0x14) = 0, MEM32(L + 0x18) = 0;
        MEM32(L - 4) = d3;
        g_eax = d3, g_ecx = ecx, g_edx = v3;
        gcall(L - 4, m90);
        uint32_t ebp = p, esi = obj + 0x2068;
        /* A slot out of range calls nothing: what its test writes (the frame's three floats and the
         * slots below, the x87 window, edx, eax's status) is overwritten by the next tested slot, and
         * read by nobody before. So it is kept here (pend) and written once: before a slot in range
         * writes its own, or at the loop's end (2026-11-14, the town: most of the 128 slots are far,
         * and those writes were half of the routine's time) */
        int pend = 0, pend_eax = 0, pend_o = 0;
        float pend_fx = 0, pend_fz = 0;
        double pend_x2 = 0, pend_len = 0;
        uint32_t pend_sw = 0;
        for (uint32_t ebx = 0; ebx < 0x80; ebx++, esi += 4) {
            g_ebx = ebx, g_esi = esi, g_ebp = ebp;
            pend_eax = 0;                       /* this slot writes eax first */
            const uint32_t it = MEM32(esi);
            g_eax = it;
            if (!it)
                break;
            const uint32_t mdl = MEM32(it + 0x2c);
            g_ecx = mdl;
            if (!mdl)
                continue;
            g_edi = MEM32(mdl);
            g_ecx = MEM32(it + 0x28);
            if (g_ecx)
                continue;
            /* (dx, 0, dz) at L+0x10, its length against the float at 0x4956fc */
            int c;
            const int o = g_st_off;
            if (o >= 3 && o <= 240) {
                /* the same double operations as the sequence below (the subtractions, the
                 * stores as float, 0x46b7c0's z² + (0² + x²), the root), without the x87
                 * stack: its window written as the sequence leaves it (st0 the length,
                 * st1 and st2 x², the three slots its pops bring in zeroed, every shadow 0).
                 * Not where a push or pop would move the window (fp_st_recentre) */
                const float fx = (float)((double)hle_f32(it) - (double)hle_f32(p));
                const float fz = (float)((double)hle_f32(it + 8) - (double)hle_f32(p + 8));
                const double x2 = (double)fx * (double)fx, z2 = (double)fz * (double)fz;
                const double len = sqrt(z2 + (0.0 + x2));
                c = FPU_CMP(len, nm_limit());
                const uint32_t sw = c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u;
                if (!((sw >> 8) & 0x41u)) {     /* out of range: kept, written later */
                    pend = 1, pend_eax = 1, pend_o = o;
                    pend_fx = fx, pend_fz = fz, pend_x2 = x2, pend_len = len, pend_sw = sw;
                    continue;
                }
                pend = 0;
                g_edx = L + 0x10;
                MEM32(L - 4) = L + 0x10;
                hle_put_f32(L + 0x10, fx);
                MEM32(L + 0x14) = 0;
                hle_put_f32(L + 0x18, fz);
                MEM32(L - 8) = RECOMP_RETADDR;          /* 0x46b7a0's return slot */
                g_eax = L + 0x10;
                g_st_buf[o - 1] = len, g_st_buf[o - 2] = 0.0 + x2, g_st_buf[o - 3] = x2;
                g_st_i64_buf[o - 1] = g_st_i64_buf[o - 2] = g_st_i64_buf[o - 3] = 0;
                g_st_buf[o + 5] = g_st_buf[o + 6] = g_st_buf[o + 7] = 0.0;
                g_st_i64_buf[o + 5] = g_st_i64_buf[o + 6] = g_st_i64_buf[o + 7] = 0;
            } else {
                if (pend) {                     /* the window about to move: the kept slot first */
                    nm_pend_write(L, pend_o, pend_fx, pend_fz, pend_x2, pend_len);
                    pend = 0;
                }
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(it));
                g_st[0] -= (double)hle_f32(p);
                g_edx = L + 0x10;
                MEM32(L - 4) = L + 0x10;
                hle_put_f32(L + 0x10, (float)fp_pop_impl(g_st, &g_fp_top));
                fp_push_impl(g_st, &g_fp_top, (double)hle_f32(it + 8));
                MEM32(L + 0x14) = 0;
                g_st[0] -= (double)hle_f32(p + 8);
                hle_put_f32(L + 0x18, (float)fp_pop_impl(g_st, &g_fp_top));
                g_esp = L - 4;
                inl_len2(1);
                c = FPU_CMP(g_st[0], nm_limit());
                (void)fp_pop_impl(g_st, &g_fp_top);
            }
            g_esp = L;
            g_eax = (g_eax & 0xFFFF0000u) | (c == 2 ? 0x4500u : c < 0 ? 0x0100u : c == 0 ? 0x4000u : 0u);
            if (!((g_eax >> 8) & 0x41u))
                continue;
            MEM32(L - 4) = d3, g_eax = d3, g_ecx = v3;
            gcall(L - 4, m90);
            {
                const uint32_t i2 = MEM32(esi);
                MEM32(L - 4) = MEM32(i2 + 8), MEM32(L - 8) = MEM32(i2 + 4), MEM32(L - 0xc) = MEM32(i2), MEM32(L - 0x10) = d3;
                g_ebp = MEM32(i2 + 4), g_eax = MEM32(i2), g_ecx = d3, g_edx = v3;
                gcall(L - 0x10, ma8);
            }
            MEM32(L - 4) = 0, MEM32(L - 8) = L + 0x20, MEM32(L - 0xc) = d3;
            g_eax = d3, g_ecx = v3, g_edx = L + 0x20;
            gcall(L - 0xc, me8);
            MEM32(L + 0x2c) = MEM32(MEM32(esi) + 0x1c);
            MEM32(L - 4) = L + 0x20, MEM32(L - 8) = d3;
            g_eax = d3, g_ecx = L + 0x20, g_edx = v3;
            gcall(L - 8, mf8);
            if (g_eax) {
                const uint32_t m = g_edi, i3 = MEM32(esi);
                MEM32(L + 0x30) = MEM32(m);
                MEM32(L + 0x40) = 0, MEM32(L + 0x44) = 0, MEM32(L + 0x48) = 0;
                MEM32(L + 0x34) = MEM32(i3 + 0x1c);
                MEM32(L + 0x38) = MEM32(i3 + 0x20);
                const uint32_t f = MEM32(m + 0xc) | 4u;
                MEM32(L + 0x3c) = f;
                MEM32(L - 4) = L + 0x30, MEM32(L - 8) = dr;
                g_eax = dr, g_ecx = MEM32(dr), g_edx = L + 0x30;
                gcall(L - 8, m1c);
            }
            MEM32(L - 4) = d3, g_eax = d3, g_ecx = v3;
            gcall(L - 4, m98);
            ebp = MEM32(L + 0x54);
        }
        if (pend) {                             /* the last slot tested was out of range */
            nm_pend_write(L, pend_o, pend_fx, pend_fz, pend_x2, pend_len);
            if (pend_eax)                       /* nothing after it wrote eax */
                g_eax = ((L + 0x10) & 0xFFFF0000u) | pend_sw;
        }
        g_ebp = ebp;
        MEM32(L - 4) = d3, g_eax = d3, g_edx = v3;
        gcall(L - 4, m98);
    } else {
        g_eax = eax, g_ecx = ecx, g_edx = edx;
    }
    g_edi = edi0, g_esi = esi0, g_ebx = ebx0, g_ebp = ebp0;     /* pop (ebp,) edi, esi, ebx */
    flags_add(E - 0x40, 0x40);
    g_esp = E + 8;
    return 1;
}

#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
/* The scenery's skip (owner, 2026-11-23; option `scene_skip`, 0 by default; docs/game/hle/exe/
 * scene_skip.md, src/dx6/d3d/skip.c). An item's draw [this]'s +0x64 is MGameGL's mesh_draw
 * (0x1000db40): when the item comes again with the renderer's same material and texture, the same
 * state digest and MGameGL's same words as when its draws were kept (all frozen, nothing changed),
 * mesh_draw is not run: its first call +0x148 (the world matrix from MGameGL's current matrix) is
 * made, src/dx6 sends the kept draws (d3d_replay: it checks the freeze still holds each), and the
 * words mesh_draw writes are set: MGameGL +0x12914, +0x12918, +0x12c14 and MGameD3D +0x11fc4 their
 * recorded value, MGameD3D +0x12764 and +0x12d64 the recorded change added (scene_rec.md, measured
 * 2026-11-16); a word found changed by a draw without a rule gets « change added », logged. */
static const struct { uint8_t gl; uint32_t off; } sk_word[] = {
    {1, 0x113F4u}, {1, 0x12910u}, {1, 0x12914u}, {1, 0x12918u}, {1, 0x1291Cu}, {1, 0x129E8u}, {1, 0x129ECu},
    {1, 0x129F0u}, {1, 0x129F4u}, {1, 0x12C0Cu}, {1, 0x12C10u}, {1, 0x12C14u}, {1, 0x12C18u}, {1, 0x12958u},
    {0, 0x11224u}, {0, 0x11238u}, {0, 0x11258u}, {0, 0x11FC4u}, {0, 0x12764u}, {0, 0x12D64u},
    {0, 0x12D68u}, {0, 0x12D6Cu}, {0, 0x12D70u},
};
#define SK_WORDS ((int)(sizeof sk_word / sizeof sk_word[0]))
#define SK_RECS 16384u
typedef struct {
    uint32_t item, ok, mat, tex;
    uint64_t dig;
    uint32_t pre[SK_WORDS], fin[SK_WORDS], dlt[SK_WORDS];
} sk_rec;
static struct {
    int mode, stat, cache;                      /* scene_skip; scene_lit_stat (a study: classes and times, no skip); scene_cache */
    uint32_t pre;                               /* scene_cache: the item's words before, hashed (the counters out) */
    uint64_t t0;
    uint64_t cls_n[3], cls_ns[3], cls_draws[3], cls_dns[3], cls_sns[3];
    unsigned long reports;
    uint32_t glb, d3b, item, mat, tex, before[SK_WORDS];
    uint64_t dig;
    uint8_t rule[SK_WORDS];
    sk_rec *t;
    unsigned long items, skipped;
} sk = { .mode = -1 };

#include <time.h>
static inline uint64_t hal_now_us_ns(void)   /* the study's clock (ns) */
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

static int sk_on(void)
{
    if (sk.mode < 0) {
        sk.mode = hal_option("scene_skip", 0) != 0;
        /* course_bake (2026-11-28, study/draw-chain-review.md « A »): the compact cache below; the replay of
         * 2026-11-23 (`scene_skip`) was slower on the console, the cache faster (performance-facts §4z10) */
        sk.cache = hal_option("scene_cache", hal_option("course_bake", 1)) != 0;   /* on by default since 2026-11-28 (owner) */
        if (sk.cache)
            fprintf(stderr, "[skip] scene_cache=1: the scenery's frozen unlit items sent from a compact record, checked once a "
                            "freeze generation\n");
        sk.stat = hal_option("scene_lit_stat", 0) != 0;
        sr2_lit_study = sk.stat;
        sr2_skip_lit = hal_option("scene_skip_lit", 1) != 0;
        if (sk.stat)
            fprintf(stderr, "[skip] scene_lit_stat=1: the scenery items classed (A unlit kept, B lit all frozen, C other) and timed\n");
        if (sk.mode)
            fprintf(stderr, "[skip] scene_skip=1: the scenery's frozen items sent from their record, without mesh_draw and d3d_draw "
                    "(lit ones too: scene_skip_lit=%d)\n", sr2_skip_lit);
    }
    return sk.mode || sk.stat || sk.cache;
}

static sk_rec *sk_rec_find(uint32_t item, int make)
{
    if (!sk.t && !(sk.t = (sk_rec *)calloc(SK_RECS, sizeof *sk.t)))
        return NULL;
    for (uint32_t k = (item * 2654435761u) >> 18, n = 0; n < SK_RECS; k = (k + 1) & (SK_RECS - 1), n++) {
        if (sk.t[k].item == item)
            return &sk.t[k];
        if (!sk.t[k].item)
            return make ? (sk.t[k].item = item, &sk.t[k]) : NULL;
    }
    return NULL;
}

static inline uint32_t sk_addr(int i)
{
    return (sk_word[i].gl ? sk.glb : sk.d3b) + sk_word[i].off;
}

/* The compact cache (`scene_cache`, 2026-11-28; study/draw-chain-review.md §8). course_bake's replay
 * (sk_rec here, sk_item in d3d/skip.c: two hashed tables of 16 384 records of ~300 and ~400 bytes,
 * and the freeze's checks at every draw) cost the console more than mesh_draw and d3d_draw it
 * spared (+3 % a frame, performance-facts §4z10). Here an unlit item's record is ~2-4 cache lines
 * found through a table of 8-byte slots: its renderer material and texture, its state digest, a
 * hash of the words it starts from (the counters 18, 19 out), the final values of the words its
 * mesh_draw sets (2, 3, 11, 17) and the counters' change (18, 19), its kept draws (4 at most). The
 * draws are checked against the freeze when they are kept and again only when the freeze's
 * generation has moved (d3d_kept_gen); a word changed without a known rule turns the cache off. */
#define SC_SLOTS 32768u
#define SC_RECS 16384u
#define SC_DRAWS 4
static const uint8_t sc_fin[] = {2, 3, 11, 17}, sc_dlt[] = {18, 19};
typedef struct {
    uint32_t item, mat, tex, pre, gen;
    uint64_t dig;
    uint32_t fin[sizeof sc_fin], dlt[sizeof sc_dlt];
    uint8_t n, ok, fails, verify;
    uint32_t retry;                             /* no capture before this frame (failed three times) */
    d3d_kept_light L;                           /* a lit item's lighting range (L.lo 0: unlit) */
    uint8_t st_ok;                              /* course_native: st is its draws' common opaque state */
    uint8_t st[D3D_KEPT_STATE];
    d3d_kept d[SC_DRAWS];
} sc_rec;
static struct { uint32_t key, rec; } *sc_slot;
static sc_rec *sc_tab;
static uint32_t sc_used;
static int sc_broken;
static unsigned long sc_sent, sc_checked, sc_items;
static unsigned long sc_why[8];                 /* why an item was not sent: 0 no record, 1 not ok, 2 material, 3 texture,
                                                   4 words before, 5 digest, 6 a check failed, 7 send refused */


static sc_rec *sc_find(uint32_t item, int make)
{
    if (!sc_slot && (!(sc_slot = calloc(SC_SLOTS, sizeof *sc_slot)) || !(sc_tab = calloc(SC_RECS, sizeof *sc_tab))))
        return NULL;
    for (uint32_t k = (item * 2654435761u) >> 17, n = 0; n < 16; k = (k + 1) & (SC_SLOTS - 1), n++) {
        if (sc_slot[k].key == item)
            return &sc_tab[sc_slot[k].rec];
        if (!sc_slot[k].key) {
            if (!make)
                return NULL;
            if (sc_used >= SC_RECS) {           /* full (stages add their items): all forgotten, made again */
                memset(sc_slot, 0, SC_SLOTS * sizeof *sc_slot), sc_used = 0;
                k = (item * 2654435761u) >> 17;
            }
            sc_slot[k].key = item, sc_slot[k].rec = sc_used;
            sc_rec *r = &sc_tab[sc_used++];
            memset(r, 0, sizeof *r);
            r->item = item;
            return r;
        }
    }
    return NULL;
}

/* the words an item's record is matched on: not the counters (18, 19), not the words its draw sets
 * whatever they were (2, 3, 11), and with `scene_cache_loose` (1 by default) not 9, 10, 20, 21 either,
 * which an unlit item's draw never changes and which only reflect the item drawn before (the
 * renderer's items come sorted by material, 0x47bed0, so the one before varies); whether they change
 * what the draw sends: `scene_cache_verify=1` compares the draw with the record each time */
static int sc_loose = -1, sc_verify;
static unsigned long sc_ver_n, sc_ver_bad;
static int sc_word_tested(int i)
{
    if (i == 18 || i == 19 || i == 2 || i == 3 || i == 11)
        return 0;
    return !(sc_loose && (i == 9 || i == 10 || i == 20 || i == 21));
}
static uint32_t sc_pre_hash(void)
{
    if (sc_loose < 0) {
        sc_loose = hal_option("scene_cache_loose", 1) != 0, sc_verify = hal_option("scene_cache_verify", 0) != 0;
        fprintf(stderr, "[skip] scene_cache: words matched %s%s\n", sc_loose ? "loosely" : "all but the draw's own",
                sc_verify ? "; verify: every match drawn and compared, nothing skipped" : "");
    }
    uint32_t h = 2166136261u;
    for (int i = 0; i < SK_WORDS; i++)
        if (sc_word_tested(i))
            h = (h ^ MEM32(sk_addr(i))) * 16777619u;
    return h;
}
static uint32_t sc_frame;                       /* 0x46cfc0's calls: the scene's frames (the backoff) */

/* scene_cache's sk_before: 1 sent from its record, else 0 (the capture on when it can be kept) */
/* The cache's bookkeeping when it serves nothing (2026-11-28, champ10_1 on the console: in the light
 * changes' frames the scenery fades every frame, nothing can be kept, and the lookups, hashes and
 * captures of ~170 items cost ~0.5 ms of frames already heavy): a frame whose items were sent from a
 * record or drawn natively less than one in 8 turns the cache off for the next 16 frames, then it tries
 * again; an item failing three times is left at once, before any hash. */
static uint32_t sc_f_tried, sc_f_sent, sc_off_until, cn_taken_frame;
static unsigned long sc_off_frames;
static void sc_frame_end(void)                  /* 0x46cfc0's end: this frame judged */
{
    const uint32_t native = cn_taken_frame;
    if (sc_f_tried + native > 32 && (sc_f_sent + native) * 8 < sc_f_tried + native)
        sc_off_until = sc_frame + 16, sc_off_frames += 16;
    sc_f_tried = sc_f_sent = cn_taken_frame = 0;
}

static int sc_before(uint32_t self, uint32_t item, uint32_t e)
{
    sc_items++;
    if (sc_frame < sc_off_until)
        return 0;                               /* futile lately: the game's way, no capture */
    sc_f_tried++;
    sc_rec *r = sc_find(item, 0);
    if (r && !r->ok && r->fails >= 3 && sc_frame < r->retry) {
        sc_why[1]++;
        return 0;                               /* failed three times: no hash, no capture */
    }
    const uint32_t mat = MEM32(self + 0x214), tex = MEM32(self + 0x9A80), pre = sc_pre_hash();
    const uint64_t dig = d3d_state_digest();
    sc_why[!r ? 0 : !r->ok ? 1 : r->mat != mat ? 2 : r->tex != tex ? 3 : r->pre != pre ? 4 : r->dig != dig ? 5 : 7]++;
    if (r && r->ok && r->mat == mat && r->tex == tex && r->pre == pre && r->dig == dig && sc_verify) {
        sc_why[7]--;
        /* what the replay would do: the freeze's checks when the generation moved, the send's own */
        const uint32_t g = d3d_kept_gen();
        if (r->gen != g && d3d_kept_check(r->d, r->n))
            r->gen = g;
        r->verify = r->gen == g && d3d_kept_sendable(r->d, r->n);   /* then drawn and compared at sc_after */
        sk.item = item, sk.mat = mat, sk.tex = tex, sk.dig = dig, sk.pre = pre;
        for (int i = 0; i < SK_WORDS; i++)
            sk.before[i] = MEM32(sk_addr(i));
        d3d_capture_begin();
        return 0;
    }
    if (r && r->ok && r->mat == mat && r->tex == tex && r->pre == pre && r->dig == dig) {
        sc_why[7]--;
        const uint32_t g = d3d_kept_gen();
        int ok = 1;
        if (r->gen != g) {
            sc_checked++;
            ok = d3d_kept_check(r->d, r->n);
            if (ok)
                r->gen = g;
            else
                r->ok = 0, sc_why[6]++;
        }
        if (ok) {
            const uint32_t dev = MEM32(sk.glb + 0x1274Cu), s = e - 0x10;   /* mesh_draw's first call: the world matrix */
            MEM32(s) = dev, MEM32(s + 4) = MEM32(sk.glb + 0x12C68u);
            call_va(s, MEM32(MEM32(dev) + 0x148u), 0x1000DB6Bu);
            g_esp = e;
#ifdef SR2_HLE_DIRECT
            int (*prep)(uint32_t, uint32_t) = sr2_hle_lit_prep;   /* a lit item's lighting (MGameGL/mesh.c lit_prep) */
#else
            int (*prep)(uint32_t, uint32_t) = NULL;
#endif
            if (d3d_kept_send(r->d, r->n, &r->L, prep, MEM32(e + 4), s)) {
                for (unsigned i = 0; i < sizeof sc_fin; i++)
                    MEM32(sk_addr(sc_fin[i])) = r->fin[i];
                for (unsigned i = 0; i < sizeof sc_dlt; i++)
                    MEM32(sk_addr(sc_dlt[i])) += r->dlt[i];
                sk.item = 0;
                sc_f_sent++;
                if (pow2_hit(&sc_sent)) {
                    fprintf(stderr, "[skip] scene_cache: %lu of %lu items sent from their record, %lu checks, %u records; not sent: "
                            "no record %lu, not kept %lu, material %lu, texture %lu, words %lu, digest %lu, check %lu, send %lu; "
                            "frames off (futile) %lu\n",
                            sc_sent, sc_items, sc_checked, sc_used, sc_why[0], sc_why[1], sc_why[2], sc_why[3], sc_why[4],
                            sc_why[5], sc_why[6], sc_why[7], sc_off_frames);
                }
                return 1;
            }
            sc_why[7]++;
        }
    }
    if (r && !r->ok && r->fails >= 3 && sc_frame < r->retry)
        return 0;                               /* failed three times: drawn as before, no capture, for a while */
    sk.item = item, sk.mat = mat, sk.tex = tex, sk.dig = dig, sk.pre = pre;
    for (int i = 0; i < SK_WORDS; i++)
        sk.before[i] = MEM32(sk_addr(i));
    d3d_capture_begin();
    return 0;
}

static void sc_after(void)
{
    d3d_kept d[SC_DRAWS];
    d3d_kept_light L;
    const int n = d3d_capture_take(d, SC_DRAWS, &L);
    sc_rec *r = sc_find(sk.item, 1);            /* a record for the failures too: their backoff */
    sk.item = 0;
    if (!r)
        return;
    if (r->verify) {                            /* scene_cache_verify: what the replay would have sent and set */
        r->verify = 0;
        int same = n == r->n;
        for (int k = 0; same && k < n; k++)
            same = d[k].id == r->d[k].id && d[k].verts == r->d[k].verts && d[k].idx == r->d[k].idx && d[k].nv == r->d[k].nv &&
                   d[k].ni == r->d[k].ni && d[k].prim == r->d[k].prim && d[k].fvf == r->d[k].fvf && d[k].stride == r->d[k].stride;
        for (unsigned k = 0; same && k < sizeof sc_fin; k++)
            same = MEM32(sk_addr(sc_fin[k])) == r->fin[k];
        for (unsigned k = 0; same && k < sizeof sc_dlt; k++)
            same = MEM32(sk_addr(sc_dlt[k])) - sk.before[sc_dlt[k]] == r->dlt[k];
        sc_ver_n++, sc_ver_bad += !same;
        if (!same && sc_ver_bad <= 64) {
            char why[200];
            d3d_capture_why(why, sizeof why);
            fprintf(stderr, "[skip] scene_cache verify: item 0x%08x drawn otherwise than its record (n %d / %u): %s; fz gen %u rec %u\n",
                    r->item, n, r->n, why, d3d_kept_gen(), r->gen);
        }
        if (pow2_hit(&sc_ver_n))
            fprintf(stderr, "[skip] scene_cache verify: %lu matches drawn, %lu differ\n", sc_ver_n, sc_ver_bad);
    }
    r->ok = 0;
    if (n <= 0) {
        if (r->fails < 255)
            r->fails++;
        r->retry = sc_frame + 64u;
        return;
    }
    r->fails = 0;
    uint32_t after[SK_WORDS];
    for (int i = 0; i < SK_WORDS; i++) {
        after[i] = MEM32(sk_addr(i));
        int known = i == 18 || i == 19;
        for (unsigned k = 0; k < sizeof sc_fin; k++)
            known |= i == sc_fin[k];
        if (!known && after[i] != sk.before[i]) {   /* a word its draw changed without a rule: not kept */
            static unsigned long unk[SK_WORDS];
            if (pow2_hit(&unk[i]))
                fprintf(stderr, "[skip] scene_cache: word %d (%s+0x%x) changed by an item's draw (%s): not kept, %lu times\n", i,
                        sk_word[i].gl ? "MGameGL" : "MGameD3D", sk_word[i].off, L.lo ? "lit" : "unlit", unk[i]);
            if (r->fails < 255)
                r->fails++;
            r->retry = sc_frame + 64u;
            return;
        }
    }
    r->mat = sk.mat, r->tex = sk.tex, r->dig = sk.dig, r->pre = sk.pre, r->n = (uint8_t)n, r->gen = d3d_kept_gen();
    for (unsigned k = 0; k < sizeof sc_fin; k++)
        r->fin[k] = after[sc_fin[k]];
    for (unsigned k = 0; k < sizeof sc_dlt; k++)
        r->dlt[k] = after[sc_dlt[k]] - sk.before[sc_dlt[k]];
    memcpy(r->d, d, (size_t)n * sizeof d[0]);
    r->L = L;
    r->st_ok = !L.lo && d3d_capture_state(r->st);   /* of a node, only the fog's range changes frame to frame (2026-11-28) */
    r->ok = 1;
}

/* The course drawn natively, step 4a (2026-11-28, TODO « the plan of 2026-11-28 evening » 4; fast
 * builds; option `course_native`, 0 by default, with the compact cache's records): a node of the
 * course whose record is valid, unlit and of one opaque state is not appended by 0x47c050 (scene.c,
 * after the game's own sphere test) but queued here; 0x46cfc0's first call sends the queue (cn_flush):
 * the world matrix of the pass once (the device's +0x148), each node's kept draws with its kept state
 * and the pass's fog, viewport and depth range. The game runs its item chain for the others only: its
 * current material and texture stay those of what it drew. The node's lamps are chosen at the take (their
 * off bits are read by the lit draws after the pass: without them the tunnel's lit walls went dark; lamps
 * in reach send the node the game's way, to be drawn lit). Not run for a queued node: 0x46cdd0, 0x4810b0 when it would
 * change nothing (the fade off, or the item's +0x70 the object's +0xd4 and +0x74 zero; the object's
 * +0xe4 cleared once, as each call clears it), mesh_draw, d3d_draw. The game's state may part (fewer
 * items: the MGameD3D counters; owner, 2026-11-28: the RNG may change in fast builds). */
#define CN_MAX 4096u
static sc_rec *cn_q[CN_MAX];
static uint32_t cn_n;
static int cn_mode = -1;
static unsigned long cn_sent, cn_lost, cn_taken;

static int cn_on(void)
{
    if (cn_mode < 0) {
        cn_mode = hal_option("course_native", 1) != 0;   /* on by default since 2026-11-28 (owner) */
        if (cn_mode)
            fprintf(stderr, "[skip] course_native=1: the course's cached nodes drawn without the item chain\n");
    }
    return cn_mode;
}

/* 0x47c050's append of a visible node (sph: the entry's +4, its view-space sphere): 1 queued here
 * (not appended), 0 the game's way */
static int cn_take(uint32_t node, uint32_t sph)
{
    if (!cn_on() || !sk.cache || sc_broken || cn_n >= CN_MAX)
        return 0;
    sc_rec *r = sc_find(node, 0);
    if (!r || !r->ok || !r->st_ok || r->L.lo)
        return 0;
    const uint32_t g = d3d_kept_gen();
    if (r->gen != g) {
        if (!d3d_kept_check(r->d, r->n)) {
            r->ok = 0;
            return 0;
        }
        r->gen = g;
    }
    /* its lamps chosen now, as 0x46cfc0's [renderer+8]+0x20 (the light manager, the entry's sphere) would
     * before its draw: the off bits later lit draws read; lamps in reach would light it (mesh_draw's lit
     * path, MGameGL +0x12958): then the game's way (the item's chain chooses them again, the same) */
    if (!sk.glb)
        return 0;
    {
        const uint32_t lm = MEM32(MEM32(0x50B110u) + 8), lvt = MEM32(lm), ls = g_esp - 0x80, e0 = g_esp;
        const uint32_t eax0 = g_eax, ecx0 = g_ecx, edx0 = g_edx;
        MEM32(ls - 4) = sph, MEM32(ls - 8) = lm;
        g_eax = lm, g_edx = lvt;
        call_va(ls - 8, MEM32(lvt + 0x20), 0x0046D018u);
        g_esp = e0, g_eax = eax0, g_ecx = ecx0, g_edx = edx0;
        if (MEM32(sk.glb + 0x12958u))
            return 0;
    }
    /* F2 (2026-11-29): a fade on, 0x4810b0 for it now, as its chain would after the lamps (the object
     * [0x50afd8], the item): it hands the mesh's fade over (d3d_fade_defer) and writes the item's +0x70,
     * +0x74 and the object's counters; the course's job then sends the fade's parameters (fz_mode 5). Its
     * draws not sendable so (colours in guest memory): the game's way (the chain's second call finds the
     * item faded) */
    if (MEM32(G_COLOUR_FADE_ON)) {
        const uint32_t e0 = g_esp, s = g_esp - 0x80, eax0 = g_eax, ecx0 = g_ecx, edx0 = g_edx;
        g_ecx = MEM32(0x50AFD8u);
        MEM32(s - 4) = node;
        call_atn(s - 4, 0x004810B0u, sub_004810B0);
        g_esp = e0, g_eax = eax0, g_ecx = ecx0, g_edx = edx0;
    }
    if (!d3d_course_ok(r->d, r->n))
        return 0;
    cn_q[cn_n++] = r;
    cn_taken++, cn_taken_frame++;
    return 1;
}

/* 0x46cfc0's end, before 0x46cec0 (self the renderer, sp a free stack slot): the queue sent, with
 * the fog's range the pass's items were drawn with (drawn: an item ran its chain in this pass) */
static void cn_flush(uint32_t self, uint32_t sp, int drawn)
{
    if (!cn_n)
        return;
    const uint32_t o2 = MEM32(self), vt2 = MEM32(o2), glb = MEM32(vt2 + 0x64) - 0xDB40u;
    if (sk.glb && glb == sk.glb) {              /* mesh_draw's first call, once: the world matrix */
        const uint32_t dev = MEM32(glb + 0x1274Cu), s = sp - 0x40, esp0 = g_esp;
        MEM32(s) = dev, MEM32(s + 4) = MEM32(glb + 0x12C68u);
        call_va(s, MEM32(MEM32(dev) + 0x148u), 0x1000DB6Bu);
        g_esp = esp0;
        if (MEM32(G_COLOUR_FADE_ON)) {
            const uint32_t obj = MEM32(0x50AFD8u);
            hle_touch(obj + 0xE4, 4);
            MEM32(obj + 0xE4) = 0;              /* what each 0x4810b0 call does first */
        }
        if (d3d_course_begin(drawn)) {          /* 4b: one render-thread job for the pass's nodes */
            for (uint32_t i = 0; i < cn_n; i++) {
                if (i + 4 < cn_n)
                    __builtin_prefetch(cn_q[i + 4]);
                if (d3d_course_add(cn_q[i]->d, cn_q[i]->n, cn_q[i]->st))
                    cn_sent++;
                else
                    cn_lost++;                  /* not drawn this frame (a fade handed over it, the lit output) */
            }
            d3d_course_end();
        } else
            cn_lost += cn_n;
    } else
        cn_lost += cn_n;
    cn_n = 0;
    static unsigned long said;
    if (pow2_hit(&said))
        fprintf(stderr, "[skip] course_native: %lu nodes taken, %lu sent, %lu lost\n", cn_taken, cn_sent, cn_lost);
}

/* before the item's draw (self the renderer, the draw's two arguments pushed below e, vt its
 * object's vtable): 1 when it was sent here (the caller skips the call), else 0 with the capture on */
static int sk_before(uint32_t self, uint32_t item, uint32_t vt, uint32_t e)
{
    sk.item = 0;
    if (!sk_on())
        return 0;
    WORK_ADD(WK_SK_TRIED, 1);
    if (!sk.glb) {
        sk.glb = MEM32(vt + 0x64) - 0xDB40u;    /* mesh_draw's entry */
        const uint32_t dev = MEM32(sk.glb + 0x1274Cu);
        sk.d3b = dev ? MEM32(MEM32(dev) + 0xC4) - 0x5170u : 0;
        sk.rule[2] = sk.rule[3] = sk.rule[11] = 1;
        sk.rule[17] = 1, sk.rule[18] = sk.rule[19] = 2;
        fprintf(stderr, "[skip] MGameGL at 0x%08x, MGameD3D at 0x%08x\n", sk.glb, sk.d3b);
    }
    if (!sk.d3b || MEM32(vt + 0x64) != sk.glb + 0xDB40u)
        return 0;
    if (sk.cache)
        return sc_broken ? 0 : sc_before(self, item, e);
    sk.items++;
    sk.item = item, sk.mat = MEM32(self + 0x214), sk.tex = MEM32(self + 0x9A80), sk.dig = d3d_state_digest();
    for (int i = 0; i < SK_WORDS; i++)
        sk.before[i] = MEM32(sk_addr(i));
    sk_rec *r = sk_rec_find(item, 0);
    int can = r && r->ok && r->mat == sk.mat && r->tex == sk.tex && r->dig == sk.dig;
    for (int i = 0; can && i < SK_WORDS; i++)
        if (sk.rule[i] != 2 && sk.before[i] != r->pre[i])
            can = 0;
    if (can && sk.mode) {
        /* mesh_draw's first call: the device's +0x148 (dev, MGameGL's current matrix): the world
         * matrix; below the draw's two arguments, as a call from there */
        const uint32_t dev = MEM32(sk.glb + 0x1274Cu), s = e - 0x10;
        MEM32(s) = dev, MEM32(s + 4) = MEM32(sk.glb + 0x12C68u);
        call_va(s, MEM32(MEM32(dev) + 0x148u), 0x1000DB6Bu);
        g_esp = e;
#ifdef SR2_HLE_DIRECT
        int (*prep)(uint32_t, uint32_t) = sr2_hle_lit_prep;   /* a lit item's lighting (MGameGL/mesh.c lit_prep) */
#else
        int (*prep)(uint32_t, uint32_t) = NULL;
#endif
        if (d3d_replay(item, prep, MEM32(e + 4), s)) {
            for (int i = 0; i < SK_WORDS; i++)
                if (sk.rule[i] == 1)
                    MEM32(sk_addr(i)) = r->fin[i];
                else if (sk.rule[i] == 2)
                    MEM32(sk_addr(i)) += r->dlt[i];
            sk.item = 0;
            if (pow2_hit(&sk.skipped))
                fprintf(stderr, "[skip] %lu of %lu scenery items sent from their record\n", sk.skipped, sk.items);
            return 1;
        }
    }
    d3d_capture_begin();
    if (sk.stat)
        sk.t0 = hal_now_us_ns();
    return 0;
}

static void sk_after(void)
{
    if (!sk.item)
        return;
    if (sk.cache) {
        sc_after();
        return;
    }
    if (sk.stat) {                              /* the class of this item's draw, and its time */
        const uint64_t ns = hal_now_us_ns() - sk.t0;
        uint32_t calls, kept, litf, lito, ch;
        d3d_capture_stats(&calls, &kept, &litf, &lito, &ch);
        int c = 2;
        if (!ch && calls && calls <= 8 && kept == calls)
            c = 0;
        else if (!ch && calls && calls <= 8 && litf && !lito && kept + litf == calls)
            c = 1;
        uint64_t dns, sns;
        d3d_capture_parts(&dns, &sns);
        sk.cls_n[c]++, sk.cls_ns[c] += ns, sk.cls_draws[c] += calls, sk.cls_dns[c] += dns, sk.cls_sns[c] += sns;
        if (pow2_hit(&sk.reports)) {
            static const char *const nm[3] = { "A unlit kept", "B lit all frozen", "C other" };
            for (int i = 0; i < 3; i++)
                if (sk.cls_n[i])
                    fprintf(stderr, "[litstat] %s: %llu items, %.2f draws each, %.2f us each (mesh_draw with d3d_draw): d3d_draw %.2f, "
                            "the light's snapshot %.2f, the rest of mesh_draw %.2f\n", nm[i],
                            (unsigned long long)sk.cls_n[i], (double)sk.cls_draws[i] / sk.cls_n[i], (double)sk.cls_ns[i] / sk.cls_n[i] / 1000.0,
                            (double)sk.cls_dns[i] / sk.cls_n[i] / 1000.0, (double)sk.cls_sns[i] / sk.cls_n[i] / 1000.0,
                            (double)(sk.cls_ns[i] - sk.cls_dns[i] - sk.cls_sns[i]) / sk.cls_n[i] / 1000.0);
        }
    }
    const int kept = d3d_capture_end(sk.item);
    sk_rec *r = sk_rec_find(sk.item, kept);
    if (!r)
        return;
    r->ok = 0;
    if (!kept)
        return;
    uint32_t after[SK_WORDS];
    for (int i = 0; i < SK_WORDS; i++) {
        after[i] = MEM32(sk_addr(i));
        if (after[i] != sk.before[i] && !sk.rule[i]) {
            sk.rule[i] = 2;
            fprintf(stderr, "[skip] word %d (%s+0x%x) found changed by an item's draw: its change added from now on\n", i,
                    sk_word[i].gl ? "MGameGL" : "MGameD3D", sk_word[i].off);
        }
    }
    r->ok = 1, r->mat = sk.mat, r->tex = sk.tex, r->dig = sk.dig;
    for (int i = 0; i < SK_WORDS; i++)
        r->pre[i] = sk.before[i], r->fin[i] = after[i], r->dlt[i] = after[i] - sk.before[i];
}
#else
#define sk_before(self, item, vt, e) 0
#define sk_after() ((void)0)
#endif

/* exe:0x46cfc0 (ecx an object, list, count, a third argument), thiscall ret
 * 0xc, once a frame from the scene walk (0x47bff5, 0x47c035): count zero,
 * nothing (eax 0, the flags of test eax, eax). Else [this+0x214] = 0,
 * [this+0x9a80] = -1, then for each 20-byte entry of the list (its first
 * word an item, then 16 bytes at +4): an item whose +0xc is not -1 and whose
 * flag word [[this+0x18] + 4 * that] has bit 8 goes to 0x46d8f0 (thiscall
 * this, item); any other to 0x46cdd0 (thiscall this, item), then the object
 * [this+8]'s method +0x20 (it, the entry's +4), 0x4810b0 (thiscall the third
 * argument, item) and the object [this]'s method +0x64 (it, [item]); the
 * count in its argument slot decremented each time (dec: the carry as the
 * last callee left it). Then 0x46cec0 (thiscall this). Registers at each call
 * as the lifted code has them (the callees' own pushes are compared by the
 * check); after the loop, as 0x46cec0 leaves them, edi, esi, ebp, ebx popped. */
static int hle_46cfc0(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
#ifdef SR2_WSET
    {
        extern long sr2_wset_call46;
        sr2_wset_call46++;
    }
#endif
    const uint32_t cnt = MEM32(sp + 8), edi0 = g_edi, self = g_ecx;
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    sc_frame++;
#endif
    MEM32(sp - 4) = edi0;                       /* mov eax, [esp+8]; test eax, eax; push edi; mov edi, ecx */
    g_eax = cnt;
    hle_flags_test(cnt);
    if (!cnt) {                                 /* je: pop edi; ret 0xc */
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
        cn_flush(self, sp, 0);                  /* every node drawn natively: the last pass's fog */
        sc_frame_end();
#endif
        g_esp = sp + 0x10;
        return 1;
    }
    MEM32(sp - 8) = g_ebx;                      /* push ebx; mov ebx, [esp+0xc]; push ebp; push esi */
    MEM32(sp - 0xc) = g_ebp;
    MEM32(sp - 0x10) = g_esi;
    g_ebx = MEM32(sp + 4);
    g_edi = self, g_esp = sp - 0x10;
    hle_touch(self + 0x214, 4);
    MEM32(self + 0x214) = 0;
    hle_touch(self + 0x9A80, 4);
    MEM32(self + 0x9A80) = 0xFFFFFFFFu;
    for (;;) {
        /* the registers as the callees left them (ebx, esi, edi, ebp: kept by them) */
        const uint32_t edi = g_edi, esi = MEM32(g_ebx), item_c = MEM32(esi + 0xC), ebp = g_ebx + 4;
#ifdef SR2_SCENETAG
        {                                       /* the item's section (scene.c's study table) */
            const uint32_t ix = (g_ebx - 0x54E2C0u) / 0x14u;
            sr2_scene_sec = g_ebx >= 0x54E2C0u && ix < 4096u ? sr2_st_entry_root[ix] : 0;
        }
#endif
        g_ebx += 0x14;
        g_esi = esi, g_ebp = ebp, g_eax = item_c;
        int special = 0;
        if (item_c != 0xFFFFFFFFu) {
            const uint32_t tab = MEM32(edi + 0x18);
            g_ecx = tab;
            special = (MEM8(tab + item_c * 4) & 8) != 0;
        }
        uint32_t e = g_esp;
        if (special) {                          /* push esi; mov ecx, edi; call 0x46d8f0 */
            MEM32(e - 4) = esi;
            g_ecx = edi;
            RECOMP_CALL_SITE(0x0046D007u);
            call_atn(e - 4, 0x0046D8F0u, sub_0046D8F0);
        } else {
#ifdef SR2_WSET
            /* the item's chain measured (platform/linux/wset.c): SR2_WSET_FRAMES=from:count of this
             * routine's calls (one a race frame) */
            extern void sr2_wset_init(uintptr_t), sr2_wset_begin(int), sr2_wset_end(int, uint32_t);
            extern uint32_t sr2_wset_draws, sr2_wset_frozen;
            static long ws_from = -2, ws_n;
            extern long sr2_wset_call46;
            const long ws_call = sr2_wset_call46;
            static uint32_t ws_frame = 0xFFFFFFFFu;
            if (ws_from == -2) {
                const char *v = getenv("SR2_WSET_FRAMES");
                ws_from = v ? strtol(v, NULL, 10) : -1, ws_n = v && strchr(v, ':') ? strtol(strchr(v, ':') + 1, NULL, 10) : 0;
                if (ws_from >= 0)
                    sr2_wset_init((uintptr_t)ADDR(0));
            }
            const int ws_on = ws_from >= 0 && ws_call >= ws_from && ws_call < ws_from + ws_n;
            const uint32_t ws_esp = g_esp;
            if (ws_on) {
                sr2_wset_draws = sr2_wset_frozen = 0;
                sr2_wset_begin(ws_frame != (uint32_t)ws_call);
                ws_frame = (uint32_t)ws_call;
            }
#endif
#ifdef SR2_LIGHTPROOF
            {                                   /* the item's chain named (platform/linux/lightproof.c) */
                extern void sr2_lp_item(uint32_t);
                static uint32_t lp_seq;
                sr2_lp_item(++lp_seq ? lp_seq : ++lp_seq);
            }
#endif
            MEM32(e - 4) = esi;                 /* push esi; mov ecx, edi; call 0x46cdd0 */
            g_ecx = edi;
            RECOMP_CALL_SITE(0x0046D011u);
            call_atn(e - 4, 0x0046CDD0u, sub_0046CDD0);
            const uint32_t obj = MEM32(g_edi + 8), vt = MEM32(obj);  /* push ebp; push eax; call [edx+0x20] */
            e = g_esp;
            MEM32(e - 4) = g_ebp, MEM32(e - 8) = obj;
            g_eax = obj, g_edx = vt;
            RECOMP_CALL_SITE(0x0046D01Bu);
            call_va(e - 8, MEM32(vt + 0x20), 0x0046D018u);
            e = g_esp;                          /* mov ecx, [esp+0x1c]; push esi; call 0x4810b0 */
            g_ecx = MEM32(e + 0x1C);
            MEM32(e - 4) = g_esi;
            RECOMP_CALL_SITE(0x0046D025u);
            call_atn(e - 4, 0x004810B0u, sub_004810B0);
            const uint32_t edx = MEM32(g_esi), o2 = MEM32(g_edi), vt2 = MEM32(o2);   /* push edx; push eax; call [ecx+0x64] */
            e = g_esp;
            MEM32(e - 4) = edx, MEM32(e - 8) = o2;
            g_edx = edx, g_eax = o2, g_ecx = vt2;
            if (sk_before(edi, g_esi, vt2, e - 8))
                g_esp = e;                      /* sent from its record: as after the call's ret 8 */
            else {
                RECOMP_CALL_SITE(0x0046D030u);
                call_va(e - 8, MEM32(vt2 + 0x64), 0x0046D02Du);
                sk_after();
            }
#ifdef SR2_LIGHTPROOF
            {
                extern void sr2_lp_item(uint32_t);
                sr2_lp_item(0);
            }
#endif
#ifdef SR2_WSET
            if (ws_on)                          /* 0 every draw frozen unchanged and unlit, 1 the others, 2 no draw */
                sr2_wset_end(!sr2_wset_draws ? 2 : sr2_wset_draws == sr2_wset_frozen ? 0 : 1, ws_esp);
#endif
        }
        e = g_esp;                              /* dec dword [esp+0x18]; jne */
        const uint32_t old = MEM32(e + 0x18);
        MEM32(e + 0x18) = old - 1;
        g_flag_k = FK_DEC, g_flag_a = old, g_flag_b = 1;
        if (old == 1)
            break;
    }
#ifdef SR2_WSET
    {
        extern void sr2_wset_report(const char *const names[4]);
        extern long sr2_wset_call46;
        const char *v = getenv("SR2_WSET_FRAMES");
        if (v && sr2_wset_call46 == strtol(v, NULL, 10) + (strchr(v, ':') ? strtol(strchr(v, ':') + 1, NULL, 10) : 0)) {
            static const char *const names[4] = { "every draw frozen, unchanged, unlit", "other draws", "no draw", "-" };
            sr2_wset_report(names);
        }
    }
#endif
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    cn_flush(g_edi, g_esp, 1);                  /* the course's natively drawn nodes (4a), after the items */
    sc_frame_end();
#endif
    g_ecx = g_edi;                              /* mov ecx, edi; call 0x46cec0 */
    RECOMP_CALL_SITE(0x0046D03Du);
    call_atn(g_esp, 0x0046CEC0u, sub_0046CEC0);
    {                                           /* pop esi, ebp, ebx, edi; ret 0xc */
        const uint32_t e = g_esp;
        g_esi = MEM32(e), g_ebp = MEM32(e + 4), g_ebx = MEM32(e + 8), g_edi = MEM32(e + 0xC);
        g_esp = e + 0x10 + 4 + 0xC;
    }
    return 1;
}
