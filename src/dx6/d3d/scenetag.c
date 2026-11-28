/* d3d/scenetag.c — a study build (SCENETAG=1, with FAST=1 GAMEHLE=1): the freeze's verdict on
 * each draw counted by the scene's flow that made it (owner, 2026-11-23: « which buckets of the
 * scenery are always frozen »). The tags are set by src/hle/exe/scene.c (0x47bed0, 0x47b610):
 * 0 outside the scene pass, 1 exe 0x46cfc0's items (the course's nodes, 0x47c050), 2 0x47b610's
 * sorted items (bucket 0), 3..14 buckets 1..12, 15 the rest of 0x47bed0, 16 the batch flush
 * 0x47b7a0. Part of freeze.c (one translation unit), never compiled alone; picture and state
 * untouched (it only counts). Lines « [stag] » on stderr at each stage's end and at the exit. */

#define ST_TAGS 17
uint32_t sr2_scene_tag, sr2_scene_vt;

/* The batches a baked course would draw (2026-11-28, study/draw-chain-review.md §3.1): per frame,
 * the frozen unlit draws of 0x46cfc0's items (tag 1) and of bucket 0 (tag 2), the items' sections
 * (the tree root 0x47c050 collected them from: one section at one level of detail), the pairs
 * section x draw state, and the draw states (the hal_draw_state core: texture, blending, depth,
 * fog...). Written at the exit: « [stag] batches ». */
uint32_t sr2_st_entry_root[4096], sr2_scene_sec;
enum { SB_SET = 1024, SB_FRAMES = 1u << 17 };
typedef struct { uint16_t d1, d2, sec1, pair1, st1, st2, st12, lit12, other; } sb_frame;
static sb_frame *sb_fr;
static uint32_t sb_n, sb_cur = 0xFFFFFFFFu;
static uint32_t sb_sec[SB_SET], sb_pair[SB_SET], sb_st1[SB_SET], sb_st2[SB_SET], sb_st12[SB_SET];
static sb_frame sb_now;
static void sb_print(void);

static int sb_put(uint32_t *set, uint32_t key)  /* 1 when the key is new this frame (keys are never 0) */
{
    key |= 1u;
    uint32_t k = (key * 2654435761u) & (SB_SET - 1);
    for (uint32_t p = 0; p < SB_SET; p++, k = (k + 1) & (SB_SET - 1)) {
        if (set[k] == key)
            return 0;
        if (!set[k])
            return set[k] = key, 1;
    }
    return 0;
}

static uint32_t sb_hash(const void *v, size_t n)
{
    const uint8_t *b = v;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}

static void sb_flush(void)
{
    if (sb_cur != 0xFFFFFFFFu && (sb_now.d1 || sb_now.d2)) {
        if (!sb_fr)
            sb_fr = calloc(SB_FRAMES, sizeof *sb_fr);
        if (sb_fr && sb_n < (uint32_t)SB_FRAMES) {
            sb_fr[sb_n++] = sb_now;
            if (!(sb_n & 1023))                 /* a run may end by a quit: no exit report */
                sb_print();
        }
    }
    memset(&sb_now, 0, sizeof sb_now);
    memset(sb_sec, 0, sizeof sb_sec), memset(sb_pair, 0, sizeof sb_pair);
    memset(sb_st1, 0, sizeof sb_st1), memset(sb_st2, 0, sizeof sb_st2), memset(sb_st12, 0, sizeof sb_st12);
}

static void sb_count(const draw_job *j, uint32_t t, int lit, int why, uint32_t frame)
{
    if (frame != sb_cur)
        sb_flush(), sb_cur = frame;
    if (t != 1 && t != 2) {
        sb_now.other++;
        return;
    }
    if (lit || why != STW_FROZEN) {
        sb_now.lit12++;
        return;
    }
    const uint32_t st = sb_hash(j->s_core, sizeof j->s_core);
    if (t == 1) {
        sb_now.d1++;
        sb_now.sec1 += sb_put(sb_sec, sr2_scene_sec);
        sb_now.pair1 += sb_put(sb_pair, sr2_scene_sec * 0x9E3779B1u ^ st);
        sb_now.st1 += sb_put(sb_st1, st);
    } else {
        sb_now.d2++;
        sb_now.st2 += sb_put(sb_st2, st);
    }
    sb_now.st12 += sb_put(sb_st12, st);
}

static int sb_cmp(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static void sb_report(void)
{
    sb_flush();
    sb_print();
}

static void sb_print(void)
{
    if (!sb_n)
        return;
    /* the heavy frames: the top tenth by all draws counted here */
    uint32_t *tot = malloc(sb_n * sizeof *tot);
    if (!tot)
        return;
    for (uint32_t i = 0; i < sb_n; i++)
        tot[i] = sb_fr[i].d1 + sb_fr[i].d2 + sb_fr[i].lit12 + sb_fr[i].other;
    qsort(tot, sb_n, sizeof *tot, sb_cmp);
    const uint32_t cut = tot[sb_n * 9 / 10];
    free(tot);
    for (int heavy = 0; heavy < 2; heavy++) {
        double s[9] = {0};
        uint32_t n = 0;
        for (uint32_t i = 0; i < sb_n; i++) {
            const sb_frame *f = &sb_fr[i];
            if (heavy && (uint32_t)(f->d1 + f->d2 + f->lit12 + f->other) < cut)
                continue;
            n++;
            s[0] += f->d1, s[1] += f->d2, s[2] += f->sec1, s[3] += f->pair1, s[4] += f->st1;
            s[5] += f->st2, s[6] += f->st12, s[7] += f->lit12, s[8] += f->other;
        }
        if (!n)
            continue;
        fprintf(stderr, "[stag] batches %s: %u frames; a frame: items frozen unlit %.1f in %.1f sections, "
                "%.1f section x state pairs, %.1f states; bucket 0 frozen unlit %.1f, %.1f states; "
                "both %.1f states; items and bucket 0 lit or not frozen %.1f; other draws %.1f\n",
                heavy ? "heavy (top tenth)" : "all", n, s[0] / n, s[2] / n, s[3] / n, s[4] / n, s[1] / n,
                s[5] / n, s[6] / n, s[7] / n, s[8] / n);
    }
}

static const char *const st_why_name[STW_N] = {
    "off", "nostatic", "banned", "noslot", "mobile", "full", "dirty", "frozen", "litchg", "prob", "new", "idsover",
};
static const char *st_tag_name(uint32_t t)
{
    static const char *const n[ST_TAGS] = { "other", "items46cfc0", "sorted_b0", "b1", "b2", "b3", "b4", "b5", "b6",
                                            "b7", "b8", "b9", "b10", "b11", "b12", "bed0_rest", "batch_flush" };
    return t < ST_TAGS ? n[t] : "?";
}

/* the draws: [tag][lit][why], and their vertex bytes */
static uint64_t st_draws[2][ST_TAGS][2][STW_N], st_bytes[2][ST_TAGS][2][STW_N];   /* [0] the stage, [1] the whole run */
/* the meshes: per tag, at the stage's end (the freeze's table), then summed */
static uint64_t st_mesh[ST_TAGS][6];            /* entries, ever frozen, unfrozen, mobile, shared with another tag, still frozen */
/* the buckets' lists frame to frame (0x47b610): [bucket 1..12] */
static struct { uint64_t frames, nonempty, changed, pieces, drawn; uint32_t last, maxp; } st_bk[12];
/* the piece classes (vtables) per tag */
#define ST_VTN 2048u
static struct { uint32_t vt, tag; uint64_t draws, frozen, nostatic, lit, mobile; } st_vtab[ST_VTN];
static uint32_t st_stages, st_frames0;

void sr2_st_bucket_frame(uint32_t b, uint32_t hash, uint32_t pieces, uint32_t drawn)
{
    if (b >= 12)
        return;
    st_bk[b].frames++;
    st_bk[b].nonempty += pieces != 0;
    st_bk[b].changed += st_bk[b].frames > 1 && hash != st_bk[b].last;
    st_bk[b].last = hash;
    st_bk[b].pieces += pieces, st_bk[b].drawn += drawn;
    if (pieces > st_bk[b].maxp)
        st_bk[b].maxp = pieces;
}

static void st_report(int whole);
static void st_tally_meshes(void);
static void st_atexit(void)
{
    st_tally_meshes();
    st_report(1);
    sb_report();
}

static void st_count(const draw_job *j, int why, fz_ent *e, uint32_t vb)
{
    static int reg;
    if (!reg)
        reg = 1, atexit(st_atexit);
    const uint32_t t = sr2_scene_tag < ST_TAGS ? sr2_scene_tag : 0;
    const int lit = j->light != 0;
    sb_count(j, t, lit, why, fz_frame);
    for (int w = 0; w < 2; w++)
        st_draws[w][t][lit][why]++, st_bytes[w][t][lit][why] += vb;
    if (e) {
        e->st_tags |= 1u << t;
        if (why == STW_FROZEN || why == STW_NEW)
            e->st_was_frozen = 1;
        else if (e->st_was_frozen && (why == STW_DIRTY || why == STW_BANNED || why == STW_LITCHG || why == STW_MOBILE || why == STW_FULL))
            e->st_unfrozen = 1;
    }
    if (t >= 2 && t <= 14 && sr2_scene_vt) {    /* the bucket's piece class */
        uint32_t k = (sr2_scene_vt * 2654435761u ^ t * 40503u) & (ST_VTN - 1);
        for (uint32_t p = 0; p < 64; p++, k = (k + 1) & (ST_VTN - 1)) {
            if (!st_vtab[k].vt || (st_vtab[k].vt == sr2_scene_vt && st_vtab[k].tag == t)) {
                st_vtab[k].vt = sr2_scene_vt, st_vtab[k].tag = t;
                st_vtab[k].draws++, st_vtab[k].lit += lit;
                st_vtab[k].frozen += why == STW_FROZEN || why == STW_NEW;
                st_vtab[k].nostatic += why == STW_NOSTATIC;
                st_vtab[k].mobile += why == STW_MOBILE || why == STW_DIRTY || why == STW_BANNED || why == STW_LITCHG;
                break;
            }
        }
    }
}

static void st_tally_meshes(void)                /* the freeze's table walked: each entry's flows */
{
    if (!fz_tab)
        return;
    for (uint32_t k = 0; k < FZ_TAB; k++) {
        const fz_ent *e = &fz_tab[k];
        if (!e->used || !e->st_tags)
            continue;
        const int shared = __builtin_popcount(e->st_tags) > 1;
        for (uint32_t t = 0; t < ST_TAGS; t++) {
            if (!(e->st_tags >> t & 1))
                continue;
            st_mesh[t][0]++;
            st_mesh[t][1] += e->st_was_frozen;
            st_mesh[t][2] += e->st_unfrozen;
            st_mesh[t][3] += e->mobile;
            st_mesh[t][4] += shared;
            st_mesh[t][5] += e->id != 0;
        }
    }
}

static void st_report(int whole)
{
    const int w = whole ? 1 : 0;
    fprintf(stderr, "[stag] %s at frame %u (stage %u)\n", whole ? "== whole run" : "-- stage end", fz_frame, st_stages);
    for (uint32_t t = 0; t < ST_TAGS; t++)
        for (int lit = 0; lit < 2; lit++) {
            uint64_t n = 0;
            for (int y = 0; y < STW_N; y++)
                n += st_draws[w][t][lit][y];
            if (!n)
                continue;
            char line[512];
            int o = snprintf(line, sizeof line, "[stag] draws %s %s n=%llu", st_tag_name(t), lit ? "lit" : "unlit", (unsigned long long)n);
            for (int y = 0; y < STW_N; y++)
                if (st_draws[w][t][lit][y])
                    o += snprintf(line + o, sizeof line - (size_t)o, " %s=%llu", st_why_name[y], (unsigned long long)st_draws[w][t][lit][y]);
            fprintf(stderr, "%s\n", line);
        }
    if (!whole)
        return;
    for (uint32_t t = 0; t < ST_TAGS; t++)
        if (st_mesh[t][0])
            fprintf(stderr, "[stag] meshes %s entries=%llu ever_frozen=%llu unfrozen=%llu mobile=%llu shared=%llu frozen_at_end=%llu\n",
                    st_tag_name(t), (unsigned long long)st_mesh[t][0], (unsigned long long)st_mesh[t][1],
                    (unsigned long long)st_mesh[t][2], (unsigned long long)st_mesh[t][3], (unsigned long long)st_mesh[t][4],
                    (unsigned long long)st_mesh[t][5]);
    for (int b = 0; b < 12; b++)
        if (st_bk[b].frames)
            fprintf(stderr, "[stag] bucket b%d frames=%llu nonempty=%llu list_changed=%llu pieces=%llu drawn=%llu max=%u\n", b + 1,
                    (unsigned long long)st_bk[b].frames, (unsigned long long)st_bk[b].nonempty, (unsigned long long)st_bk[b].changed,
                    (unsigned long long)st_bk[b].pieces, (unsigned long long)st_bk[b].drawn, st_bk[b].maxp);
    for (uint32_t k = 0; k < ST_VTN; k++)
        if (st_vtab[k].vt)
            fprintf(stderr, "[stag] class %s vt=0x%08x draws=%llu frozen=%llu nostatic=%llu lit=%llu mobile=%llu\n", st_tag_name(st_vtab[k].tag),
                    st_vtab[k].vt, (unsigned long long)st_vtab[k].draws, (unsigned long long)st_vtab[k].frozen,
                    (unsigned long long)st_vtab[k].nostatic, (unsigned long long)st_vtab[k].lit, (unsigned long long)st_vtab[k].mobile);
}

static void st_stage_end(void)                   /* fz_reset, before the table is cleared */
{
    uint64_t n = 0;
    for (uint32_t t = 0; t < ST_TAGS; t++)
        for (int y = 0; y < STW_N; y++)
            n += st_draws[0][t][0][y] + st_draws[0][t][1][y];
    st_tally_meshes();
    if (n) {
        st_stages++;
        st_report(0);
        st_report(1);
    }
    memset(st_draws[0], 0, sizeof st_draws[0]);
    memset(st_bytes[0], 0, sizeof st_bytes[0]);
    (void)st_frames0;
}
