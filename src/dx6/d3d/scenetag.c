/* d3d/scenetag.c — a study build (SCENETAG=1, with FAST=1 GAMEHLE=1): the freeze's verdict on
 * each draw counted by the scene's flow that made it (owner, 2026-11-23: « which buckets of the
 * scenery are always frozen »). The tags are set by src/hle/exe/scene.c (0x47bed0, 0x47b610):
 * 0 outside the scene pass, 1 exe 0x46cfc0's items (the course's nodes, 0x47c050), 2 0x47b610's
 * sorted items (bucket 0), 3..14 buckets 1..12, 15 the rest of 0x47bed0, 16 the batch flush
 * 0x47b7a0. Part of freeze.c (one translation unit), never compiled alone; picture and state
 * untouched (it only counts). Lines « [stag] » on stderr at each stage's end and at the exit. */

#define ST_TAGS 17
uint32_t sr2_scene_tag, sr2_scene_vt;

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
}

static void st_count(const draw_job *j, int why, fz_ent *e, uint32_t vb)
{
    static int reg;
    if (!reg)
        reg = 1, atexit(st_atexit);
    const uint32_t t = sr2_scene_tag < ST_TAGS ? sr2_scene_tag : 0;
    const int lit = j->light != 0;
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
